// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_shield_shots.h"

#include "coop_boss_blast.h"
#include "coop_every.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

#include "coop/host/mirror_shield.hpp"
#include "coop_shot_reflect.h"

namespace CoopShieldShots {

namespace {
namespace sa = CoopBossShooter::addr;
namespace ra = CoopShotReflect::addr;
using CoopBossShooter::Kind;
using CoopBossShooter::Role;

constexpr std::uint64_t kBlockSize = 0x20;
constexpr std::uint64_t kPlaceAt = 0x8;
constexpr std::size_t kMaxNotes = 32;

std::uint64_t ShooterOf(CoopPuppet::Guest& guest, std::uint64_t actor) {
    std::uint64_t parts = 0, shooter = 0;
    if (actor == 0 || !guest.Read(actor + sa::kActorComponents, &parts, sizeof parts) || parts == 0 ||
        !guest.Read(parts + sa::kComponentShooter, &shooter, sizeof shooter)) {
        return 0;
    }
    return shooter;
}

// The record's address in the shooter's map; 0: no such key or record.
std::uint64_t RecordAt(CoopPuppet::Guest& guest, std::uint64_t shooter, std::uint32_t key, std::int32_t index) {
    std::uint64_t map = 0;
    std::uint32_t slots = 0;
    if (shooter == 0 || key == 0 || index < 0 || !guest.Read(shooter + ra::kShooterMap, &map, sizeof map) || map == 0 ||
        !guest.Read(shooter + ra::kShooterSlots, &slots, sizeof slots)) {
        return 0;
    }
    for (std::uint32_t i = 0; i < slots && i < CoopShotReflect::kMaxSlots; ++i) {
        const std::uint64_t entry = map + i * ra::kMapEntrySize;
        std::uint32_t k = 0, count = 0;
        std::uint64_t records = 0;
        if (!guest.Read(entry, &k, sizeof k) || k != key) {
            continue;
        }
        if (!guest.Read(entry + ra::kEntryCount, &count, sizeof count) || static_cast<std::uint32_t>(index) >= count ||
            !guest.Read(entry + ra::kEntryRecords, &records, sizeof records) || records == 0) {
            return 0;
        }
        return records + static_cast<std::uint64_t>(index) * ra::kRecordSize;
    }
    return 0;
}

// The shield is still in the game with its own shooter (the game's resolve refuses an actor that is going away).
bool Alive(CoopPuppet::Guest& guest, std::uint64_t shield) {
    namespace ms = coop::host::mirror_shield;
    const std::uint64_t shooter = ShooterOf(guest, shield);
    std::uint64_t owner = 0;
    std::uint32_t state = 0;
    return shooter != 0 && guest.Read(shooter + sa::kShooterOwner, &owner, sizeof owner) && owner == shield &&
           guest.Read(shield + ms::kActorState, &state, sizeof state) &&
           (state < ms::kStateGoneFirst || state > ms::kStateGoneLast);
}

// The record a shoot that asks < 0 takes ("the first prepared one", as a Mirror Shield's own AI asks); -1: none yet.
std::int32_t FirstPrepared(CoopPuppet::Guest& guest, std::uint64_t shooter, std::uint32_t key) {
    for (std::int32_t i = 0; i < 32; ++i) {
        const auto state = CoopShotReflect::RecordState(guest, shooter, key, i);
        if (!state) {
            break;
        }
        if (*state == 1) {
            return i;
        }
    }
    return -1;
}

bool Finite(const std::array<float, 3>& v) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}
}  // namespace

void Shields::Note(std::string text) {
    if (notes_.size() < kMaxNotes) {
        notes_.push_back(std::move(text));
    }
}

void Shields::SetOn(bool on) {
    table_.SetOn(on);
}

void Shields::Shot() {
    ++shot_count_;
    CoopBossBlast::TheRound().Fired(0, CoopEvery::NowUs() / 1000);
}

void Shields::Seats(CoopPuppet::Guest& guest, std::span<const std::uint64_t> links) {
    const auto read = [&guest](std::uint64_t a, void* out, std::size_t n) { return guest.Read(a, out, n); };
    std::set<std::uint64_t> shooters;
    for (const std::uint64_t link : links) {
        const std::uint64_t shield = link != 0 ? coop::host::mirror_shield::shield_of(read, link) : 0;
        if (const std::uint64_t shooter = shield != 0 ? ShooterOf(guest, shield) : 0) shooters.insert(shooter);
    }
    std::lock_guard lock(mutex_);
    seat_shooters_ = std::move(shooters);
}

void Shields::OnDone(const CoopBossShooter::Seen& seen, std::uint64_t x0, std::uint64_t now_ms) {
    table_.OnDone(seen, x0, now_ms);
    if (!seen.valid) {
        return;
    }
    std::lock_guard lock(mutex_);
    if (seen.actor != own_shield_ || own_shield_ == 0) {
        return;
    }
    if (seen.kind == Kind::prepare) {
        if (static_cast<std::int32_t>(x0) >= 0) {
            prepared_[seen.key] = static_cast<std::int32_t>(x0);
        }
    } else if (seen.kind == Kind::shoot) {
        if ((x0 & 0xff) != 0) {
            Shot();
            const auto it = prepared_.find(seen.key);
            out_ = {seen.key, seen.asked >= 0 || it == prepared_.end() ? seen.asked : it->second};
            own_aim_.reset();
            if (++counts_.sent <= 8) {
                Note("our Mirror Shield's beam goes to the others");
            }
        }
    } else if (seen.kind == Kind::sleep && (x0 & 0xff) != 0 && out_ && out_->first == seen.key) {
        out_.reset();
        own_aim_.reset();
    }
}

std::optional<coop::protocol::ShieldShots> Shields::Ours(std::uint64_t now_ms) const {
    std::lock_guard lock(mutex_);
    const auto shots = own_shield_ != 0 ? table_.OwnerShots(own_shield_, now_ms) : std::nullopt;
    if (!shots) {
        return std::nullopt;
    }
    return coop::protocol::ShieldShots{*shots, own_aim_};
}

std::optional<coop::protocol::BossShooterBodies> Shields::OurBodies(std::uint64_t now_ms) const {
    std::lock_guard lock(mutex_);
    return own_shield_ != 0 ? table_.OwnerBodies(own_shield_, now_ms) : std::nullopt;
}

void Shields::Receive(std::uint8_t number, const std::optional<coop::protocol::ShieldShots>& shots,
                      const std::optional<coop::protocol::BossShooterBodies>& bodies) {
    std::lock_guard lock(mutex_);
    if (number == 0 || number >= aims_.size()) {
        return;
    }
    aims_[number] = shots ? shots->aim : std::nullopt;
    // Ended by Begin: a call of ours may be in flight now.
    if (seqs_[number] && (!shots || shots->calls.seq < *seqs_[number])) {
        over_[number] = true;
        gone_[number] = gone_[number] || !shots;
    }
    seqs_[number] = shots ? std::optional(shots->calls.seq) : std::nullopt;
    if (!shots) {
        return;
    }
    // A shield that is not here yet gets the next sample's: each carries the whole list.
    for (const auto& [shield, whose] : shields_) {
        if (whose == number) {
            table_.Receive(shield, shots->calls);
            if (bodies) {
                table_.ReceiveBodies(shield, *bodies);
            }
        }
    }
}

std::vector<std::uint64_t> Shields::List(CoopPuppet::Guest& guest, std::span<const Wearer> others,
                                         std::vector<CoopBossShooter::Member>& members) {
    const auto read = [&guest](std::uint64_t a, void* out, std::size_t n) { return guest.Read(a, out, n); };
    const std::map<std::uint64_t, std::uint8_t> before = std::exchange(shields_, {});
    std::map<std::uint8_t, std::uint64_t> worn;  // 0: a body with no Mirror Shield
    for (const Wearer& w : others) {
        if (w.number == 0 || w.number >= aims_.size()) {
            continue;
        }
        const std::uint64_t shield = coop::host::mirror_shield::shield_of(read, w.actor);
        worn.emplace(w.number, ShooterOf(guest, shield) != 0 ? shield : 0);
    }
    std::vector<std::uint64_t> leaving;
    for (const auto& [shield, number] : before) {
        const auto now = worn.find(number);
        if (now != worn.end() && now->second == shield) {
            continue;
        }
        if (!Alive(guest, shield)) {
            continue;
        }
        // A copy whose body is hidden for a moment (a late sample), or swapped for its other one while a beam is on
        // this shield: the shield keeps its list. Dropped, the list began again and what was open stayed for good.
        const std::uint64_t shooter = ShooterOf(guest, shield);
        const bool beam = std::any_of(beams_.begin(), beams_.end(), [shooter](const auto& b) {
            return std::get<0>(b.first) == shooter;
        });
        if (clock_ms_ - worn_ms_[number] <= kBodyGapMs && (now == worn.end() || beam)) {
            worn[number] = shield;
            continue;
        }
        leaving.push_back(shield);
        if (beam) {
            left_.insert(shield);
        }
    }
    for (const auto& [number, shield] : worn) {
        if (shield == 0 || !shields_.emplace(shield, number).second) {
            continue;
        }
        members.push_back({shield, Role::copy, number, "P" + std::to_string(number) + "'s shield"});
        left_.erase(shield);
    }
    for (const Wearer& w : others) {
        const auto it = worn.find(w.number);
        if (it != worn.end() && it->second != 0 &&
            it->second == coop::host::mirror_shield::shield_of(read, w.actor)) {
            worn_ms_[w.number] = clock_ms_;
        }
    }
    return leaving;
}

void Shields::Begin(CoopPuppet::Guest& guest, std::uint64_t main_base, std::uint64_t now_ms, std::uint64_t link,
                    std::span<const Wearer> others) {
    last_ = Last::none;
    shooting_.reset();
    extras_.clear();
    if (main_base != main_base_) {
        main_base_ = main_base;
        block_ = 0;
        no_block_ = false;
        beams_.clear();
    }
    // A frame of 3 s (a load, a hitch) is one frame in which something was not seen, not a gap of 3 s.
    clock_ms_ += frame_ms_ != 0 && now_ms > frame_ms_ ? std::min(now_ms - frame_ms_, kFrameMs) : 0;
    frame_ms_ = now_ms;
    const auto read = [&guest](std::uint64_t a, void* out, std::size_t n) { return guest.Read(a, out, n); };
    std::vector<CoopBossShooter::Member> members;
    const std::vector<std::uint64_t> leaving = List(guest, others, members);
    // Nobody else here (not only hidden for a moment): nothing of ours is kept or sent.
    if (!others.empty()) {
        others_ms_ = clock_ms_;
    }
    const bool alone = others_ms_ == 0 || clock_ms_ - others_ms_ > kBodyGapMs;
    if (link != 0) {
        link_ms_ = clock_ms_;
    }
    // Our Link is not known in the frame after a long one (OurLinkActor's age limit): the shield we wear keeps its
    // list. Begun again, its beam's end was seq 1 of a new list and named a record the others no longer held (NEXT302).
    const bool link_gap = link == 0 && clock_ms_ - link_ms_ <= kBodyGapMs && Alive(guest, own_shield_);
    std::uint64_t own = alone ? 0 : link_gap ? own_shield_ : coop::host::mirror_shield::shield_of(read, link);
    if (ShooterOf(guest, own) == 0 || shields_.contains(own)) {
        own = 0;
    }
    if (own != 0) {
        members.push_back({own, Role::owner, 0, "our shield"});
    }
    if (own != own_shield_) {
        if (own_shield_ != 0 && (++own_changes_ <= 8 || out_)) {
            Note(std::string("our shield's list ends") + (out_ ? " with a beam out: " : ": ") +
                 (alone ? "nobody else here" : link == 0 ? "no Link" : own == 0 ? "no Mirror Shield on our Link" : "another shield"));
        }
        own_shield_ = own;
        prepared_.clear();
        out_.reset();
    }
    table_.Publish(members, now_ms, leaving);
    for (const auto& [shield, number] : shields_) {
        if (gone_[number]) {
            table_.OwnerGone(shield);
        }
    }
    for (auto& [key, beam] : beams_) {
        if (!beam.ending && beam.out && over_[beam.number]) {
            beam.ending = true;
            if (++ends_said_ <= 16) {
                Note("P" + std::to_string(beam.number) + "'s list is gone or new: its beam here (record " +
                     std::to_string(std::get<2>(key)) + ") is put to sleep");
            }
        }
    }
    over_ = {};
    gone_ = {};

    own_aim_.reset();
    if (out_) {
        const std::uint64_t shooter = ShooterOf(guest, own_shield_);
        const std::uint64_t record = RecordAt(guest, shooter, out_->first, out_->second);
        std::uint8_t flags = 0;
        std::array<float, 3> aim{};
        const auto state = CoopShotReflect::RecordState(guest, shooter, out_->first, out_->second);
        if (state.value_or(0) == 0) {
            // Over, by a way that is no sleep call; or its record is not there any more: the others must hear that too.
            table_.ShotOver(own_shield_, out_->first, out_->second, now_ms);
            out_.reset();
        } else if (record != 0 && guest.Read(record + addr::kRecordAimed, &flags, sizeof flags) &&
                   (flags & addr::kAimedBit) != 0 && guest.Read(record + addr::kRecordAim, aim.data(), sizeof aim) &&
                   Finite(aim)) {
            own_aim_ = aim;
        }
    }

    std::map<std::uint64_t, std::uint8_t> shooters;
    for (const auto& [shield, number] : shields_) {
        shooters.emplace(ShooterOf(guest, shield), number);
    }
    // A shield no longer listed but still in the game: its shown beam is ended (it stayed for good).
    for (auto it = left_.begin(); it != left_.end();) {
        const std::uint64_t shooter = Alive(guest, *it) ? ShooterOf(guest, *it) : 0;
        bool any = false;
        for (auto& [at, beam] : beams_) {
            if (shooter != 0 && std::get<0>(at) == shooter && (beam.out || beam.ending)) {
                beam.ending = any = true;
                shooters.emplace(shooter, beam.number);
            }
        }
        it = any ? std::next(it) : left_.erase(it);
    }
    for (auto it = beams_.begin(); it != beams_.end();) {
        const auto& [shooter, key, index] = it->first;
        const auto state = shooters.contains(shooter) ? CoopShotReflect::RecordState(guest, shooter, key, index)
                                                      : std::nullopt;
        // One that still waits for its shot stays, whatever its record says: NextShot gives it up after kLayerWaitMs.
        // Erased here for a record that is not read, its wait began again each frame, and its owner's sleep behind it
        // was never made.
        const bool waits = !it->second.out && !it->second.ending && now_ms - it->second.asked_ms <= kLayerWaitMs;
        // A shown one whose record is not read for a moment stays too: forgotten, nothing ended it. One that ends and
        // reads "prepared" is asleep already: the record is the next beam's.
        const bool unread = it->second.out && !state;
        if (!shooters.contains(shooter) || (state.value_or(0) == 0 && !waits && !unread) ||
            (it->second.ending && state == 1)) {
            it = beams_.erase(it);
            continue;
        }
        if (state == 0) {
            it->second.layered_ms = 0;  // put back: the table prepares it again (Follow), with a body not on the layer yet
        }
        if (unread) {
            ++it;
            continue;
        }
        if (it->second.ending) {
            // Asked each frame until the game says it sleeps: its yes to one call is not the end.
            if (++it->second.asks == kSaidAsks) {
                Note("P" + std::to_string(it->second.number) + "'s beam here is still out after " +
                     std::to_string(kSaidAsks) + " sleeps (record " + std::to_string(index) + ", state " +
                     std::to_string(state.value_or(0)) + ")");
            }
            extras_.push_back({it->first, 0, std::nullopt});
            ++it;
            continue;
        }
        std::uint64_t parts = 0, set = 0;
        const std::uint64_t shot = CoopShotReflect::RecordShot(guest, shooter, key, index);
        if (shot != 0 && guest.Read(shot + sa::kActorComponents, &parts, sizeof parts) && parts != 0 &&
            guest.Read(parts + addr::kPartsControllerSet, &set, sizeof set) && set != 0) {
            extras_.push_back({it->first, set, std::nullopt});
        }
        if (it->second.out && aims_[it->second.number] && Finite(*aims_[it->second.number])) {
            extras_.push_back({it->first, 0, aims_[it->second.number]});
        }
        ++it;
    }
}

std::optional<CoopPuppet::Call> Shields::NextExtra(CoopPuppet::Guest& guest, std::uint64_t main_base) {
    while (!extras_.empty()) {
        const Extra e = extras_.front();
        CoopPuppet::Call c;
        if (e.set != 0) {
            extras_.pop_front();
            asked_ = e.beam;
            last_ = Last::layer;
            c.function = main_base + addr::kSetLayer;
            c.x[0] = e.set;
            c.x[1] = kBodyBullet;
            c.x[2] = kLayerNoHit;
            return c;
        }
        if (!e.aim) {
            extras_.pop_front();
            asked_ = e.beam;
            last_ = Last::sleep;
            c.function = main_base + sa::kSleep;
            c.x[0] = std::get<0>(e.beam);
            c.x[1] = std::get<1>(e.beam);
            c.x[2] = static_cast<std::uint64_t>(static_cast<std::int64_t>(std::get<2>(e.beam)));
            return c;
        }
        if (block_ == 0 && !no_block_) {
            last_ = Last::malloc;
            c.function = main_base + sa::kMalloc;
            c.x[0] = kBlockSize;
            return c;
        }
        extras_.pop_front();
        const auto& [shooter, key, index] = e.beam;
        if (block_ == 0 || !guest.Write(block_, &key, sizeof key) ||
            !guest.Write(block_ + kPlaceAt, e.aim->data(), sizeof *e.aim)) {
            continue;
        }
        last_ = Last::aim;
        ++counts_.aimed;
        c.function = main_base + addr::kSetTarget;
        c.x[0] = shooter;
        c.x[1] = block_;
        c.x[2] = static_cast<std::uint32_t>(index);
        c.x[3] = block_ + kPlaceAt;
        return c;
    }
    return std::nullopt;
}

namespace {

// The layer the shot's own hits go by. A beam puts its body on the layer of its shot's record at every hit it makes, so
// a body put on NoHit from outside does not stay there: the record has to say it. `block` is the table's own copy.
bool ShootNoHit(CoopPuppet::Guest& guest, std::uint64_t block) {
    std::uint8_t set = 0;
    if (!guest.Read(block + sa::kShootLayerSet, &set, sizeof set)) {
        return false;
    }
    set |= sa::kLayerSetBit;
    return guest.Write(block + sa::kShootLayer, &kLayerNoHit, sizeof kLayerNoHit) &&
           guest.Write(block + sa::kShootLayerSet, &set, sizeof set);
}

}  // namespace

std::optional<CoopPuppet::Call> Shields::NextShot(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                                  std::uint64_t main_base, std::uint64_t now_ms) {
    if (after_call && shooting_) {
        if ((result & 0xff) != 0) {
            Beam& b = beams_[*shooting_];
            b.out = true;
            if (++counts_.shown <= 8) {
                Note("P" + std::to_string(b.number) + "'s Mirror Shield beam shown here (its shot and body on the NoHit layer)");
            }
        } else {
            beams_.erase(*shooting_);
        }
    }
    shooting_.reset();
    for (;;) {
        auto c = table_.Step(guest, after_call, result, main_base, now_ms);
        last_ = c ? Last::table : Last::none;
        if (!c) {
            return std::nullopt;
        }
        if (c->function == main_base + sa::kSleep) {
            const auto it =
                beams_.find({c->x[0], static_cast<std::uint32_t>(c->x[1]), static_cast<std::int32_t>(c->x[2])});
            if (it != beams_.end() && it->second.out) {
                it->second.ending = true;  // (gone from the list once its record sleeps)
            } else if (it != beams_.end()) {
                beams_.erase(it);
            }
        }
        if (c->function != main_base + sa::kShoot) {
            return c;
        }
        std::uint32_t key = 0;
        std::int32_t index = -1;
        std::uint64_t shield = 0;
        guest.Read(c->x[1] + sa::kShootKey, &key, sizeof key);
        guest.Read(c->x[1] + sa::kShootIndex, &index, sizeof index);
        guest.Read(c->x[0] + sa::kShooterOwner, &shield, sizeof shield);
        if (index < 0) {
            // Named in the call too: the body on NoHit is the one that is shot.
            const std::int32_t first = FirstPrepared(guest, c->x[0], key);
            if (first >= 0 && guest.Write(c->x[1] + sa::kShootIndex, &first, sizeof first)) {
                index = first;
            }
        }
        const BeamKey at{c->x[0], key, index};
        Beam& b = beams_[at];
        if (b.out || b.since_ms == 0) {
            const auto whose = shields_.find(shield);
            b = Beam{};
            b.since_ms = now_ms;
            b.number = whose != shields_.end() ? whose->second : std::uint8_t{0};
        }
        b.asked_ms = now_ms;
        const bool landed = b.layered_ms != 0 && now_ms - b.layered_ms >= kLayerLandMs;
        if (landed && ShootNoHit(guest, c->x[1])) {
            shooting_ = at;
            return c;
        }
        if (!landed && (b.layered_ms != 0 || now_ms - b.since_ms < kLayerWaitMs)) {
            last_ = Last::none;
            return std::nullopt;  // not made: the table keeps it and gives it again next frame
        }
        // A beam that could hit is not shown: the table hears it was refused and goes on.
        if (++counts_.hidden <= 8) {
            const auto state = CoopShotReflect::RecordState(guest, c->x[0], key, index);
            Note("P" + std::to_string(b.number) + "'s Mirror Shield beam not shown: " +
                 (landed ? "its shot could not be put on NoHit" : "its body was not found") + " (record " +
                 std::to_string(index) + ", state " + (state ? std::to_string(*state) : std::string("not read")) + ")");
        }
        beams_.erase(at);
        after_call = true;
        result = 0;
    }
}

std::optional<CoopPuppet::Call> Shields::Step(CoopPuppet::Guest& guest, bool after_call, std::uint64_t result,
                                              std::uint64_t main_base, std::uint64_t now_ms, std::uint64_t link,
                                              std::span<const Wearer> others) {
    if (main_base == 0 || !On()) {
        return std::nullopt;
    }
    std::lock_guard lock(mutex_);
    if (!after_call) {
        Begin(guest, main_base, now_ms, link, others);
    } else {
        switch (std::exchange(last_, Last::none)) {
        case Last::table:
            return NextShot(guest, true, result, main_base, now_ms);
        case Last::malloc:
            block_ = result;
            no_block_ = result == 0;
            break;
        case Last::layer:
            if (const auto it = beams_.find(asked_); it != beams_.end() && it->second.layered_ms == 0) {
                it->second.layered_ms = now_ms;
            }
            break;
        case Last::sleep:
            break;  // (Begin sees whether it sleeps, and asks again if not)
        case Last::aim:
            break;
        case Last::none:
            return std::nullopt;
        }
    }
    if (auto c = NextExtra(guest, main_base)) {
        return c;
    }
    return NextShot(guest, false, 0, main_base, now_ms);
}

void Shields::Reset() {
    std::lock_guard lock(mutex_);
    table_.Reset();
    own_shield_ = 0;
    seat_shooters_.clear();
    prepared_.clear();
    out_.reset();
    own_aim_.reset();
    shields_.clear();
    aims_ = {};
    seqs_ = {};
    over_ = {};
    gone_ = {};
    worn_ms_ = {};
    left_.clear();
    others_ms_ = 0;
    link_ms_ = 0;
    clock_ms_ = 1;
    frame_ms_ = 0;
    beams_.clear();
    extras_.clear();
    shooting_.reset();
    last_ = Last::none;
    main_base_ = 0;
    block_ = 0;
    no_block_ = false;
}

Counts Shields::GetCounts() const {
    std::lock_guard lock(mutex_);
    return counts_;
}

std::vector<std::string> Shields::TakeNotes() {
    std::lock_guard lock(mutex_);
    std::vector<std::string> out = std::exchange(notes_, {});
    for (std::string& n : table_.TakeNotes()) {
        out.push_back(std::move(n));
    }
    return out;
}

Shields& TheShields() {
    static Shields shields;
    return shields;
}

}  // namespace CoopShieldShots
