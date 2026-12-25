// SPDX-License-Identifier: GPL-3.0-or-later
// One place that decides how much text a native row, button or caption holds (the game's text panes have a fixed
// width and a proportional font): the rows used to be cut by BYTES (coop_pause_tab.cpp Fit/FitWidth/FitTo,
// coop_title_native.cpp Fit) or by code points (the microphone's name), which let a run of wide letters ("WWWWWWWW"),
// wide scripts counted as one letter (a 28-character Korean microphone name) and, in Wrap, a cut inside a
// multi-byte letter (a Chinese line has no spaces) run past the pane or show a broken letter.
//
// A text's width is counted in half-letters: an ordinary letter is 2, the widest letters of the game's font (W, @, %)
// are 3, a wide script's character (CJK, kana, hangul, fullwidth forms) is 4. A
// budget of `n` letters is 2 * n half-letters, so every text that fitted before still fits and the byte limit is kept
// as well (the pane's text buffer): a cut text is never longer than before. Logic only: tests/hookshot/text_fit_test.cpp.
#pragma once

#include <algorithm>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace CoopTextFit {

// The code point that starts at s[at] and how many bytes it takes (a broken byte counts as one letter of 1 byte).
inline std::uint32_t Decode(std::string_view s, std::size_t at, std::size_t* bytes) {
    const unsigned char c = static_cast<unsigned char>(s[at]);
    std::size_t n = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
    if (at + n > s.size()) n = 1;
    std::uint32_t cp = n == 1 ? c : c & (0xFF >> (n + 1));
    for (std::size_t i = 1; i < n; ++i) {
        const unsigned char d = static_cast<unsigned char>(s[at + i]);
        if ((d & 0xC0) != 0x80) {
            n = 1, cp = c;
            break;
        }
        cp = (cp << 6) | (d & 0x3F);
    }
    *bytes = n;
    return cp;
}

// Half-letters one code point takes.
inline int Half(std::uint32_t cp) {
    if (cp == 'W' || cp == '@' || cp == '%') return 3;
    const bool wide = (cp >= 0x1100 && cp <= 0x115F) || (cp >= 0x2E80 && cp <= 0xA4CF) || (cp >= 0xAC00 && cp <= 0xD7A3) ||
                      (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFE30 && cp <= 0xFE6F) || (cp >= 0xFF00 && cp <= 0xFF60) ||
                      (cp >= 0xFFE0 && cp <= 0xFFE6) || (cp >= 0x20000 && cp <= 0x3FFFD);
    return wide ? 4 : 2;
}

// The width of `s`, in half-letters.
inline std::size_t Halves(std::string_view s) {
    std::size_t w = 0;
    for (std::size_t at = 0, n = 1; at < s.size(); at += n) w += static_cast<std::size_t>(Half(Decode(s, at, &n)));
    return w;
}

// The longest start of `s` (a whole number of letters) that holds at most `bytes` bytes and `halves` half-letters.
inline std::size_t PrefixEnd(std::string_view s, std::size_t bytes, std::size_t halves) {
    std::size_t end = 0, w = 0;
    for (std::size_t at = 0, n = 1; at < s.size(); at += n) {
        const int h = Half(Decode(s, at, &n));
        if (at + n > bytes || w + static_cast<std::size_t>(h) > halves) break;
        w += static_cast<std::size_t>(h);
        end = at + n;
    }
    return end;
}

// `t` as it is when it holds at most `n` bytes and `n` letters of width, else its start and "..." (also within both).
inline std::string Fit(const std::string& t, std::size_t n) {
    if (t.size() <= n && Halves(t) <= 2 * n) return t;
    if (n <= 3) return std::string();
    return t.substr(0, PrefixEnd(t, n - 3, 2 * n - 6)) + "...";
}

// `head` + `tail` in `n` letters (and bytes) as Fit counts them, the tail kept whole: whole when both fit, else the head
// cut (Fit's "...") before the tail. "" when the tail leaves no room for a head of 4 letters (the caller picks what
// shows then). One rule for every text that ends in a tag the player must read whole: a list heading's page line
// (CoopListPages::Heading), a setting's " (restart)" (menu-restart-c41: the tag was taken from a fixed budget and cut
// "Intel shader compiles" where it fitted in 0.11.12).
inline std::string FitTail(const std::string& head, const std::string& tail, std::size_t n) {
    const std::string whole = head + tail;
    if (whole.size() <= n && Halves(whole) <= 2 * n) return whole;
    const std::size_t tail_bytes = tail.size(), tail_halves = Halves(tail);
    if (tail_bytes + 4 > n || tail_halves + 8 > 2 * n) return std::string();
    const std::string cut = Fit(head, std::min(n - tail_bytes, (2 * n - tail_halves) / 2));
    return cut.empty() ? std::string() : cut + tail;
}

// What a text pane shows of `words` that end in `tail` (kept whole; "" or not its end: none), for the width fit
// (coop_pause_tab_module.cpp FitPut): `brief`, when `use_brief`, takes the tail's place (a shorter tag that says the
// same: a setting's " *" for " (restart)", as 0.11.12 showed it); `n` the letter budget (0: whole). Never "" for words
// that are not: a tail too long for `n` gives way to the plain cut.
inline std::string FitShown(const std::string& words, const std::string& tail, const std::string& brief, bool use_brief,
                            std::size_t n) {
    const bool tailed = !tail.empty() && words.size() >= tail.size() &&
                        words.compare(words.size() - tail.size(), tail.size(), tail) == 0;
    if (!tailed) return n != 0 ? Fit(words, n) : words;
    const std::string head = words.substr(0, words.size() - tail.size());
    const std::string& end = use_brief && !brief.empty() ? brief : tail;
    if (n == 0) return head + end;
    const std::string kept = FitTail(head, end, n);
    return kept.empty() ? Fit(head + end, n) : kept;
}

// The letter budget (for Fit) that makes `shown`, drawn `drawn` wide by the game, fit its box `box` wide
// (menu-polish-01113: a count of letters alone cannot know a proportional font: "Co-op came with the game" is 24
// letters and ran past its button). The drawn width scaled down to the box, always at least a letter shorter than now,
// never below 4 (one letter and "..."); 0 when it fits already, or there is nothing to cut.
inline std::size_t LettersForWidth(const std::string& shown, float drawn, float box) {
    if (!(box > 0.0f) || !(drawn > box)) return 0;
    const std::size_t now = (Halves(shown) + 1) / 2;
    if (now <= 4) return 0;
    std::size_t n = static_cast<std::size_t>(static_cast<float>(now) * box / drawn);
    if (n >= now) n = now - 1;
    return n < 4 ? 4 : n;
}

// The end of the first line of `t` from `at`, for a line of `n` letters: the last space that fits, else the letter
// before the one that does not (never inside a letter; at least one letter, so a loop always moves on).
inline std::size_t LineEnd(const std::string& t, std::size_t at, std::size_t n) {
    const std::size_t end = at + PrefixEnd(std::string_view(t).substr(at), n, 2 * n);
    if (end >= t.size() || t[end] == ' ') return end > at ? end : std::min(t.size(), at + 1);
    const std::size_t space = t.rfind(' ', end);
    if (space != std::string::npos && space > at) return space;
    if (end > at) return end;
    std::size_t k = 1;
    Decode(t, at, &k);
    return at + k;
}

// A list row's words (PaOptionBtnLevel_00: the name T_Option_00, the value T_Text_00, both the font "Normal" at 54,
// scale 1; tools/puppet_pack/tests/test_coop_menu.py reads it), in the row's own units. The game's kept width of a text
// pane (+0x13c) cannot be used for them: it is 0 on the name, and on the value it stays 90 whatever words we set ("Off",
// "Private" and "1/4  This network" all read 90.0). A scale learned on it was up to five times too small, so no
// name was ever cut (A386: a name of 16 W ran over the row's value). kRowScale is measured on the game's picture: units
// for each hundredth of an em of the font (CoopNativeUi::Width); 0.60 to 0.61 on five rows.
inline constexpr float kRowScale = 0.61f;
inline constexpr float kRowNameRoom = 908.0f;    // the name's own pane, up to the value's box
inline constexpr float kRowLineRoom = 1640.0f;   // a line nobody picks (a note, a heading): on up to the row's right arrow
inline constexpr float kRowValueRoom = 760.0f;   // inside the value's box frame (807)
inline constexpr float kRowArrowRoom = 618.0f;   // between the value's two arrows

// The - page's title (T_Name_00: 824 of its layout's units, drawn at 0.545 of them for each hundredth of an em, measured
// on the picture), as a room in the row's units, so that FitRow's one scale serves it.
inline constexpr float kTitleRoom = 824.0f * kRowScale / 0.545f;
// (`boxed`: the row has a value, or can be picked: the focus frame shows the value's box on it, value or not)
inline constexpr float RowRoom(bool name, bool boxed, bool arrows) {
    if (name) return boxed ? kRowNameRoom : kRowLineRoom;
    return arrows ? kRowArrowRoom : kRowValueRoom;
}

// `words` as they are when `width` (hundredths of an em: CoopNativeUi::Width) times kRowScale is within `room`; else
// their start and "...". A `tail` they end in stays whole, or its `brief` form when that is shorter (FitShown's rule),
// and the words before it are cut; a tail that leaves no room for a letter gives way to the plain cut.
template <typename WidthOf>
std::string FitRow(const std::string& words, const std::string& tail, const std::string& brief, float room, WidthOf width) {
    const auto fits = [&](const std::string& t) { return static_cast<float>(width(t)) * kRowScale <= room; };
    if (fits(words)) return words;
    const bool tailed = !tail.empty() && words.size() > tail.size() &&
                        words.compare(words.size() - tail.size(), tail.size(), tail) == 0;
    std::string head = tailed ? words.substr(0, words.size() - tail.size()) : words;
    const std::string end = !tailed ? std::string() : brief.empty() ? tail : brief;
    if (tailed && fits(head + end)) return head + end;
    // (cut once already by its letters: one "..." is enough)
    if (head.size() > 3 && head.compare(head.size() - 3, 3, "...") == 0) head.resize(head.size() - 3);
    std::size_t kept = 0;
    for (std::size_t at = 0, n = 1; at < head.size(); at += n) {
        Decode(head, at, &n);
        if (!fits(head.substr(0, at + n) + "..." + end)) break;
        kept = at + n;
    }
    if (kept == 0 && tailed) return FitRow(words, std::string(), std::string(), room, width);
    return head.substr(0, kept) + "..." + end;
}

}  // namespace CoopTextFit
