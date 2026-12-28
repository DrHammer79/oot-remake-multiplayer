// The D-pad's own slots, plain and with L held (lichii/hook/coop_dpad_slots.h).
#include <doctest/doctest.h>

#include "coop_dpad_slots.h"

using namespace CoopDpadSlots;

namespace {

constexpr std::uint64_t kU = kDirBit[kUp], kD = kDirBit[kDown], kLf = kDirBit[kLeft], kRt = kDirBit[kRight];

struct Rig {
    Choices c;
    Pad pad;
    std::uint64_t now = 1000;
    bool play = true;
    std::string on_zr = "Bomb";
    std::uint64_t owned = kAllItems;
    Out Step(std::uint64_t buttons, std::uint64_t ms = 16) {
        now += ms;
        return pad.Step(c, {buttons, now, play, kAdult, on_zr, owned});
    }
};

}  // namespace

TEST_CASE("dpad slots: nothing chosen passes the whole pad, holds and L included") {
    Rig r;
    for (const std::uint64_t b : {kU, kD, kLf, kRt, kL, kL | kU}) {
        for (int i = 0; i < 40; ++i) CHECK(r.Step(b).buttons == b);
        r.Step(0);
    }
}

TEST_CASE("dpad slots: an item goes on ZR first, then ZR is held as long as the direction") {
    Rig r;
    REQUIRE(r.c.Set(kAdult, kPlain, kUp, Item("Bow")));
    Out o = r.Step(kU);
    CHECK(o.buttons == 0);
    CHECK(o.want == "Bow");
    r.on_zr = "Bow";
    for (int i = 0; i < 40; ++i) {
        o = r.Step(kU);
        CHECK(o.buttons == kZR);
        CHECK(o.want.empty());
    }
    CHECK(r.Step(0).buttons == 0);
}

TEST_CASE("dpad slots: a tap let go before the item is there still uses it, and a refused item is dropped") {
    Rig r;
    REQUIRE(r.c.Set(kAdult, kPlain, kUp, Item("Bow")));
    r.Step(kU);
    CHECK(r.Step(0).want == "Bow");
    r.on_zr = "Bow";
    CHECK(r.Step(0).buttons == kZR);
    CHECK(r.Step(0, kTapMs).buttons == 0);

    r.on_zr = "Bomb";
    r.Step(kU);
    const Out late = r.Step(kU, kItemWaitMs);
    CHECK(late.want.empty());
    CHECK(late.buttons == 0);
    r.on_zr = "Bow";
    CHECK(r.Step(kU).buttons == 0);
}

TEST_CASE("dpad slots: ZR already held is let go for one step so the new item gets a press") {
    Rig r;
    REQUIRE(r.c.Set(kAdult, kPlain, kUp, Item("Bow")));
    r.on_zr = "Bow";
    CHECK(r.Step(kU | kZR).buttons == 0);
    CHECK(r.Step(kU | kZR).buttons == kZR);
}

TEST_CASE("dpad slots: a moved action is a short press, Navi is held for the trip back") {
    Rig r;
    REQUIRE(r.c.Set(kAdult, kPlain, kUp, {Kind::ocarina, {}}));
    CHECK(r.Step(kU).buttons == kLf);
    CHECK(r.Step(kU, kTapMs).buttons == 0);
    CHECK(r.Step(kU).buttons == 0);
    r.Step(0);
    REQUIRE(r.c.Set(kAdult, kPlain, kDown, {Kind::navi, {}}));
    REQUIRE(r.c.Set(kAdult, kPlain, kRight, {Kind::nothing, {}}));
    for (int i = 0; i < 60; ++i) CHECK(r.Step(kD).buttons == kRt);
    CHECK(r.Step(0).buttons == 0);
    CHECK(r.Step(kRt).buttons == 0);
}

TEST_CASE("dpad slots: with an L slot set, L and the direction are both hidden and only the slot runs") {
    Rig r;
    REQUIRE(r.c.Set(kAdult, kWithL, kUp, Item("Bow")));
    r.on_zr = "Bow";
    CHECK(r.Step(kL).buttons == 0);
    CHECK(r.Step(kL | kU).buttons == kZR);
    CHECK(r.Step(kU).buttons == kZR);    // (L let go first: the item stays held, no mask)
    CHECK(r.Step(0, kTapMs).buttons == 0);
    r.Step(kL);
    CHECK(r.Step(kL | kD).buttons == 0);  // (no slot there: no boots either)
    r.Step(0);
    CHECK(r.Step(kD).buttons == kD);
    r.Step(0);
    CHECK(r.pad.Step(r.c, {kL, r.now + 16, true, kChild, "Bow"}).buttons == kL);   // (none set as a child)
}

TEST_CASE("dpad slots: menus and events get the pad, a press belongs to where it began") {
    Rig r;
    REQUIRE(r.c.Set(kAdult, kPlain, kUp, Item("Bow")));
    REQUIRE(r.c.Set(kAdult, kWithL, kUp, Item("Hookshot")));
    r.play = false;
    CHECK(r.Step(kU).buttons == kU);
    CHECK(r.Step(kU | kL).buttons == (kU | kL));
    r.play = true;
    CHECK(r.Step(kU | kL).buttons == (kU | kL));
    r.Step(0);
    r.on_zr = "Bow";
    CHECK(r.Step(kU).buttons == kZR);
    r.play = false;
    CHECK(r.Step(kU).buttons == 0);
    r.Step(0);
    CHECK(r.Step(kU).buttons == kU);
}

TEST_CASE("dpad slots: both sticks in and Up stays the randomizer's, an unknown age passes") {
    Rig r;
    REQUIRE(r.c.Set(kAdult, kPlain, kUp, Item("Bow")));
    r.Step(kStickInL | kStickInR);
    CHECK(r.Step(kStickInL | kStickInR | kU).buttons == (kStickInL | kStickInR | kU));
    r.Step(0);
    CHECK(r.pad.Step(r.c, {kU, r.now + 16, true, std::nullopt, "Bow"}).buttons == kU);
}

TEST_CASE("dpad slots: the last Navi cannot be taken off, an L slot does not count") {
    Choices c;
    CHECK_FALSE(c.Set(kChild, kPlain, kRight, Item("Bow")));
    CHECK(c == Choices{});
    REQUIRE(c.Set(kChild, kWithL, kRight, {Kind::navi, {}}));
    CHECK_FALSE(c.Set(kChild, kPlain, kRight, Item("Bow")));
    REQUIRE(c.Set(kChild, kPlain, kLeft, {Kind::navi, {}}));
    CHECK(c.Set(kChild, kPlain, kRight, Item("Bow")));
    CHECK_FALSE(c.Set(kChild, kPlain, kLeft, {Kind::ocarina, {}}));
}

TEST_CASE("dpad slots: the file keeps both layers and ages, and a bad file gets Navi back") {
    Choices c;
    CHECK(Write(c).empty());
    REQUIRE(c.Set(kAdult, kPlain, kUp, Item("Bow")));
    REQUIRE(c.Set(kAdult, kWithL, kLeft, Item("Hookshot")));
    REQUIRE(c.Set(kChild, kPlain, kDown, {Kind::nothing, {}}));
    CHECK(Read(Write(c)) == c);
    const Choices bad = Read("adult.right:Bow,adult.up:NoSuchItem,rubbish,child.l+up:Bomb");
    CHECK(bad.HasNavi(kAdult));
    CHECK(bad.Untouched(kAdult, kRight));
    CHECK(bad.Untouched(kAdult, kUp));
    CHECK(bad.at[kChild][kWithL][kUp] == Item("Bomb"));
    // An item the age cannot use (a line edited by hand) never goes on that age's ZR.
    CHECK(Read("child.up:Bow,adult.l+down:SlingShot") == Choices{});
}

TEST_CASE("dpad slots: an item not owned does nothing and leaves ZR alone") {
    Rig r;
    REQUIRE(r.c.Set(kAdult, kPlain, kUp, Item("Bow")));
    r.owned = 0;
    const Out o = r.Step(kU);
    CHECK(o.buttons == 0);
    CHECK(o.want.empty());
}

TEST_CASE("dpad slots: the page's choices go round through the actions and the age's own items") {
    const std::uint64_t owned = (1ull << *ItemIndex("Bow")) | (1ull << *ItemIndex("Bomb")) | (1ull << *ItemIndex("Boomerang"));
    CHECK(Next({Kind::nothing, {}}, kAdult, owned, 1) == Item("Bomb"));
    CHECK(Next(Item("Bomb"), kAdult, owned, 1) == Item("Bow"));
    CHECK(Next(Item("Bow"), kAdult, owned, 1).kind == Kind::mask);
    CHECK(Next({Kind::mask, {}}, kChild, owned, -1) == Item("Boomerang"));
    CHECK(Next(Item("Hookshot"), kAdult, owned, -1).kind == Kind::navi);
    CHECK(Words(Item("BottleA")) == "Bottle 1");
}

TEST_CASE("dpad slots: A281: only what the game's item button can hold is offered") {
    // The game's item table gives masks, boots and the Lens no item button entry (ZR stayed empty with one in a run).
    for (const char* name : {"KeatonMask", "SkullMask", "SpookyMask", "BunnyMask", "GoronMask", "ZoraMask", "GerudoMask",
                             "TruthMask", "GlassTruth", "HeavyBoot", "HoverBoot"}) {
        CAPTURE(name);
        CHECK_FALSE(ItemIndex(name).has_value());
        CHECK(Read("child.up:" + std::string(name)) == Choices{});   // (an older file: the direction is the game's again)
    }
}
