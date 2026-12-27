// SPDX-License-Identifier: GPL-3.0-or-later
// Heroes vs Villains: our own Navi not drawn while we are a spirit (CoopHvSpirit::HidesOurNavi). Only her picture: the
// two model bits our Link is hidden by (CoopEnemyForms::BodyHide, actor + 0x4ac). Her actor, her AI, her place and her
// targets go on, so the lock-on, NAVI_SAMPLE and NAVI_STATE read her as before. Her halo is an effect, not the model:
// NaviGlowFrame (hookshot/src/coop_hookshot.cpp) lists it black, which an additive effect shows as nothing.
#pragma once

#include <cstdint>

#include "coop_char_colours.h"
#include "coop_enemy_forms.h"
#include "coop_puppet.h"

namespace CoopHvNavi {

class Hide {
public:
    enum class Did : std::uint8_t { nothing, hidden, shown };

    // One frame on the calc thread. `navi`: our live Npc_Navi (0: none). Hidden each frame, as the game may show her
    // again itself; a new Navi after a load has the game's own bits, so nothing is given back to the old one.
    Did Frame(CoopPuppet::Guest& guest, std::uint64_t navi, bool want) {
        if (navi != navi_) {
            navi_ = 0;
            bits_.Reset();
        }
        const std::uint64_t at = navi + CoopCharColours::kActorFlags;
        if (want) {
            std::uint32_t before = 0;
            if (navi == 0 || !guest.Fetch32(at, 0, CoopEnemyForms::BodyHide::kBits, &before)) return Did::nothing;
            bits_.Hidden(before);
            const bool first = navi_ == 0;
            navi_ = navi;
            return first ? Did::hidden : Did::nothing;
        }
        if (navi_ == 0) return Did::nothing;
        if (const std::uint32_t back = bits_.Ours(); back != 0 && !guest.Fetch32(at, back, 0, nullptr)) {
            return Did::nothing;  // (asked again next frame)
        }
        bits_.Reset();
        navi_ = 0;
        return Did::shown;
    }
    bool Held() const { return navi_ != 0; }

private:
    CoopEnemyForms::BodyHide bits_;
    std::uint64_t navi_ = 0;  // the Navi we hid (0: none)
};

}  // namespace CoopHvNavi
