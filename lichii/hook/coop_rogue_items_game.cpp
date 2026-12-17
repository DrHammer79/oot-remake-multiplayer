// SPDX-License-Identifier: GPL-3.0-or-later
//
// Item upgrades in the game (coop_rogue_items_game.h, design-rogue-item-upgrades-0144 P1a).
#include "coop_rogue_items_game.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <span>
#include <utility>

#include "common/logging.h"
#include "coop_boss_native.h"
#include "coop_difficulty.h"
#include "coop_enemy_forms_game.h"
#include "coop_every.h"
#include "coop_fairy.h"
#include "coop_hit_replay.h"
#include "coop_mod_data.h"
#include "coop_objects.h"
#include "coop_projectiles.h"
#include "coop_puppet.h"
#include "coop_pvp_native.h"
#include "coop_rogue_effects_game.h"
#include "coop_rogue_items.h"
#include "coop_rogue_items_owner.h"
#include "coop_rogue_level.h"
#include "coop_spawn.h"
#include "coop_status.h"

namespace CoopRogueItemsGame {
namespace {

namespace ri = CoopRogueItems;
namespace ra = CoopRogueArsenal;
namespace bn = CoopBossNative;
namespace ro = CoopRogueItemsOwner;
using Vec3 = std::array<float, 3>;

static_assert(ri::kWeaponNone == CoopPvpNative::kWeaponNone && ri::kWeaponKokiri == CoopPvpNative::kWeaponKokiri &&
                  ri::kWeaponBroken == CoopPvpNative::kWeaponBroken && ri::kWeaponHammer == CoopPvpNative::kWeaponHammer &&
                  ri::kWeaponStick == CoopPvpNative::kWeaponStick,
              "coop_rogue_items.h: the weapon ids are CoopPvpNative::WeaponOf's");
static_assert(ri::kSpinStrength == 0x03020302u);

constexpr std::uint64_t kActorName = 0x260;    // -> the actor's name (as coop_rogue_effects_game.cpp)
constexpr std::uint64_t kLifeValue = 0x1c10;   // the Life component's value entry, the life at its +8
constexpr std::size_t kMaxNameBytes = 48;
constexpr std::uint32_t kHeldSlots = 8;        // the EquipmentUser's hand slots (coop_objects.cpp kHeldSlots)
constexpr std::uint64_t kShotKeepMs = 1500;    // a solo shot read by the walk, kept as OwnShots keeps one
constexpr std::size_t kMaxStrikes = 32;        // strikes waiting for the calc thread (more in one frame: dropped)
constexpr std::size_t kMaxLines = 64;
// The hit record's words (Life + 0x240): the hit place (3 floats) and the strength word.
constexpr std::uint64_t kRecPlaceAt = CoopHitReplay::kHitRecord + 4 * CoopHitReplay::kRecPlace;
constexpr std::uint64_t kRecStrengthAt = CoopHitReplay::kHitRecord + 4 * CoopHitReplay::kRecStrength;
static_assert(kRecPlaceAt == 0x27c && kRecStrengthAt == 0x2d0, "design facts 7 and 11");

std::uint64_t SteadyMs() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

bool Said(std::uint64_t n) { return n <= 20 || n % 20 == 0; }  // the first 20 lines, then every 20th

std::string Place(const Vec3& v) {
    char b[64];
    std::snprintf(b, sizeof b, "(%.1f, %.1f, %.1f)", v[0], v[1], v[2]);
    return b;
}

struct Struck {
    std::uint64_t life = 0;
    std::uint64_t attacker = 0;
    ri::Item item = ri::Item::none;
    std::uint64_t at_ms = 0;
    std::uint64_t seed = 0;
    // design-rogue-weapon-upgrades-0144: the held weapon (a hit of our Link or his piece, never a shot) and the
    // strength word if the Life step read it (else Step reads the record, as before).
    bool held = false;
    std::uint32_t weapon = ri::kWeaponNone;
    std::optional<std::uint32_t> word;
    // W2: an effect strike's made row id (the table's own text; empty: an item hit).
    std::string_view of{};
};

// The MAKE keys of a held weapon's strikes (W8), apart from each other and from a shot's address (below 2^48).
constexpr std::uint64_t kSpinKey = 1ull << 60, kFinisherKey = 2ull << 60, kSwingKey = 3ull << 60;
constexpr std::size_t kMaxWords = 32;

const char* WeaponName(std::uint32_t w) {
    switch (w) {
    case CoopPvpNative::kWeaponKokiri: return "kokiri";
    case CoopPvpNative::kWeaponMaster: return "master";
    case CoopPvpNative::kWeaponBiggoron: return "biggoron";
    case CoopPvpNative::kWeaponGiant: return "giant";
    case CoopPvpNative::kWeaponBroken: return "broken";
    case CoopPvpNative::kWeaponHammer: return "hammer";
    case CoopPvpNative::kWeaponStick: return "stick";
    default: return "unknown";
    }
}

// A condition start whose proof is read over the next calc frames (act1 / act5 / total).
struct Probe {
    std::uint64_t actor = 0;
    std::string name;
    int type = 0;
    std::string_view row;  // empty: the dev command's /rogue cond
    ri::CondWatch watch;   // frame 1 = the call after the start's (design-rogue-stun-burn-0145 S1)
    bool act1 = false;
    float total = -1.0f;   // the timer's total at the act5 line
    // design-rogue-conditions-0144 change 2: " dist=<m> takes=<0|1> req=<+0x158 bit> why=<+0x420> busy=<+0x28> no=<+0x160
    // bit>": dist and takes at the ask, the rest read at frame 1 (req=1: its update did not run; req=0 why=1 act1=0: a
    // check refused it; why=4: a delay runs).
    std::string facts;
};

// Everything, under one lock (the Life step takes it only while an item row is owned; never across a walk).
struct State {
    std::mutex mutex;
    ri::Loadout loadout;
    std::uint64_t seed = 0;
    // What the calc thread's walk read (for the Life step).
    std::uint64_t link = 0;
    std::map<std::uint64_t, std::uint32_t> pieces;   // a piece our Link holds -> its WeaponOf
    std::uint32_t held = ri::kWeaponNone;            // the piece in his sword hand (slot 0)
    std::map<std::uint64_t, std::uint64_t> enemies;  // a living enemy's Life component -> its actor
    std::map<std::uint64_t, std::pair<std::uint8_t, std::uint64_t>> shots;  // solo: our shot -> (cause, last seen)
    bool solo = true;
    // The Life step's strikes and lines, said by the calc thread.
    std::deque<Struck> strikes;
    std::vector<std::string> lines;
    std::uint64_t scale_lines = 0, blast_lines = 0, cond_lines = 0, copy_lines = 0, owner_lines = 0;
    // P2 (a session): a struck body's Life component -> (the item's DamageCause, when), for the objects walk's own hit
    // (TakeHitCause): it rides in our DAMAGE to the enemy's owner, or goes to our own owner path. Only for an item a
    // cond row of ours covers.
    std::map<std::uint64_t, std::pair<HitCause, std::uint64_t>> causes;
    bool weapon_said = false;
    // WU1 (design-rogue-weapon-upgrades-0144): each (weapon, strength word) said once, so the owner's log shows which
    // words the adult and two-handed swords write.
    std::set<std::pair<std::uint32_t, std::uint32_t>> words_said;
    // The calc thread's own.
    ri::Gate gate;
    ri::Spins spins;                         // spin hits only
    ri::Spins finishers;                     // finisher hits only
    ri::Spins swings{ri::kSwingGapMs};       // any other hit of a held weapon (hammer, stick, plain sword)
    std::vector<Probe> probes;
    std::optional<int> cond_ask;  // /rogue cond <type>: on the nearest living enemy at the next Step
};

std::atomic<bool> g_armed{false};
std::atomic<bool> g_busy{false};

State& TheState() {
    static State s;
    return s;
}

void Line(State& s, std::string line) {
    if (s.lines.size() < kMaxLines) s.lines.push_back(std::move(line));
}

std::string NameOf(CoopPuppet::Guest& guest, std::uint64_t actor) {
    std::uint64_t name_at = 0;
    std::array<char, kMaxNameBytes> text{};
    if (actor == 0 || !guest.Read(actor + kActorName, &name_at, sizeof name_at) || name_at == 0 ||
        !guest.Read(name_at, text.data(), text.size())) {
        return {};
    }
    const std::size_t length = std::find(text.begin(), text.end(), '\0') - text.begin();
    return length == text.size() ? std::string{} : std::string(text.data(), length);
}

// The Life component of 'actor' and its life.
std::optional<std::pair<std::uint64_t, std::int32_t>> LifeOf(CoopPuppet::Guest& guest, std::uint64_t actor) {
    std::uint64_t table = 0, life = 0, value = 0;
    std::int32_t hearts = 0;
    if (!guest.Read(actor + bn::addr::kActorComponents, &table, sizeof table) || table == 0 ||
        !guest.Read(table + bn::addr::kComponentLife, &life, sizeof life) || life == 0 ||
        !guest.Read(life + kLifeValue, &value, sizeof value) || value == 0 ||
        !guest.Read(value + 8, &hearts, sizeof hearts)) {
        return std::nullopt;
    }
    return std::pair{life, hearts};
}

// (s.mutex held) WU1's line: a held weapon's strength word, once per new (weapon, word).
void SayWord(State& s, std::uint32_t weapon, std::uint32_t word) {
    if (s.words_said.size() >= kMaxWords || !s.words_said.insert({weapon, word}).second) return;
    char b[96];
    std::snprintf(b, sizeof b, "rogue: strike %s word=0x%08x%s", WeaponName(weapon), static_cast<unsigned>(word),
                  ri::IsSpin(word) ? " (spin)" : ri::IsFinisher(word) ? " (finisher)" : "");
    Line(s, b);
}

bool EnemyKind(CoopDifficulty::Kind k) {
    using K = CoopDifficulty::Kind;
    return k == K::enemy_life || k == K::folded_enemy_life || k == K::boss_life || k == K::rogue_enemy_life;
}

void Refresh() {
    State& s = TheState();
    g_armed.store(s.loadout.Any(), std::memory_order_release);
    g_busy.store(!s.probes.empty() || s.cond_ask.has_value(), std::memory_order_release);
}

// (s.mutex held) The walk's reads: the living enemies (as the Runner's LivingFoes: an Enemy_* actor Difficulty counts,
// life above 0, never our own form), and in solo our shots (an item actor of CoopProjectiles' table that is not one
// the Runner made; in a session OwnShots names ours, copies of others' shots are no item hit of ours).
// The dev command's pick: the nearest living enemy, and the nearest that takes 'type' by its own setting.
struct Nearest {
    int type = 0;
    std::optional<std::pair<std::uint64_t, float>> any, taking;
};
void Walk(State& s, CoopPuppet::Guest& guest, std::uint64_t main, std::uint64_t now_ms, Vec3 link_at,
          Nearest* nearest) {
    s.enemies.clear();
    for (auto it = s.shots.begin(); it != s.shots.end();) {
        it = now_ms - it->second.second > kShotKeepMs ? s.shots.erase(it) : std::next(it);
    }
    if (main == 0) return;
    const std::uint64_t form = CoopEnemyFormsGame::OurFormActor();
    const auto made = CoopSpawn::Director::RogueAddresses(CoopSpawn::TheDirector().Live());
    CoopFairy::WalkActors(guest, main, [&](std::uint64_t a) {
        if (a == form || !CoopFairy::ActorPresent(guest, a)) return false;
        const std::string name = NameOf(guest, a);
        if (name.starts_with("Enemy_")) {
            if (!CoopDifficulty::IsEnemy(name, false)) return false;
            const auto life = LifeOf(guest, a);
            if (!life || life->second <= 0) return false;
            s.enemies[life->first] = a;
            Vec3 at{};
            if (nearest != nullptr && guest.Read(a + CoopPuppet::addr::kActorPosition, at.data(), sizeof at)) {
                const float dx = at[0] - link_at[0], dy = at[1] - link_at[1], dz = at[2] - link_at[2];
                const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (!nearest->any || d < nearest->any->second) nearest->any = std::pair{a, d};
                if ((!nearest->taking || d < nearest->taking->second) &&
                    CoopStatus::Takes(guest, a, nearest->type) == std::optional<bool>(true)) {
                    nearest->taking = std::pair{a, d};
                }
            }
            return false;
        }
        if (s.solo && made.count(a) == 0) {
            if (const auto* info = CoopProjectiles::Find(name)) {
                s.shots[a] = {static_cast<std::uint8_t>(CoopProjectiles::CauseOf(info->kind)), now_ms};
            }
        }
        return false;
    });
}

// (s.mutex held) A condition start on 'actor' through CoopStatus' one start request, its proof read after.
bool StartCond(State& s, CoopPuppet::Guest& guest, std::uint64_t actor, int type, std::string_view row) {
    const auto takes = CoopStatus::Takes(guest, actor, type);
    if (!CoopStatus::RequestBit(guest, actor, CoopStatus::kStartRequest, type)) return false;
    if (s.probes.size() < 16) {
        Vec3 me{}, at{};
        char dist[24] = "?";
        if (s.link != 0 && guest.Read(s.link + CoopPuppet::addr::kActorPosition, me.data(), sizeof me) &&
            guest.Read(actor + CoopPuppet::addr::kActorPosition, at.data(), sizeof at)) {
            const float dx = at[0] - me[0], dy = at[1] - me[1], dz = at[2] - me[2];
            std::snprintf(dist, sizeof dist, "%.1f", std::sqrt(dx * dx + dy * dy + dz * dz));
        }
        Probe p{.actor = actor, .name = NameOf(guest, actor), .type = type, .row = row};
        p.watch.made_ms = SteadyMs();
        p.facts = std::string(" dist=") + dist + " takes=" + (takes ? (*takes ? "1" : "0") : "?");
        s.probes.push_back(std::move(p));
    }
    return true;
}

// (s.mutex held) design-rogue-conditions-0144 change 2: the start's own words at frame 1 (read only).
std::string FrameFacts(CoopPuppet::Guest& guest, std::uint64_t component, int type) {
    std::uint32_t req = 0, why = 0, busy = 0, no = 0;
    const auto word = [&](std::uint64_t at, std::uint32_t& v) { return guest.Read(component + at, &v, sizeof v); };
    const auto bit = [&](bool ok, std::uint32_t v) { return std::string(ok ? ((v >> type & 1u) != 0 ? "1" : "0") : "?"); };
    const auto hex = [](bool ok, std::uint32_t v) {
        char b[16] = "?";
        if (ok) std::snprintf(b, sizeof b, "%#x", v);
        return std::string(b);
    };
    const bool r = word(CoopStatus::kStartRequest, req), w = word(CoopStatus::kWhyWord, why),
               b = word(CoopStatus::kBusyWord, busy), n = word(CoopStatus::kSwitchedOff, no);
    return " req=" + bit(r, req) + " why=" + hex(w, why) + " busy=" + hex(b, busy) + " no=" + bit(n, no);
}

// (s.mutex held) The probes' lines: active at frame 1 (the call after the start's) and at frame CondWatch::kFrames,
// the timer's total; then, for a start that is on, how long it lasted (design-rogue-stun-burn-0145 S1).
void Probes(State& s, CoopPuppet::Guest& guest) {
    const std::uint64_t now_ms = SteadyMs();
    for (auto it = s.probes.begin(); it != s.probes.end();) {
        Probe& p = *it;
        const auto c = CoopStatus::Read(guest, p.actor);
        const bool on = c && (c->active & (1u << p.type)) != 0;
        const auto say = p.watch.Next(c.has_value(), on, now_ms);
        if (p.watch.first) {
            p.act1 = on;
            p.facts += c ? FrameFacts(guest, c->component, p.type) : std::string(" req=? why=? busy=? no=?");
        }
        if (say == ri::CondWatch::Say::none) {
            ++it;
            continue;
        }
        if (say == ri::CondWatch::Say::act5) {
            const auto timer = c ? CoopStatus::TimerOf(guest, c->component, p.type) : std::nullopt;
            p.total = timer ? timer->total : -1.0f;
            char total[32];
            std::snprintf(total, sizeof total, "%.1f", p.total);
            if (p.row.empty()) {
                LOG_INFO(Core, "coop: rogue: cond type={} on {} act1={} act5={} total={}{}{}", p.type, p.name,
                         p.act1 ? 1 : 0, on ? 1 : 0, total, p.facts, c ? "" : " (its Condition component went)");
            } else if (Said(++s.cond_lines)) {
                LOG_INFO(Core, "coop: rogue: item {} cond {} on {} act1={} act5={}{}", p.row, p.type, p.name,
                         p.act1 ? 1 : 0, on ? 1 : 0, p.facts);
            } else {
                p.watch.watching = false;   // (its start line not said: its end is not either)
            }
            if (p.watch.watching) {
                ++it;
                continue;
            }
        } else if (say == ri::CondWatch::Say::ended) {
            if (p.row.empty()) {
                LOG_INFO(Core, "coop: rogue: cond type={} on {} ended after {} ms (total {:.0f})", p.type, p.name,
                         p.watch.Ms(now_ms), p.total);
            } else {
                LOG_INFO(Core, "coop: rogue: item {} cond {} on {} ended after {} ms (total {:.0f})", p.row, p.type,
                         p.name, p.watch.Ms(now_ms), p.total);
            }
        }
        it = s.probes.erase(it);
    }
}

// (s.mutex held) design-rogue-conditions-0144 CondFor: the type a cond row asks of 'actor' by its own setting; a
// refusal (it takes neither) is logged (counted) and asks nothing.
std::optional<int> Asked(State& s, CoopPuppet::Guest& guest, std::uint64_t actor, const ri::Strike::Cond& c) {
    const auto type = ri::CondFor(c.type, [&](int t) { return CoopStatus::Takes(guest, actor, t); });
    if (!type && Said(++s.cond_lines)) {
        LOG_INFO(Core, "coop: rogue: item {} cond {}: {} takes {}: nothing asked", c.row->id, c.type,
                 NameOf(guest, actor),
                 c.type == CoopCondProofs::kFrozen && CoopCondProofs::Live(CoopCondProofs::kStun) ? "neither it nor the stun"
                                                                                                    : "not it");
    }
    return type;
}

// (s.mutex held) P2: one hit on an enemy we own by a player's item: that player's cond rows (ours: our loadout; another
// player's: its picks in MOD_DATA coop/rogue, live rows only), rolled, started on the real enemy (a living enemy of
// the walk: never a player, a form or a body Difficulty does not count; the Gate: never while active, kCondCooldownMs).
void OwnerCond(State& s, CoopPuppet::Guest& guest, const ro::Due& d, std::uint64_t now_ms) {
    std::uint64_t life = 0;
    for (const auto& [l, a] : s.enemies) {
        if (a == d.actor) {
            life = l;
            break;
        }
    }
    if (life == 0) return;   // (gone, or no enemy the walk counts)
    std::vector<ri::Owned> theirs;
    std::span<const ri::Owned> owned = s.loadout.All();
    if (!d.ours) {
        const auto value = CoopModData::Get(d.player, CoopModData::kCoopModId, CoopRogueLevel::kModKey);
        const auto picks = value ? CoopRogueLevel::UnpackPicks(*value) : std::nullopt;
        if (!picks) {
            if (Said(++s.owner_lines)) {
                LOG_INFO(Core, "coop: rogue: item cond by P{} (cause {}): no picks of theirs known: nothing", d.player,
                         d.cause);
            }
            return;
        }
        theirs = ro::OwnedOf(*picks);
        owned = theirs;
    }
    for (const ri::Strike::Cond& c : ro::Conds(owned, d.cause, ri::Seed(s.seed, d.player, life, d.at_ms), d.of)) {
        // design-rogue-conditions-0144: what this enemy's own setting takes, before the Gate (a refusal costs no cooldown)
        const auto type = Asked(s, guest, d.actor, c);
        if (!type) continue;
        const auto cond = CoopStatus::Read(guest, d.actor);
        const bool active = cond && (cond->active & (1u << *type)) != 0;
        if (!cond || !s.gate.Cond(life, active, now_ms)) continue;
        if (StartCond(s, guest, d.actor, *type, c.row->id) && Said(++s.owner_lines)) {
            LOG_INFO(Core, "coop: rogue: item {} cond {} by P{} on our {} (owner path)", c.row->id, *type, d.player,
                     NameOf(guest, d.actor));
        }
    }
}

}  // namespace

bool Armed() { return g_armed.load(std::memory_order_acquire); }
bool Busy() { return g_busy.load(std::memory_order_acquire) || ro::Pending(); }

std::string Arm(std::string_view id, int level, bool dev) {
    State& s = TheState();
    std::lock_guard lock(s.mutex);
    if (s.seed == 0) s.seed = SteadyMs() | 1;
    const std::string sid(id);
    switch (s.loadout.Arm(id, level, dev)) {
    case ri::Loadout::Armed::unknown:
        return "rogue: no item row '" + sid + "'; " + ri::Usage();
    case ri::Loadout::Armed::not_item:
        return "rogue: " + sid + " is not an item row; " + ri::Usage();
    case ri::Loadout::Armed::not_live:
        return "rogue: " + sid + " is a trial row (its proof is open): the dev command arms it";
    case ri::Loadout::Armed::ok:
        break;
    }
    Refresh();
    const ra::Row& row = *ra::Find(id);
    const std::string line = "rogue: item " + sid + " owned, level " + std::to_string(s.loadout.Level(id)) + " (" +
                             ri::NameOf(row.item) + (row.trial ? ", trial" : "") + "; owned: " + s.loadout.Show() + ")";
    LOG_INFO(Core, "coop: {}", line);
    return line;
}

void Disarm() {
    State& s = TheState();
    std::lock_guard lock(s.mutex);
    if (s.loadout.Any()) LOG_INFO(Core, "coop: rogue: item rows off ({})", s.loadout.Show());
    s.loadout.Disarm();
    s.strikes.clear();
    s.causes.clear();
    Refresh();
}

std::string Show() {
    State& s = TheState();
    std::lock_guard lock(s.mutex);
    return s.loadout.Show();
}

std::int32_t OnHit(std::uint64_t life, std::int32_t sum, std::uint64_t attacker,
                   const std::function<std::uint32_t()>& word) {
    if (!g_armed.load(std::memory_order_acquire) || life == 0 || attacker == 0 || sum <= 0) {
        return sum;
    }
    const auto shot = CoopProjectiles::TheOwnShots().Find(attacker, CoopEvery::NowUs());
    State& s = TheState();
    std::lock_guard lock(s.mutex);
    ri::Hit h;
    h.target_enemy = EnemyKind(CoopDifficulty::TheKinds().Of(life)) || s.enemies.contains(life);
    if (shot) {
        h.shot_cause = shot->cast ? std::uint8_t{12} : shot->cause;
    } else if (const auto it = s.shots.find(attacker); s.solo && it != s.shots.end()) {
        h.shot_cause = it->second.first;
    }
    if (const auto it = s.pieces.find(attacker); it != s.pieces.end()) {
        h.by_our_link = true;
        h.weapon = it->second;   // (the piece's own: a shield's bash is no sword hit)
    } else if (attacker == s.link && s.link != 0) {
        h.by_our_link = true;
        h.weapon = s.held;
    }
    const ri::Item item = ri::Attribute(h);
    if (item == ri::Item::none) {
        if (h.by_our_link && h.target_enemy && !h.shot_cause && !s.weapon_said) {
            s.weapon_said = true;
            Line(s, "rogue: item: our Link's hit, but the piece in his sword hand is not known: the sword, hammer and "
                    "stick rows do nothing for it");
        }
        return sum;
    }
    // design-rogue-weapon-upgrades-0144: the held weapon names the sword (Covers); the strength word is read only when
    // a covering row is spin_only / finisher_only (it gates SCALE as well as MAKE).
    const bool held = h.by_our_link && !h.shot_cause;
    ri::Blow blow{held ? h.weapon : ri::kWeaponNone, 0};
    std::optional<std::uint32_t> read;
    if (held && word && ri::NeedsWord(s.loadout.All(), item, blow.weapon)) {
        read = word();
        blow.word = *read;
        SayWord(s, blow.weapon, *read);
    }
    std::vector<const ra::Row*> said;
    const std::int32_t out = ri::Scale(s.loadout.All(), item, sum, &said, blow);
    for (const ra::Row* r : said) {
        if (Said(++s.scale_lines)) {
            Line(s, "rogue: item " + std::string(r->id) + " sum " + std::to_string(sum) + " -> " + std::to_string(out));
        }
    }
    if (ri::Strikes(s.loadout.All(), item, blow.weapon) && s.strikes.size() < kMaxStrikes) {
        const std::uint64_t now = SteadyMs();
        s.strikes.push_back(Struck{life, attacker, item, now, ri::Seed(s.seed, 0, life, now), held, blow.weapon, read, {}});
    }
    // P2: in a session COND is the enemy owner's: the item's cause for the objects walk (TakeHitCause), only when a
    // cond row of ours covers it (none: the DAMAGE says "unknown", as before).
    if (!s.solo && h.target_enemy) {
        if (const std::uint8_t cause = ro::WireCause(h, item);
            cause != 0 && ro::HasCond(s.loadout.All(), item, blow.weapon)) {
            const std::uint64_t now = SteadyMs();
            for (auto it = s.causes.begin(); it != s.causes.end();) {
                it = now - it->second.second > kShotKeepMs ? s.causes.erase(it) : std::next(it);
            }
            if (s.causes.size() < kMaxStrikes) s.causes[life] = {HitCause{cause, {}}, now};
        }
    }
    return out;
}

std::int32_t OnMadeHit(std::uint64_t life, std::int32_t sum, std::uint64_t attacker, std::string_view of,
                       std::uint64_t fire) {
    if (!g_armed.load(std::memory_order_acquire) || life == 0 || attacker == 0 || sum <= 0 || of.empty()) {
        return sum;
    }
    State& s = TheState();
    std::lock_guard lock(s.mutex);
    const ri::Blow blow{ri::kWeaponNone, 0, of};
    std::vector<const ra::Row*> said;
    const std::int32_t out = ri::Scale(s.loadout.All(), ri::Item::effect, sum, &said, blow);
    for (const ra::Row* r : said) {
        if (Said(++s.scale_lines)) {
            Line(s, "rogue: item " + std::string(r->id) + " (" + std::string(of) + ") sum " + std::to_string(sum) +
                        " -> " + std::to_string(out));
        }
    }
    if (ri::Strikes(s.loadout.All(), ri::Item::effect, ri::kWeaponNone, of) && s.strikes.size() < kMaxStrikes) {
        const std::uint64_t now = SteadyMs();
        Struck k;
        k.life = life;
        k.attacker = attacker;
        k.item = ri::Item::effect;
        k.at_ms = now;
        // One roll per bomb (section 4: the chance is per bomb), not per enemy it hits: every hit of this made actor
        // (its address within its fire) rolls the same, and the gate keeps the one blast.
        k.seed = ri::Seed(s.seed, 0, attacker, fire);
        k.of = ra::Find(of) != nullptr ? ra::Find(of)->id : std::string_view{};   // (the table's own text)
        s.strikes.push_back(k);
        // W3 (a session): a cond effect row of 'of' (Frost / Fire Bloom) on this made hit goes to our owner path when
        // the enemy is ours (the objects walk, TakeHitCause); a made actor's hit sends no cause to another game.
        if (!s.solo && !k.of.empty() && ro::HasCond(s.loadout.All(), ri::Item::effect, ri::kWeaponNone, k.of)) {
            for (auto it = s.causes.begin(); it != s.causes.end();) {
                it = now - it->second.second > kShotKeepMs ? s.causes.erase(it) : std::next(it);
            }
            if (s.causes.size() < kMaxStrikes) s.causes[life] = {HitCause{0, k.of}, now};
        }
    }
    return out;
}

std::optional<std::string> OnChat(std::string_view text) {
    const auto c = ri::ParseCommand(text);
    if (!c) return std::nullopt;
    switch (c->kind) {
    case ri::Command::Kind::bad:
        return ri::Usage();
    case ri::Command::Kind::off:
        Disarm();
        return std::string("rogue: item rows off");
    case ri::Command::Kind::item:
        return Arm(c->id, c->level, true);
    case ri::Command::Kind::cond: {
        State& s = TheState();
        std::lock_guard lock(s.mutex);
        s.cond_ask = c->type;
        Refresh();
        LOG_INFO(Core, "coop: rogue: cond {} asked (dev) on the nearest living enemy", c->type);
        return "rogue: cond " + std::to_string(c->type) + " (" + CoopStatus::Word(c->type) +
               ") on the nearest living enemy: its line follows in the log";
    }
    }
    return std::nullopt;
}

std::vector<MakeOrder> Step(CoopPuppet::Guest& guest, std::uint64_t main, std::uint64_t link, std::size_t players,
                            std::size_t room, std::uint64_t now_ms) {
    std::vector<MakeOrder> out;
    State& s = TheState();
    std::vector<std::string> lines;
    {
        std::lock_guard lock(s.mutex);
        lines = std::exchange(s.lines, {});
    }
    for (const std::string& l : lines) LOG_INFO(Core, "coop: {}", l);
    if (!Armed() && !Busy()) return out;

    // Our Link's held pieces (their weapon by name) and the one in his sword hand: read before the lock.
    std::map<std::uint64_t, std::uint32_t> pieces;
    std::uint32_t held = ri::kWeaponNone;
    Vec3 link_at{};
    if (link != 0) {
        for (std::uint32_t slot = 0; slot < kHeldSlots; ++slot) {
            if (const std::uint64_t piece = CoopObjects::HeldPiece(guest, link, slot); piece != 0) {
                const std::uint32_t w = CoopPvpNative::WeaponOf(NameOf(guest, piece));
                pieces[piece] = w;
                if (slot == 0) held = w;
            }
        }
        guest.Read(link + CoopPuppet::addr::kActorPosition, link_at.data(), sizeof link_at);
    }
    std::lock_guard lock(s.mutex);
    s.link = link;
    s.pieces = std::move(pieces);
    s.held = held;
    s.solo = players <= 1;
    Nearest nearest{s.cond_ask.value_or(0), {}, {}};
    Walk(s, guest, main, now_ms, link_at, s.cond_ask ? &nearest : nullptr);
    // The Gate's cond cooldown counts from the end of our condition (Gate::Held): read only enemies it started on.
    s.gate.Held(now_ms, [&](std::uint64_t life) -> std::optional<bool> {
        const auto e = s.enemies.find(life);
        if (e == s.enemies.end()) return std::nullopt;
        constexpr std::uint32_t kOurs = 1u << CoopCondProofs::kBurning | 1u << CoopCondProofs::kFrozen |
                                        1u << CoopCondProofs::kStun;
        const auto c = CoopStatus::Read(guest, e->second);
        return c && (c->active & kOurs) != 0;
    });

    if (s.cond_ask) {   // the dev command: /rogue cond <type> on the nearest living enemy that takes it by its own setting
        const int type = *std::exchange(s.cond_ask, std::nullopt);
        if (!nearest.any) {
            LOG_INFO(Core, "coop: rogue: cond type={}: no living enemy here", type);
        } else if (!nearest.taking) {
            LOG_INFO(Core, "coop: rogue: no enemy here takes type {} (nearest {})", type, NameOf(guest, nearest.any->first));
        } else if (!StartCond(s, guest, nearest.taking->first, type, {})) {
            LOG_INFO(Core, "coop: rogue: cond type={} on {}: no Condition component (or the request failed)", type,
                     NameOf(guest, nearest.taking->first));
        }
    }

    // P2: the hits on enemies we own that a player's items made (their DAMAGE's cause, or our own in a session): that
    // player's cond rows, rolled here, started on our real enemy.
    for (const ro::Due& d : ro::Take(now_ms)) {
        OwnerCond(s, guest, d, now_ms);
    }

    while (!s.strikes.empty()) {
        const Struck k = s.strikes.front();
        s.strikes.pop_front();
        std::uint32_t strength = 0;
        Vec3 at{};
        const bool place = guest.Read(k.life + kRecPlaceAt, at.data(), sizeof at) && std::isfinite(at[0]) &&
                           std::isfinite(at[1]) && std::isfinite(at[2]);
        if (k.word) {
            strength = *k.word;
        } else {
            guest.Read(k.life + kRecStrengthAt, &strength, sizeof strength);
            if (k.held) SayWord(s, k.weapon, strength);
        }
        const bool sword = ra::FamilyOf(k.item) == ri::Item::sword;
        const bool spin = sword && ri::IsSpin(strength);
        const bool finisher = sword && ri::IsFinisher(strength);
        const ri::Strike plan = ri::Plan(s.loadout.All(), k.item, ri::Blow{k.weapon, strength, k.of}, k.seed);
        // W8: a held weapon's MAKE key is its strike's (each kind its own Spins, renewed only by that kind of hit);
        // a shot keeps its address; a made actor's hit (W2 effect rows) its actor's: one blast per bomb.
        const std::uint64_t shot = !k.held ? k.attacker
                                   : spin     ? kSpinKey | s.spins.Key(k.at_ms)
                                   : finisher ? kFinisherKey | s.finishers.Key(k.at_ms)
                                              : kSwingKey | s.swings.Key(k.at_ms);
        for (const ri::Strike::Make& m : plan.makes) {
            const auto& h = m.row->on_hit;
            if (!place) {
                Line(s, "rogue: item " + std::string(m.row->id) + ": the hit place is unreadable: no blast");
                continue;
            }
            const std::uint32_t limit = h.spin_only ? m.count : 1;
            const std::uint32_t count = h.spin_only ? 1 : m.count;
            if (!s.gate.Make(m.row->id, shot, limit, ra::At(*m.row, h.cooldown_ms, m.level), now_ms)) continue;
            if (count > room) {
                if (Said(++s.blast_lines)) {
                    LOG_INFO(Core, "coop: rogue: item {} blast at {}: over LiveCap ({} made actors live)", m.row->id,
                             Place(at), room);
                }
                continue;
            }
            room -= count;
            for (const Vec3& p : ri::Places(at, count, h.ring_dm)) {
                out.push_back(MakeOrder{m.row->id, m.level, h.thing, h.set_off, p, h.delay_ms});
            }
            if (Said(++s.blast_lines)) {
                LOG_INFO(Core, "coop: rogue: item {} blast at {} ({} {}{})", m.row->id, Place(at), count, h.thing,
                         spin ? ", spin" : finisher ? ", finisher" : "");
            }
        }
        for (const ri::Strike::Cond& c : plan.conds) {
            if (c.row->on_hit.on_attacker) {
                continue;   // (frost_guard / nayrus_rebuke: the attacker's condition waits on U2, P4)
            }
            if (!s.solo) {   // (P2: the enemy owner's game starts it, by our cause in its DAMAGE or our own walk)
                if (Said(++s.copy_lines)) {
                    LOG_INFO(Core, "coop: rogue: item {} cond in a session: the enemy's owner starts it", c.row->id);
                }
                continue;
            }
            const auto e = s.enemies.find(k.life);
            if (e == s.enemies.end()) continue;   // (gone, or no enemy the walk counts)
            const auto type = Asked(s, guest, e->second, c);   // (before the Gate: a refusal costs no cooldown)
            if (!type) continue;
            const auto cond = CoopStatus::Read(guest, e->second);
            const bool active = cond && (cond->active & (1u << *type)) != 0;
            if (!cond || !s.gate.Cond(k.life, active, now_ms)) continue;
            StartCond(s, guest, e->second, *type, c.row->id);
        }
    }
    Probes(s, guest);
    Refresh();
    return out;
}

HitCause TakeHitCause(std::uint64_t life) {
    if (life == 0 || !g_armed.load(std::memory_order_acquire)) return {};
    State& s = TheState();
    std::lock_guard lock(s.mutex);
    const auto it = s.causes.find(life);
    if (it == s.causes.end()) return {};
    const auto [cause, at] = it->second;
    s.causes.erase(it);
    return SteadyMs() - at <= kShotKeepMs ? cause : HitCause{};
}

void Clear() {
    ro::Clear();
    State& s = TheState();
    std::lock_guard lock(s.mutex);
    s.strikes.clear();
    s.causes.clear();
    s.gate.Clear();
    s.spins.Clear();
    s.finishers.Clear();
    s.swings.Clear();
    s.probes.clear();
    s.enemies.clear();
    s.shots.clear();
    s.pieces.clear();
    s.link = 0;
    Refresh();
}

}  // namespace CoopRogueItemsGame
