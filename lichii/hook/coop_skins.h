// SPDX-License-Identifier: GPL-3.0-or-later
//
// Custom player models on the puppets (design-custom-models-0145; docs/puppet.md "Custom models"). A player installs
// model folders in <profile>\coop-models; the kit makes each a skin of THEIR OWN puppet pack (tools/puppet_pack
// coop_models.py / skin.py: CoopPuppet_<Age>_Skin_<id>) with the hash of the folder's files (coop_puppet.json
// "skins": [{"id", "sha256", "actors": {"Child", "Adult"}}]). The model a player wears goes to the others as MOD_DATA
// coop/skin (Encode: format, ages, the hash, the id); a viewer shows the skin of ITS OWN pack whose hash is that hash
// (ActorFor), else the puppet it would show anyway. Nothing is ever downloaded or opened by a sent name: the lookup is
// hash -> this pack's own list. A bad value (length, format, id) is dropped (Decode).
//
// Pure: no game, no network (the tests drive it). CoopPuppetConfig::Configure reads the pack and sends our own value;
// the puppet planner (CoopPuppet::Planner::ActorFor) asks ActorFor.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace CoopSkins {

inline constexpr std::uint8_t kFormat = 1;
inline constexpr std::uint8_t kChild = 1;   // ages bits
inline constexpr std::uint8_t kAdult = 2;
inline constexpr std::size_t kHashBytes = 32;
inline constexpr std::size_t kMaxId = 20;
inline constexpr std::size_t kHead = 2 + kHashBytes + 1;   // format, ages, hash, id length
using Hash = std::array<std::uint8_t, kHashBytes>;

// MOD_DATA coop/skin: u8 format (1), u8 ages (bit 0 child, bit 1 adult), 32 bytes sha256, u8 id length (1-20), the id.
struct Value {
    std::uint8_t ages = 0;
    Hash hash{};
    std::string id;
    bool operator==(const Value&) const = default;
};

// One skin of this game's own pack (coop_puppet.json "skins").
struct PackSkin {
    std::string id;
    Hash hash{};
    std::string child;   // CoopPuppet_Child_Skin_<id>, "" when the model has no child
    std::string adult;
    bool operator==(const PackSkin&) const = default;
};

inline bool IdOk(std::string_view id) {
    if (id.empty() || id.size() > kMaxId) return false;
    for (const char c : id) {
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) return false;
    }
    return true;
}

inline std::vector<std::uint8_t> Encode(const Value& v) {
    if ((v.ages & ~(kChild | kAdult)) != 0 || v.ages == 0 || !IdOk(v.id)) return {};
    std::vector<std::uint8_t> out;
    out.reserve(kHead + v.id.size());
    out.push_back(kFormat);
    out.push_back(v.ages);
    out.insert(out.end(), v.hash.begin(), v.hash.end());
    out.push_back(static_cast<std::uint8_t>(v.id.size()));
    out.insert(out.end(), v.id.begin(), v.id.end());
    return out;
}

inline std::optional<Value> Decode(std::span<const std::uint8_t> b) {
    if (b.size() < kHead + 1 || b[0] != kFormat) return std::nullopt;
    Value v;
    v.ages = b[1];
    if (v.ages == 0 || (v.ages & ~(kChild | kAdult)) != 0) return std::nullopt;
    for (std::size_t i = 0; i < kHashBytes; ++i) v.hash[i] = b[2 + i];
    const std::size_t n = b[kHead - 1];
    if (b.size() != kHead + n) return std::nullopt;
    v.id.assign(reinterpret_cast<const char*>(b.data() + kHead), n);
    if (!IdOk(v.id)) return std::nullopt;
    return v;
}

inline std::optional<Hash> HashFromHex(std::string_view hex) {
    if (hex.size() != 2 * kHashBytes) return std::nullopt;
    const auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    Hash h{};
    for (std::size_t i = 0; i < kHashBytes; ++i) {
        const int hi = nib(hex[2 * i]), lo = nib(hex[2 * i + 1]);
        if (hi < 0 || lo < 0) return std::nullopt;
        h[i] = static_cast<std::uint8_t>(hi << 4 | lo);
    }
    return h;
}

inline std::string HashHead(const Hash& h, std::size_t bytes = 6) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    for (std::size_t i = 0; i < bytes && i < h.size(); ++i) {
        out.push_back(kHex[h[i] >> 4]);
        out.push_back(kHex[h[i] & 15]);
    }
    return out;
}

namespace detail {
// A small reader for the JSON build.py writes (json.dumps): only what PackSkins needs. Each returns the index after
// what it read, npos when the text is not JSON there.
inline constexpr std::size_t npos = std::string_view::npos;
inline std::size_t Ws(std::string_view s, std::size_t i) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i;
    return i;
}
inline std::size_t String(std::string_view s, std::size_t i, std::string* out) {
    if (i >= s.size() || s[i] != '"') return npos;
    for (++i; i < s.size(); ++i) {
        if (s[i] == '\\') {
            if (++i >= s.size()) return npos;
            if (out != nullptr) out->push_back(s[i] == 'n' ? '\n' : s[i]);   // (ids, hashes and actor names have none)
            continue;
        }
        if (s[i] == '"') return i + 1;
        if (out != nullptr) out->push_back(s[i]);
    }
    return npos;
}
inline std::size_t Value(std::string_view s, std::size_t i) {
    i = Ws(s, i);
    if (i >= s.size()) return npos;
    if (s[i] == '"') return String(s, i, nullptr);
    if (s[i] == '{' || s[i] == '[') {
        int depth = 0;
        for (; i < s.size(); ++i) {
            if (s[i] == '"') {
                i = String(s, i, nullptr);
                if (i == npos) return npos;
                --i;
            } else if (s[i] == '{' || s[i] == '[') {
                ++depth;
            } else if (s[i] == '}' || s[i] == ']') {
                if (--depth == 0) return i + 1;
            }
        }
        return npos;
    }
    while (i < s.size() && s[i] != ',' && s[i] != '}' && s[i] != ']') ++i;
    return i;
}
// Calls fn(key, value text) for each member of the object at s[i] ('{'); false when it is not one.
template <class Fn>
bool Members(std::string_view s, std::size_t i, Fn&& fn) {
    i = Ws(s, i);
    if (i >= s.size() || s[i] != '{') return false;
    i = Ws(s, i + 1);
    if (i < s.size() && s[i] == '}') return true;
    while (i < s.size()) {
        std::string key;
        i = String(s, Ws(s, i), &key);
        if (i == npos) return false;
        i = Ws(s, i);
        if (i >= s.size() || s[i] != ':') return false;
        const std::size_t start = Ws(s, i + 1);
        const std::size_t end = Value(s, start);
        if (end == npos) return false;
        fn(key, s.substr(start, end - start));
        i = Ws(s, end);
        if (i < s.size() && s[i] == ',') { ++i; continue; }
        return i < s.size() && s[i] == '}';
    }
    return false;
}
template <class Fn>
bool Elements(std::string_view s, Fn&& fn) {
    std::size_t i = Ws(s, 0);
    if (i >= s.size() || s[i] != '[') return false;
    i = Ws(s, i + 1);
    if (i < s.size() && s[i] == ']') return true;
    while (i < s.size()) {
        const std::size_t start = Ws(s, i);
        const std::size_t end = Value(s, start);
        if (end == npos) return false;
        fn(s.substr(start, end - start));
        i = Ws(s, end);
        if (i < s.size() && s[i] == ',') { ++i; continue; }
        return i < s.size() && s[i] == ']';
    }
    return false;
}
inline std::string Text(std::string_view v) {
    std::string out;
    return String(v, 0, &out) == npos ? std::string() : out;
}
}  // namespace detail

// The skins of one pack's coop_puppet.json ("skins": [...]); an entry without a good id, hash or actor is left out.
inline std::vector<PackSkin> PackSkins(std::string_view manifest) {
    std::vector<PackSkin> out;
    detail::Members(manifest, 0, [&](const std::string& key, std::string_view value) {
        if (key != "skins") return;
        detail::Elements(value, [&](std::string_view entry) {
            PackSkin s;
            bool hash_ok = false;
            detail::Members(entry, 0, [&](const std::string& k, std::string_view v) {
                if (k == "id") {
                    s.id = detail::Text(v);
                } else if (k == "sha256") {
                    if (const auto h = HashFromHex(detail::Text(v))) { s.hash = *h; hash_ok = true; }
                } else if (k == "actors") {
                    detail::Members(v, 0, [&](const std::string& age, std::string_view name) {
                        if (age == "Child") s.child = detail::Text(name);
                        if (age == "Adult") s.adult = detail::Text(name);
                    });
                }
            });
            if (IdOk(s.id) && hash_ok && (!s.child.empty() || !s.adult.empty())) out.push_back(std::move(s));
        });
    });
    return out;
}

// Our own value for the model 'id' we wear (LICHII_COOP_SKIN, the kit's coop-model.txt): nothing when this pack has no
// skin of that id (left out at pack time, or none installed).
inline std::optional<Value> Own(const std::vector<PackSkin>& skins, std::string_view id) {
    const auto lower = [](std::string_view a) {
        std::string s(a);
        for (auto& c : s) c = static_cast<char>((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
        return s;
    };
    for (const auto& s : skins) {
        if (lower(s.id) != lower(id)) continue;
        Value v{static_cast<std::uint8_t>((s.child.empty() ? 0 : kChild) | (s.adult.empty() ? 0 : kAdult)), s.hash, s.id};
        return v;
    }
    return std::nullopt;
}

// The skin puppet this game shows for a player who sent 'value', at that age: the actor of this pack's skin with the
// same hash, when the wearer has that age (an age the model lacks: the usual puppet); "" when this pack has none.
inline std::string ActorFor(const std::vector<PackSkin>& skins, const Value& value, bool adult) {
    if ((value.ages & (adult ? kAdult : kChild)) == 0) return {};
    for (const auto& s : skins) {
        if (s.hash == value.hash) return adult ? s.adult : s.child;
    }
    return {};
}

}  // namespace CoopSkins
