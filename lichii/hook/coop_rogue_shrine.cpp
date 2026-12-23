// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_rogue_shrine.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "coop_rogue_waves.h"  // BossWave, SplitMix64

namespace CoopRogueShrine {

namespace {

constexpr std::uint32_t kChargeStep = 16;  // the wire's charge moves in this many steps, so it is not sent each frame

std::uint32_t StepOf(std::uint32_t charge_ms) {
    return std::min(charge_ms, kFullMs) * kChargeStep / kFullMs;
}
std::int16_t Dm(float m) {
    return static_cast<std::int16_t>(std::lround(std::clamp(m * 10.0f, -32767.0f, 32767.0f)));
}
void Put16(std::vector<std::uint8_t>& b, std::int16_t v) {
    const auto u = static_cast<std::uint16_t>(v);
    b.push_back(static_cast<std::uint8_t>(u & 0xffu));
    b.push_back(static_cast<std::uint8_t>(u >> 8));
}
float Metres(std::span<const std::uint8_t> b, std::size_t at) {
    const auto u = static_cast<std::uint16_t>(b[at] | (b[at + 1] << 8));
    return static_cast<float>(static_cast<std::int16_t>(u)) / 10.0f;
}
std::uint8_t CapOf(std::size_t i) { return kRows[i].cap; }

}  // namespace

CoopRogueEffectsLink::Bonus BonusOf(const Levels& levels) {
    const auto of = [&levels](Boon b) {
        const auto i = static_cast<std::size_t>(b);
        return std::uint32_t{std::min(levels[i], CapOf(i))};
    };
    CoopRogueEffectsLink::Bonus bonus;
    bonus.might_pct = 100 + kMightPct * of(Boon::power);
    bonus.fortitude_pct = 100 - kGuardPct * of(Boon::guard);
    bonus.haste_permille = 1000 - kHastePermille * of(Boon::haste);
    bonus.vessel_quarters = kVigorQuarters * static_cast<std::int32_t>(of(Boon::vigor));
    return bonus;
}

std::uint32_t RateOf(unsigned inside) {
    return inside == 0 ? 0 : std::min(1000 + kMorePermille * (inside - 1), kRateMost);
}

bool ShrineWave(unsigned wave) {
    return wave != 0 && wave % kEveryWaves == 0 && !CoopRogueWaves::BossWave(wave);
}

unsigned HowMany(bool circle, unsigned party) {
    return !circle || party <= 2 ? 1 : party <= 4 ? 2 : 3;
}

std::uint8_t SerialOf(unsigned wave, unsigned i) {
    return static_cast<std::uint8_t>((wave / kEveryWaves * kMost + i) % 255 + 1);
}

std::optional<Point> PickPlace(const Ground& ground, std::span<const Shrine> standing) {
    const float off = ground.Circle() ? kFieldOffM : kSealedOffM;
    std::optional<Point> best;
    float best_m = off;
    for (const Marker& m : ground.floor) {
        if (ground.Circle() &&
            CoopRogueProp::Flat(m.at, {ground.centre_x, m.at[1], ground.centre_z}) > ground.r_m - kEdgeInM) {
            continue;
        }
        const float apart = ground.Circle() ? kFieldApartM : kSealedOffM;
        if (std::any_of(standing.begin(), standing.end(),
                        [&](const Shrine& s) { return CoopRogueProp::Flat(s.at, m.at) < apart; }) ||
            (ground.free && !ground.free(m.at))) {
            continue;
        }
        float nearest = std::numeric_limits<float>::max();
        for (const Point& p : ground.players) nearest = std::min(nearest, CoopRogueProp::Flat(p, m.at));
        if (nearest >= best_m && (!best || nearest > best_m)) {
            best = m.at;
            best_m = nearest;
        }
    }
    return best;
}

std::size_t Shrines::Up(std::uint64_t seed, unsigned wave, unsigned party, const Ground& ground) {
    up_.clear();
    const unsigned want = HowMany(ground.Circle(), party);
    for (unsigned i = 0; i < want; ++i) {
        std::vector<Boon> open;  // under its cap, and not in this set yet
        for (std::size_t k = 0; k < kBoons; ++k) {
            const auto boon = static_cast<Boon>(k);
            if (levels_[k] < CapOf(k) &&
                std::none_of(up_.begin(), up_.end(), [boon](const Shrine& s) { return s.boon == boon; })) {
                open.push_back(boon);
            }
        }
        if (open.empty()) break;
        const std::optional<Point> at = PickPlace(ground, up_);
        if (!at) break;
        Shrine s;
        s.serial = SerialOf(wave, i);
        std::uint64_t rng = seed ^ (std::uint64_t{wave} * kMost + i + 1) * 0x9E3779B97F4A7C15ull;
        s.boon = open[static_cast<std::size_t>(CoopRogueWaves::SplitMix64(rng) % open.size())];
        s.at = *at;
        up_.push_back(s);
    }
    return up_.size();
}

void Shrines::Count(std::span<const Point> players) {
    for (Shrine& s : up_) {
        s.inside = static_cast<std::uint8_t>(std::count_if(players.begin(), players.end(), [&s](const Point& p) {
            return CoopRogueProp::Flat(p, s.at) <= kInsideM && std::abs(p[1] - s.at[1]) <= kInsideStepM;
        }));
    }
}

std::vector<Done> Shrines::Step(std::uint32_t clock_ms, bool owner) {
    const std::uint32_t before = clock_.value_or(clock_ms);
    const std::uint32_t dt = clock_ms > before ? std::min(clock_ms - before, kStepMostMs) : 0;
    clock_ = clock_ms;
    std::vector<Done> done;
    for (auto it = up_.begin(); it != up_.end();) {
        Shrine& s = *it;
        if (s.inside != 0) {
            s.empty_ms = 0;
            s.charge_ms = std::min(s.charge_ms + dt * RateOf(s.inside) / 1000, kFullMs);
        } else {
            const std::uint32_t held = std::min(dt, kHoldMs - std::min(s.empty_ms, kHoldMs));
            s.empty_ms = std::min(s.empty_ms + dt, kHoldMs);
            s.charge_ms -= std::min(s.charge_ms, dt - held);
        }
        if (!owner) s.charge_ms = std::min(s.charge_ms, kFullMs - 1);
        if (s.charge_ms < kFullMs) {
            ++it;
            continue;
        }
        std::uint8_t& level = levels_[static_cast<std::size_t>(s.boon)];
        if (level < CapOf(static_cast<std::size_t>(s.boon))) ++level;
        done.push_back({s, s.inside, level});
        it = up_.erase(it);
    }
    return done;
}

std::vector<std::uint8_t> Shrines::Pack() const {
    if (up_.empty() && Total() == 0) return {};
    std::vector<std::uint8_t> b(levels_.begin(), levels_.end());
    const std::size_t n = std::min(up_.size(), kMost);
    b.push_back(static_cast<std::uint8_t>(n));
    for (std::size_t i = 0; i < n; ++i) {
        const Shrine& s = up_[i];
        b.push_back(s.serial);
        b.push_back(static_cast<std::uint8_t>(s.boon));
        b.push_back(s.inside);
        b.push_back(static_cast<std::uint8_t>((StepOf(s.charge_ms) * 255 + kChargeStep - 1) / kChargeStep));
        for (const float m : s.at) Put16(b, Dm(m));
    }
    return b;
}

std::vector<Done> Shrines::Take(std::span<const std::uint8_t> body) {
    if (body.size() < kLeastBody) return {};
    const std::vector<Shrine> had = std::exchange(up_, {});
    std::vector<Done> grew;
    for (std::size_t k = 0; k < kBoons; ++k) {
        const std::uint8_t now = std::min(body[k], CapOf(k));
        if (heard_ && now > levels_[k]) {
            Done d;
            d.level = now;
            d.shrine.boon = static_cast<Boon>(k);
            for (const Shrine& s : had) {
                if (s.boon == d.shrine.boon) {
                    d.shrine = s;
                    d.players = s.inside;
                }
            }
            grew.push_back(d);
        }
        levels_[k] = now;
    }
    heard_ = true;
    for (std::size_t i = 0; i < body[5] && i < kMost && body.size() >= kLeastBody + (i + 1) * kShrineBytes; ++i) {
        const auto b = body.subspan(kLeastBody + i * kShrineBytes, kShrineBytes);
        const std::size_t kind = b[1] & 7u;
        if (kind >= kBoons || CapOf(kind) == 0 || (b[1] & 0xf8u) != 0) continue;  // (a newer game's kind)
        Shrine s;
        s.serial = b[0];
        s.boon = static_cast<Boon>(kind);
        s.inside = b[2];
        s.at = {Metres(b, 4), Metres(b, 6), Metres(b, 8)};
        s.charge_ms = std::uint32_t{b[3]} * kChargeStep / 255 * kFullMs / kChargeStep;  // (the step's low end)
        for (const Shrine& h : had) {
            if (h.serial != s.serial) continue;
            if (StepOf(h.charge_ms) == StepOf(s.charge_ms)) s.charge_ms = h.charge_ms;  // (ours, finer)
            // Nobody inside and it falls at its owner: the hold is over there.
            if (s.inside == 0) s.empty_ms = s.charge_ms < h.charge_ms && h.inside == 0 ? kHoldMs : h.empty_ms;
        }
        s.charge_ms = std::min(s.charge_ms, kFullMs - 1);
        up_.push_back(s);
    }
    return grew;
}

unsigned Shrines::Total() const {
    unsigned n = 0;
    for (const std::uint8_t l : levels_) n += l;
    return n;
}

unsigned PercentOf(const Shrine& s) {
    return std::min(s.charge_ms / (kFullMs / 100), 99u);
}

const Shrine* ForLine(std::span<const Shrine> standing, const std::optional<Point>& link) {
    const Shrine* best = nullptr;
    float best_m = kNearLineM;
    if (link) {
        for (const Shrine& s : standing) {
            const float d = CoopRogueProp::Flat(s.at, *link);
            if (d <= best_m) {
                best = &s;
                best_m = d;
            }
        }
    }
    if (best != nullptr) return best;
    for (const Shrine& s : standing) {
        if (PercentOf(s) != 0 && (best == nullptr || s.charge_ms > best->charge_ms)) best = &s;
    }
    return best;
}

}  // namespace CoopRogueShrine
