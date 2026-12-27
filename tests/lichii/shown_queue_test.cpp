// Tests for what another player did once, shown with the move that made it (lichii/hook/coop_shown_queue.h,
// design-sync-all-0152 S6): the queue, and a swing's sound, its broken pot, its sign hit and a door through the parts
// that show them.
#include <doctest/doctest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "coop_door_seen.h"
#include "coop_frame_clock.h"
#include "coop_link_sound.h"
#include "coop_puppet.h"
#include "coop_show_delay.h"
#include "coop_shown_queue.h"
#include "coop_world.h"

namespace proto = coop::protocol;
using CoopObjects::Seen;
using CoopShownQueue::Due;
using CoopWorld::WorldSync;

namespace {

constexpr std::uint64_t kMs = 1000;
constexpr std::uint8_t kThem = 1, kUs = 2;
constexpr std::uint64_t kPot = 0x11, kSign = 0x70, kDoor = 0x508e2bd85d7a21eaull;
const std::string kScene = "KakarikoVillage_Child";
const proto::Vec3 kLink{1.0f, 2.0f, 4.0f};

// The phase on, one player drawn `delay_us` late; all as before at the end.
struct Timed {
    explicit Timed(std::uint64_t delay_us, bool on = true) {
        CoopShownQueue::SetOn(on);
        CoopShowDelay::Set(kThem, delay_us);
    }
    ~Timed() {
        CoopShownQueue::SetOn(false);
        CoopShownQueue::SetClock(0, 0);
        CoopShowDelay::Set(kThem, 0);
    }
};

Seen Thing(std::uint64_t address, std::uint64_t hash, std::int32_t life, std::string name) {
    Seen s;
    s.address = address;
    s.name = std::move(name);
    s.hash = hash;
    s.life = proto::ObjectLife{life, 1};
    s.position = {1.0f, 2.0f, 3.0f};
    return s;
}

proto::WorldBreak BreakAt(std::uint64_t time_us, std::uint64_t hash = kPot, std::uint8_t flags = 0) {
    proto::WorldBreak b;
    b.player_number = kThem;
    b.scene = kScene;
    b.hash = hash;
    b.flags = flags;
    b.time_us = time_us;
    return b;
}

WorldSync::Out Walk(WorldSync& w, std::uint64_t now, const std::vector<Seen>& seen,
                    std::optional<proto::Vec3> link = kLink) {
    WorldSync::Out out;
    w.Tick(kScene, kUs, now, seen, link, out);
    return out;
}

std::vector<CoopLinkSound::Sound> SoundsAt(std::uint64_t server_now_us) {
    CoopShownQueue::SetClock(server_now_us, CoopFrameClock::SteadyUs());
    std::vector<CoopPuppet::Remote> remotes(1);
    remotes[0].number = kThem;
    CoopPuppet::TakeSounds(remotes);
    return remotes[0].sounds;
}

struct Shown {  // when each was shown, 0: never
    std::uint64_t sound = 0, broke = 0, sign = 0, door = 0;
};

// A swing at `at`: its sound, a pot, a sign and a door, all with that stamp, heard `trip` later; 60 frames a second,
// the objects' step every second one.
Shown Run(std::uint64_t at, std::uint64_t trip) {
    WorldSync world;
    CoopDoorSeen::DoorSeen doors;
    Shown shown;
    bool heard = false;
    std::vector<Seen> seen{Thing(0x100, kPot, 1, "Obj_Pot_A_01"), Thing(0x200, kSign, 100, "Obj_GuidePost_A_02")};
    CoopDoorSeen::Door door;
    door.address = 0x300;
    door.placement = kDoor;
    door.name = "Obj_Kokiri_Door_A_03";
    door.command = "Wait";
    for (int frame = 0; frame < 240; ++frame) {
        const std::uint64_t now = 1'000'000 + static_cast<std::uint64_t>(frame) * 1'000'000 / 60;
        CoopShownQueue::SetClock(now, CoopFrameClock::SteadyUs());
        if (!heard && now >= at + trip) {
            heard = true;
            CoopPuppet::QueueSoundAt(kThem, CoopLinkSound::Sound{"Sword_Swing", CoopFrameClock::SteadyUs() / kMs}, at);
            world.Receive(BreakAt(at));
            proto::WorldHit hit;
            hit.player_number = kThem;
            hit.scene = kScene;
            hit.hash = kSign;
            hit.time_us = at;
            world.Receive(hit);
            proto::DoorPlay play;
            play.player_number = kThem;
            play.placement = kDoor;
            play.command = CoopDoorSeen::CommandHash("Push_R_ByPlayer");
            play.time_us = at;
            doors.Receive(play, now);
        }
        if (!SoundsAt(now).empty() && shown.sound == 0) shown.sound = now;
        if (frame % 2 != 0) continue;
        const auto out = Walk(world, now, seen);
        if (!out.lives.empty() && shown.broke == 0) shown.broke = now;
        if (!out.hits.empty() && shown.sign == 0) shown.sign = now;
        CoopDoorSeen::DoorSeen::Out said;
        doors.Tick(now, {door}, std::nullopt, {}, "", said);
        if (!doors.Plays().empty() && shown.door == 0) shown.door = now;
    }
    return shown;
}

std::int64_t Apart(std::uint64_t a, std::uint64_t b) {
    return static_cast<std::int64_t>(a) - static_cast<std::int64_t>(b);
}

} // namespace

TEST_CASE("events with the move: a swing's sound, pot, sign and door come as the swing is drawn, at any trip") {
    for (const std::uint64_t trip : {20 * kMs, 80 * kMs, 200 * kMs}) {
        CAPTURE(trip);
        const std::uint64_t at = 3'000'000, delay = trip + 60 * kMs;
        Timed on(delay);
        const Shown s = Run(at, trip);
        const std::uint64_t drawn = at + delay;  // the first moment the body is drawn at the swing
        REQUIRE(s.sound != 0);
        REQUIRE(s.broke != 0);
        REQUIRE(s.sign != 0);
        REQUIRE(s.door != 0);
        CHECK(Apart(s.sound, drawn) >= 0);
        CHECK(Apart(s.sound, drawn) <= 17 * 1000);
        for (const std::uint64_t t : {s.broke, s.sign, s.door}) {
            CHECK(Apart(t, drawn) >= -17 * 1000);
            CHECK(Apart(t, drawn) <= 17 * 1000);
        }
    }
}

TEST_CASE("events with the move: switched off, all play on arrival, before the swing is drawn") {
    Timed off(140 * kMs, false);
    const Shown s = Run(3'000'000, 80 * kMs);
    for (const std::uint64_t t : {s.sound, s.broke, s.sign, s.door}) {
        CHECK(Apart(t, 3'080'000) >= 0);
        CHECK(Apart(t, 3'080'000) <= 34 * 1000);
    }
}

TEST_CASE("shown queue: due at the player's shown time, at once with no time, clock or player, and 0.6 s at most") {
    Timed on(100 * kMs);
    CHECK_FALSE(Due(kThem, 5'000'000, 5'020'000, 5'099'999));
    CHECK(Due(kThem, 5'000'000, 5'020'000, 5'100'000));
    CHECK(Due(kThem, 5'000'000, 5'020'000, 5'085'000, CoopShownQueue::kWalkLeadUs));
    CHECK(Due(kThem, 0, 5'020'000, 5'020'000));
    CHECK(Due(kThem, 5'000'000, 5'020'000, 0));
    CHECK(Due(0, 5'000'000, 5'020'000, 5'020'000));
    CHECK_FALSE(Due(kThem, 9'000'000, 5'020'000, 5'619'999));  // a time ahead of ours
    CHECK(Due(kThem, 9'000'000, 5'020'000, 5'620'000));
    CHECK(Due(kThem, 5'000'000, 5'020'000, 4'000'000));  // our clock was set back
    CoopShownQueue::SetOn(false);
    CHECK(Due(kThem, 5'000'000, 5'020'000, 5'020'000));
}

TEST_CASE("shown queue: in the order it happened, an untimed one takes what waits before it along, none is dropped") {
    Timed on(100 * kMs);
    CoopShownQueue::Queue<int> q;
    q.Push(kThem, 5'040'000, 5'050'000, 2);
    q.Push(kThem, 5'000'000, 5'060'000, 1);  // happened first, came second
    q.Push(3, 5'000'000, 5'060'000, 9);      // another player, the floor's 60 ms
    CHECK(q.Take(5'059'000).empty());
    CHECK(q.Take(5'060'000) == std::vector<int>{9});
    CHECK(q.Take(5'100'000) == std::vector<int>{1});
    q.Push(kThem, 0, 5'110'000, 3);
    CHECK(q.Take(5'110'000) == std::vector<int>{2, 3});
    for (int i = 0; i < 66; ++i) q.Push(kThem, 6'000'000 + static_cast<std::uint64_t>(i), 6'000'000, i);
    CHECK(q.Take(6'000'000) == std::vector<int>{0, 1});  // past 64 waiting: the oldest play
    CHECK(q.Waiting() == 64);
    q.Forget(kThem);
    CHECK(q.Waiting() == 0);
}

TEST_CASE("events with the move: an effect's end stays behind its start, and a sound's age counts from when it is shown") {
    Timed on(100 * kMs);
    CoopShownQueue::SetClock(5'000'000, CoopFrameClock::SteadyUs());
    const std::uint64_t came_ms = CoopFrameClock::SteadyUs() / kMs - 300;  // heard 0.3 s ago
    CoopPuppet::QueueSoundAt(kThem, CoopLinkSound::Sound{"NayruLove", came_ms, true, false, 0}, 5'000'000);
    CoopPuppet::QueueSoundAt(kThem, CoopLinkSound::Sound{"NayruLove", came_ms, true, true, 0}, 5'030'000);
    CHECK(SoundsAt(5'050'000).empty());
    const auto held = [] { return CoopLinkSound::Casting(kThem, CoopFrameClock::SteadyUs() / kMs).size(); };
    CHECK(held() == 0);  // not on their body before the cast is seen
    const auto start = SoundsAt(5'100'000);
    REQUIRE(start.size() == 1);
    CHECK_FALSE(start[0].end);
    CHECK(start[0].at_ms >= came_ms + 300);
    CHECK(held() == 1);
    const auto end = SoundsAt(5'130'000);
    REQUIRE(end.size() == 1);
    CHECK(end[0].end);
    CHECK(held() == 0);
    CoopLinkSound::ForgetPlayer(kThem);
}

TEST_CASE("a break that waits: known at once, one drop, and our own hit or the owner's life 0 never makes a second") {
    Timed on(140 * kMs);
    const auto pot = [](std::int32_t life) { return std::vector<Seen>{Thing(0x100, kPot, life, "Obj_Pot_A_01")}; };
    WorldSync w;
    Walk(w, 1'000'000, pot(1));
    w.Receive(BreakAt(3'000'000));
    auto out = Walk(w, 3'060'000, pot(1));
    CHECK(out.lives.empty());
    CHECK(w.Broken(kPot));               // our book on arrival
    CHECK(w.BreakWritten(0x100));        // the drop's verdict: their break, nothing rolls here
    CHECK(w.BreakShownLater(0x100));     // not deleted meanwhile
    CHECK(w.HoldsBreak(0x100, kThem, 3'070'000));  // the owner's life 0 waits too
    SUBCASE("shown at its time") {
        out = Walk(w, 3'140'000, pot(1));
        CHECK(out.lives.size() == 1);
        CHECK_FALSE(w.HoldsBreak(0x100, kThem, 3'140'000));
        CHECK_FALSE(w.BreakShownLater(0x100));
        CHECK(Walk(w, 3'170'000, pot(0)).send.empty());
    }
    SUBCASE("our own Link breaks it first") {
        out = Walk(w, 3'090'000, pot(0));
        CHECK(out.send.empty());  // no second break told
        CHECK(w.BreakWritten(0x100));
        CHECK_FALSE(w.BreakShownLater(0x100));
    }
    SUBCASE("taken back while it waits") {
        w.Receive(BreakAt(3'070'000, kPot, proto::world_break::restored));
        CHECK(Walk(w, 3'100'000, pot(1)).lives.empty());
        CHECK_FALSE(w.BreakShownLater(0x100));
        CHECK(Walk(w, 3'400'000, pot(1)).lives.empty());
    }
}

TEST_CASE("a break that waits: the owner's life 0 that passes its break is held as long, then written") {
    Timed on(140 * kMs);
    WorldSync w;
    const std::vector<Seen> pot{Thing(0x100, kPot, 1, "Obj_Pot_A_01")};
    Walk(w, 1'000'000, pot);
    CHECK(w.HoldsBreak(0x100, kThem, 3'000'000));
    CHECK(w.HoldsBreak(0x100, kThem, 3'100'000));
    CHECK_FALSE(w.HoldsBreak(0x100, kThem, 3'140'000));  // no break came: as before
    CHECK_FALSE(w.HoldsBreak(0x100, kUs, 3'000'000));    // ours
    CHECK_FALSE(w.HoldsBreak(0x999, kThem, 3'000'000));  // no world object
    CoopShownQueue::SetOn(false);
    CHECK_FALSE(w.HoldsBreak(0x100, kThem, 3'000'000));
}

TEST_CASE("a break that decides the game never waits: a small key's, nor a kept one with no time") {
    Timed on(140 * kMs);
    WorldSync w;
    const char* const key = "Obj_Dungeon_SmallKey_GerudoFortress_A_01";
    REQUIRE(CoopWorld::IsLyingKey(key));
    const std::vector<Seen> seen{Thing(0x100, 0x21, 1, key), Thing(0x200, 0x22, 1, "Obj_Pot_A_01")};
    Walk(w, 1'000'000, seen);
    w.Receive(BreakAt(3'000'000, 0x21));
    w.Receive(BreakAt(0, 0x22));
    CHECK(Walk(w, 3'020'000, seen).lives.size() == 1);
    CHECK(w.Removes() == std::vector<std::uint64_t>{0x100});
}
