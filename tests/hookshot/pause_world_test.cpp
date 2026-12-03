// SPDX-License-Identifier: GPL-3.0-or-later
// Row 299's PauseMgr reader (hookshot/src/coop_pause_world.h) against a made-up game memory: the GOT slot, the global,
// the manager, its holds.
#include <doctest/doctest.h>

#include <cstdint>
#include <cstring>
#include <map>
#include <string>

#include "coop_pause_world.h"

namespace {

namespace P = CoopPauseWorld;
constexpr P::MenuGate kUp{true, false};   // a menu in front
constexpr std::uint64_t kBase = 0x80020000;
constexpr std::uint64_t kGlobal = 0x85000000, kManager = 0x86000000, kArray = 0x86100000;

struct Memory {
    std::map<std::uint64_t, std::uint8_t> bytes;
    void Put(std::uint64_t a, const void* v, std::size_t n) {
        for (std::size_t i = 0; i < n; ++i) bytes[a + i] = static_cast<const std::uint8_t*>(v)[i];
    }
    void Put32(std::uint64_t a, std::uint32_t v) { Put(a, &v, 4); }
    void Put64(std::uint64_t a, std::uint64_t v) { Put(a, &v, 8); }
    P::ReadFn Reader() {
        return [this](std::uint64_t a, void* out, std::size_t n) {
            for (std::size_t i = 0; i < n; ++i) {
                const auto it = bytes.find(a + i);
                if (it == bytes.end()) return false;
                static_cast<std::uint8_t*>(out)[i] = it->second;
            }
            return true;
        };
    }
    // A manager with `n` holds, keys 0x100 + i, counts as given.
    void Manager(std::initializer_list<std::uint32_t> counts) {
        Put64(kBase + P::kPauseMgrSlot, kGlobal);
        Put64(kGlobal, kManager);
        Put32(kManager, static_cast<std::uint32_t>(counts.size()));
        Put64(kManager + P::kHolds, kArray);
        for (std::uint32_t w = 0; w < 4; ++w) Put32(kManager + P::kWords + 4 * w, w == 2 ? 1 : 0);
        std::uint32_t i = 0;
        for (const std::uint32_t c : counts) {
            const std::uint64_t at = kArray + P::kHoldSize * i;
            for (std::uint64_t b = 0; b < P::kHoldSize; b += 8) Put64(at + b, 0);
            Put32(at + P::kHoldKey, 0x100 + i);
            Put32(at + P::kHoldCount, c);
            ++i;
        }
    }
};

}  // namespace

TEST_CASE("pause world: the held holds and the manager's words") {
    Memory m;
    m.Manager({0, 2, 0, 1});
    const P::Snapshot s = P::Take(m.Reader(), kBase);
    REQUIRE(s.ok);
    CHECK(s.manager == kManager);
    CHECK(s.holds == 4);
    CHECK(s.words[2] == 1);
    REQUIRE(s.held.size() == 2);
    CHECK(s.held[0].index == 1);
    CHECK(s.held[0].key == 0x101);
    CHECK(s.held[0].count == 2);
    CHECK(s.held[1].index == 3);
    CHECK(P::Json(s) ==
          "{\"ok\":true,\"manager\":\"0x86000000\",\"holds\":4,\"words\":[0,0,1,0],\"held\":[{\"index\":1,\"key\":"
          "\"0x101\",\"count\":2},{\"index\":3,\"key\":\"0x103\",\"count\":1}]}");
    CHECK(P::AllHoldLines(m.Reader(), kBase).size() == 5);   // (the manager's line, then one per hold)
}

TEST_CASE("pause world: no manager yet, or a count no manager has, is not ok") {
    Memory m;
    CHECK_FALSE(P::Take(m.Reader(), kBase).ok);
    m.Put64(kBase + P::kPauseMgrSlot, kGlobal);
    m.Put64(kGlobal, 0);
    const P::Snapshot none = P::Take(m.Reader(), kBase);
    CHECK_FALSE(none.ok);
    CHECK(none.why == "no manager yet");
    CHECK(P::Json(none) == "{\"ok\":false,\"why\":\"no manager yet\"}");
    m.Manager({1});
    m.Put32(kManager, P::kMostHolds + 1);
    CHECK_FALSE(P::Take(m.Reader(), kBase).ok);
    CHECK_FALSE(P::Take(m.Reader(), 0).ok);
}

TEST_CASE("pause world: only the menu's own holds are let go, and the world is free only with none held") {
    CHECK(P::IsMenuHold(0xba597383u));   // (phase 0's run: the + menu open)
    CHECK(P::IsMenuHold(0xb584333eu));
    CHECK(P::IsMenuHold(0x90ddf88bu));
    CHECK_FALSE(P::IsMenuHold(0x7bf055fcu));   // (a hold screens test: not the menu's)
    Memory m;
    m.Manager({0, 1, 1});
    m.Put32(kArray + P::kHoldSize * 2 + P::kHoldKey, 0xba597383u);
    P::Snapshot s = P::Take(m.Reader(), kBase);
    REQUIRE(s.held.size() == 2);
    const P::Hold* h = P::MenuHeld(s);
    REQUIRE(h != nullptr);
    CHECK(h->index == 2);   // never hold 1 (an event's, Game Over's: not in the table)
    CHECK_FALSE(P::WorldFree(s));
    m.Put32(kArray + P::kHoldSize * 2 + P::kHoldCount, 0);
    s = P::Take(m.Reader(), kBase);
    CHECK(P::MenuHeld(s) == nullptr);
    CHECK_FALSE(P::WorldFree(s));   // hold 1 still holds the world: the menu player stays paused for the others
    m.Put32(kArray + P::kHoldSize * 1 + P::kHoldCount, 0);
    CHECK(P::WorldFree(P::Take(m.Reader(), kBase)));
    CHECK_FALSE(P::WorldFree(P::Snapshot{}));   // (not read: not free)
}

TEST_CASE("pause world: on by default, so every failure falls back to 0.12.0's pause and nothing half-runs") {
    Memory m;
    m.Manager({0, 1});
    m.Put32(kArray + P::kHoldSize * 1 + P::kHoldKey, 0xba597383u);
    const P::Snapshot held = P::Take(m.Reader(), kBase);
    REQUIRE(held.ok);
    // Not in force (the host turned it off, solo, co-op idle): nothing, whatever else is true.
    CHECK(P::PlanFor(false, true, false, held, kUp) == P::Plan::kIdle);
    CHECK(P::PlanFor(false, false, true, P::Snapshot{}, kUp) == P::Plan::kIdle);
    // In force: the menu's hold is let go.
    CHECK(P::PlanFor(true, true, false, held, kUp) == P::Plan::kRelease);
    // The fallbacks: an exe with no call/cas, a release that failed this session, a manager not read.
    CHECK(P::PlanFor(true, false, false, held, kUp) == P::Plan::kFallback);
    CHECK(P::PlanFor(true, true, true, held, kUp) == P::Plan::kFallback);
    CHECK(P::PlanFor(true, true, false, P::Take(Memory{}.Reader(), kBase), kUp) == P::Plan::kFallback);
    // Nothing of the menu's held (free play, or only an event's hold): wait, release nothing.
    m.Put32(kArray + P::kHoldSize * 1 + P::kHoldCount, 0);
    CHECK(P::PlanFor(true, true, false, P::Take(m.Reader(), kBase), kUp) == P::Plan::kWait);
    m.Put32(kArray + P::kHoldCount, 1);   // (hold 0, key 0x100: not the menu's)
    CHECK(P::PlanFor(true, true, false, P::Take(m.Reader(), kBase), kUp) == P::Plan::kWait);
}

// design-pause-run Changes 2026-12-03: the release is gated on a menu. The load check (LoadCheck) takes the same three
// holds with no menu in front once its load starts: it must pause as the game does. The ocarina (OcarinaPauseOn) takes
// them too: since design-pause-run-v2 phase 1a its notes screen is a menu kind (the next case).
TEST_CASE("pause world: the menu gate, Pre/GamePause only with a menu in front, PostGamePause also in its 1 s tail") {
    constexpr P::MenuGate none{false, false}, tail{false, true}, up{true, false};
    struct GateRow {
        std::uint32_t key;
        P::MenuGate gate;
        P::Plan plan;
    };
    const GateRow rows[] = {
        {0xb584333eu, none, P::Plan::kWait},    {0xba597383u, none, P::Plan::kWait},
        {0x90ddf88bu, none, P::Plan::kWait},    // (no menu, no tail: a load check)
        {0xb584333eu, tail, P::Plan::kWait},    {0xba597383u, tail, P::Plan::kWait},
        {0x90ddf88bu, tail, P::Plan::kRelease},   // (the closing state as the menu goes down)
        {0xb584333eu, up, P::Plan::kRelease},   {0xba597383u, up, P::Plan::kRelease},
        {0x90ddf88bu, up, P::Plan::kRelease},   {0x100u, up, P::Plan::kWait},   // (not the menu's: never)
    };
    for (const GateRow& r : rows) {
        Memory m;
        m.Manager({1});
        m.Put32(kArray + P::kHoldKey, r.key);
        const P::Snapshot s = P::Take(m.Reader(), kBase);
        REQUIRE(s.ok);
        CAPTURE(r.key);
        CAPTURE(r.gate.menu_up);
        CAPTURE(r.gate.tail);
        CHECK(P::PlanFor(true, true, false, s, r.gate) == r.plan);
        CHECK(P::MayGo(r.key, r.gate) == (r.plan == P::Plan::kRelease));
        CHECK(P::PlanFor(false, true, false, s, r.gate) == P::Plan::kIdle);   // (solo, idle: nothing either way)
    }
    // Pre held (a load check) and Post held in the tail: only Post goes.
    Memory m;
    m.Manager({1, 1});
    m.Put32(kArray + P::kHoldKey, 0xb584333eu);
    m.Put32(kArray + P::kHoldSize + P::kHoldKey, 0x90ddf88bu);
    const P::Snapshot both = P::Take(m.Reader(), kBase);
    const P::Hold* h = P::Releasable(both, tail);
    REQUIRE(h != nullptr);
    CHECK(h->key == 0x90ddf88bu);
    CHECK(P::Releasable(both, none) == nullptr);
    CHECK(P::Releasable(both, up)->key == 0xb584333eu);
    // The tail: 1 s after the last update with a menu in front, never before one, never on a clock that went back.
    CHECK_FALSE(P::InTail(0, 1000));
    CHECK(P::InTail(1000, 1000));
    CHECK(P::InTail(1000, 1000 + P::kTailUs));
    CHECK_FALSE(P::InTail(1000, 1001 + P::kTailUs));
    CHECK_FALSE(P::InTail(2000, 1000));
    CHECK(P::kTailUs == 1000000);
}

// design-pause-run-v2 phase 1a (owner 2026-12-03: nothing pauses in multiplayer): the ocarina's notes are a menu kind.
// In a session (in force) its holds go like a menu's; no menu kind in front, none of them goes (the tail aside); solo
// and co-op idle (not in force) keep the game's pause whatever is in front.
TEST_CASE("pause world: the ocarina's notes, released in a session, kept solo") {
    using K = P::MenuKind;
    struct KindRow {
        K kind;
        std::uint32_t key;
        P::Plan plan;   // in a session
    };
    const KindRow rows[] = {
        {K::kOcarina, 0xb584333eu, P::Plan::kRelease}, {K::kOcarina, 0xba597383u, P::Plan::kRelease},
        {K::kOcarina, 0x90ddf88bu, P::Plan::kRelease}, {K::kOcarina, 0x100u, P::Plan::kWait},   // (not the menu's)
        {K::kNone, 0xb584333eu, P::Plan::kWait},       {K::kNone, 0xba597383u, P::Plan::kWait},
        {K::kNone, 0x90ddf88bu, P::Plan::kWait},       {K::kNone, 0x100u, P::Plan::kWait},
        {K::kMenu, 0xba597383u, P::Plan::kRelease},    {K::kQuick, 0xba597383u, P::Plan::kRelease},
        {K::kForms, 0xba597383u, P::Plan::kRelease},
    };
    for (const KindRow& r : rows) {
        Memory m;
        m.Manager({1});
        m.Put32(kArray + P::kHoldKey, r.key);
        const P::Snapshot s = P::Take(m.Reader(), kBase);
        REQUIRE(s.ok);
        CAPTURE(static_cast<int>(r.kind));
        CAPTURE(r.key);
        const P::MenuGate gate = P::GateFor(r.kind, false);
        CHECK(gate.menu_up == (r.kind != K::kNone));
        CHECK_FALSE(gate.tail);
        CHECK(P::PlanFor(true, true, false, s, gate) == r.plan);              // (a session)
        CHECK(P::PlanFor(false, true, false, s, gate) == P::Plan::kIdle);     // (solo: the game's pause, kept)
    }
    // The tail is read only with no menu kind in front.
    CHECK(P::GateFor(K::kOcarina, true).menu_up);
    CHECK_FALSE(P::GateFor(K::kOcarina, true).tail);
    CHECK(P::GateFor(K::kNone, true).tail);
    CHECK_FALSE(P::GateFor(K::kNone, false).tail);
    // The open test: UIOcarinaScreen's vtable (main+0x4bea4f8) in state 1 (opening) or 2 (open), nothing else.
    CHECK(P::kOcarinaVtable == 0x4bea4f8);
    CHECK(P::kScreenState == 0x1a6);
    CHECK_FALSE(P::OcarinaShows(P::kOcarinaVtable, 0));
    CHECK(P::OcarinaShows(P::kOcarinaVtable, 1));
    CHECK(P::OcarinaShows(P::kOcarinaVtable, 2));
    CHECK_FALSE(P::OcarinaShows(P::kOcarinaVtable, 3));
    CHECK_FALSE(P::OcarinaShows(0x4bed430, 2));   // (UIShortCutScreen: the R item choice, its own kind)
    CHECK(std::string(P::MenuName(K::kOcarina)) == "ocarina");
}

// carry-rca-rc13 on pause-run-p1c: the notes are played with the Player's pad, so both input-off wraps (kWrapInputOff
// and the pad read main+0x574ab0) keep our Link's input on under the ocarina's notes, also while the world runs; every
// other menu kind cuts it while the world runs, and nothing cuts it while the world is held.
TEST_CASE("pause world: our Link's input stays on under the ocarina's notes") {
    using K = P::MenuKind;
    struct InputRow {
        bool world_runs;
        K kind;
        bool off;
    };
    const InputRow rows[] = {
        {true, K::kOcarina, false}, {true, K::kMenu, true},     {true, K::kQuick, true},
        {true, K::kForms, true},    {true, K::kNone, true},     // (the menu shut this update: WorldRuns goes false next)
        {false, K::kOcarina, false}, {false, K::kMenu, false},  {false, K::kQuick, false},
        {false, K::kForms, false},   {false, K::kNone, false},
    };
    for (const InputRow& r : rows) {
        CAPTURE(r.world_runs);
        CAPTURE(static_cast<int>(r.kind));
        CHECK(P::InputOff(r.world_runs, r.kind) == r.off);
    }
    static_assert(!P::InputOff(true, K::kOcarina), "the songs are played with our Link's pad");
}

TEST_CASE("pause world: the world runs only while screen updates keep coming") {
    CHECK_FALSE(P::Fresh(0, 1000));   // (never updated)
    CHECK(P::Fresh(1000, 1000));
    CHECK(P::Fresh(1000, 1000 + P::kFreshUs));
    CHECK_FALSE(P::Fresh(1000, 1001 + P::kFreshUs));   // (the screens stopped: our Link's input is not kept off)
    CHECK_FALSE(P::Fresh(2000, 1000));   // (a clock that went back: not fresh)
}

// design-pause-run phase 1: the live picture follows WorldRuns (BackdropPlan), for every menu kind x world runs x what
// we already hold hidden; the restore on every drop is the same table's world_runs false rows.
TEST_CASE("pause world: BackdropPlan, the live picture iff the world runs") {
    using K = P::MenuKind;
    const P::PaneSet menu = P::PanesOf(K::kMenu), quick = P::PanesOf(K::kQuick);
    const auto all = static_cast<P::PaneSet>(menu | quick);
    CHECK(menu == 0x1);    // MenuBG_00 P_Capture_00
    CHECK(quick == 0x6);   // ShortCutBG_00 P_CaptureBG_00 + P_CaptureClearBG_00
    CHECK(P::PanesOf(K::kForms) == 0);
    CHECK(P::PanesOf(K::kNone) == 0);
    CHECK(P::PanesOf(K::kOcarina) == quick);   // (design-pause-run-v2 phase 1a: the item choice's picture rule)
    for (const K kind : {K::kNone, K::kMenu, K::kQuick, K::kForms, K::kOcarina}) {
        for (const bool runs : {false, true}) {
            for (unsigned hidden = 0; hidden <= all; ++hidden) {
                if ((hidden & ~all) != 0) continue;
                const auto h = static_cast<P::PaneSet>(hidden);
                const P::Backdrop b = P::BackdropPlan(runs, kind, h);
                const bool live = runs && (kind == K::kMenu || kind == K::kQuick || kind == K::kOcarina);
                const P::PaneSet want = live ? P::PanesOf(kind) : P::PaneSet{0};
                CAPTURE(static_cast<int>(kind));
                CAPTURE(runs);
                CAPTURE(hidden);
                CHECK(b.layer_on == live);   // (forms: no layer call, its menu makes none in a session)
                CHECK(b.hide == (want & ~h));
                CHECK(b.restore == (h & ~want));
                CHECK((b.hide & b.restore) == 0);
                // After the plan we hold exactly the panes the menu's live picture wants: nothing left hidden
                // behind a menu whose world stopped, nor behind another menu's backdrop.
                CHECK(static_cast<P::PaneSet>((h | b.hide) & ~b.restore) == want);
                if (!runs) CHECK(b.restore == h);   // (every drop of WorldRuns shows every pane again)
                // Owner question 3 answer a: a page that keeps the game's picture is the world-stopped row.
                const P::Backdrop kept = P::BackdropPlan(runs, kind, h, true);
                CHECK_FALSE(kept.layer_on);
                CHECK(kept.hide == 0);
                CHECK(kept.restore == h);
            }
        }
    }
    // The table: one source, names as the romfs layouts give them.
    CHECK(std::string(P::kBackdropPanes[0].screen) == "MenuBG_00");
    CHECK(std::string(P::kBackdropPanes[0].pane) == "P_Capture_00");
    CHECK(P::kBackdropPanes[1].screen_hash == 0xc5a49707u);
    CHECK(P::kBackdropPanes[0].screen_hash == 0xf5b7168bu);
    CHECK(std::string(P::MenuName(K::kQuick)) == "quick");
}

TEST_CASE("pause world: the menu layer's index, as SeqOneShotSetLayerVisible's run searches the registry") {
    Memory m;
    constexpr std::uint64_t kReg = 0x87000000, kG1 = 0x87100000, kG2 = 0x87200000, kT1 = 0x87300000,
                            kT2 = 0x87400000;
    m.Put32(kReg + P::kRegistryBits, (1u << 3) | (1u << 5));
    m.Put64(kReg + P::kRegistryGroups + 8 * 3, kG1);
    m.Put64(kReg + P::kRegistryGroups + 8 * 5, kG2);
    // Group 3: tags without the menu's.
    m.Put32(kG1 + P::kGroupCap, 4);
    m.Put32(kG1 + P::kGroupCount, 3);
    m.Put64(kG1 + P::kGroupTags, kT1);
    m.Put32(kT1, 0x10), m.Put32(kT1 + 4, 0x20), m.Put32(kT1 + 8, 0xfffffff0u);
    m.Put32(kG1 + P::kGroupIndex, 1);
    // Group 5: sorted tags with it.
    const std::uint32_t tags[] = {0x01000000u, 0x1b6ce343u, 0x450f9d67u, 0xabb747f4u, 0xb9f65e9au};
    m.Put32(kG2 + P::kGroupCap, 8);
    m.Put32(kG2 + P::kGroupCount, 5);
    m.Put64(kG2 + P::kGroupTags, kT2);
    for (std::uint32_t i = 0; i < 5; ++i) m.Put32(kT2 + 4 * i, tags[i]);
    m.Put32(kG2 + P::kGroupIndex, 7);
    CHECK(P::LayerIndex(m.Reader(), kReg, P::kMenuLayerTag) == 7);
    for (const std::uint32_t t : tags) CHECK(P::LayerIndex(m.Reader(), kReg, t) == 7);   // (every place of the search)
    CHECK(P::LayerIndex(m.Reader(), kReg, 0x20) == 1);
    CHECK(P::LayerIndex(m.Reader(), kReg, 0x12345678) == -1);
    // A group whose count is past its cap is skipped, as the run's `ccmp; b.hs`.
    m.Put32(kG2 + P::kGroupCount, 9);
    CHECK(P::LayerIndex(m.Reader(), kReg, P::kMenuLayerTag) == -1);
    m.Put32(kG2 + P::kGroupCount, 0);
    CHECK(P::LayerIndex(m.Reader(), kReg, P::kMenuLayerTag) == -1);
    // One tag: no loop, tags[0] alone.
    m.Put32(kG2 + P::kGroupCount, 1);
    m.Put32(kT2, P::kMenuLayerTag);
    CHECK(P::LayerIndex(m.Reader(), kReg, P::kMenuLayerTag) == 7);
    CHECK(P::LayerIndex(m.Reader(), 0, P::kMenuLayerTag) == -1);
    CHECK(P::LayerIndex(Memory{}.Reader(), kReg, P::kMenuLayerTag) == -1);
}
