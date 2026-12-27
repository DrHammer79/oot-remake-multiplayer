// SPDX-License-Identifier: GPL-3.0-or-later
// design-sync-all-0152 S4 (coop_own_hit.h): our own hit on another player's ordinary enemy shows its flinch at once, once.
// The copy's game is a small one here: a slot 0, its own AI's asks through the real gate, the walk every 33 ms.

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "coop_copy_gate.h"
#include "coop_objects_sync.h"
#include "coop_own_hit.h"

namespace proto = coop::protocol;
using CoopObjects::PlayWish;
using CoopObjects::Seen;
using CoopObjects::Sync;

namespace {

constexpr std::uint64_t kMs = 1000;
constexpr std::uint64_t kCopy = 0x200;
constexpr std::uint64_t kController = 0x2000;
constexpr std::uint64_t kFrameMs = 16;
constexpr std::uint64_t kHitMs = 10'000;

struct Fight {
    Sync sync;
    Seen seen;
    proto::ObjectId id{};
    std::uint8_t owner = 1;
    std::uint16_t epoch = 4;
    CoopCopyGate::Table gate;
    CoopOwnHit::Flinches flinches;
    // The copy's slot 0 and what was put there.
    std::string slot = "Walk";
    float frame = 0.0f;
    struct Start {
        std::string name;
        std::uint64_t ms = 0;
        bool own = false;
    };
    std::vector<Start> starts;
    float worst_place = 0.0f;
    // Its own AI: the flinch it asks for `ai_late` ms after each hit, over after `flinch_ms` (0: it asks nothing more).
    std::vector<std::uint64_t> hits;
    std::uint64_t ai_late = 0;
    std::uint64_t flinch_ms = 400;
    std::int32_t life = 9;
    // Its owner's game: from when to when it plays 'Damage'.
    struct Hurt {
        std::uint64_t from = 0, to = 0;
        std::string name = "Damage";
    };
    std::vector<Hurt> hurts;
    std::uint64_t now = 0, next_walk = 0, next_sample = 0;
    bool ours = false;
    bool by_verb = false;

    explicit Fight(const std::string& name = "Enemy_Stalchild") {
        seen.address = kCopy;
        seen.name = name;
        seen.hash = 0x11;
        seen.life = proto::ObjectLife{life, 9};
        seen.animation = proto::Animation{"Walk", 0.0f, 1.0f};
        Walk(0);
        id = *sync.IdOf(kCopy);
        sync.Receive(proto::ObjectOwner{id, owner, epoch, 0});
        now = next_walk = next_sample = kHitMs - 1000;
    }
    void Walk(std::uint64_t ms) {
        std::vector<proto::Message> send;
        std::vector<CoopObjects::LifeWrite> writes;
        sync.Tick("scene", 2, ms * kMs, {seen}, send, writes);
    }
    void Send(std::uint64_t ms) {
        proto::ObjectSample s;
        s.player_number = owner;
        s.epoch = epoch;
        s.id = id;
        s.state.time = {ms * kMs, 1};
        s.state.position = proto::Vec3{static_cast<float>(ms) * 0.001f, 0.0f, 0.0f};
        s.state.animation = proto::Animation{"Walk", static_cast<float>(ms % 1000) * 0.03f, 1.0f};
        for (const Hurt& h : hurts) {
            if (ms >= h.from && ms < h.to) {
                s.state.animation = proto::Animation{h.name, static_cast<float>(ms - h.from) * 0.03f, 1.0f};
            }
        }
        sync.Receive(s);
    }
    void Put(const std::string& name, bool own) {
        slot = name;
        frame = 0.0f;
        starts.push_back({name, now, own});
    }
    void Ask(const std::string& name) {
        if (!ours && gate.Refuse(kController, 0, false, name, [](std::string_view) { return false; })) {
            return;
        }
        Put(name, true);
    }
    void Run(std::uint64_t until) {
        for (; now < until; now += kFrameMs) {
            for (; next_sample + 20 <= now; next_sample += 66) {
                if (!ours) {
                    Send(next_sample);
                }
            }
            std::vector<PlayWish> plays;
            if (!ours) {
                sync.Plays(now * kMs, plays);
            }
            // The Mover's game frame start.
            for (const auto& r : gate.Take()) {
                flinches.Refused(r.address, r.name, now);
            }
            std::vector<CoopCopyGate::GateEntry> entries;
            std::string give;
            for (const PlayWish& p : plays) {
                if (p.slot == 0 && p.gate) {
                    const auto ask = flinches.Frame(p, by_verb, now);
                    entries.push_back({kController, kCopy, CoopCopyGate::Pass::none, false, ask.pass});
                    give = ask.give;
                }
            }
            flinches.EndFrame(now);
            gate.Update(entries);
            if (!give.empty()) {
                Put(give, true);
            }
            for (const PlayWish& p : plays) {
                if (p.slot != 0 || flinches.Keeps(p, slot, gate.PassedHit(kController), frame, now)) {
                    continue;
                }
                if (slot != p.name) {
                    Put(p.name, false);
                }
            }
            // The game: our hits, its AI, its animation.
            for (const std::uint64_t h : hits) {
                if (h >= now && h < now + kFrameMs) {
                    life -= 1;
                    seen.life = proto::ObjectLife{life, 9};
                    seen.own_hit = true;
                    seen.hit_ours = true;
                }
                if (h + ai_late >= now && h + ai_late < now + kFrameMs) {
                    Ask("Damage");
                }
                const std::uint64_t over = h + ai_late + flinch_ms;
                if (flinch_ms != 0 && over >= now && over < now + kFrameMs) {
                    Ask("Wait");
                }
            }
            frame += static_cast<float>(kFrameMs) * 0.03f;
            if (now >= next_walk) {
                next_walk = now + 33;
                seen.animation = proto::Animation{slot, frame, 1.0f};
                Walk(now);
                seen.own_hit = false;
                seen.hit_ours.reset();
            }
            std::vector<CoopObjects::PoseWrite> poses;
            sync.Poses(now * kMs, poses);
            for (const auto& p : poses) {
                if (now < kHitMs - 200) {
                    continue;  // (its first samples: no place that late is known yet)
                }
                const float want = static_cast<float>(now - Sync::ShownDelayUs(owner) / kMs) * 0.001f;
                worst_place = std::max(worst_place, std::fabs(p.position[0] - want));
            }
        }
    }
    std::vector<Start> Flinched() const {
        std::vector<Start> out;
        for (const Start& s : starts) {
            if (s.name == "Damage") {
                out.push_back(s);
            }
        }
        return out;
    }
};

}  // namespace

TEST_CASE("own hit: an ordinary enemy of another player's flinches at once at our hit, and only once") {
    for (const std::string name : {"Enemy_Stalchild", "Enemy_Octorok", "Enemy_Keese"}) {
        for (const std::uint64_t ai_late : {0, 60, 120}) {
            CAPTURE(name);
            CAPTURE(ai_late);
            Fight f(name);
            f.ai_late = ai_late;
            f.hits = {kHitMs};
            f.hurts = {{kHitMs + 150, kHitMs + 550}};
            f.Run(kHitMs + 3000);
            const auto flinched = f.Flinched();
            REQUIRE(flinched.size() == 1);
            CHECK(flinched[0].own);
            CHECK(flinched[0].ms <= kHitMs + ai_late + 50);
            CHECK(f.slot == "Walk");  // its owner's again
            CHECK(f.worst_place < 0.02f);
        }
    }
}

TEST_CASE("own hit: switched off, the flinch is its owner's, when it comes") {
    Fight f;
    f.sync.enemy_own_hit = false;
    f.hits = {kHitMs};
    f.hurts = {{kHitMs + 150, kHitMs + 550}};
    f.Run(kHitMs + 3000);
    const auto flinched = f.Flinched();
    REQUIRE(flinched.size() == 1);
    CHECK_FALSE(flinched[0].own);
    CHECK(flinched[0].ms >= kHitMs + 150);
}

TEST_CASE("own hit: its owner's game refuses our hit: the flinch ends and the owner's walk goes on") {
    Fight f;
    f.hits = {kHitMs};
    f.Run(kHitMs + 3000);
    REQUIRE(f.Flinched().size() == 1);
    REQUIRE(f.starts.size() == 2);
    CHECK(f.starts[1].name == "Walk");
    CHECK(f.starts[1].ms >= kHitMs + 380);
    CHECK(f.starts[1].ms <= kHitMs + 480);
    // Another player's hit long after it is that player's.
    f.hurts = {{kHitMs + 3500, kHitMs + 3900}};
    f.Run(kHitMs + 5000);
    CHECK(f.Flinched().size() == 2);
}

TEST_CASE("own hit: an AI that asks nothing more does not keep its flinch") {
    Fight f;
    f.flinch_ms = 0;
    f.hits = {kHitMs};
    f.Run(kHitMs + 3000);
    REQUIRE(f.starts.size() == 2);
    CHECK(f.starts[1].name == "Walk");
    CHECK(f.starts[1].ms <= kHitMs + 50 + CoopOwnHit::kLongestMs + kFrameMs);
}

TEST_CASE("own hit: each hit of a combo has its flinch, no answer is one more") {
    Fight f;
    f.flinch_ms = 250;
    f.hits = {kHitMs, kHitMs + 400};
    f.hurts = {{kHitMs + 150, kHitMs + 400}, {kHitMs + 550, kHitMs + 800}};
    f.Run(kHitMs + 3000);
    const auto flinched = f.Flinched();
    REQUIRE(flinched.size() == 2);
    CHECK(flinched[0].own);
    CHECK(flinched[1].own);
    CHECK(flinched[1].ms <= kHitMs + 450);
}

TEST_CASE("own hit: a longer combo under one unbroken flinch of its owner's: each hit still has its flinch") {
    // (its owner's 'Damage' is hit again before it is over: its samples show one reaction, begun at the first answer)
    Fight f;
    f.flinch_ms = 250;
    f.hits = {kHitMs, kHitMs + 400, kHitMs + 800, kHitMs + 1200};
    f.hurts = {{kHitMs + 150, kHitMs + 1600}};
    f.Run(kHitMs + 4000);
    const auto flinched = f.Flinched();
    REQUIRE(flinched.size() == 4);
    for (std::size_t i = 0; i < 4; ++i) {
        CHECK(flinched[i].own);
        CHECK(flinched[i].ms <= kHitMs + 400 * i + 50);
    }
    CHECK(f.slot == "Walk");
}

TEST_CASE("own hit: another player's hit is shown") {
    SUBCASE("its owner shows it already: none of ours") {
        Fight f;
        f.hurts = {{kHitMs - 120, kHitMs + 280}};
        f.hits = {kHitMs};
        f.Run(kHitMs + 3000);
        for (const auto& s : f.Flinched()) {
            CHECK_FALSE(s.own);
        }
        CHECK_FALSE(f.Flinched().empty());
    }
    SUBCASE("it landed before our DAMAGE can have left: ours gives way") {
        Fight f;
        f.hits = {kHitMs};
        f.hurts = {{kHitMs + 20, kHitMs + 700, "Damage_Back"}};
        f.Run(kHitMs + 3000);
        CHECK(f.Flinched().size() == 1);
        bool theirs = false;
        for (const auto& s : f.starts) {
            theirs = theirs || (s.name == "Damage_Back" && !s.own);
        }
        CHECK(theirs);
    }
    SUBCASE("it comes after the answer to ours") {
        Fight f;
        f.hits = {kHitMs};
        f.hurts = {{kHitMs + 130, kHitMs + 330}, {kHitMs + 530, kHitMs + 730}};
        f.Run(kHitMs + 3000);
        const auto flinched = f.Flinched();
        REQUIRE(flinched.size() == 2);
        CHECK(flinched[0].own);
        CHECK_FALSE(flinched[1].own);
    }
}

TEST_CASE("own hit: its owner's stun or death is shown over our flinch at once") {
    for (const std::string more : {"Down_Start", "Dead"}) {
        CAPTURE(more);
        REQUIRE_FALSE(CoopObjects::IsFlinch(more));
        Fight f;
        f.flinch_ms = 700;
        f.hits = {kHitMs};
        f.hurts = {{kHitMs + 150, kHitMs + 1500, more}};
        f.Run(kHitMs + 1200);
        REQUIRE(f.Flinched().size() == 1);
        CHECK(f.slot == more);
        CHECK(f.starts.back().ms <= kHitMs + 150 + 66 + 20 + kFrameMs + Sync::ShownDelayUs(1) / kMs);
    }
}

TEST_CASE("own hit: handed over in the middle, it is not played again") {
    SUBCASE("to a third player") {
        Fight f;
        f.hits = {kHitMs};
        f.Run(kHitMs + 100);
        REQUIRE(f.Flinched().size() == 1);
        f.owner = 3;
        f.epoch = 5;
        f.sync.Receive(proto::ObjectOwner{f.id, 3, 5, 0});
        f.hurts = {{kHitMs + 180, kHitMs + 580}};
        f.Run(kHitMs + 3000);
        CHECK(f.Flinched().size() == 1);
        CHECK(f.slot == "Walk");
    }
    SUBCASE("while its old owner's answer is shown: that answer runs on (S5), still as the one left out") {
        Fight f;
        f.hits = {kHitMs};
        f.hurts = {{kHitMs + 150, kHitMs + 1500}};
        f.Run(kHitMs + 600);
        const auto wish = [&f] {
            std::vector<PlayWish> plays;
            f.sync.Plays(f.now * kMs, plays);
            return plays.empty() ? PlayWish{} : plays[0];
        };
        const PlayWish was = wish();
        REQUIRE(was.name == "Damage");
        REQUIRE(was.owner_hurt != 0);
        f.sync.Receive(proto::ObjectOwner{f.id, 3, 5, 0});
        f.Walk(f.now);
        CHECK(wish().name == "Damage");
        CHECK(wish().owner_hurt == was.owner_hurt);
        CHECK(f.flinches.Keeps(wish(), "Damage", 0, 0.0f, f.now));
    }
    SUBCASE("to us") {
        Fight f;
        f.hits = {kHitMs};
        f.Run(kHitMs + 100);
        f.sync.Receive(proto::ObjectOwner{f.id, 2, 5, 0});
        f.gate.Lift(kCopy);
        f.flinches.Forget(kCopy);
        f.ours = true;
        f.Run(kHitMs + 3000);
        CHECK(f.Flinched().size() == 1);
        CHECK(f.slot == "Wait");  // its own AI went on from it
    }
}

TEST_CASE("own hit: none for a boss, at life 0, for another's hit here, or while its verbs show it") {
    const auto told = [](Fight& f) {
        f.Run(kHitMs + 60);
        std::vector<PlayWish> plays;
        f.sync.Plays((kHitMs + 60) * kMs, plays);
        REQUIRE_FALSE(plays.empty());
        return plays[0].own_hit != 0;
    };
    {
        Fight f;
        f.hits = {kHitMs};
        CHECK(told(f));
    }
    {
        Fight f("Enemy_DungeonBoss_Gohma");
        f.hits = {kHitMs};
        CHECK_FALSE(told(f));
    }
    {
        Fight f;
        f.life = 1;
        f.hits = {kHitMs};
        CHECK_FALSE(told(f));
    }
    {
        Fight f;  // no hit of ours
        CHECK_FALSE(told(f));
    }
    {
        Fight f;  // coop_hit_window.h shows its reaction: this one keeps out of it
        f.by_verb = true;
        f.hits = {kHitMs};
        f.hurts = {{kHitMs + 150, kHitMs + 550}};
        f.Run(kHitMs + 3000);
        for (const auto& s : f.Flinched()) {
            CHECK_FALSE(s.own);
        }
    }
}

TEST_CASE("own hit: solo, or an enemy of ours, nothing is told and nothing refused") {
    Sync sync;
    Seen seen;
    seen.address = kCopy;
    seen.name = "Enemy_Stalchild";
    seen.hash = 0x11;
    seen.life = proto::ObjectLife{5, 5};
    seen.own_hit = true;
    seen.hit_ours = true;
    std::vector<proto::Message> send;
    std::vector<CoopObjects::LifeWrite> writes;
    for (std::uint64_t ms = 0; ms < 500; ms += 33) {
        sync.Tick("scene", 1, ms * kMs, {seen}, send, writes);
        std::vector<PlayWish> plays;
        sync.Plays(ms * kMs, plays);
        CHECK(plays.empty());
    }
}

TEST_CASE("own hit: the gate lets one flinch through for each hit of ours, and nothing else") {
    CoopCopyGate::Table gate;
    const auto none = [](std::string_view) { return false; };
    const auto with = [&gate](std::uint64_t hit) {
        gate.Update({{kController, kCopy, CoopCopyGate::Pass::none, false, hit}});
    };
    with(0);
    CHECK(gate.Refuse(kController, 0, false, "Damage", none));
    with(7);
    CHECK(gate.Refuse(kController, 0, false, "Walk", none));
    CHECK(gate.Refuse(kController, 0, false, "Dead", none));
    CHECK(gate.PassedHit(kController) == 0);
    CHECK_FALSE(gate.Refuse(kController, 0, false, "Damage", none));
    CHECK(gate.PassedHit(kController) == 7);
    CHECK(gate.Refuse(kController, 0, false, "Damage", none));
    with(7);
    CHECK(gate.Refuse(kController, 0, false, "Damage", none));
    with(8);
    CHECK_FALSE(gate.Refuse(kController, 0, false, "Damage", none));
}
