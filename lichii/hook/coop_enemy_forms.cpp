// SPDX-License-Identifier: GPL-3.0-or-later
//
// Enemy forms, the pure part (coop_enemy_forms.h).

#include "coop_enemy_forms.h"

#include <cmath>

namespace CoopEnemyForms {

std::optional<std::string_view> FormActorFor(std::string_view enemy, const std::set<std::string>& pack_forms) {
    for (const Form& f : kForms) {
        if (f.enemy == enemy && pack_forms.contains(std::string(f.actor))) {
            return f.actor;
        }
    }
    return std::nullopt;
}

std::set<std::string> PackFormsIn(std::string_view manifest) {
    // tools/puppet_pack/build.py: "forms": [{"actor": "CoopForm_<Enemy>", "from": ..., ...}], only in a pack made
    // with --enemy-forms. A name counts only after the "forms" key (the same name nowhere else in the manifest).
    std::set<std::string> out;
    const std::size_t key = manifest.find("\"forms\"");
    if (key == std::string_view::npos) {
        return out;
    }
    const std::string_view rest = manifest.substr(key);
    for (const Form& f : kForms) {
        const std::string quoted = "\"" + std::string(f.actor) + "\"";
        if (rest.find(quoted) != std::string_view::npos) {
            out.insert(std::string(f.actor));
        }
    }
    return out;
}

bool HoldToggle::Step(bool held, std::uint64_t now_ms) {
    if (!held) {
        since_ms_.reset();
        fired_ = false;
        return false;
    }
    if (!since_ms_) {
        since_ms_ = now_ms;
    }
    if (!fired_ && now_ms - *since_ms_ >= kHoldMs) {
        fired_ = true;
        return true;
    }
    return false;
}

std::optional<Move> Driver::Step(const Pad& pad, const std::array<float, 3>& at, std::uint64_t now_ms) {
    if (retry_) {
        asked_ = retry_;
        retry_.reset();
        return asked_;
    }
    // A or B starts a move even while the stick is held; a move asked while an attack or a sink still plays is
    // only the next press (the game's own verb ends the swing; kAttackMs keeps a walk from cutting it).
    if (pad.sink && now_ms >= busy_until_ms_) {
        Move m;
        m.verb = sunk_ ? verb::kAppear : verb::kDisappear;
        asked_ = m;
        return asked_;
    }
    if (sunk_) {
        return std::nullopt;  // under the ground: only A brings it up (the game's Stalchild walks only above)
    }
    if (pad.attack && now_ms >= busy_until_ms_) {
        Move m;
        m.verb = verb::kBasicAttack;
        m.start_over = moving_ == verb::kBasicAttack;
        asked_ = m;
        return asked_;
    }
    if (now_ms < busy_until_ms_) {
        return std::nullopt;
    }
    const float length = std::sqrt(pad.stick_x * pad.stick_x + pad.stick_y * pad.stick_y);
    if (length < kDeadZone) {
        if (moving_ == verb::kWait) {
            return std::nullopt;
        }
        asked_ = Move{};
        return asked_;
    }
    // The stick on the camera's ground plane: forward is the camera's yaw, right is a quarter turn clockwise.
    const float yaw = pad.camera_yaw + std::atan2(pad.stick_x, pad.stick_y);
    Move m;
    m.verb = length >= kRunAt ? verb::kRun : verb::kWalk;
    m.place = std::array<float, 3>{at[0] + kStrideM * std::sin(yaw), at[1], at[2] + kStrideM * std::cos(yaw)};
    asked_ = m;
    return asked_;
}

void Driver::Answer(bool taken, std::uint64_t now_ms) {
    if (!asked_) {
        return;
    }
    if (!taken) {
        retry_ = asked_;
        asked_.reset();
        return;
    }
    moving_ = asked_->verb;
    if (asked_->verb == verb::kBasicAttack) {
        busy_until_ms_ = now_ms + kAttackMs;
    } else if (asked_->verb == verb::kDisappear || asked_->verb == verb::kAppear) {
        sunk_ = asked_->verb == verb::kDisappear;
        busy_until_ms_ = now_ms + kSinkMs;
    }
    asked_.reset();
}

std::string_view LeaveName(Leave l) {
    switch (l) {
    case Leave::none: return "none";
    case Leave::button: return "the form button";
    case Leave::link_dead: return "Link's life ran out";
    case Leave::form_gone: return "the form's actor went";
    case Leave::do_action: return "a door, ladder, crawlspace or talk";
    case Leave::event: return "an event";
    case Leave::scene: return "a scene change";
    case Leave::void_out: return "a void out";
    case Leave::switch_off: return "forms turned off";
    }
    return "?";
}

Leave LeaveFor(const World& w) {
    // Order: what the game does to Link first (his death, the void, the scene, an event), then the player's own.
    if (!w.switch_on) {
        return Leave::switch_off;
    }
    if (w.link_life && *w.link_life <= 0) {
        return Leave::link_dead;
    }
    if (w.void_out) {
        return Leave::void_out;
    }
    if (w.scene_changed) {
        return Leave::scene;
    }
    if (w.event) {
        return Leave::event;
    }
    if (!w.form_live) {
        return Leave::form_gone;
    }
    if (SendsBackToLink(w.do_action)) {
        return Leave::do_action;
    }
    if (w.toggle) {
        return Leave::button;
    }
    return Leave::none;
}

NoStart CanStart(const StartWorld& w) {
    if (!w.switch_on) {
        return NoStart::switch_off;
    }
    if (!w.form_in_pack) {
        return NoStart::not_in_pack;
    }
    if (!w.link_life || *w.link_life <= 0) {
        return NoStart::dead;
    }
    if (w.event) {
        return NoStart::event;
    }
    if (w.menu) {
        return NoStart::menu;
    }
    if (!w.on_ground) {
        return NoStart::in_air;
    }
    if (!w.child) {
        return NoStart::adult;
    }
    return NoStart::none;
}

std::string_view NoStartName(NoStart n) {
    switch (n) {
    case NoStart::none: return "none";
    case NoStart::switch_off: return "forms are off";
    case NoStart::not_in_pack: return "the puppet pack has no form actor (made before forms, or with them off)";
    case NoStart::event: return "an event";
    case NoStart::menu: return "a menu";
    case NoStart::in_air: return "not on the ground";
    case NoStart::adult: return "adult Link (the Stalchild is the child's form)";
    case NoStart::dead: return "no life";
    }
    return "?";
}

}  // namespace CoopEnemyForms
