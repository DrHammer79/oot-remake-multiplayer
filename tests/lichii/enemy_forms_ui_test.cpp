// Tests for the enemy forms strip's pure part (lichii/hook/coop_enemy_forms_ui.cpp, row 342 phase 2).
#include <doctest/doctest.h>

#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "coop_enemy_forms_ui.h"

using namespace CoopEnemyFormsUi;

namespace {

const std::vector<Entry> kKinds{{"Enemy_Stalchild", "CoopForm_Stalchild"},
                                {"Enemy_Moblin", "CoopForm_Moblin"},
                                {"Enemy_Stalfos", "CoopForm_Stalfos"}};

// forms-gate-342's unlock, as a stub: the kinds killed on this save.
UnlockedFn Killed(std::set<std::string> kinds) {
    return [kinds = std::move(kinds)](std::string_view enemy) { return kinds.count(std::string(enemy)) != 0; };
}

StripPad Down() {
    StripPad p;
    p.down = true;
    return p;
}

}  // namespace

TEST_CASE("the strip lists Link first, then each kind both in the pack and unlocked, in the table's order") {
    const std::set<std::string> pack{"CoopForm_Stalchild", "CoopForm_Moblin", "CoopForm_Stalfos"};
    const auto all = StripEntries(kKinds, pack, Killed({"Enemy_Stalfos", "Enemy_Stalchild", "Enemy_Moblin"}));
    REQUIRE(all.size() == 4);
    CHECK(all[0].IsLink());
    CHECK(all[1].enemy == "Enemy_Stalchild");
    CHECK(all[2].enemy == "Enemy_Moblin");
    CHECK(all[3].enemy == "Enemy_Stalfos");

    SUBCASE("a kind the player has not killed is not listed") {
        const auto some = StripEntries(kKinds, pack, Killed({"Enemy_Stalfos"}));
        REQUIRE(some.size() == 2);
        CHECK(some[1].actor == "CoopForm_Stalfos");
    }
    SUBCASE("a kind the pack has no actor for (an old pack, a kind that failed its pack checks) is not listed") {
        const auto some = StripEntries(kKinds, {"CoopForm_Moblin"}, Killed({"Enemy_Stalchild", "Enemy_Moblin"}));
        REQUIRE(some.size() == 2);
        CHECK(some[1].enemy == "Enemy_Moblin");
    }
    SUBCASE("no unlock function, nothing unlocked or an empty pack: Link alone") {
        CHECK(StripEntries(kKinds, pack, nullptr).size() == 1);
        CHECK(StripEntries(kKinds, pack, Killed({})).size() == 1);
        CHECK(StripEntries(kKinds, {}, Killed({"Enemy_Stalchild"})).size() == 1);
        CHECK(StripEntries({}, pack, Killed({"Enemy_Stalchild"})).size() == 1);
    }
    SUBCASE("a Link row or a kind twice in the table is listed once, Link stays first") {
        std::vector<Entry> kinds{{}, {"Enemy_Stalchild", "CoopForm_Stalchild"},
                                 {"Enemy_Stalchild", "CoopForm_Stalchild"}};
        const auto e = StripEntries(kinds, pack, Killed({"Enemy_Stalchild"}));
        REQUIRE(e.size() == 2);
        CHECK(e[0].IsLink());
    }
    SUBCASE("each kind's name is the game's own message label, Link has none") {
        CHECK(NameLabel(all[1]) == "Enemy_Stalchild_Name");
        CHECK(NameLabel(all[3]) == "Enemy_Stalfos_Name");
        CHECK(NameLabel(all[0]).empty());
    }
    SUBCASE("IndexOf: the player's slot, Link for none or a kind not listed") {
        CHECK(IndexOf(all, "") == 0);
        CHECK(IndexOf(all, "Enemy_Moblin") == 2);
        CHECK(IndexOf(all, "Enemy_Wolfos") == 0);
    }
}

TEST_CASE("plain Link: a tap of D-pad Down is the game's at once, a hold opens the strip on Link") {
    Strip s;
    // A tap: the game gets it on the same read and nothing is picked.
    auto o = s.Step(Down(), 0, true, 3, false, 0);
    CHECK(o.down_to_game);
    CHECK_FALSE(o.open);
    o = s.Step({}, 100, true, 3, false, 0);
    CHECK_FALSE(o.down_to_game);
    CHECK_FALSE(o.pick);
    CHECK_FALSE(o.closed);

    // A hold: the game's until kOpenMs, then ours.
    o = s.Step(Down(), 1000, true, 3, false, 0);
    CHECK(o.down_to_game);
    o = s.Step(Down(), 1000 + Strip::kOpenMs - 1, true, 3, false, 0);
    CHECK(o.down_to_game);
    CHECK_FALSE(o.open);
    o = s.Step(Down(), 1000 + Strip::kOpenMs, true, 3, false, 0);
    CHECK(o.opened);
    CHECK(o.open);
    CHECK(o.eat);
    CHECK(o.cursor == 0);
    CHECK_FALSE(o.down_to_game);
    // Let go on Link: closed, no pick (Link is what the player is).
    o = s.Step({}, 1700, true, 3, false, 0);
    CHECK(o.closed);
    CHECK_FALSE(o.pick);
    CHECK_FALSE(o.open);
    CHECK_FALSE(o.eat);
}

TEST_CASE("open: D-pad Right / Left and the stick move the cursor, stopping at the ends, letting go takes it") {
    Strip s;
    s.Step(Down(), 0, true, 3, false, 0);
    REQUIRE(s.Step(Down(), Strip::kOpenMs, true, 3, false, 0).open);
    std::uint64_t t = Strip::kOpenMs;

    auto p = Down();
    p.right = true;
    auto o = s.Step(p, t += 16, true, 3, false, 0);
    CHECK(o.moved);
    CHECK(o.cursor == 1);
    // Held: no step again before kRepeatFirstMs, then one every kRepeatMs; it stops at the last slot.
    o = s.Step(p, t + Strip::kRepeatFirstMs - 1, true, 3, false, 0);
    CHECK_FALSE(o.moved);
    o = s.Step(p, t + Strip::kRepeatFirstMs, true, 3, false, 0);
    CHECK(o.moved);
    CHECK(o.cursor == 2);
    o = s.Step(p, t + Strip::kRepeatFirstMs + Strip::kRepeatMs, true, 3, false, 0);
    CHECK_FALSE(o.moved);
    CHECK(o.cursor == 2);
    t += Strip::kRepeatFirstMs + Strip::kRepeatMs;

    // The stick: one step per push past kStickOn, again only after it came back under kStickOff.
    p = Down();
    p.stick_x = -0.8f;
    o = s.Step(p, t += 16, true, 3, false, 0);
    CHECK(o.cursor == 1);
    o = s.Step(p, t += 16, true, 3, false, 0);
    CHECK(o.cursor == 1);
    p.stick_x = -0.4f;  // between the two: still out
    s.Step(p, t += 16, true, 3, false, 0);
    p.stick_x = -0.8f;
    o = s.Step(p, t += 16, true, 3, false, 0);
    CHECK(o.cursor == 1);
    p.stick_x = 0;
    s.Step(p, t += 16, true, 3, false, 0);
    p.stick_x = -0.8f;
    o = s.Step(p, t += 16, true, 3, false, 0);
    CHECK(o.cursor == 0);
    o = s.Step(p, t += 16, true, 3, false, 0);
    CHECK(o.cursor == 0);  // (the first slot: it stops)
    p.stick_x = 0;
    s.Step(p, t += 16, true, 3, false, 0);
    p.left = false;
    p.right = true;
    o = s.Step(p, t += 16, true, 3, false, 0);
    CHECK(o.cursor == 1);

    o = s.Step({}, t += 16, true, 3, false, 0);
    CHECK(o.closed);
    REQUIRE(o.pick);
    CHECK(*o.pick == 1);
}

TEST_CASE("open: what is held when it opens does not step, B closes it with no pick and keeps the hold") {
    Strip s;
    auto p = Down();
    p.right = true;
    p.stick_x = 1.0f;
    s.Step(p, 0, true, 3, false, 0);
    auto o = s.Step(p, Strip::kOpenMs, true, 3, false, 0);
    REQUIRE(o.opened);
    CHECK(o.cursor == 0);
    o = s.Step(p, Strip::kOpenMs + 16, true, 3, false, 0);
    CHECK(o.cursor == 0);

    p = Down();
    p.cancel = true;
    o = s.Step(p, Strip::kOpenMs + 32, true, 3, false, 0);
    CHECK(o.closed);
    CHECK_FALSE(o.open);
    CHECK(o.eat);  // (the rest of this hold, B too, is not the game's)
    CHECK_FALSE(o.down_to_game);
    o = s.Step(Down(), Strip::kOpenMs + 2000, true, 3, false, 0);
    CHECK_FALSE(o.open);  // (not again in the same hold)
    CHECK_FALSE(o.down_to_game);
    o = s.Step({}, Strip::kOpenMs + 2016, true, 3, false, 0);
    CHECK_FALSE(o.pick);
    CHECK_FALSE(o.closed);
    // The next press is the game's at once.
    CHECK(s.Step(Down(), Strip::kOpenMs + 3000, true, 3, false, 0).down_to_game);
}

TEST_CASE("in a form: a tap is back to Link, a hold opens on the form, the D-pad Down is never the game's") {
    Strip s;
    auto o = s.Step(Down(), 0, true, 3, true, 2);
    CHECK_FALSE(o.down_to_game);
    o = s.Step({}, 200, true, 3, true, 2);
    REQUIRE(o.pick);
    CHECK(*o.pick == 0);

    s.Step(Down(), 1000, true, 3, true, 2);
    o = s.Step(Down(), 1000 + Strip::kOpenMs, true, 3, true, 2);
    REQUIRE(o.open);
    CHECK(o.cursor == 2);
    // Let go on the form it is: no pick.
    o = s.Step({}, 1600, true, 3, true, 2);
    CHECK(o.closed);
    CHECK_FALSE(o.pick);
}

TEST_CASE("nothing to take: plain Link's hold stays the game's, a form with nothing else turns back on the hold") {
    Strip s;
    s.Step(Down(), 0, true, 1, false, 0);
    auto o = s.Step(Down(), Strip::kOpenMs + 100, true, 1, false, 0);
    CHECK_FALSE(o.open);
    CHECK(o.down_to_game);
    CHECK_FALSE(s.Step({}, 900, true, 1, false, 0).pick);

    // (a form on while the strip has only Link: its unlock went away)
    s.Step(Down(), 2000, true, 1, true, 1);
    o = s.Step(Down(), 2000 + Strip::kOpenMs, true, 1, true, 1);
    REQUIRE(o.pick);
    CHECK(*o.pick == 0);
    CHECK(o.eat);
    CHECK_FALSE(s.Step({}, 2700, true, 1, false, 0).pick);  // (no second pick on the let go)
}

TEST_CASE("not armed: D-pad Down as it comes, an open strip closes with no pick, a hold begun unarmed never counts") {
    Strip s;
    s.Step(Down(), 0, true, 3, false, 0);
    REQUIRE(s.Step(Down(), Strip::kOpenMs, true, 3, false, 0).open);
    auto o = s.Step(Down(), Strip::kOpenMs + 16, false, 3, false, 0);  // (a menu or an event came)
    CHECK(o.closed);
    CHECK_FALSE(o.open);
    CHECK_FALSE(o.pick);
    CHECK(o.down_to_game);
    // Armed again with the same hold: it does not open.
    o = s.Step(Down(), Strip::kOpenMs + 2000, true, 3, false, 0);
    CHECK_FALSE(o.open);
    CHECK(o.down_to_game);
    o = s.Step({}, Strip::kOpenMs + 2016, true, 3, false, 0);
    CHECK_FALSE(o.pick);
    // Unarmed: never a pick, never open, the button is the game's.
    for (std::uint64_t t = 5000; t < 6000; t += 16) {
        o = s.Step(Down(), t, false, 3, false, 0);
        CHECK(o.down_to_game);
        CHECK_FALSE(o.open);
    }
    CHECK_FALSE(s.Step({}, 6000, false, 3, false, 0).pick);
}

TEST_CASE("the strip shrinking while open keeps the cursor on a slot, a bad current slot is Link") {
    Strip s;
    s.Step(Down(), 0, true, 4, true, 3);
    auto o = s.Step(Down(), Strip::kOpenMs, true, 4, true, 3);
    REQUIRE(o.cursor == 3);
    o = s.Step(Down(), Strip::kOpenMs + 16, true, 2, true, 1);
    CHECK(o.cursor == 1);
    o = s.Step({}, Strip::kOpenMs + 32, true, 2, true, 1);
    CHECK_FALSE(o.pick);

    Strip t;
    t.Step(Down(), 0, true, 2, true, 9);
    o = t.Step(Down(), Strip::kOpenMs, true, 2, true, 9);
    CHECK(o.cursor == 0);
    CHECK(t.Step(Down(), 0, true, 0, false, 0).open);  // (a count of 0 is Link alone: still open, cursor 0)
}

TEST_CASE("a form that is not listed (its unlock went away): the strip opens on Link and letting go there is a pick") {
    Strip s;
    s.Step(Down(), 0, true, 3, true, 0);
    auto o = s.Step(Down(), Strip::kOpenMs, true, 3, true, 0);
    REQUIRE(o.open);
    CHECK(o.cursor == 0);
    CHECK_FALSE(o.down_to_game);
    o = s.Step({}, Strip::kOpenMs + 16, true, 3, true, 0);
    REQUIRE(o.pick);
    CHECK(*o.pick == 0);
}

TEST_CASE("open: a B already held when the strip opens does not close it, a new press does (review-a105-4)") {
    Strip s;
    auto p = Down();
    p.cancel = true;
    s.Step(p, 0, true, 3, false, 0);
    auto o = s.Step(p, Strip::kOpenMs, true, 3, false, 0);
    REQUIRE(o.opened);
    o = s.Step(p, Strip::kOpenMs + 16, true, 3, false, 0);
    CHECK(o.open);
    p.cancel = false;
    o = s.Step(p, Strip::kOpenMs + 32, true, 3, false, 0);
    CHECK(o.open);
    p.cancel = true;
    o = s.Step(p, Strip::kOpenMs + 48, true, 3, false, 0);
    CHECK(o.closed);
    CHECK_FALSE(o.open);
}

TEST_CASE("the banner line: the cursor's slot in brackets with its neighbours and where it is") {
    const std::vector<Entry> e{{}, {"Enemy_Stalchild", "CoopForm_Stalchild"}, {"Enemy_Moblin", "CoopForm_Moblin"}};
    CHECK(BannerLine(e, 0) == "[ Link ]  Stalchild  1/3");
    CHECK(BannerLine(e, 1) == "Link  [ Stalchild ]  Moblin  2/3");
    CHECK(BannerLine(e, 2) == "Stalchild  [ Moblin ]  3/3");
    CHECK(BannerLine(e, 3).empty());
    CHECK(BannerLine({}, 0).empty());
    CHECK(ShownName({"Enemy_Wolfos", ""}) == "Wolfos");
}

TEST_CASE("the banner line puts each slot's word through the i18n (review-a105-4 c), the frame stays as it is") {
    const std::vector<Entry> e{{}, {"Enemy_Stalchild", "CoopForm_Stalchild"}, {"Enemy_Moblin", "CoopForm_Moblin"}};
    std::vector<std::string> asked;
    const auto word = [&](std::string_view en) {
        asked.emplace_back(en);
        return en == "Stalchild" ? std::string("Stalkind") : std::string(en);
    };
    CHECK(BannerLine(e, 1, word) == "Link  [ Stalkind ]  Moblin  2/3");
    CHECK(asked == std::vector<std::string>{"Link", "Stalchild", "Moblin"});
    CHECK(BannerLine(e, 1, nullptr) == BannerLine(e, 1));
}

TEST_CASE("unarmed with the button held (the banner went or came back mid-hold): no open, no pick, the next hold counts") {
    Strip s;
    s.Step(Down(), 0, true, 3, false, 0);
    REQUIRE(s.Step(Down(), Strip::kOpenMs, true, 3, false, 0).open);
    auto o = s.Step(Down(), Strip::kOpenMs + 16, false, 3, false, 0);   // (the banner went)
    CHECK(o.closed);
    CHECK_FALSE(o.pick);
    o = s.Step(Down(), Strip::kOpenMs + 2000, true, 3, false, 0);        // (it came back, same hold)
    CHECK_FALSE(o.open);
    o = s.Step({}, Strip::kOpenMs + 2016, true, 3, false, 0);
    CHECK_FALSE(o.pick);
    s.Step(Down(), 9000, true, 3, false, 0);
    CHECK(s.Step(Down(), 9000 + Strip::kOpenMs, true, 3, false, 0).open);
}
