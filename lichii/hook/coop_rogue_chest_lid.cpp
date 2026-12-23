// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_rogue_chest_lid.h"

#include <array>
#include <cstring>
#include <string_view>
#include <utility>

namespace CoopRogueChest {

namespace {
// Our block in the game's memory: the play request (as the puppets', coop_emote_body.cpp), then the command's name.
constexpr std::size_t kPlaySize = 0x30;
constexpr std::size_t kTextSize = 0x40;
constexpr std::size_t kBlockSize = kPlaySize + kTextSize;
constexpr std::string_view kClosed = "Close";       // Sync::kChestClosedIdle
constexpr const char* kOpenIdle = "OpenWait";       // Sync::kChestOpenIdle
bool IsClosed(const std::string& pose) { return pose.find(kClosed) != std::string::npos; }
}  // namespace

void LidPlayer::Watch(std::uint64_t address, std::uint16_t number, std::string actor, std::string opening) {
    std::lock_guard lock(mutex_);
    if (number != number_) {
        left_ = false;
        play_ = Play::none;
        plays_ = 0;
        seen_closed_ = false;
    }
    if (address != address_) seen_closed_ = false;   // (made again: it is closed first)
    number_ = number;
    address_ = address;
    actor_ = std::move(actor);
    opening_ = std::move(opening);
}

void LidPlayer::Show() {
    std::lock_guard lock(mutex_);
    if (play_ == Play::none && !left_) play_ = Play::asked;
}

Lid LidPlayer::Now() const {
    std::lock_guard lock(mutex_);
    return left_ ? Lid::left : seen_closed_ ? Lid::closed : Lid::unread;
}

std::vector<std::string> LidPlayer::TakeNotes() {
    std::lock_guard lock(mutex_);
    return std::exchange(notes_, {});
}

std::optional<CoopPuppet::Call> LidPlayer::PlayAs(CoopPuppet::Guest& guest, const std::string& command,
                                                  std::uint64_t main) {
    std::array<char, kTextSize> text{};
    if (command.empty() || command.size() >= text.size()) return std::nullopt;
    std::memcpy(text.data(), command.data(), command.size());
    const std::uint64_t name = block_ + kPlaySize;
    std::array<std::uint8_t, kPlaySize> request{};
    const float rate = 1.0f, unset = -1.0f;
    std::memcpy(request.data(), &address_, 8);
    std::memcpy(request.data() + 0x08, &name, 8);
    std::memcpy(request.data() + CoopPuppet::addr::kPlayRate, &rate, 4);
    std::memcpy(request.data() + 0x18, &unset, 4);
    std::memcpy(request.data() + 0x1c, &unset, 4);
    if (!guest.Write(name, text.data(), text.size()) || !guest.Write(block_, request.data(), request.size())) {
        return std::nullopt;
    }
    CoopPuppet::Call c;
    c.function = main + CoopPuppet::addr::kPlayAs;
    c.x[0] = block_;
    return c;
}

std::optional<CoopPuppet::Call> LidPlayer::Next(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                                std::uint64_t now_ms, std::uint64_t main, const Facts& facts) {
    std::lock_guard lock(mutex_);
    if (after_call) {
        if (std::exchange(asked_malloc_, false)) block_ = result;   // (0: asked again next frame)
        return std::nullopt;                                        // (one call a frame is enough here)
    }
    if (address_ == 0 || main == 0 || !facts.is || !facts.pose || !facts.is(address_, actor_)) return std::nullopt;
    const std::string pose = facts.pose(address_).value_or("");
    if (pose.empty()) return std::nullopt;
    const bool closed = IsClosed(pose);
    if (play_ == Play::none) {
        if (closed) {
            seen_closed_ = true;
        } else if (seen_closed_ && !left_) {
            left_ = true;
            notes_.push_back("chest " + std::to_string(number_) + " opened here: it plays '" + pose + "'");
        }
        return std::nullopt;
    }
    if (play_ == Play::done) return std::nullopt;
    if (block_ == 0) {
        asked_malloc_ = true;
        CoopPuppet::Call c;
        c.function = main + CoopPuppet::addr::kMalloc;
        c.x[0] = kBlockSize;
        return c;
    }
    if (play_ == Play::asked || (closed && now_ms - played_ms_ >= kLidTryMs)) {
        if (!closed) {   // (open already)
            play_ = Play::done;
            return std::nullopt;
        }
        if (plays_ == 2) {
            notes_.push_back("chest " + std::to_string(number_) + ": its lid took no '" + opening_ + "'");
            play_ = Play::done;
            return std::nullopt;
        }
        auto c = PlayAs(guest, opening_, main);
        if (!c) {
            play_ = Play::done;
            return std::nullopt;
        }
        ++plays_;
        play_ = Play::lid;
        played_ms_ = now_ms;
        return c;
    }
    if (pose == kOpenIdle) {
        play_ = Play::done;
        return std::nullopt;
    }
    if (!closed && now_ms - played_ms_ >= kLidMs) {
        play_ = Play::done;
        notes_.push_back("chest " + std::to_string(number_) + ": its lid opened here for another player");
        return PlayAs(guest, kOpenIdle, main);
    }
    return std::nullopt;
}

}  // namespace CoopRogueChest
