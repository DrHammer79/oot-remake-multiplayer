// SPDX-License-Identifier: GPL-3.0-or-later
// A disk scan kept on a worker thread, so the game's threads never wait for the disk: they ask for a new scan
// (Request) and read the last finished one (Latest). WriteLater does the same for a small file's writes.
// Without it the 600-frame character check walked the mods folders on the game's present thread: a hitch every 10 s on
// a hard disk or an SD card.
#pragma once

#include <condition_variable>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

namespace CoopBackgroundScan {

template <class T>
class Scan {
public:
    using Make = std::function<T()>;                    // the scan; runs on the worker, with no lock of ours held
    using Failed = std::function<void(const char*)>;    // a scan threw (the one before it is kept)

    explicit Scan(Make make, Failed failed = {}) : make_(std::move(make)), failed_(std::move(failed)) {}
    Scan(const Scan&) = delete;
    Scan& operator=(const Scan&) = delete;
    ~Scan() {
        {
            std::lock_guard lock(mutex_);
            stop_ = true;
        }
        changed_.notify_all();
        if (worker_.joinable()) worker_.join();
    }

    // Asks for a new scan and returns at once. Asks made while a scan runs make one more after it.
    void Request() {
        std::lock_guard lock(mutex_);
        RequestLocked();
    }

    // The last finished scan; null before the first one. Never waits for a scan.
    std::shared_ptr<const T> Latest() const {
        std::lock_guard lock(mutex_);
        return latest_;
    }

    // As Latest, but with no scan finished yet it waits for the first one (asking for it if nobody did): for a caller
    // that cannot go on without an answer. Null only when that scan threw.
    std::shared_ptr<const T> First() {
        std::unique_lock lock(mutex_);
        if (finished_ == 0) {
            if (!asked_ && !running_) RequestLocked();
            changed_.wait(lock, [this] { return finished_ != 0; });
        }
        return latest_;
    }

    // Scans finished, thrown ones too (tests).
    std::uint64_t Finished() const {
        std::lock_guard lock(mutex_);
        return finished_;
    }

private:
    void RequestLocked() {
        if (!worker_.joinable()) worker_ = std::thread([this] { Work(); });
        asked_ = true;
        changed_.notify_all();
    }
    void Work() {
        std::unique_lock lock(mutex_);
        for (;;) {
            changed_.wait(lock, [this] { return stop_ || asked_; });
            if (stop_) return;
            asked_ = false;
            running_ = true;
            lock.unlock();
            std::shared_ptr<const T> made;
            try {
                made = std::make_shared<const T>(make_());
            } catch (const std::exception& e) {
                if (failed_) failed_(e.what());
            } catch (...) {
                if (failed_) failed_("unknown");
            }
            lock.lock();
            if (made) latest_ = std::move(made);
            running_ = false;
            ++finished_;
            changed_.notify_all();
        }
    }

    const Make make_;
    const Failed failed_;
    mutable std::mutex mutex_;   // (never held over a scan)
    std::condition_variable changed_;
    std::shared_ptr<const T> latest_;
    std::uint64_t finished_ = 0;
    bool asked_ = false;
    bool running_ = false;
    bool stop_ = false;
    std::thread worker_;
};

// A small file kept on a worker: Write returns at once, the latest text wins, and it goes through a temporary file so
// a game closed in the middle never leaves a cut file.
class WriteLater {
public:
    using Failed = std::function<void(const char*)>;
    explicit WriteLater(std::filesystem::path file, Failed failed = {})
        : file_(std::move(file)), worker_([this] { return WritePending(); }, std::move(failed)) {}

    void Write(std::string text) {
        {
            std::lock_guard lock(mutex_);
            pending_ = std::move(text);
        }
        worker_.Request();
    }
    std::uint64_t Finished() const { return worker_.Finished(); }   // (tests)

private:
    bool WritePending() {
        std::optional<std::string> text;
        {
            std::lock_guard lock(mutex_);
            text.swap(pending_);
        }
        if (!text) return false;   // (an earlier pass already took the latest)
        std::filesystem::path tmp = file_;
        tmp += ".tmp";
        {
            std::ofstream out(tmp, std::ios::trunc);
            out << *text;
            out.close();
            if (!out) throw std::runtime_error("could not be written");
        }
        std::filesystem::rename(tmp, file_);
        return true;
    }
    const std::filesystem::path file_;
    std::mutex mutex_;
    std::optional<std::string> pending_;   // (mutex_)
    Scan<bool> worker_;                    // (last: its thread stops before the rest goes)
};

}  // namespace CoopBackgroundScan
