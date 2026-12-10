// SPDX-License-Identifier: GPL-3.0-or-later
// Row 283 (fix-283-final-blow-frames): WHICH part of co-op's frame work made a slow present. The 5 s tally
// (hookshot/src/coop_frame_cost.h, `coop: frame:`) proved it is ours: in the 0.13.x player logs every boss kill, and
// ~93% of the events our Link is in (any cutscene or talk), are followed by ~5 calls of our present-site work over
// 25 ms (52-120 ms), while events with no local event work almost never are. That line cannot say which part.
//
// Marks: named checkpoints in the frame work. Mark("x") closes the span since the call began or since the last mark
// and names it "x" (the part that just ran); End() closes the rest as "rest" and gives the longest span. Per thread
// (the frame work runs on one thread at a time, OnFrameGate), nothing allocated: two clock reads a mark.
//
// Window: for kWindowUs after a boss is beaten (`the group beat the boss of room`) or our Link's event begins, one
// line per present slower than kSlowUs: `boss kill frame: <ms> ours=<ms> top=<part> <ms>` (or `event start frame:`),
// at most kLinesMax a window. Outside a window: nothing said, nothing built.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>

namespace CoopFrameTop {

inline constexpr std::uint64_t kSlowUs = 25'000;       // as coop_frame_cost.h: a frame and a half at 60 Hz
inline constexpr std::uint64_t kWindowUs = 10'000'000;  // the brief's 10 s after the kill
inline constexpr unsigned kLinesMax = 40;               // a window's lines at most (a PC slow all along says enough)

struct Top {
    const char* name = "none";
    std::uint64_t us = 0;
};

class Marks {
public:
    void Begin(std::uint64_t now_us) noexcept {
        last_us_ = now_us;
        top_ = Top{};
        open_ = true;
    }
    // The span since the last mark (or Begin) was the part `name` (a string literal). Before Begin: nothing.
    void Mark(const char* name, std::uint64_t now_us) noexcept {
        if (!open_) return;
        Close(name, now_us);
    }
    Top End(std::uint64_t now_us) noexcept {
        if (open_) Close("rest", now_us);
        open_ = false;
        return top_;
    }

private:
    void Close(const char* name, std::uint64_t now_us) noexcept {
        const std::uint64_t span = now_us >= last_us_ ? now_us - last_us_ : 0;
        if (span > top_.us) top_ = Top{name, span};
        last_us_ = now_us;
    }
    std::uint64_t last_us_ = 0;
    Top top_{};
    bool open_ = false;
};

// A boss's own body (an Enemy_DungeonBoss_ actor that is not one of its parts or spawns: Gohma's eggs, the baby
// Dodongos, Bongo Bongo's hands, Barinade's jellyfish), as reports/boss-blow-283.md counted deaths.
inline bool MainBossBody(std::string_view name) noexcept {
    if (!name.starts_with("Enemy_DungeonBoss_")) return false;
    for (const std::string_view part : {"Egg", "Baby", "_Hand", "Spawn", "Jellyfish"}) {
        if (name.find(part) != std::string_view::npos) return false;
    }
    return true;
}

enum class Why : int { none = 0, boss_kill = 1, event_start = 2 };

class Window {
public:
    // Any thread: a boss was beaten or our Link's event began. A boss kill is not displaced by an event start (the
    // death's own cutscene begins right after it).
    void Open(Why why, std::uint64_t now_us) noexcept {
        if (why == Why::event_start && Current(now_us) == Why::boss_kill) return;
        lines_.store(0, std::memory_order_relaxed);
        until_us_.store(now_us + kWindowUs, std::memory_order_relaxed);
        why_.store(static_cast<int>(why), std::memory_order_release);
    }
    Why Current(std::uint64_t now_us) const noexcept {
        const Why why = static_cast<Why>(why_.load(std::memory_order_acquire));
        return why != Why::none && now_us < until_us_.load(std::memory_order_relaxed) ? why : Why::none;
    }
    // One present: `frame_us` since the one before, `ours_us` our work in it, `top` its longest part.
    std::optional<std::string> Note(std::uint64_t frame_us, std::uint64_t ours_us, const Top& top,
                                    std::uint64_t now_us) {
        const Why why = Current(now_us);
        if (why == Why::none || frame_us < kSlowUs) return std::nullopt;
        if (lines_.fetch_add(1, std::memory_order_relaxed) >= kLinesMax) return std::nullopt;
        char text[200];
        std::snprintf(text, sizeof text, "%s frame: %.1f ms ours=%.1f ms top=%s %.1f ms",
                      why == Why::boss_kill ? "boss kill" : "event start", static_cast<double>(frame_us) / 1000.0,
                      static_cast<double>(ours_us) / 1000.0, top.name, static_cast<double>(top.us) / 1000.0);
        return std::string(text);
    }

private:
    std::atomic<int> why_{0};
    std::atomic<std::uint64_t> until_us_{0};
    std::atomic<unsigned> lines_{0};
};

// The module's: hos_coop_frame Begins/Ends the marks; the frame work marks its parts; boss / event code opens the
// window. NowUs as CoopEvery's steady clock (the callers pass it).
inline Marks& ThreadMarks() noexcept {
    thread_local Marks marks;
    return marks;
}
inline Window& TheWindow() noexcept {
    static Window window;
    return window;
}
// The steady clock in microseconds (CoopEvery::NowUs's and hos_coop_frame's clock).
inline std::uint64_t NowUs() noexcept {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count());
}
// The part of the frame work that just ran was `name` (a string literal).
inline void Here(const char* name) noexcept { ThreadMarks().Mark(name, NowUs()); }

}  // namespace CoopFrameTop
