// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// design-enhanced-enemies-shared 5 ("Mine: custom enemy names"): a randomizer seed's custom enemy (Enemy_C_...) is a
// copy of one of the game's own enemies, its base, and runs the base's AI. Our turn, shot and part tables name the
// game's own enemies, so they ask Of(name): the base of a custom enemy, any other name as it is.
//
// The bases are the seed's own data, never a list of ours: each custom enemy's actor file names its base as its
// $parent. The kit's start merge reads them from the packs of the mods that are on (tools/puppet_pack/merge_tables.py
// enemy_bases) into <mods>/coop-enemy-bases.txt: "coop-enemy-bases 1", "key <hash>", then "base <custom> <base>" lines.
// The hook reads the file when a session starts (LICHII_COOP_ENEMY_BASES). No file, or no line for a kind: Of gives
// the name back, so the kind is handled by its own name.
#include <atomic>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace CoopEnemyBase {

inline constexpr std::string_view kPrefix = "Enemy_C_";
inline constexpr const char* kFile = "coop-enemy-bases.txt";
inline constexpr const char* kEnv = "LICHII_COOP_ENEMY_BASES";
inline constexpr std::string_view kHead = "coop-enemy-bases 1";
inline constexpr std::uintmax_t kMaxBytes = 1u << 20;

using Map = std::map<std::string, std::string, std::less<>>;

namespace detail {
inline std::atomic<const Map*> g_map{nullptr};
}

// The file's lines; empty for another format. Only custom names, and only bases that are the game's own enemies.
inline Map Parse(const std::string& text) {
    Map out;
    std::istringstream lines(text);
    std::string line;
    const auto next = [&lines, &line] {
        if (!std::getline(lines, line)) return false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        return true;
    };
    if (!next() || line != kHead) return out;
    while (next()) {
        std::istringstream words(line);
        std::string key, name, base;
        if (!(words >> key >> name >> base) || key != "base") continue;
        if (!name.starts_with(kPrefix) || !base.starts_with("Enemy_") || base.starts_with(kPrefix)) continue;
        out.insert_or_assign(name, base);
    }
    return out;
}

// The bases from now on. Asked on the game's threads without a lock, and Of's views live on: a map once set is kept
// (a new one only when it differs, so one per seed played in this run).
inline void Set(Map map) {
    static std::mutex mutex;
    static std::vector<std::unique_ptr<const Map>> kept;
    std::lock_guard lock(mutex);
    const Map* now = detail::g_map.load(std::memory_order_relaxed);
    if (now != nullptr ? *now == map : map.empty()) return;
    kept.push_back(std::make_unique<const Map>(std::move(map)));
    detail::g_map.store(kept.back().get(), std::memory_order_release);
}

// Reads `file` (UTF-8) and sets it; a missing file sets none. How many bases there are.
inline std::size_t Load(const std::string& file) {
    Map map;
    if (!file.empty()) {
        const std::filesystem::path path(std::u8string(file.begin(), file.end()));
        std::error_code ec;
        const auto size = std::filesystem::file_size(path, ec);
        if (!ec && size <= kMaxBytes) {
            std::ifstream in(path, std::ios::binary);
            map = Parse(std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()));
        }
    }
    const std::size_t count = map.size();
    Set(std::move(map));
    return count;
}

// The name our tables know `name` by: a custom enemy's base when it is known, else `name` itself.
inline std::string_view Of(std::string_view name) {
    if (!name.starts_with(kPrefix)) return name;
    const Map* map = detail::g_map.load(std::memory_order_acquire);
    if (map == nullptr) return name;
    const auto it = map->find(name);
    return it == map->end() ? name : std::string_view(it->second);
}

// A custom enemy whose base is known.
inline bool Known(std::string_view name) { return Of(name) != name; }

}  // namespace CoopEnemyBase
