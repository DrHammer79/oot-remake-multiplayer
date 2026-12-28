// SPDX-License-Identifier: GPL-3.0-or-later
//
// The "Look there" ping, the pure part (coop_ping.h).

#include "coop_ping.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace CoopPing {
namespace {

constexpr std::uint8_t kVersion = 1;
constexpr std::uint8_t kFlagOnActor = 1, kFlagDanger = 2, kFlagObject = 4;

}  // namespace

// version, seq, flags, object kind, object maker, object value (8), scene (4), place (3 floats); little-endian, as
// every game build is.
std::vector<std::uint8_t> Encode(const Ping& ping) {
    std::vector<std::uint8_t> out(kBytes, 0);
    out[0] = kVersion;
    out[1] = ping.seq;
    out[2] = static_cast<std::uint8_t>((ping.on_actor ? kFlagOnActor : 0) | (ping.danger ? kFlagDanger : 0) |
                                       (ping.object ? kFlagObject : 0));
    if (ping.object) {
        out[3] = static_cast<std::uint8_t>(ping.object->kind);
        out[4] = ping.object->maker;
        std::memcpy(&out[5], &ping.object->value, 8);
    }
    std::memcpy(&out[13], &ping.scene, 4);
    std::memcpy(&out[17], ping.at.data(), 12);
    return out;
}

std::optional<Ping> Decode(std::span<const std::uint8_t> bytes) {
    if (bytes.size() != kBytes || bytes[0] != kVersion) {
        return std::nullopt;
    }
    Ping p;
    p.seq = bytes[1];
    p.on_actor = (bytes[2] & kFlagOnActor) != 0;
    p.danger = (bytes[2] & kFlagDanger) != 0;
    if ((bytes[2] & kFlagObject) != 0) {
        coop::protocol::ObjectId id;
        id.kind = static_cast<coop::protocol::ObjectKind>(bytes[3]);
        id.maker = bytes[4];
        std::memcpy(&id.value, &bytes[5], 8);
        p.object = id;
    }
    std::memcpy(&p.scene, &bytes[13], 4);
    std::memcpy(p.at.data(), &bytes[17], 12);
    for (const float v : p.at) {
        if (!std::isfinite(v)) {
            return std::nullopt;
        }
    }
    return p;
}

std::string Text(std::string_view name, bool danger) {
    const std::string_view tail = danger ? ": danger!" : ": here!";
    std::size_t n = std::min(name.size(), kMaxText - tail.size());
    // Not through a letter: back off continuation bytes.
    while (n > 0 && n < name.size() && (static_cast<unsigned char>(name[n]) & 0xC0) == 0x80) {
        --n;
    }
    std::string out(name.substr(0, n));
    out += tail;
    return out;
}

PadRule::Out PadRule::Step(std::uint64_t buttons, std::uint64_t zl_bit, std::uint64_t ping_bit,
                           std::uint64_t other_bits, bool allowed) {
    Out out{buttons, false};
    const bool held = (buttons & ping_bit) != 0;
    if (!held) {
        ours_ = false;
    } else if (!held_ && allowed && (buttons & zl_bit) != 0 && (buttons & other_bits) == 0) {
        ours_ = true;
        out.ping = true;
    }
    // The forms button joins a press we took: both sticks in is the game's chord, so the press is given back.
    if ((buttons & other_bits) != 0) {
        ours_ = false;
    }
    held_ = held;
    if (ours_) {
        out.buttons &= ~ping_bit;
    }
    return out;
}

bool Limiter::Allow(std::uint64_t now_ms) {
    if (last_ && now_ms - *last_ < kEveryMs) {
        return false;
    }
    last_ = now_ms;
    return true;
}

bool Board::Note(std::uint8_t player, std::span<const std::uint8_t> value, std::uint64_t now_ms) {
    Entry& e = entries_[player];
    if (std::equal(e.value.begin(), e.value.end(), value.begin(), value.end())) {
        return false;
    }
    e.value.assign(value.begin(), value.end());
    e.ping = Decode(value);
    e.until = e.ping ? now_ms + kShowMs : 0;
    return e.ping.has_value();
}

void Board::Own(std::uint8_t player, const Ping& ping, std::uint64_t now_ms) {
    Entry& e = entries_[player];
    e.value = Encode(ping);
    e.ping = ping;
    e.until = now_ms + kShowMs;
}

std::vector<Board::Shown> Board::Live(std::uint64_t now_ms, std::uint32_t scene,
                                      std::span<const std::uint8_t> present) {
    std::vector<Shown> out;
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (std::find(present.begin(), present.end(), it->first) == present.end()) {
            it = entries_.erase(it);
            continue;
        }
        const Entry& e = it->second;
        if (e.ping && now_ms < e.until && e.ping->scene == scene) {
            out.push_back({it->first, *e.ping});
        }
        ++it;
    }
    return out;
}

}  // namespace CoopPing
