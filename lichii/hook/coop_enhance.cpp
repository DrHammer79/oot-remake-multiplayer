// SPDX-License-Identifier: GPL-3.0-or-later
// The fights' multiplayer changes: the rules. Pure.
#include "coop_enhance.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>

namespace CoopEnhance {
namespace proto = coop::protocol;

std::optional<Command> Parse(std::string_view text) {
    const auto trim = [](std::string_view s) {
        while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
        while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
        return s;
    };
    std::string line(trim(text));
    for (char& c : line) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    constexpr std::string_view kName = "/enhance";
    if (!line.starts_with(kName) || (line.size() > kName.size() && line[kName.size()] != ' ')) return std::nullopt;
    const std::string_view arg = trim(std::string_view(line).substr(kName.size()));
    if (arg.empty()) return Command::show;
    if (arg == "on" || arg == "1" || arg == "yes") return Command::on;
    if (arg == "off" || arg == "0" || arg == "no") return Command::off;
    return Command::bad;
}

Fight Fights::Ask(const Key& key, unsigned players, bool open) {
    const auto [entry, fresh] = fights_.try_emplace(key);
    if (fresh) {
        const unsigned count = std::clamp(players, 1u, static_cast<unsigned>(proto::kMaxPlayers));
        out_.push_back({key.kind, key.id, proto::EnhanceState::start, false, static_cast<std::uint8_t>(count)});
        if (!open) Hurt(key);
    }
    return entry->second.fight;
}

void Fights::Hurt(const Key& key) {
    const auto entry = fights_.find(key);
    if (entry == fights_.end() || entry->second.hurt) return;
    entry->second.hurt = true;
    out_.push_back({key.kind, key.id, proto::EnhanceState::hurt, false, 0});
}

void Fights::Answer(const proto::EnhanceFight& m) {
    const auto entry = fights_.find(Key{m.kind, m.id});
    if (entry == fights_.end() || m.state != proto::EnhanceState::start) return;
    if (entry->second.answered && (entry->second.fight.on || !m.on)) return;
    entry->second.answered = true;
    entry->second.fight = Fight{m.on, std::max<unsigned>(m.players, 1)};
}

void Fights::End(const Key& key) {
    if (fights_.erase(key) != 0) out_.push_back({key.kind, key.id, proto::EnhanceState::over, false, 0});
}

void Fights::Clear(bool tell) {
    if (tell) {
        while (!fights_.empty()) End(fights_.begin()->first);
        return;
    }
    fights_.clear();
    out_.clear();
}

std::vector<proto::EnhanceFight> Fights::TakeOut() { return std::exchange(out_, {}); }

}  // namespace CoopEnhance
