// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Link-side rows' pure rules (coop_rogue_effects_link.h).
#include "coop_rogue_effects_link.h"

#include <algorithm>
#include <utility>

namespace CoopRogueEffectsLink {
namespace {

namespace ra = CoopRogueArsenal;

std::uint32_t Permille(std::uint32_t ms, std::uint32_t permille) {
    return static_cast<std::uint32_t>(static_cast<std::uint64_t>(ms) * permille / 1000);
}

}  // namespace

std::uint32_t Mods::Cooldown(std::uint32_t ms) const {
    return Permille(ms, haste_permille);
}

std::uint32_t Mods::MakePermille() const {
    return Permille(haste_permille, bloom_permille);
}

Loadout::Owned* Loadout::Find(std::string_view id) {
    for (Owned& o : owned_) {
        if (o.row->id == id) {
            return &o;
        }
    }
    return nullptr;
}

const Loadout::Owned* Loadout::Find(std::string_view id) const {
    for (const Owned& o : owned_) {
        if (o.row->id == id) {
            return &o;
        }
    }
    return nullptr;
}

Loadout::Armed Loadout::Arm(std::string_view id, int level) {
    const Row* row = ra::Find(id);
    if (row == nullptr) {
        return Armed::unknown;
    }
    if (row->block == ra::Block::make) {
        return Armed::make;
    }
    if (!row->live) {
        return Armed::not_live;
    }
    if (Owned* o = Find(id)) {
        o->level = ra::ClampLevel(*row, level);  // (its timer runs on)
        return Armed::ok;
    }
    owned_.push_back(Owned{row, ra::ClampLevel(*row, level), std::nullopt});
    return Armed::ok;
}

void Loadout::Disarm() {
    owned_.clear();
    wave_ = false;
    if (ward_on_) {
        ward_until_ = 0;  // ends at the next Step
    }
}

int Loadout::Level(std::string_view id) const {
    const Owned* o = Find(id);
    return o == nullptr ? 0 : o->level;
}

Mods Loadout::mods() const {
    Mods m;
    for (const Owned& o : owned_) {
        const Row& r = *o.row;
        if (r.id == "might") {
            m.might_pct = ra::At(r, r.pct, o.level);
        } else if (r.id == "fortitude") {
            m.fortitude_pct = ra::At(r, r.amount, o.level);
        } else if (r.id == "haste") {
            m.haste_permille = ra::At(r, r.amount, o.level);
        } else if (r.id == "bloom") {
            m.bloom_extra = ra::At(r, r.count, o.level);
            m.bloom_permille = ra::At(r, r.amount, o.level);
        } else if (r.id == "heart_vessel") {
            m.vessel_quarters = static_cast<std::int32_t>(ra::At(r, r.amount, o.level)) * 4;
        } else if (r.id == "magic_font") {
            m.font_pct = ra::At(r, r.amount, o.level);
            m.font_every_ms = ra::At(r, r.cooldown_ms, o.level);
        }
    }
    return m;
}

std::string Loadout::Show() const {
    std::string out;
    for (const Owned& o : owned_) {
        out += (out.empty() ? "" : ", ") + std::string(o.row->id) + " " + std::to_string(o.level);
    }
    return out;
}

void Loadout::Rearm(std::uint64_t now_ms) {
    for (Owned& o : owned_) {
        o.last = now_ms;
    }
    font_last_ = now_ms;
    if (ward_on_) {
        ward_until_ = 0;  // ends at the next Step (its look went with the scene)
    }
}

bool Loadout::Due(const Owned& o, std::uint64_t now_ms, std::uint32_t cooldown) const {
    return !o.last || now_ms - *o.last >= cooldown;
}

void Loadout::StartWard(Orders& out, std::uint64_t now_ms, std::uint32_t ms) {
    if (ms == 0) {
        return;
    }
    ward_until_ = std::max(ward_on_ ? ward_until_ : 0, now_ms + ms);
    ward_on_ = true;
    out.ward_up_ms = static_cast<std::uint32_t>(ward_until_ - now_ms);
    out.ward_end = false;
}

Orders Loadout::Step(std::uint64_t now_ms, const Hold& hold, const std::optional<Vitals>& vitals) {
    Orders out;
    const Mods m = mods();
    // A ward up ends on its time, held or not.
    if (ward_on_ && now_ms >= ward_until_) {
        ward_on_ = false;
        ward_until_ = 0;
        out.ward_end = true;
    }
    std::optional<Vitals> v = vitals;
    if (v && v->max <= 0) {
        v.reset();  // (no Life component read: nothing written)
    }
    if (hold.Any()) {
        return out;  // (a held wave's gift waits; a Heart Vessel never fills a downed Link)
    }
    // Heart Vessel: what is in force follows the level (filled on the pick), and goes when the row goes.
    if (v && m.vessel_quarters != vessel_target_) {
        if (m.vessel_quarters > vessel_target_) {
            const std::int32_t add = std::clamp(m.vessel_quarters - vessel_target_, 0, kMostQuarters - v->max);
            v->max += add;
            vessel_ += add;
            v->life = v->max;
            out.lines.push_back("heart_vessel: " + std::to_string(add) + " quarter(s) more, max " +
                                std::to_string(v->max) + ", filled");
        } else {
            const std::int32_t back = std::min(vessel_, vessel_target_ - m.vessel_quarters);
            const std::int32_t to = std::max(kLeastQuarters, v->max - back);
            vessel_ -= v->max - std::min(v->max, to);
            v->max = std::min(v->max, to);
            v->life = std::min(v->life, v->max);
            out.lines.push_back("heart_vessel: max back to " + std::to_string(v->max));
        }
        if (m.vessel_quarters == 0) {
            vessel_ = 0;
        }
        vessel_target_ = m.vessel_quarters;
        out.max = v->max;
        out.life = v->life;
    }
    for (Owned& o : owned_) {
        const Row& r = *o.row;
        if (r.id == "nayrus_ward") {
            if (Due(o, now_ms, m.Cooldown(ra::At(r, r.cooldown_ms, o.level)))) {
                o.last = now_ms;
                StartWard(out, now_ms, ra::At(r, r.amount, o.level));
                out.lines.push_back("nayrus_ward: up " + std::to_string(ra::At(r, r.amount, o.level)) + " ms (level " +
                                    std::to_string(o.level) + ")");
            }
        } else if (r.id == "fairys_favor") {
            if (!v || v->life <= 0 || v->life >= v->max || !Due(o, now_ms, m.Cooldown(ra::At(r, r.cooldown_ms, o.level)))) {
                continue;  // (full: it waits, the timer kept ready)
            }
            o.last = now_ms;
            const std::int32_t heal =
                std::min<std::int32_t>(static_cast<std::int32_t>(ra::At(r, r.amount, o.level)), v->max - v->life);
            v->life += heal;
            out.life = v->life;
            out.keys.push_back(v->life >= v->max ? kHealFullKey : kHealKey);
            out.lines.push_back("fairys_favor: +" + std::to_string(heal) + " quarter(s), life " +
                                std::to_string(v->life) + " of " + std::to_string(v->max));
        }
    }
    if (std::exchange(wave_, false)) {
        if (const Owned* o = Find("great_fairys_gift")) {
            const Row& r = *o->row;
            out.keys.push_back(kMagicFullKey);
            out.keys.push_back(kGiftKey);
            std::string what = "great_fairys_gift: wave";
            if (v && v->mp && v->mp_max && *v->mp_max > 0) {
                const auto add = std::max<std::int32_t>(
                    1, static_cast<std::int32_t>(static_cast<std::int64_t>(*v->mp_max) * ra::At(r, r.amount, o->level) / 100));
                const std::int32_t to = std::min(*v->mp_max, *v->mp + add);
                if (to != *v->mp) {
                    v->mp = to;
                    out.mp = to;
                }
                what += ", magic " + std::to_string(*v->mp) + " of " + std::to_string(*v->mp_max);
            } else {
                what += ", no magic to fill";
            }
            const std::uint32_t ward = ra::At(r, r.ward_ms, o->level);
            if (ward != 0) {
                StartWard(out, now_ms, ward);
                what += ", ward " + std::to_string(ward) + " ms";
            }
            out.lines.push_back(what);
        }
    }
    if (m.font_every_ms != 0) {
        if (!font_last_) {
            font_last_ = now_ms;  // (counts from its pick)
        } else if (now_ms - *font_last_ >= m.font_every_ms) {
            font_last_ = now_ms;
            if (v && v->mp && v->mp_max && *v->mp_max > 0 && *v->mp < *v->mp_max) {
                const auto add = std::max<std::int32_t>(
                    1, static_cast<std::int32_t>(static_cast<std::int64_t>(*v->mp_max) * m.font_pct / 100));
                v->mp = std::min(*v->mp_max, *v->mp + add);
                out.mp = v->mp;
            }
        }
    } else {
        font_last_.reset();
    }
    return out;
}

std::int32_t Taken(std::int32_t sum, std::uint32_t pct, std::int32_t& carry) {
    if (sum <= 0 || pct == 100) {
        return sum;
    }
    const std::int64_t total = static_cast<std::int64_t>(sum) * pct + std::clamp(carry, 0, 99);
    carry = static_cast<std::int32_t>(total % 100);
    return static_cast<std::int32_t>(std::min<std::int64_t>(total / 100, 2147483647));
}

}  // namespace CoopRogueEffectsLink
