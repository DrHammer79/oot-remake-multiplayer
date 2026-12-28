// Each other player's delay (coop_show_delay.h, report 37) reaches the enemy
// copies it owns and the holds that wait for its answer to our hit.

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop/presence/presence.hpp"
#include "coop_objects_sync.h"
#include "coop_puppet.h"
#include "coop_show_delay.h"
#include "coop_spawn.h"
#include "coop_world.h"

using CoopObjects::Sync;

TEST_CASE("show delay (hook): a player's delay is the floor until set, and reaches its copies and holds") {
    CHECK(CoopShowDelay::Us(0) == CoopShowDelay::kFloorUs);
    CHECK(CoopShowDelay::Us(200) == CoopShowDelay::kFloorUs);  // no such player
    CoopShowDelay::Set(5, 40'000);                              // under the floor: the floor
    CHECK(CoopShowDelay::Us(5) == CoopShowDelay::kFloorUs);
    CHECK(Sync::BehindUs(5) == Sync::kBehindUs);
    CHECK(Sync::AnswerHoldUs(Sync::kHitNoWakeUs, 5) == Sync::kHitNoWakeUs);  // a LAN: as before

    CoopShowDelay::Set(5, 300'000);
    CHECK(CoopShowDelay::Us(5) == 300'000);
    CHECK(Sync::BehindUs(5) == 300'000);
    // 200 ms later each way than on a LAN.
    CHECK(Sync::AnswerHoldUs(Sync::kHitNoWakeUs, 5) == Sync::kHitNoWakeUs + 400'000);
    CHECK(Sync::AnswerHoldUs(Sync::kHitHoldUs, 5) == Sync::kHitHoldUs + 400'000);
    CoopShowDelay::Set(5, 0);
    CHECK(Sync::BehindUs(5) == Sync::kBehindUs);
}

// interactions-smooth P6: the floor is 60 ms (each copy sooner on a LAN); the setting brings back the old 100 ms.
// Enemy copies keep their own floor (Sync::kBehindUs 100 ms) and the LAN hit holds.
TEST_CASE("show delay (hook): the floor is 60 ms, the setting brings the old 100 ms back") {
    CHECK(CoopShowDelay::kFloorUs == 60'000);
    CHECK(CoopShowDelay::FloorUs() == 60'000);
    CoopShowDelay::Set(5, 70'000);  // a LAN's aim (age ~10 ms + the 60 ms margin): shown at it, not at 100
    CHECK(CoopShowDelay::Us(5) == 70'000);
    CHECK(Sync::BehindUs(5) == Sync::kBehindUs);
    CHECK(Sync::AnswerHoldUs(Sync::kHitNoWakeUs, 5) == Sync::kHitNoWakeUs);
    CoopShowDelay::SetFloor(coop::presence::floor_from_ms("100"));  // the stutter fallback
    CHECK(CoopShowDelay::Us(5) == 100'000);
    CHECK(CoopShowDelay::Us(0) == 100'000);
    CoopShowDelay::SetFloor(CoopShowDelay::kFloorUs);
    CoopShowDelay::Set(5, 0);
    CHECK(CoopShowDelay::Us(5) == 60'000);
}

TEST_CASE("build-sync-enemies-0144 P3: an owner's copies drawn past their newest sample too often are shown later") {
    CoopCopyDelay::Instance().Reset();
    CoopCopyDelay::Table::SetOn(true);
    REQUIRE(Sync::BehindUs(5) == Sync::kBehindUs);
    std::uint64_t at = 1'000'000;
    for (int i = 0; i < 130; ++i, at += 16'000) {
        CoopCopyDelay::Instance().Show(5, i % 3 == 0, at);
    }
    CHECK(Sync::BehindUs(5) == Sync::kBehindUs + CoopCopyDelay::kRaiseUs);
    CHECK(Sync::BehindUs(6) == Sync::kBehindUs);
    // The hit hold waits for the owner's answer that much later too (both ways).
    CHECK(Sync::AnswerHoldUs(Sync::kHitNoWakeUs, 5) == Sync::kHitNoWakeUs + 2 * CoopCopyDelay::kRaiseUs);
    CoopCopyDelay::Instance().Reset();
    CoopCopyDelay::Table::SetOn(false);
    CHECK(Sync::BehindUs(5) == Sync::kBehindUs);
}

namespace {

namespace proto = coop::protocol;
constexpr std::uint64_t kMs = 1000;
constexpr float kRun = 7.0f;  // m/s, along x: where a thing is drawn says what time it is drawn for

struct OneDelay {  // on (or off) for one case, everything put back after it
    explicit OneDelay(bool on) {
        Clear();
        CoopShowDelay::SetOne(on);
        CoopCopyDelay::Table::SetOn(true);
        CoopCopyDelay::Table::SetMeasuredOn(true);
    }
    ~OneDelay() {
        CoopShowDelay::SetOne(false);
        CoopCopyDelay::Table::SetOn(false);
        CoopCopyDelay::Table::SetMeasuredOn(false);
        Clear();
    }
    static void Clear() {
        CoopCopyDelay::Instance().Reset();
        for (std::uint8_t n = 1; n <= proto::kMaxPlayers; ++n) {
            CoopShowDelay::Set(n, 0);
            CoopShowDelay::Steps()[n].at_us.store(0);
        }
    }
};

coop::presence::Presence Watching(bool one) {
    coop::presence::Settings settings;
    settings.show_delay_us = CoopShowDelay::kFloorUs;
    settings.one_delay = one;
    coop::presence::Presence p(settings);
    proto::Welcome w;
    w.player_number = 2;
    p.on_welcome(w);
    proto::PlayerJoined join;
    join.player_number = 1;
    join.nickname = "One";
    REQUIRE(p.on_joined(join));
    return p;
}

// Player 1 runs along x at kRun for 10 s with a bomb in its hands, an arrow in the air, a box pushed along and an enemy
// of its beside it, all at the same place at the same time; each at its own send step, over a line whose trip goes from
// 5 to 60 ms and back. Drawn at 60 fps.
struct Drawn {
    float apart = 0.0f;         // the furthest a thing was drawn from the body, m
    bool back = false;          // something was drawn for an earlier moment than the frame before
    std::uint64_t low = ~0ull;  // the delay
    std::uint64_t high = 0;
    int frames = 0;
    std::array<int, 4> seen{};  // frames each thing was drawn in: bomb, arrow, box, enemy
};

Drawn RunTogether(bool one) {
    OneDelay guard(one);
    const std::string scene = "Spot_GraveYard";
    constexpr std::uint64_t kBegin = 10'000 * kMs;
    const auto x_at = [](std::uint64_t t) { return kRun * static_cast<float>(t - kBegin) / 1e6f; };
    auto presence = Watching(one);
    CoopSpawn::Sync shots;
    CoopWorld::WorldSync world;
    Sync enemies;
    std::vector<proto::Message> send;
    std::vector<CoopObjects::LifeWrite> writes;
    std::vector<CoopSpawn::Copy> copies;
    const std::map<std::uint64_t, std::uint64_t> live;
    const auto enemy = [](float x) {
        CoopObjects::Seen s;
        s.address = 0x200;
        s.name = "Enemy_Stalchild";
        s.hash = 0x11;
        s.life = proto::ObjectLife{2, 2};
        s.position = {x, 0.0f, 0.0f};
        return s;
    };
    const auto box = [](float x) {
        CoopObjects::Seen s;
        s.address = 0x100;
        s.name = "Obj_ForestTemple_MovableBox_A_01";
        s.hash = 0x50;
        s.position = {x, 0.0f, 0.0f};
        return s;
    };
    const proto::Vec3 far_link{-500.0f, 0.0f, 0.0f};
    CoopWorld::WorldSync::Out out;
    world.Tick(scene, 2, kBegin - 1000 * kMs, {box(0.0f)}, far_link, out);
    enemies.Tick(scene, 2, kBegin - 1000 * kMs, {enemy(0.0f)}, send, writes);
    const proto::ObjectId id = *enemies.IdOf(0x200);
    enemies.Receive(proto::ObjectOwner{id, 1, 0, 0});
    shots.Tick(scene, 2, kBegin - 1000 * kMs, {}, live, send, copies);

    std::multimap<std::uint64_t, std::function<void(std::uint64_t)>> line;
    const auto trip = [&](std::uint64_t t) {  // 5 ms, to 60 ms from 3 s to 5 s, back from 6 s to 8 s
        const double s = static_cast<double>(t - kBegin) / 1e6;
        const double k = std::clamp(std::min((s - 3.0) / 2.0, (8.0 - s) / 2.0), 0.0, 1.0);
        return static_cast<std::uint64_t>(5'000.0 + 55'000.0 * k);
    };
    const auto state = [&](std::uint64_t t, float y) {
        proto::ObjectState s;
        s.time = {t, 0};
        s.position = proto::Vec3{x_at(t), y, 0.0f};
        s.velocity = proto::Vec3{kRun, 0.0f, 0.0f};
        return s;
    };
    std::uint32_t sequence = 0;
    const auto shot = [&](std::uint32_t n, const char* actor, bool held, std::uint64_t t) {
        const proto::ObjectId made{proto::ObjectKind::made, 1, n};
        auto s = state(t, 1.0f);
        if (held) s.state = proto::object_state::held;
        if (t == kBegin) {
            proto::ObjectSpawn m;
            m.player_number = 1;
            m.id = made;
            m.actor = actor;
            m.state = s;
            line.emplace(t + trip(t), [&shots, m](std::uint64_t) { shots.Receive(m); });
        } else {
            proto::ObjectSample m;
            m.player_number = 1;
            m.id = made;
            m.state = s;
            line.emplace(t + trip(t), [&shots, m](std::uint64_t) { shots.Receive(m); });
        }
    };
    constexpr std::uint64_t kFrame = 16'667;
    for (std::uint64_t t = kBegin, i = 0; t < kBegin + 10'000 * kMs; t += kFrame, ++i) {
        proto::PlayerSample body;
        body.player_number = 1;
        body.time = {t, ++sequence};
        body.position = proto::Vec3{x_at(t), 0.0f, 0.0f};
        body.velocity = proto::Vec3{kRun, 0.0f, 0.0f};
        line.emplace(t + trip(t), [&presence, body](std::uint64_t now) {
            presence.on_sample(body);
            presence.seen(1, body.time.server_time_us, now);
        });
        if (i % 2 == 0) {
            shot(7, "Item_Bomb", true, t);
            shot(8, "NormalArrow", false, t);
        }
        if (i % 4 == 0) {
            proto::WorldMove move;
            move.player_number = 1;
            move.scene = scene;
            move.hash = 0x50;
            move.time_us = t;
            move.position = {x_at(t), 0.0f, 0.0f};
            line.emplace(t + trip(t), [&world, move](std::uint64_t) { world.Receive(move); });
            proto::ObjectSample s;
            s.player_number = 1;
            s.id = id;
            s.state = state(t, 0.0f);
            line.emplace(t + trip(t), [&enemies, s](std::uint64_t) { enemies.Receive(s); });
        }
    }

    Drawn drawn;
    std::array<float, 5> last{};
    last.fill(-1e9f);
    float box_x = 0.0f;
    float enemy_x = 0.0f;
    for (std::uint64_t now = kBegin; now < kBegin + 9'900 * kMs; now += kFrame) {
        while (!line.empty() && line.begin()->first <= now) {
            line.begin()->second(now);
            line.erase(line.begin());
        }
        const auto remotes = CoopPuppet::CollectFrom(presence, now);
        out = {};
        world.Tick(scene, 2, now, {box(box_x)}, far_link, out);
        send.clear();
        writes.clear();
        enemies.Tick(scene, 2, now, {enemy(enemy_x)}, send, writes);
        copies.clear();
        shots.Tick(scene, 2, now, {}, live, send, copies);
        std::array<std::optional<float>, 5> x{};
        if (!remotes.empty()) x[0] = remotes[0].position[0];
        for (const auto& c : copies) {
            if (c.act == CoopSpawn::Act::show) x[c.actor == "Item_Bomb" ? 1 : 2] = c.position[0];
        }
        std::vector<CoopObjects::PoseWrite> poses;
        world.Poses(now, poses);
        if (!poses.empty()) x[3] = box_x = poses[0].position[0];
        poses.clear();
        enemies.Poses(now, poses);
        if (!poses.empty()) x[4] = enemy_x = poses[0].position[0];
        if (now < kBegin + 1'000 * kMs) continue;  // (the streams just began)
        REQUIRE(x[0]);
        ++drawn.frames;
        for (std::size_t k = 0; k < x.size(); ++k) {
            if (!x[k]) continue;
            if (k > 0) {
                ++drawn.seen[k - 1];
                drawn.apart = std::max(drawn.apart, std::fabs(*x[k] - *x[0]));
            }
            drawn.back = drawn.back || *x[k] < last[k];
            last[k] = *x[k];
        }
        drawn.low = std::min(drawn.low, CoopShowDelay::Us(1));
        drawn.high = std::max(drawn.high, CoopShowDelay::Us(1));
    }
    return drawn;
}

} // namespace

TEST_CASE("one delay (sync-all S1): a player's body, bomb, arrow, box and enemy are drawn for one moment each frame") {
    const Drawn on = RunTogether(true);
    for (const int n : on.seen) CHECK(n == on.frames);
    CHECK(on.apart < 0.02f);  // 3 ms of the run
    CHECK_FALSE(on.back);
    CHECK(on.high >= on.low + 30 * kMs);  // (the delay did change)

    const Drawn off = RunTogether(false);  // LICHII_COOP_ONE_DELAY=0: as before, each with its own floor
    for (const int n : off.seen) CHECK(n == off.frames);
    CHECK(off.apart > 0.1f);
}

TEST_CASE("one delay (sync-all S1): what a player's enemies and moved things need counts only while they are there") {
    OneDelay guard(true);
    auto p = Watching(true);
    std::uint64_t now = 10'000 * kMs;
    std::uint32_t sequence = 0;
    const auto frames = [&](int n, bool enemy, bool moves) {
        for (int i = 0; i < n; ++i, now += 16 * kMs) {
            proto::PlayerSample s;
            s.player_number = 1;
            s.time = {now - 5 * kMs, ++sequence};
            s.position = proto::Vec3{0.0f, 0.0f, 0.0f};
            p.on_sample(s);
            p.seen(1, s.time.server_time_us, now);
            if (enemy && i % 4 == 0) {
                CoopCopyDelay::Instance().Sample(1, now - 45 * kMs, now, now - 109 * kMs);
                CoopCopyDelay::Table::Drawn(1, now);
            }
            if (moves && i % 4 == 0) CoopShowDelay::Stream(1, 66 * kMs, now);
            CoopPuppet::CollectFrom(p, now);
        }
    };
    frames(60, false, false);
    CHECK(Sync::ShownDelayUs(1) == 65 * kMs);  // its own samples' age + 60
    frames(120, true, false);
    CHECK(Sync::ShownDelayUs(1) == 129 * kMs);  // the enemies' way 45 + step 64 + 20
    CHECK(CoopShowDelay::Us(1) == 129 * kMs);   // and its body with them
    frames(120, false, false);                  // no copy drawn for under 2 s: kept
    CHECK(CoopShowDelay::Us(1) == 129 * kMs);
    frames(60 * 20, false, false);  // gone: back, 5 ms a second
    CHECK(CoopShowDelay::Us(1) == 65 * kMs);
    frames(60, false, true);  // a box pushed: the age 5 + its step 66 + a frame
    CHECK(CoopShowDelay::Us(1) == 91 * kMs);
    // They leave: the floor, also for what they left behind.
    proto::PlayerLeft left;
    left.player_number = 1;
    CHECK(p.on_left(left));
    CoopPuppet::CollectFrom(p, now);
    CHECK(CoopShowDelay::Us(1) == CoopShowDelay::kFloorUs);
    CHECK(Sync::ShownDelayUs(1) == CoopShowDelay::kFloorUs);
}

TEST_CASE("one delay (sync-all S1): the moves of a thing a player pushes give their send step, a rest gives none") {
    OneDelay guard(true);
    CoopWorld::WorldSync world;
    const auto move = [&world](std::uint64_t t, float x) {
        proto::WorldMove m;
        m.player_number = 1;
        m.scene = "Spot_GraveYard";
        m.hash = 0x50;
        m.time_us = t;
        m.position = {x, 0.0f, 0.0f};
        world.Receive(m);
        CoopWorld::WorldSync::Out out;
        world.Tick("Spot_GraveYard", 2, t + 5 * kMs, {}, proto::Vec3{-500.0f, 0.0f, 0.0f}, out);
        return CoopShowDelay::StepUs(1, t + 5 * kMs);
    };
    move(9'000 * kMs, 0.0f);
    CHECK(move(9'300 * kMs, 1.0f) == 0);  // it lay still between the two
    CHECK(move(9'366 * kMs, 1.5f) == 66 * kMs);
    CHECK(move(9'416 * kMs, 2.0f) == 66 * kMs);  // the widest of the last 2 s
    CHECK(CoopShowDelay::StepUs(1, 11'500 * kMs) == 0);
}

TEST_CASE("one delay (sync-all S1): off, nothing is asked of the player's delay and the enemies keep their own") {
    OneDelay guard(false);
    CoopCopyDelay::Table::Drawn(1, 1'000 * kMs);
    CoopShowDelay::Stream(1, 66 * kMs, 1'000 * kMs);
    const auto need = CoopCopyDelay::Instance().Need(1, 1'000 * kMs);
    CHECK(need.want_us == 0);
    CHECK(need.extra_us == 0);
    CHECK(need.step_us == 0);
    CoopShowDelay::Set(1, 70 * kMs);
    CHECK(Sync::ShownDelayUs(1) == Sync::kBehindUs);
    CHECK(CoopShowDelay::BehindUs(1, 100 * kMs) == 100 * kMs);
}
