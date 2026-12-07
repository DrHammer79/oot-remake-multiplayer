// The host's heart check at its save load (lichii/hook/coop_heart_restore.h; rows 514/515/520/522/527). No
// emulator code: a fake game store.
#include <doctest/doctest.h>

#include <map>
#include <string>

#include "coop/host/game_items.hpp"
#include "coop_cheat_give.h"
#include "coop_heart_restore.h"

namespace {

using coop::protocol::FlagEntry;
using coop::protocol::FlagKey;
using coop::protocol::FlagKind;

// A game's flags: a flag the save has can be read and written with its kind; a 64-bit key reads 0 until set.
class FakeHeartGame final : public coop::host::FlagStore {
public:
    std::map<FlagKey, FlagEntry> flags;
    bool keys_readable = true;

    void put_int(std::uint32_t hash, std::int32_t v) {
        flags[FlagKey{hash, 0}] = FlagEntry(FlagKey{hash, 0}, FlagKind::int32, static_cast<std::uint32_t>(v));
    }
    std::int32_t at(std::uint32_t hash) { return static_cast<std::int32_t>(flags.at(FlagKey{hash, 0}).value); }
    void take(std::uint64_t key) {  // the pickup rule's write (or our own pickup)
        flags[FlagKey::key64_flag(key)] = FlagEntry(FlagKey::key64_flag(key), FlagKind::boolean, 1);
    }
    std::optional<FlagEntry> read(FlagKey key) override {
        const auto it = flags.find(key);
        if (it != flags.end()) return it->second;
        if (key.kind == coop::protocol::FlagKeyKind::key64 && keys_readable) {
            return FlagEntry(key, FlagKind::boolean, 0);
        }
        return std::nullopt;
    }
    bool write(const FlagEntry& entry) override {
        const auto it = flags.find(entry.key);
        if (it == flags.end() || it->second.kind != entry.kind) return false;
        it->second.value = entry.value;
        return true;
    }
    bool is_count(FlagKey) override { return false; }
};

class FakeHeartLink final : public CoopCheatGive::LinkLife {
public:
    std::int32_t max = 0;
    bool set_life(std::int32_t) override { return true; }
    bool set_max(std::int32_t q) override {
        max = q;
        return true;
    }
};

constexpr std::uint32_t kMax = CoopHeartRestore::kMaxLifeHash;
constexpr std::uint32_t kStock = CoopHeartRestore::kPieceCountHash;

// The game's list: one boss container (0x50) and five heart pieces (0x10..0x14).
CoopPickups::OneTime List() {
    CoopPickups::OneTime l;
    l.hearts.push_back({0x50, true});
    for (std::uint64_t k = 0x10; k <= 0x14; ++k) l.hearts.push_back({k, false});
    return l;
}

}  // namespace

TEST_CASE("hearts: the hash constants are the game's flags") {
    CHECK(coop::host::flag_hash("PlayerStatus.MaxLife") == CoopHeartRestore::kMaxLifeHash);
    CHECK(coop::host::flag_hash("PouchData.Obj_Heart_Piece.StockNum") == CoopHeartRestore::kPieceCountHash);
}

TEST_CASE("hearts: a save that lost the 4th piece's heart gets it back once (MaxLife 16 -> 20)") {
    FakeHeartGame game;
    FakeHeartLink link;
    game.put_int(kMax, 16);
    game.put_int(kStock, 0);
    game.take(0x50);
    for (std::uint64_t k = 0x10; k <= 0x13; ++k) game.take(k);
    CoopPickups::OneTime list = List();
    CoopCheatGive::LinkBackedFlags store(game, &link);
    CoopHeartRestore::Check check;
    CHECK(check.Frame(store, false, &list).log.empty());  // not armed: nothing
    check.Arm();
    const auto out = check.Frame(store, false, &list);
    CHECK(game.at(kMax) == 20);
    CHECK(link.max == 20);  // (our Link's Life component first)
    CHECK(out.log == "hearts: save check: MaxLife 16 expected 20 (start 12, containers 1, pieces 4 -> 1 hearts, "
                     "StockNum 0) -> raised to 20");
    CHECK(out.chat == "Co-op gave back 1 heart this save lost (max 4 -> 5)");
    CHECK_FALSE(check.Armed());
    CHECK(check.Frame(store, false, &list).log.empty());  // once per load
    check.Arm();  // the next load: nothing to do
    CHECK(check.Frame(store, false, &list).log.find(") -> ok") != std::string::npos);
    CHECK(game.at(kMax) == 20);
}

TEST_CASE("hearts: two of the pieces a guest took count the same (pickup rule + StockNum deltas)") {
    FakeHeartGame game;
    FakeHeartLink link;
    game.put_int(kMax, 16);
    game.put_int(kStock, 0);
    game.take(0x50);
    // The host took 0x10 and 0x11 (its own game: StockNum 0 -> 2).
    game.take(0x10);
    game.take(0x11);
    game.put_int(kStock, 2);
    // The guest took 0x12 and 0x13: the keys come by the pickup rule (one way), StockNum by count deltas through
    // the host's ItemFlagStore: +1, then the 4th piece's -3 (the game's GE 3 path zeroes it), never below 0.
    game.take(0x12);
    game.take(0x13);
    coop::host::ItemFlagStore items(game);
    const auto delta = [&](std::int32_t d) {
        return items.write(FlagEntry(FlagKey{kStock, 0}, FlagKind::count_delta, static_cast<std::uint32_t>(d)));
    };
    CHECK(delta(1));
    CHECK(game.at(kStock) == 3);
    CHECK(delta(-3));
    CHECK(game.at(kStock) == 0);
    CoopPickups::OneTime list = List();
    CoopCheatGive::LinkBackedFlags store(game, &link);
    CoopHeartRestore::Check check;
    check.Arm();
    check.Frame(store, false, &list);
    CHECK(game.at(kMax) == 20);
}

TEST_CASE("hearts: guards refuse or wait and write nothing") {
    FakeHeartGame game;
    FakeHeartLink link;
    game.put_int(kMax, 16);
    game.put_int(kStock, 0);
    game.take(0x50);
    for (std::uint64_t k = 0x10; k <= 0x13; ++k) game.take(k);
    CoopPickups::OneTime list = List();
    CoopCheatGive::LinkBackedFlags store(game, &link);
    CoopHeartRestore::Check check;

    SUBCASE("mods not hashed yet: one line, then waits silently, then decides") {
        check.Arm();
        CHECK(check.Frame(store, std::nullopt, &list).log == "hearts: save check waits: the mods are not hashed yet");
        CHECK(check.Frame(store, std::nullopt, &list).log.empty());
        CHECK(check.Armed());
        CHECK(game.at(kMax) == 16);
        check.Frame(store, false, &list);
        CHECK(game.at(kMax) == 20);
    }
    SUBCASE("a randomizer seed is served") {
        check.Arm();
        CHECK(check.Frame(store, true, &list).log.find("refused: a randomizer seed is served") != std::string::npos);
        CHECK(game.at(kMax) == 16);
        CHECK_FALSE(check.Armed());
    }
    SUBCASE("a mod's saved values list is served") {
        list.served = "seed/romfs/GameData/GameDataList.byml.zs";
        check.Arm();
        CHECK(check.Frame(store, false, &list).log.find("refused: a mod's saved values list") != std::string::npos);
        CHECK(game.at(kMax) == 16);
    }
    SUBCASE("no list, or an older kit's list without heart lines") {
        check.Arm();
        CHECK(check.Frame(store, false, nullptr).log.find("refused: no one-time list") != std::string::npos);
        CoopPickups::OneTime old;
        check.Arm();
        CHECK(check.Frame(store, false, &old).log.find("refused: no one-time list") != std::string::npos);
        CHECK(game.at(kMax) == 16);
    }
    SUBCASE("MaxLife already at or above it: unchanged") {
        game.put_int(kMax, 24);
        check.Arm();
        CHECK(check.Frame(store, false, &list).log.find("-> ok") != std::string::npos);
        CHECK(game.at(kMax) == 24);
    }
    SUBCASE("StockNum does not match the taken pieces: a source is missing") {
        game.put_int(kStock, 2);
        check.Arm();
        CHECK(check.Frame(store, false, &list).log.find("refused: StockNum 2 is not pieces 4 % 4") != std::string::npos);
        CHECK(game.at(kMax) == 16);
    }
    SUBCASE("MaxLife or StockNum unknown: waits") {
        game.flags.erase(FlagKey{kStock, 0});
        check.Arm();
        CHECK(check.Frame(store, false, &list).log.empty());
        CHECK(check.Armed());
    }
    SUBCASE("unreadable keys count as not taken (never an over-raise)") {
        CoopPickups::OneTime more = List();
        more.hearts.push_back({0x99, true});
        game.keys_readable = false;
        check.Arm();
        const auto out = check.Frame(store, false, &more);
        CHECK(out.log.find("2 keys unread") != std::string::npos);  // (0x14 not taken, 0x99 not in the table)
        CHECK(game.at(kMax) == 20);
    }
    SUBCASE("no Link to write into: stays armed, one line, then the write") {
        CoopCheatGive::LinkBackedFlags no_link(game, nullptr);
        check.Arm();
        CHECK(check.Frame(no_link, false, &list).log.find(": the write failed, tries again") != std::string::npos);
        CHECK(check.Frame(no_link, false, &list).log.empty());
        CHECK(check.Armed());
        CHECK(game.at(kMax) == 16);
        CHECK(check.Frame(store, false, &list).log.find("raised to 20") != std::string::npos);
    }
}

TEST_CASE("hearts: Expected stops at the game's 20 hearts") {
    CoopHeartRestore::Taken t;
    t.containers = 8;
    t.pieces = 36;
    CHECK(CoopHeartRestore::Expected(t) == 80);
    t.containers = 9;
    t.pieces = 40;
    CHECK(CoopHeartRestore::Expected(t) == coop::host::kMostMaxLife);
}
