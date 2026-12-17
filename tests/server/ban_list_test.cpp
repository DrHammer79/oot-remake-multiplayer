// The host's ban list (server/ban_list.hpp, design-perma-ban-0144): parse, write, match, link, expire.

#include <doctest/doctest.h>

#include <string>

#include "ban_list.hpp"

using namespace coop::server;

namespace {

const std::int32_t kToday = *day_of("2026-12-17");
const std::string P1(32, 'a'), P2(32, 'b'), PC1(32, 'c'), PC2(32, 'd'), PC3(32, 'e'), M1(32, 'f'), NET(32, '1'),
    K1(32, '2'), P3(32, '3');

BanCandidate who(std::string p, std::vector<std::string> pcs = {}, std::string net = {}) {
  BanCandidate c;
  c.p = std::move(p);
  c.pcs = std::move(pcs);
  c.net = std::move(net);
  return c;
}

}  // namespace

TEST_CASE("ban list: days read and write") {
  CHECK(day_text(0) == "1970-01-01");
  CHECK(day_of("1970-01-01") == 0);
  CHECK(day_text(kToday) == "2026-12-17");
  CHECK(day_text(kToday + 30) == "2027-01-16");
  CHECK_FALSE(day_of("2026-13-01"));
  CHECK_FALSE(day_of("26-12-17"));
}

TEST_CASE("ban list: a new name, key and kit on the same PC is refused and its ids are linked in") {
  BanList list;
  REQUIRE(list.add_ban(who(P1, {PC1}, NET), "Riley", kToday) == 1);
  const std::uint64_t v = list.version();
  // A fresh kit: a new player id, the same PC.
  const BanMatch m = list.check(who(P2, {PC1}), kToday, false);
  CHECK(m.verdict == BanVerdict::banned);
  CHECK(m.why == "same PC");
  CHECK(m.name == "Riley");
  CHECK(m.changed);
  CHECK(list.version() > v);
  // The new player id was added ("+"): from another PC it is still refused.
  CHECK(list.check(who(P2, {PC2}), kToday, false).verdict == BanVerdict::banned);
  const std::string text = list.text();
  CHECK(text.find("+p:" + P2) != std::string::npos);
  CHECK(text.find("net:" + NET + "@2027-01-16") != std::string::npos);
}

TEST_CASE("ban list: one step only: a + id refuses but adds no PC, it only notes it, and that PC is asked about") {
  BanList list;
  list.add_ban(who(P1, {PC1}), "Max", kToday);
  // The brother tries once on the banned PC: refused, his player id is linked ("+").
  CHECK(list.check(who(P2, {PC1}), kToday, false).verdict == BanVerdict::banned);
  // At his own PC: refused by the "+" id, his PC is only noted ("?").
  const BanMatch m = list.check(who(P2, {PC2}), kToday, false);
  CHECK(m.verdict == BanVerdict::banned);
  CHECK(list.text().find("?pc:" + PC2) != std::string::npos);
  CHECK(list.text().find("+pc:" + PC2) == std::string::npos);
  // Someone else on the brother's PC: not refused, the host is asked.
  const BanMatch other = list.check(who(P3, {PC2}), kToday, false);
  CHECK(other.verdict == BanVerdict::ask);
  CHECK(other.why == "PC seen with");
}

TEST_CASE("ban list: an ok line wins over a matching PC") {
  BanList list;
  list.add_ban(who(P1, {PC1}), "Max", kToday);
  REQUIRE(list.add_ok(P2, "Sam", kToday) == 2);
  CHECK(list.check(who(P2, {PC1}), kToday, false).verdict == BanVerdict::ok);
  CHECK(list.check(who(P3, {PC1}), kToday, false).verdict == BanVerdict::banned);
  // Banning that player later takes the ok line out.
  list.add_ban(who(P2), "Sam", kToday);
  CHECK(list.check(who(P2), kToday, false).verdict == BanVerdict::banned);
}

TEST_CASE("ban list: a network holds 30 days, refuses in a public game, asks in a private one, and runs out") {
  BanList list;
  list.add_ban(who(P1, {PC1}, NET), "Max", kToday);
  CHECK(list.check(who(P2, {PC2}, NET), kToday, true).verdict == BanVerdict::banned);
  const BanMatch ask = list.check(who(P2, {PC2}, NET), kToday, false);
  CHECK(ask.verdict == BanVerdict::ask);
  CHECK(ask.why == "same network");
  // A network-only refusal adds nothing.
  CHECK(list.text().find(P2) == std::string::npos);
  CHECK(list.check(who(P2, {PC2}, NET), kToday + 30, true).verdict == BanVerdict::banned);
  CHECK(list.check(who(P2, {PC2}, NET), kToday + 31, true).verdict == BanVerdict::none);
  CHECK(list.expire(kToday + 31));
  CHECK(list.text().find("net:") == std::string::npos);
  // A lasting match starts the days again.
  BanList again;
  again.add_ban(who(P1, {PC1}, NET), "Max", kToday);
  CHECK(again.check(who(P1), kToday + 20, false).verdict == BanVerdict::banned);
  CHECK(again.check(who(P3, {}, NET), kToday + 45, true).verdict == BanVerdict::banned);
  // A network alone is never a ban.
  BanList none;
  BanCandidate net_only;
  net_only.net = NET;
  CHECK(none.add_ban(net_only, "x", kToday) == 0);
}

TEST_CASE("ban list: an old ban by raw key holds for an updated game by its key tag, and the other way round") {
  BanList list = BanList::parse("ban | 2026-12-01 | (old) | k:" + K1 + "\n");
  list.set_key_tag([](const std::string& raw) { return std::string(32, raw[0] == '2' ? '9' : '0'); });
  BanCandidate updated = who(P1, {PC1});
  updated.kt = std::string(32, '9');
  CHECK(list.check(updated, kToday, false).verdict == BanVerdict::banned);
  // The new game's ids were linked: its PC refuses now.
  CHECK(list.check(who(P2, {PC1}), kToday, false).verdict == BanVerdict::banned);
  // A ban by tag, the player back on an old game sending its raw key.
  BanList tagged;
  tagged.set_key_tag([](const std::string&) { return std::string(32, '9'); });
  BanCandidate b = who(P1);
  b.kt = std::string(32, '9');
  tagged.add_ban(b, "Max", kToday);
  BanCandidate old;
  old.k = K1;
  CHECK(tagged.check(old, kToday, false).verdict == BanVerdict::banned);
}

TEST_CASE("ban list: damaged lines and unknown words are kept, the list is capped") {
  const std::string text =
      "# comment\n"
      "ban | 2026-12-17 | Riley | p:" + P1 + " zz:later | net:" + NET + "@2027-01-16 | +pc:" + PC1 + "\n"
      "this is not a ban\n"
      "ban | not a date | x | p:" + P2 + "\n"
      "ok | 2026-12-17 | Sam | p:" + P3 + "\n";
  BanList list = BanList::parse(text);
  CHECK(list.entries() == 2);
  CHECK(list.bans() == 1);
  const std::string back = list.text();
  CHECK(back.find("# comment\n") != std::string::npos);
  CHECK(back.find("this is not a ban\n") != std::string::npos);
  CHECK(back.find("ban | not a date | x | p:" + P2) != std::string::npos);
  CHECK(back.find("zz:later") != std::string::npos);
  CHECK(BanList::parse(back).text() == back);
  // The damaged line bans nobody.
  CHECK(list.check(who(P2), kToday, false).verdict == BanVerdict::none);
  CHECK(list.check(who(P3, {PC1}), kToday, false).verdict == BanVerdict::ok);
  // 16 ids a ban at most.
  BanList full;
  full.add_ban(who(P1, {PC1}), "Max", kToday);
  for (int i = 0; i < 40; ++i) {
    char hex[40];
    std::snprintf(hex, sizeof hex, "%032x", i + 100);
    full.check(who(hex, {PC1}), kToday, false);
  }
  CHECK(full.entry(1)->ids.size() + full.entry(1)->nets.size() == kMaxIdsPerBan);
  // At most kMaxBanLines lines are read.
  std::string many;
  for (std::size_t i = 0; i < kMaxBanLines + 10; ++i) many += "# x\n";
  CHECK(BanList::parse(many).text().size() == kMaxBanLines * 4);
}

TEST_CASE("ban list: /bans shows numbers, dates and names, never an id, remove takes one out") {
  BanList list;
  list.add_ban(who(P1, {PC1}, NET), "Riley|evil\nname", kToday);
  list.add_ok(P2, "Sam", kToday);
  const auto lines = list.summary();
  REQUIRE(lines.size() == 2);
  CHECK(lines[0] == "1 ban 2026-12-17 Riley evil name (3 ids)");
  CHECK(lines[1] == "2 ok 2026-12-17 Sam");
  for (const std::string& l : lines) {
    CHECK(l.find(P1) == std::string::npos);
    CHECK(l.find(PC1) == std::string::npos);
  }
  CHECK_FALSE(list.remove(3));
  CHECK(list.remove(1));
  CHECK(list.check(who(P1), kToday, false).verdict == BanVerdict::none);
  CHECK(list.summary().size() == 1);
}
