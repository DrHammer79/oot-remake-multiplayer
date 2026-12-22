// SPDX-License-Identifier: GPL-3.0-or-later
// design-ruto-meeting-under-way-0153: one game at a time for a scene only its starter can play (coop_scene_hold.h).
#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "coop/host/game_flags.hpp"
#include "coop_dungeon.h"
#include "coop_quest.h"
#include "coop_quests.h"
#include "coop_scene_hold.h"
#include "coop_shared_scenes.h"
#include "coop_story.h"

using CoopSceneHold::Book;
using CoopSceneHold::Frame;
using CoopSceneHold::Row;
using CoopSceneHold::Step;
using CoopSceneHold::Vec3;

namespace {
constexpr std::uint64_t kS = 1'000'000;
constexpr const char* kRuto = "Get_StoneOfWater_MeetRuto";
constexpr const char* kJabu = "InsideJabuJabuBelly";
constexpr Vec3 kHole{1.0f, 91.0f, -71.1f};
constexpr const char* kZelda = "HyruleCastle_Goto_HyruleCastle_MeetZelda";

// One game: its book, its Link at the hole, its flag 0. Every other flag reads 0.
struct Game {
    Book book;
    const Row& row;
    std::string scene;
    Vec3 link = kHole;
    std::optional<bool> done = false;
    std::optional<bool> event = false;
    bool can_start = true;

    explicit Game(std::uint64_t now, const char* name = kRuto)
        : row(*CoopSceneHold::RowOf(name)), scene(row.scene) {
        Tick(now);
    }
    Step Tick(std::uint64_t now, std::vector<std::string> taken = {}) {
        Frame f;
        f.scene = scene;
        f.link = link;
        f.event_running = event;
        f.can_start = can_start;
        f.taken = std::move(taken);
        f.now_us = now;
        return book.Tick(f, [&](std::uint32_t h) { return h == row.done ? done : std::optional<bool>(false); });
    }
    bool Hear(std::uint64_t now, std::uint8_t player = 1) { return book.Heard(player, row.name, row.scene, now); }
    bool Refused(std::uint64_t now) { return book.Gate(row.name, now); }
    int Said(const std::string& what) {
        const auto lines = book.TakeLines();
        return static_cast<int>(std::count_if(lines.begin(), lines.end(), [&](const std::string& l) {
            return l.find(what) != std::string::npos;
        }));
    }
};
}  // namespace

TEST_CASE("scene hold: a row's name goes nowhere else, and its end is a shared flag") {
    for (const auto& row : CoopSceneHold::Rows()) {
        const std::string name(row.name);
        CAPTURE(name);
        CHECK(CoopSceneHold::RowOf(name) == &row);
        CHECK(CoopSceneHold::RowOf("Work/Event/EventSetting/" + name + ".engine__event__EventSettingParam.gyml") == &row);
        // An equal-protocol game without this drops the message: no story name, no held gimmick.
        CHECK_FALSE(CoopSharedScenes::IsStory(name));
        CHECK_FALSE(CoopDungeon::HeldIn(coop::host::flag_hash("HavePlayedEvent." + name)));
        CHECK(CoopStory::Find(row.done) != nullptr);
        CHECK_FALSE(CoopDungeon::HeldIn(row.done));  // it reaches the others at once, not when Link leaves the dungeon
    }
    CHECK(CoopSceneHold::RowOf(kRuto)->done == coop::host::flag_hash("HavePlayedEvent.Get_StoneOfWater_MeetRuto"));
    CHECK(CoopSceneHold::RowOf("Dm_InsideJabu_Jabu_0010") == nullptr);
    CHECK(CoopSceneHold::RowOf("") == nullptr);
}

TEST_CASE("scene hold: the other scenes' ends: the flag their areas read, not always their own") {
    using coop::host::flag_hash;
    const std::pair<const char*, const char*> ends[] = {
        {"KokiriForest_Get_StoneOfForest_Completed_Event", "HavePlayedEvent.Dm_Kokiri_0145"},
        {"SageOfSpirit_MeetNabooru", "HavePlayedEvent.Dm_DesertColossus_0025"},
        {"SacredForestMeadow_Field_MelodyGet_Saria", "HavePlayedEvent.Dm_MelodyGet_Saria"},
        {kZelda, "HavePlayedEvent.HyruleCastle_Goto_HyruleCastle_MeetZelda"},
    };
    CHECK(CoopSceneHold::Rows().size() == std::size(ends) + 1);
    for (const auto& [name, flag] : ends) {
        CAPTURE(name);
        REQUIRE(CoopSceneHold::RowOf(name) != nullptr);
        CHECK(CoopSceneHold::RowOf(name)->done == flag_hash(flag));
        CHECK(CoopSceneHold::RowOf(name)->by_step == (std::string(name) == kZelda));
    }
    // Impa's talk: its end is each player's own, so it is no row.
    CHECK(CoopSceneHold::RowOf("Get_StoneOfWater_TalkWithImpa") == nullptr);
}

TEST_CASE("scene hold: every row: held while another plays it, over with its flag, the way back if its starter drops") {
    for (const Row& row : CoopSceneHold::Rows()) {
        const std::string name(row.name);
        CAPTURE(name);
        Game a(1 * kS, name.c_str());
        a.event = true;
        const Step s = a.Tick(10 * kS, {name});
        REQUIRE(s.say != nullptr);
        CHECK(s.say->name == name);

        Game b(1 * kS, name.c_str());
        CHECK_FALSE(b.Refused(9 * kS));
        b.Hear(10 * kS);
        CHECK(b.Refused(10 * kS));
        b.Hear(12 * kS);
        b.book.Ended(1, coop::host::flag_hash(name), 13 * kS);
        b.done = true;  // the end came: only the flag the areas read, the event's own is still 0 here
        b.Tick(13 * kS);
        CHECK(b.Refused(13 * kS) == row.by_step);
        CHECK(b.Tick(30 * kS).ask == nullptr);  // never asked again

        Game c(1 * kS, name.c_str());
        c.Hear(10 * kS);
        CHECK(c.Refused(10 * kS));
        const Step again = c.Tick(17 * kS);
        REQUIRE(again.ask != nullptr);
        CHECK(again.ask->name == name);
    }
}

TEST_CASE("scene hold: Zelda's area waits for our quest step: refused past the flag, only where another played it") {
    Game b(1 * kS, kZelda);
    b.done = true;  // met long ago, nobody plays it: the game decides
    b.Tick(2 * kS);
    CHECK_FALSE(b.Refused(2 * kS));
    b.done = false;
    b.Tick(3 * kS);
    b.Hear(10 * kS);
    b.done = true;  // ZeldaMetMend, before our step
    b.Tick(11 * kS);
    CHECK(b.Refused(11 * kS));
    b.Tick(60 * kS);  // our step late (our own talk held it back)
    CHECK(b.Refused(60 * kS));
    CHECK(b.Said("our quest step still on its way") == 1);
    b.book.Loaded();  // a save of ours
    CHECK_FALSE(b.Refused(61 * kS));
    b.Hear(62 * kS);
    CHECK(b.Refused(62 * kS));
    b.scene = "HyruleField";
    b.Tick(63 * kS);
    b.scene = "HyruleCastle";
    b.Tick(64 * kS);
    CHECK_FALSE(b.Refused(64 * kS));
    b.Hear(65 * kS);
    CHECK(b.Refused(65 * kS));
    b.book.Forget();  // the session ends
    b.Tick(66 * kS);
    CHECK_FALSE(b.Refused(66 * kS));
}

TEST_CASE("scene hold: the quest steps these scenes set reach the others' games and their quest managers") {
    using coop::host::flag_hash;
    const std::pair<const char*, const char*> steps[] = {{"Get_StoneOfForest", "Complete"},
                                                         {"SageOfSpirit", "Step06"},
                                                         {"Get_StoneOfFire", "SariaMelodyPlay"},
                                                         {"Goto_HyruleCastle", "Complete"}};
    for (const auto& [quest, step] : steps) {
        CAPTURE(quest);
        const CoopQuest::ReadEnum value = [&](std::uint32_t h) {
            return h == flag_hash(std::string("Step_") + quest) ? std::optional<std::uint32_t>(flag_hash(step))
                                                                 : std::nullopt;
        };
        auto wants = CoopQuests::LiveWants(value);
        for (const auto& q : CoopQuest::Quests()) {
            if (auto w = CoopQuest::LiveWant(q, value)) wants.push_back(std::move(*w));
        }
        REQUIRE(wants.size() == 1);
        CHECK(wants[0].challenge == flag_hash(quest));
        CHECK(wants[0].step == flag_hash(step));
    }
}

TEST_CASE("scene hold: no session, another scene, another name or a scene that is over passes") {
    Game b(1 * kS);
    CHECK_FALSE(b.Refused(1 * kS));  // Solo: nothing heard, no hold
    CHECK_FALSE(b.book.Heard(1, "InsideTheDekuTree_Gimmick_FallingLadder", "InsideTheDekuTree", 1 * kS));
    CHECK_FALSE(b.book.Heard(1, kRuto, "ZorasDomain", 1 * kS));
    CHECK(b.Hear(1 * kS));
    CHECK(b.Refused(1 * kS));
    CHECK_FALSE(b.book.Gate("Dm_InsideJabu_Jabu_0010", 1 * kS));
    b.done = true;  // the group has it: the game decides
    b.Tick(2 * kS);
    CHECK_FALSE(b.Refused(2 * kS));
    b.done = std::nullopt;  // not known: never refused
    b.Tick(2 * kS);
    CHECK_FALSE(b.Refused(2 * kS));
    b.done = false;
    b.scene = "ZorasFountain";
    b.Tick(3 * kS);
    CHECK_FALSE(b.Refused(3 * kS));
    b.scene = kJabu;  // back: the hold went with the scene, the next repeat brings it again
    b.Tick(4 * kS);
    CHECK_FALSE(b.Refused(4 * kS));
    b.Hear(5 * kS);
    CHECK(b.Refused(5 * kS));
    b.book.Forget();  // the session ends
    CHECK_FALSE(b.Refused(5 * kS));
    b.Tick(5 * kS);
    CHECK_FALSE(b.Refused(5 * kS));
}

TEST_CASE("scene hold: held from the start, by repeats, to 3 s after the end or 6 s of silence") {
    Game b(1 * kS);
    b.Hear(10 * kS);
    CHECK(b.Refused(10 * kS));
    CHECK(b.Refused(16 * kS - 1));
    CHECK_FALSE(b.Refused(16 * kS));  // silent
    b.Tick(16 * kS);
    CHECK(b.Said("over (silent 6 s)") == 1);

    b.Hear(20 * kS);
    for (std::uint64_t t = 22; t <= 60; t += 2) b.Hear(t * kS);
    CHECK(b.Refused(65 * kS));
    b.book.Ended(2, coop::host::flag_hash(kRuto), 60 * kS);      // another player's end: not this hold's
    b.book.Ended(1, coop::host::flag_hash("Dm_Kokiri_0155"), 60 * kS);  // another scene's
    CHECK(b.Refused(64 * kS));
    b.book.Ended(1, coop::host::flag_hash(kRuto), 60 * kS);
    CHECK(b.Refused(63 * kS - 1));
    CHECK_FALSE(b.Refused(63 * kS));
    b.Tick(63 * kS);
    b.Tick(64 * kS);
    CHECK(b.Said("over (ended)") == 1);
    b.Hear(64 * kS);  // it starts one again
    CHECK(b.Refused(64 * kS));
}

TEST_CASE("scene hold: at most 5 min in a row, then its repeats hold nothing until it ends or falls silent") {
    Game b(1 * kS);
    std::uint64_t t = 10;
    for (; t < 310; t += 2) {
        b.Hear(t * kS);
        b.Tick(t * kS);
        CHECK(b.Refused(t * kS));
    }
    for (; t < 330; t += 2) {
        b.Hear(t * kS);
        b.Tick(t * kS);
        CHECK_FALSE(b.Refused(t * kS));
    }
    CHECK(b.Said("over (5 min)") == 1);
    b.Hear(340 * kS);  // 12 s of silence before it: a new start
    CHECK(b.Refused(340 * kS));

    Game c(1 * kS);
    for (t = 10; t <= 320; t += 2) c.Hear(t * kS);
    CHECK_FALSE(c.Refused(320 * kS));
    c.book.Ended(1, coop::host::flag_hash(kRuto), 320 * kS);
    c.Hear(321 * kS);  // ended, then started again
    CHECK(c.Refused(321 * kS));
}

TEST_CASE("scene hold: two holders: free once neither plays it") {
    Game b(1 * kS);
    b.Hear(10 * kS, 1);
    b.Hear(10 * kS, 3);
    b.book.Ended(1, coop::host::flag_hash(kRuto), 10 * kS);
    CHECK(b.Refused(14 * kS));
    CHECK_FALSE(b.Refused(16 * kS));
}

TEST_CASE("scene hold: the starter says it at once, every 2 s, and its end 1 s after its event") {
    Game a(1 * kS);
    Step s = a.Tick(10 * kS, {"SomeSign", kRuto});
    REQUIRE(s.say != nullptr);
    CHECK(s.say->name == kRuto);
    CHECK(s.first);
    a.event = true;
    CHECK(a.Tick(11 * kS).say == nullptr);
    s = a.Tick(12 * kS);
    CHECK(s.say != nullptr);
    CHECK_FALSE(s.first);
    a.event = false;  // a part changes inside the flow
    CHECK(a.Tick(12 * kS + kS / 2).over == nullptr);
    a.event = true;
    CHECK(a.Tick(13 * kS).over == nullptr);
    a.event = std::nullopt;  // not read for a moment
    CHECK(a.Tick(15 * kS).over == nullptr);
    a.event = true;
    a.Tick(16 * kS);
    a.event = false;
    s = a.Tick(17 * kS);
    REQUIRE(s.over != nullptr);
    CHECK(s.over->name == kRuto);
    CHECK(s.say == nullptr);
    s = a.Tick(20 * kS);
    CHECK(s.say == nullptr);
    CHECK(s.over == nullptr);
    CHECK_FALSE(a.Refused(20 * kS));  // its own scene never holds it

    a.event = true;  // left the scene in the middle: no more word, silence ends the others' holds
    a.Tick(30 * kS, {kRuto});
    a.scene = "ZorasFountain";
    s = a.Tick(33 * kS);
    CHECK(s.say == nullptr);
    CHECK(s.over == nullptr);
}

TEST_CASE("scene hold: what the game asked before the session counts only while it still runs") {
    for (const bool running : {false, true}) {
        Game a(1 * kS);
        a.book.Forget();
        a.event = running;
        CHECK((a.Tick(10 * kS, {kRuto}).say != nullptr) == running);
        a.book.Forget();
        CHECK(a.Tick(11 * kS, {kRuto, "SomeSign"}).say == nullptr);  // the sign is the event that runs
    }
}

TEST_CASE("scene hold: the way back asks once nobody plays it, where our Link was held, at most 5 times") {
    Game b(1 * kS);
    b.Hear(10 * kS);
    CHECK(b.Refused(10 * kS));
    CHECK(b.Tick(12 * kS).ask == nullptr);  // held
    b.link = {30.0f, 91.0f, -40.0f};
    CHECK(b.Tick(17 * kS).ask == nullptr);  // walked away: never pulled in
    b.link = {2.0f, 91.0f, -72.0f};
    b.can_start = false;  // a menu, a talk
    CHECK(b.Tick(17 * kS).ask == nullptr);
    b.can_start = true;
    int asks = 0;
    for (std::uint64_t t = 18 * kS; t < 60 * kS; t += kS / 10) {
        const Step s = b.Tick(t);
        if (s.ask != nullptr) {
            ++asks;
            CHECK(s.ask->name == kRuto);
            CHECK_FALSE(b.Refused(t + 1));  // our own ask passes
        }
    }
    CHECK(asks == CoopSceneHold::kAsksMax);

    // Walking out and in while another plays it again: a new count.
    b.Hear(70 * kS, 2);
    CHECK(b.Refused(70 * kS));
    CHECK(b.Tick(77 * kS).ask != nullptr);
    b.event = true;  // taken: ours now, no way back any more
    const Step s = b.Tick(77 * kS + 1, {kRuto});
    CHECK(s.say != nullptr);
    CHECK(s.ask == nullptr);
    b.event = false;
    b.done = true;
    CHECK(b.Tick(100 * kS).over != nullptr);
    CHECK(b.Tick(101 * kS).ask == nullptr);
}

TEST_CASE("scene hold: the way back waits for our game's own ask, and ends with the scene") {
    Game b(1 * kS);
    b.Hear(10 * kS);
    CHECK(b.Refused(10 * kS));
    CHECK(b.Refused(10 * kS + 16'000));  // the asker repeats a refused ask: said once
    CHECK(b.Refused(15 * kS + 900'000));
    CHECK(b.Said("asked again by itself, 16 ms after its last ask, 0 cm from there") == 1);
    CHECK(b.Tick(16 * kS + 500'000).ask == nullptr);  // it asked less than 1 s ago
    CHECK(b.Tick(17 * kS).ask != nullptr);

    for (const int end : {0, 1, 2}) {
        CAPTURE(end);
        Game c(1 * kS);
        c.Hear(10 * kS);
        CHECK(c.Refused(10 * kS));
        if (end == 0) c.done = true;       // the meeting was played
        if (end == 1) c.book.Loaded();     // our own save loads
        if (end == 2) {                    // out of the scene and back
            c.scene = "ZorasFountain";
            c.Tick(11 * kS);
            c.scene = kJabu;
        }
        CHECK(c.Tick(20 * kS).ask == nullptr);
        c.done = false;
        CHECK(c.Tick(21 * kS).ask == nullptr);
    }
}

TEST_CASE("scene hold: another player starts it between our way back's decision and its ask: refused, asked later") {
    Game b(1 * kS);
    b.Hear(10 * kS);
    CHECK(b.Refused(10 * kS));
    CHECK(b.Tick(16 * kS).ask != nullptr);
    b.Hear(16 * kS + 1, 3);
    CHECK(b.Refused(16 * kS + 2));
    CHECK(b.Tick(19 * kS).ask == nullptr);
    CHECK(b.Tick(23 * kS).ask != nullptr);
}

TEST_CASE("scene hold: both games started in the same moment: both play on, none asks again") {
    Game a(1 * kS), b(1 * kS);
    a.event = b.event = true;
    CHECK(a.Tick(10 * kS, {kRuto}).say != nullptr);
    CHECK(b.Tick(10 * kS, {kRuto}).say != nullptr);
    a.Hear(10 * kS + 50'000, 2);
    b.Hear(10 * kS + 50'000, 1);
    for (std::uint64_t t = 12 * kS; t <= 40 * kS; t += 2 * kS) {
        CHECK(a.Tick(t).say != nullptr);
        CHECK(b.Tick(t).say != nullptr);
        a.Hear(t, 2);
        b.Hear(t, 1);
    }
    a.event = b.event = false;
    a.done = b.done = true;
    CHECK(a.Tick(42 * kS).over != nullptr);
    CHECK(b.Tick(42 * kS).over != nullptr);
    CHECK(a.Tick(60 * kS).ask == nullptr);
    CHECK(b.Tick(60 * kS).ask == nullptr);
}
