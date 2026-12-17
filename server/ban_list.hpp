#pragma once

// The host's ban list (design-perma-ban-0144): coop-banlist.txt beside coop.ini (the official game: beside bans.txt).
// Pure: parse, write, match, link, expire; no file or clock here (the caller gives the text and the day).
//
// One ban a line, every id seen of that player in one entry, so a new name, key or kit does not get them back in:
//   ban | 2026-12-17 | Riley | p:<hex> pc:<hex> m:<hex> k:<hex> | net:<hex>@2027-01-16 | +p:<hex> ?pc:<hex>
//   ok | 2026-12-17 | Riley | p:<hex>
// p: the player id (per host); pc: a PC id part (per host); m: a Steam account the host's helper proved (hashed with the
// host's private key); k: an old game's raw player key; kt: a new game's tag of its old key (old "k:" bans still hold);
// net: a network (address or relay tag, hashed with the host's private key), until the day after "@". A "+" id was added
// by the game (it refuses, but never adds others: one step only); a "?" id was only seen (the host is asked about it).
// "ok" = let in although the PC or network matches. Deleting a line undoes it. Lines that do not read and words this
// build does not know are kept as they are.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace coop::server {

inline constexpr std::size_t kMaxBanLines = 4096;
inline constexpr std::size_t kMaxIdsPerBan = 16;
inline constexpr std::int32_t kNetBanDays = 30;    // (chosen) how long a network keeps a ban
inline constexpr std::size_t kMaxBanName = 32;

// Days since 1970-01-01 and back.
std::string day_text(std::int32_t day);
std::optional<std::int32_t> day_of(std::string_view text);

struct BanId {
  std::string kind;   // p, pc, m, k, kt
  std::string hex;    // lowercase hex
  char mark = 0;      // 0: lasting, '+': added by the game (refuses, never adds), '?': only seen (asks)
  bool operator==(const BanId&) const = default;
};

struct BanNet {
  std::string hex;
  std::int32_t until = 0;   // the last day it holds
  bool operator==(const BanNet&) const = default;
};

struct BanEntry {
  bool ok = false;               // an "ok" line, else a ban
  std::string date;              // as written
  std::string name;
  std::vector<BanId> ids;
  std::vector<BanNet> nets;
  std::vector<std::string> unknown;   // words this build does not know: kept
};

// What the server knows of a joining player. Empty strings: not known.
struct BanCandidate {
  std::string p;                 // player id tag (a game that proved one)
  std::vector<std::string> pcs;  // PC id parts (the host's own PC's already taken out)
  std::string m;                 // proven Steam account, hashed
  std::string k;                 // an old game's raw player key
  std::string kt;                // a new game's tag of its old key
  std::string net;               // network, hashed
};

enum class BanVerdict : std::uint8_t {
  none,     // not on the list
  ok,       // an "ok" line: in, whatever else matches
  banned,   // refused
  ask,      // the host is asked (a network-only match in a private game, a PC only seen with a banned player)
};

struct BanMatch {
  BanVerdict verdict = BanVerdict::none;
  std::size_t number = 0;    // the entry's number (1-based, /bans), 0: none
  std::string why;           // "same PC", "same player", "same Steam account", "same key", "same network", "PC seen with"
  std::string name;          // the entry's name
  std::string date;          // the entry's date
  bool changed = false;      // the list changed (ids linked, network days started again)
};

class BanList {
 public:
  // A new game's tag of an old raw key (hex in, hex out), so an old "k:" ban holds for it; none: only raw keys match.
  using KeyTag = std::function<std::string(const std::string& raw_key_hex)>;

  static BanList parse(std::string_view text);
  std::string text() const;

  void set_key_tag(KeyTag tag) { key_tag_ = std::move(tag); }

  // 4.3 steps 2 to 4 (step 1, the host's own game and PC, is the caller's). network_refuses: a public or official game
  // (a network-only match refuses, nothing added); else it asks. Links new ids into a matched ban (one step only).
  BanMatch check(const BanCandidate& who, std::int32_t today, bool network_refuses);

  // A kept ban of every id given; returns its number (0: the list is full or nothing to ban by).
  std::size_t add_ban(const BanCandidate& who, std::string_view name, std::int32_t today);
  // An "ok" line for this player id (Let in anyway); returns its number (0: full or no id).
  std::size_t add_ok(std::string_view p, std::string_view name, std::int32_t today);
  // Takes entry `number` (1-based, as /bans shows) out; false: no such entry.
  bool remove(std::size_t number);
  // Network ids past their day go.
  bool expire(std::int32_t today);

  // /bans: one line an entry, never an id ("1 ban 2026-12-17 Riley (4 ids)").
  std::vector<std::string> summary() const;
  std::size_t bans() const;
  std::size_t entries() const;
  const BanEntry* entry(std::size_t number) const;
  // Bumped on every change, so the owner writes the file only then.
  std::uint64_t version() const { return version_; }

  // A lobby id this ban list knows as banned ("k:<hex>"), for the old key-only callers (tests, the admin's /unban KEYID).
  bool has_key(std::string_view hex) const;
  std::size_t number_of_key(std::string_view hex_prefix, std::size_t& found) const;

 private:
  struct Line {
    std::optional<BanEntry> entry;
    std::string raw;   // a line that does not read (or a comment): kept as it is
  };
  bool id_matches(const BanId& id, const BanCandidate& who) const;
  Line* entry_line(std::size_t number);
  const Line* entry_line(std::size_t number) const;

  std::vector<Line> lines_;
  KeyTag key_tag_;
  std::uint64_t version_ = 0;
};

std::string clean_ban_name(std::string_view name);

}  // namespace coop::server
