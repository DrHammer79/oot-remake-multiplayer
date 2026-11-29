// SPDX-License-Identifier: GPL-3.0-or-later
// Enemy forms' strip, the pure part (coop_enemy_forms_ui.h).
#include "coop_enemy_forms_ui.h"

#include <algorithm>
#include <cmath>

namespace CoopEnemyFormsUi {

std::vector<Entry> StripEntries(const std::vector<Entry>& kinds, const std::set<std::string>& pack_forms,
                                const UnlockedFn& unlocked) {
    std::vector<Entry> out{Entry{}};
    for (const Entry& k : kinds) {
        if (k.IsLink() || k.actor.empty() || pack_forms.count(std::string(k.actor)) == 0) {
            continue;
        }
        if (!unlocked || !unlocked(k.enemy)) {
            continue;
        }
        if (std::find_if(out.begin(), out.end(), [&](const Entry& e) { return e.enemy == k.enemy; }) != out.end()) {
            continue;
        }
        out.push_back(k);
    }
    return out;
}

std::string NameLabel(const Entry& e) {
    return e.IsLink() ? std::string() : std::string(e.enemy) + "_Name";
}

std::string ShownName(const Entry& e) {
    if (e.IsLink()) {
        return "Link";
    }
    constexpr std::string_view kPrefix = "CoopForm_";
    std::string_view a = e.actor.empty() ? e.enemy : e.actor;
    if (a.substr(0, kPrefix.size()) == kPrefix) {
        a.remove_prefix(kPrefix.size());
    } else if (a.substr(0, 6) == "Enemy_") {
        a.remove_prefix(6);
    }
    return std::string(a);
}

std::string BannerLine(const std::vector<Entry>& entries, std::size_t cursor) {
    return BannerLine(entries, cursor, nullptr);
}

std::string BannerLine(const std::vector<Entry>& entries, std::size_t cursor,
                       const std::function<std::string(std::string_view)>& word) {
    if (cursor >= entries.size()) {
        return {};
    }
    const auto shown = [&](const Entry& e) {
        const std::string en = ShownName(e);
        return word ? word(en) : en;
    };
    std::string line;
    if (cursor > 0) {
        line += shown(entries[cursor - 1]) + "  ";
    }
    line += "[ " + shown(entries[cursor]) + " ]";
    if (cursor + 1 < entries.size()) {
        line += "  " + shown(entries[cursor + 1]);
    }
    line += "  " + std::to_string(cursor + 1) + "/" + std::to_string(entries.size());
    return line;
}

std::size_t IndexOf(const std::vector<Entry>& entries, std::string_view enemy) {
    if (enemy.empty()) {
        return 0;
    }
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].enemy == enemy) {
            return i;
        }
    }
    return 0;
}

bool Strip::Move(int step, std::size_t count) {
    const std::size_t was = cursor_;
    if (step < 0 && cursor_ > 0) {
        --cursor_;
    } else if (step > 0 && cursor_ + 1 < count) {
        ++cursor_;
    }
    return cursor_ != was;
}

void Strip::Close() {
    open_ = false;
    held_dir_ = Dir::none;
    stick_out_ = false;
}

Strip::Out Strip::Step(const StripPad& p, std::uint64_t now_ms, bool armed, std::size_t count, bool in_form,
                       std::size_t current) {
    Out o;
    count = std::max<std::size_t>(count, 1);  // (Link is always there)
    if (!in_form || current >= count) {
        current = 0;
    }
    // Whether slot c is what the player is now (no pick for it).
    const auto is_now = [&](std::size_t c) { return in_form ? c != 0 && c == current : c == 0; };
    if (cursor_ >= count) {
        cursor_ = count - 1;
    }
    if (!armed) {
        if (open_) {
            Close();
            o.closed = true;
        }
        since_ms_.reset();
        spent_ = p.down;  // a hold that began (or went on) unarmed is never counted
        ours_ = false;
        o.down_to_game = p.down;
        return o;
    }
    if (!p.down) {
        if (open_) {
            o.closed = true;
            if (!is_now(cursor_)) {
                o.pick = cursor_;
            }
            Close();
        } else if (since_ms_ && !spent_ && in_form) {
            o.pick = 0;  // a tap in a form: back to Link
        }
        since_ms_.reset();
        spent_ = false;
        ours_ = false;
        return o;
    }
    if (!since_ms_) {
        since_ms_ = now_ms;
    }
    if (!open_ && !spent_ && now_ms - *since_ms_ >= kOpenMs) {
        spent_ = true;
        if (count >= 2) {
            open_ = true;
            ours_ = true;
            o.opened = true;
            cursor_ = current;
            // What is already held when it opens does not step: a new press does.
            held_dir_ = p.left != p.right ? (p.left ? Dir::left : Dir::right) : Dir::none;
            next_repeat_ms_ = now_ms + kRepeatFirstMs;
            stick_out_ = std::fabs(p.stick_x) >= kStickOn;
            cancel_held_ = p.cancel;
        } else if (in_form) {
            o.pick = 0;  // in a form with nothing else to take: the hold is back to Link
            ours_ = true;
        }
    }
    const bool cancel_press = p.cancel && !cancel_held_;
    cancel_held_ = p.cancel;
    if (open_ && cancel_press) {
        Close();
        o.closed = true;
    } else if (open_) {
        int step = 0;
        const Dir d = p.left != p.right ? (p.left ? Dir::left : Dir::right) : Dir::none;
        if (d != held_dir_) {
            held_dir_ = d;
            if (d != Dir::none) {
                step = d == Dir::left ? -1 : 1;
                next_repeat_ms_ = now_ms + kRepeatFirstMs;
            }
        } else if (d != Dir::none && now_ms >= next_repeat_ms_) {
            step = d == Dir::left ? -1 : 1;
            next_repeat_ms_ = now_ms + kRepeatMs;
        }
        const float x = std::fabs(p.stick_x);
        if (!stick_out_ && x >= kStickOn) {
            stick_out_ = true;
            if (step == 0) {
                step = p.stick_x < 0 ? -1 : 1;
            }
        } else if (stick_out_ && x < kStickOff) {
            stick_out_ = false;
        }
        if (step != 0) {
            o.moved = Move(step, count);
        }
    }
    o.open = open_;
    o.cursor = cursor_;
    o.eat = ours_;
    // Plain Link: the game's until the strip took the hold. In a form the pad is the form's.
    o.down_to_game = !in_form && !ours_;
    return o;
}

}  // namespace CoopEnemyFormsUi
