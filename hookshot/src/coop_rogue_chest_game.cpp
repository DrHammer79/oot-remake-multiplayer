// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_rogue_chest_game.h"

#include <algorithm>
#include <chrono>
#include <mutex>

#include "common/logging.h"
#include "coop_caller_orders.h"
#include "coop_dbno_game.h"
#include "coop_enemy_forms_game.h"
#include "coop_fairy.h"
#include "coop_hook.h"
#include "coop_i18n.h"
#include "coop_local_net.h"
#include "coop_mod_data.h"
#include "coop_objects_sync.h"   // ChestOpening
#include "coop_puppet.h"
#include "coop_rogue_arena.h"
#include "coop_rogue_chest_lid.h"
#include "coop_rogue_director.h"
#include "coop_rogue_elite.h"
#include "coop_rogue_level.h"
#include "coop_rogue_prop_game.h"
#include "coop_rogue_run.h"
#include "coop_rogue_waves.h"
#include "coop_runtime.h"
#include "coop_svc.h"

namespace CoopRogueChestGame {
namespace {

namespace ch = CoopRogueChest;
namespace rp = CoopRogueProp;
namespace pg = CoopRoguePropGame;
using CoopRogueFeatures::Bytes;
using CoopRogueFeatures::Now;
using RS = CoopRogue::RunState;

struct Side {
    std::mutex mutex;
    ch::Chests chests;
    std::uint64_t key = 0;        // the prop asked for last (0: none)
    bool refused = false;         // ... Make said no
    bool said_no_chests = false;  // this arena makes none: said once a run
    bool used = false;            // a run's chests ran here: something to forget
};
Side& The() {
    static Side s;
    return s;
}
ch::LidPlayer& TheLid() {
    static ch::LidPlayer lid;
    return lid;
}

void Log(const std::string& line) { LOG_INFO(Core, "coop: rogue: chest: {}", line); }

std::uint64_t WallMs() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

std::string At(const rp::Point& p) {
    return std::to_string(p[0]) + " " + std::to_string(p[1]) + " " + std::to_string(p[2]);
}

// The lid's caller on the game's thread, from the first chest on.
void UseCaller() {
    static const bool registered = [] {
        CoopSvc::AddCaller(CoopCallerOrders::kRogueChestLid, [](CoopPuppet::Guest& guest, bool after_call,
                                                               std::uint64_t result, std::uint64_t /*now_ms*/) {
            ch::LidPlayer::Facts facts;
            facts.is = [&guest](std::uint64_t a, const std::string& name) {
                return CoopFairy::ActorPresent(guest, a) && CoopFairy::ActorNamed(guest, a, name);
            };
            facts.pose = [&guest](std::uint64_t a) { return CoopPuppet::Director::PlayingCommand(guest, a); };
            return TheLid().Next(guest, after_call, result, WallMs(), CoopRuntime::MainBase(), facts);
        });
        return true;
    }();
    (void)registered;
}

std::optional<CoopRogue::MeInfo> MeOf(std::uint8_t player) {
    const auto b = CoopModData::Get(player, CoopModData::kCoopModId, "trial_me");
    return b ? CoopRogue::UnpackMe(*b) : std::nullopt;
}

// The name a line gives player 'number', seat 'seat' of his PC (his trial_seats names it).
std::string NameOf(std::uint8_t number, std::uint8_t seat) {
    std::uint8_t who = number;
    if (seat != 0) {
        const auto b = CoopModData::Get(number, CoopModData::kCoopModId, "trial_seats");
        const auto seats = b ? CoopRogue::UnpackSeats(*b) : std::nullopt;
        if (seats && seat <= seats->size()) who = (*seats)[seat - 1];
    }
    std::string pc = "P" + std::to_string(number);
    for (const auto& [n, name] : CoopModData::Players()) {
        if (n == who) return name;
        if (n == number) pc = name;
    }
    return pc;
}

std::string Words(const ch::Got& got) {
    std::string out;
    for (const auto& [id, level] : got) {
        const CoopRogueLevel::Row* row = id != 0 ? CoopRogueLevel::Find(id) : nullptr;
        if (row == nullptr) continue;
        out += (out.empty() ? "" : ", ") + CoopI18n::Tr(row->name) +
               (row->filler ? std::string() : " " + std::to_string(level));
    }
    return out;
}

void Say(const ch::Line& l) {
    using What = ch::Line::What;
    std::string text;
    switch (l.what) {
    case What::left:
        text = l.size == ch::Size::big ? "A champion left a big chest." : "An elite left a chest.";
        break;
    case What::opened: {
        const std::string got = Words(l.got);
        text = NameOf(l.player, l.seat) + " opened the chest" + (got.empty() ? "." : ": " + got);
        break;
    }
    case What::first:
        text = NameOf(l.player, l.seat) + " opened it first.";
        break;
    case What::gone:
        text = "The chest is gone.";
        break;
    case What::ours:   // (Granted says it: the levels know the words)
        return;
    }
    Log(text);
    CoopHook::LocalNotice(text);
}

// The chest standing in this game at the rule's place.
std::optional<pg::Shared> Here(const std::optional<rp::Point>& where) {
    std::optional<pg::Shared> best;
    float best_m = ch::kSameM;
    if (!where) return best;
    for (const pg::Shared& s : pg::TheProps().Standing()) {
        if (s.kind != rp::Kind::chest) continue;
        if (const float d = rp::Flat(s.at, *where); d <= best_m) {
            best = s;
            best_m = d;
        }
    }
    return best;
}

}  // namespace

void OnStep(const Now& now) {
    Side& s = The();
    std::lock_guard lock(s.mutex);
    pg::Props& props = pg::TheProps();
    s.used = true;
    const CoopRogueDirector::RunView view = CoopRogueDirector::Current();
    CoopHook::MapView map;
    const bool read = CoopHook::CurrentMapView(map);

    ch::In in;
    in.now_ms = WallMs();
    in.run_ms = now.run.elapsed_ms;
    in.waves = now.run.state == RS::waves;
    in.owner = now.owner;
    in.allowed = now.props;
    in.in_arena = now.in_arena;
    in.self = now.session ? CoopModData::MyNumber() : std::uint8_t{0};
    in.wave = now.run.wave;
    in.boss_wave = view.bosses && CoopRogueWaves::BossWave(now.run.wave);
    in.champion_wave = CoopRogueElite::ChampionWave(now.run.wave) && !in.boss_wave;
    props.TakeEvents(rp::Kind::chest);   // (Find and Standing say it all; taken so they do not pile up)
    props.TakeGone(rp::Kind::chest);
    for (const pg::EliteDeath& d : props.TakeEliteDeaths()) {
        if (now.owner && in.waves) in.fell.push_back({d.at, d.champion});
    }
    in.small_works = props.Works(rp::kChestSmall).value_or(true);
    in.big_works = props.Works(rp::kChestBig).value_or(true);
    if (!in.small_works && !s.said_no_chests && in.waves) {
        s.said_no_chests = true;
        Log("this arena makes no chest");
        CoopHook::LocalNotice("This arena has no treasure chests.");
    }
    const auto here = Here(s.chests.Where());
    in.here = here.has_value();
    in.refused = s.refused || (s.key != 0 && !here && !props.Find(s.key));

    // (the chest watched is the value's; one only being made is nobody's to open yet)
    const ch::Chest& chest = s.chests.Now();
    if (here && chest.state != ch::State::none) {
        UseCaller();
        TheLid().Watch(here->address, chest.number, here->actor, CoopObjects::ChestOpening(here->actor));
        in.lid = TheLid().Now();
    } else {
        TheLid().Watch(0, chest.number, {}, {});
    }

    const std::vector<std::uint8_t> seats = CoopLocalNet::SeatNumbers();
    if (read && map.link) {
        in.event = map.event;
        in.ground.players.push_back(map.self);
        const bool down = CoopDbno::OurLinkState() != CoopDbno::State::up;
        if (!down && !CoopEnemyFormsGame::OurFormOn() && !CoopEnemyFormsGame::OurFormStarted()) in.link = map.self;
        for (const CoopHook::MapPlayer& p : map.others) {
            if (p.scene && *p.scene != map.scene) continue;
            in.ground.players.push_back(p.position);
            if (const auto it = std::find(seats.begin(), seats.end(), p.number); it != seats.end()) {
                in.seats.emplace_back(static_cast<std::uint8_t>(it - seats.begin() + 1), p.position);
            }
        }
    }
    pg::Look look;   // (its floor, copied only while a chest looks for its place)
    if (!in.fell.empty() || s.chests.Looking()) {
        look = props.LastLook();
        in.ground.floor = look.floor;
    }
    in.player_at = [&map](std::uint8_t player) -> std::optional<rp::Point> {
        for (const CoopHook::MapPlayer& p : map.others) {
            if (p.number == player) return p.position;
        }
        return std::nullopt;
    };
    in.player_in = [](std::uint8_t player) {
        const auto me = MeOf(player);
        return me && me->phase == CoopRogue::Phase::in_arena;
    };
    std::optional<rp::Places> places;   // (asked only when a chest looks for its place)
    in.ground.free = [&](const rp::Point& p) {
        if (!places) places = props.Places();
        return places->Free(p);
    };
    if (const CoopRogueArena::Row& row = CoopRogueArena::RowOf(now.run.arena); row.Circle()) {
        in.ground.circle = {{rp::Point{row.centre_x, 0.0f, row.centre_z}, row.r_m}};
    }

    const ch::Out out = s.chests.Step(in);
    ch::SetOpening(s.chests.Opening());
    if (in.refused) {
        s.refused = false;
        s.key = 0;
    }
    if (out.remove) {
        if (here) props.DeleteStanding(here->address);
        if (s.key != 0) props.Delete(s.key);
        s.key = 0;
    }
    if (out.make) {
        s.key = props.Make(rp::Kind::chest, rp::Mode::shared, out.make->big ? rp::kChestBig : rp::kChestSmall,
                           out.make->at);
        s.refused = s.key == 0;
        Log(std::string(out.make->big ? "big" : "small") + " asked at " + At(out.make->at) + ", wave " +
            std::to_string(now.run.wave) + (s.refused ? ": refused" : ""));
    }
    if (out.show_lid) TheLid().Show();
    for (const std::string_view line : out.log) Log(std::string(line));
    for (const std::string& line : TheLid().TakeNotes()) Log(line);
    for (const ch::Line& line : out.lines) Say(line);
}

Bytes PackChest(const Now&) {
    Side& s = The();
    std::lock_guard lock(s.mutex);
    return s.chests.Value();
}

void OnChest(const Now&, std::uint8_t, std::span<const std::uint8_t> body) {
    Side& s = The();
    std::lock_guard lock(s.mutex);
    s.chests.Hear(body);
}

Bytes PackAsk(const Now&) {
    Side& s = The();
    std::lock_guard lock(s.mutex);
    return s.chests.AskValue();
}

void OnAsk(const Now&, std::uint8_t player, std::span<const std::uint8_t> body) {
    Side& s = The();
    std::lock_guard lock(s.mutex);
    s.chests.HearAsk(player, body);
}

void OnRunEnd(const Now&) {
    Side& s = The();
    std::lock_guard lock(s.mutex);
    if (!s.used) return;
    s.chests.Reset();   // (the chest itself goes with the run's props: Props::Step)
    s.key = 0;
    s.refused = s.said_no_chests = s.used = false;
    ch::SetOpening(false);
    TheLid().Watch(0, 0, {}, {});
}

void OnTakeOver(const Now&) {
    Side& s = The();
    std::lock_guard lock(s.mutex);
    s.chests.TakeOver();
    s.key = 0;
    s.refused = false;
}

std::optional<ch::Grant> TakeGrant() {
    Side& s = The();
    std::lock_guard lock(s.mutex);
    return s.chests.TakeGrant();
}

void Granted(std::uint16_t number, const std::vector<std::pair<std::uint8_t, int>>& rows, const std::string& words) {
    ch::Got got{};
    for (std::size_t i = 0; i < got.size() && i < rows.size(); ++i) {
        got[i] = {rows[i].first, static_cast<std::uint8_t>(std::clamp(rows[i].second, 0, 255))};
    }
    {
        Side& s = The();
        std::lock_guard lock(s.mutex);
        s.chests.Granted(number, got);
    }
    const std::string line = "You opened the chest: " + words;
    Log(line);
    CoopHook::LocalNotice(line);
}

bool Gave(std::uint8_t number, std::uint8_t id) {
    Side& s = The();
    std::lock_guard lock(s.mutex);
    return s.chests.Gave(number, id, WallMs());
}

int OpenedByMe() {
    Side& s = The();
    std::lock_guard lock(s.mutex);
    return s.chests.OpenedByMe();
}

}  // namespace CoopRogueChestGame
