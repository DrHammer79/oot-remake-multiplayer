// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_rogue_chest_lid.h"

#include <array>
#include <cstring>
#include <string_view>
#include <utility>

#include "coop_brain_state.h"   // a blackboard's bool group and the game's setter

namespace CoopRogueChest {

namespace {
// Our block in the game's memory: the play request (as the puppets', coop_emote_body.cpp), then a cell for each command's
// name (the opening, the open idle): a slot may keep the name's pointer, so one is not written over the other.
constexpr std::size_t kPlaySize = 0x30;
constexpr std::size_t kTextSize = 0x40;
constexpr std::size_t kBlockSize = kPlaySize + 2 * kTextSize;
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
        marked_ = false;
        marks_ = 0;
    }
    if (address != address_) {   // (made again, or a copy that came late: it is closed first, and opens as the last did)
        seen_closed_ = false;
        if (play_ != Play::none) play_ = Play::asked;
        plays_ = 0;
        marked_ = false;
        marks_ = 0;
    }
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
    const std::uint64_t name = block_ + kPlaySize + (command == kOpenIdle ? kTextSize : 0);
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
    if (play_ == Play::done && marked_) return std::nullopt;
    if (block_ == 0) {
        asked_malloc_ = true;
        CoopPuppet::Call c;
        c.function = main + CoopPuppet::addr::kMalloc;
        c.x[0] = kBlockSize;
        return c;
    }
    if (auto c = Lift(guest, now_ms, main, pose)) return c;
    return play_ != Play::asked && !marked_ ? Mark(guest, main) : std::nullopt;
}

// The lid: its opening over the closed idle, then the open idle.
std::optional<CoopPuppet::Call> LidPlayer::Lift(CoopPuppet::Guest& guest, std::uint64_t now_ms, std::uint64_t main,
                                                const std::string& pose) {
    const bool closed = IsClosed(pose);
    if (play_ == Play::done) return std::nullopt;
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

// The chest's own IsOpened, looked up each time (nothing kept of a blackboard that may go).
std::optional<CoopPuppet::Call> LidPlayer::Mark(CoopPuppet::Guest& guest, std::uint64_t main) {
    namespace bb = CoopBrainState::addr;
    const auto give_up = [this](const std::string& why) {
        marked_ = true;
        notes_.push_back("chest " + std::to_string(number_) + ": " + why + ": it may be opened here again");
        return std::nullopt;
    };
    const auto read = [&guest](std::uint64_t at) {
        std::uint64_t v = 0;
        return guest.Read(at, &v, sizeof v) && v != ~std::uint64_t{0} ? v : 0;
    };
    const std::uint64_t components = read(address_ + bb::kActorComponents);
    const std::uint64_t holder = components != 0 ? read(components) : 0;
    const std::uint64_t board = holder != 0 ? read(holder + bb::kHolderBlackboard) : 0;
    const std::uint64_t names_at = board != 0 ? read(board + bb::kBoolNames) : 0;
    const std::uint64_t values_at = board != 0 ? read(board + bb::kBoolValues) : 0;
    std::int32_t names = 0, values = 0;
    if (names_at == 0 || values_at == 0 || !guest.Read(board + bb::kBoolNameCount, &names, sizeof names) ||
        !guest.Read(board + bb::kBoolValueCount, &values, sizeof values)) {
        return give_up("no blackboard");
    }
    for (std::int32_t i = 0; i < names && i < values && i < bb::kMaxNames; ++i) {
        const std::uint64_t slot = names_at + static_cast<std::uint64_t>(i) * sizeof(std::uint64_t);
        const std::uint64_t name = read(slot);
        std::array<char, kOpenedKey.size() + 1> text{};
        text.back() = '\1';
        if (name == 0 || !guest.Read(name, text.data(), text.size()) || text.back() != '\0' ||
            std::string_view(text.data(), kOpenedKey.size()) != kOpenedKey) {
            continue;
        }
        std::uint8_t is = 0;
        if (!guest.Read(values_at + static_cast<std::uint64_t>(i), &is, 1)) return give_up("IsOpened not read");
        if (is != 0) {
            marked_ = true;
            notes_.push_back("chest " + std::to_string(number_) + ": IsOpened is on here");
            return std::nullopt;
        }
        if (marks_ == kMarkTries) return give_up("the game left IsOpened alone");
        ++marks_;
        const std::uint8_t on = 1;
        if (!guest.Write(block_, &on, 1)) return give_up("IsOpened not set");
        CoopPuppet::Call c;
        c.function = main + bb::kSetBool;
        c.x[0] = board;
        c.x[1] = slot;
        c.x[2] = block_;
        return c;
    }
    return give_up("no IsOpened on its blackboard");
}

}  // namespace CoopRogueChest
