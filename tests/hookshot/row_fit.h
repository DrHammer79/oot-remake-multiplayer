// SPDX-License-Identifier: GPL-3.0-or-later
// menu-cut-texts: no row of a co-op tab is cut. What the - page's list draws of every row (CoopPauseTab::MenuLines cuts
// what is past a row's room with "..."), in every language we ship.
#pragma once
#include <doctest/doctest.h>

#include <string>

#include "coop_i18n.h"
#include "coop_pause_menu.h"
#include "coop_pause_tab.h"

namespace RowFit {

inline bool EndsCut(const std::string& s) { return s.size() >= 3 && s.compare(s.size() - 3, 3, "...") == 0; }

inline void NothingCut(const CoopPauseMenu::View& v, const std::string& where) {
    for (const char* code : {"en", "zh-Hans", "zh-Hant"}) {
        CoopI18n::ForceLanguage(code);
        INFO(where << " " << code);
        for (int top = 0; top < static_cast<int>(v.rows.size()); ++top) {
            const auto list = CoopPauseTab::MenuLines(v, 0, top, false, 1);
            const int i = list.rows[1];
            if (i < 0) continue;
            const auto& r = v.rows[static_cast<std::size_t>(i)];
            const std::string said = r.own_name ? r.name : CoopI18n::Tr(r.name);
            CHECK_MESSAGE((!EndsCut(list.lines[1].name) || EndsCut(said)), said);
            const std::string value = r.own_value ? r.value : CoopI18n::Tr(r.value);
            CHECK_MESSAGE((!EndsCut(list.lines[1].value) || EndsCut(value)), value);
        }
    }
    CoopI18n::ForceLanguage(nullptr);
}

}  // namespace RowFit
