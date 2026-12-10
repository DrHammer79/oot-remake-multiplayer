// design-native-tabs-redesign P1: the frame's table and its pure code (coop_tab_layout.h).
#include "../../hookshot/src/coop_tab_layout.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace CoopTabLayout;

static int g_fail = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #c); \
            ++g_fail;                                                    \
        }                                                                \
    } while (0)

static bool Inside(const Rect& r, const Rect& o) {
    return r.Left() >= o.Left() && r.Right() <= o.Right() && r.Bottom() >= o.Bottom() && r.Top() <= o.Top();
}

static void TableRules() {
    // every slot, FOOT, NOTE, foot line and key icon inside PANEL, margins >= 100 (y) / 200 (x), equal each side
    for (int i = 0; i < kSlots; ++i) {
        const Rect& s = kSlotRects[static_cast<std::size_t>(i)];
        CHECK(Inside(s, kPanel));
        CHECK(s.x == 540.0f && s.y == 420.0f - 172.0f * static_cast<float>(i));
        CHECK(s.Left() - kPanel.Left() >= kMinMarginX && kPanel.Right() - s.Right() >= kMinMarginX);
        CHECK(s.Left() - kPanel.Left() == kPanel.Right() - s.Right());
    }
    CHECK(kPanel.Top() - kSlotRects[0].Top() == kFoot.Bottom() - kPanel.Bottom());
    CHECK(kPanel.Top() - kSlotRects[0].Top() >= kMinMarginY);
    for (const Rect& r : {kFoot, kNote, kFootLine, kKeyIcons[0], kKeyIcons[1]}) CHECK(Inside(r, kPanel));
    CHECK(kFoot.x == kSlotRects[6].x && kFoot.y == kSlotRects[6].y);
    CHECK(kPanel.Top() < kColumnTop);
    for (const Rect& b : kButtons) CHECK(b.Right() < kPanel.Left());
    CHECK(kList7.Top() < kPanel.Bottom() + 60.0f);   // (Longshot Settings' eighth row: below the card, 0.14.0's place)
}

static void RowLooks() {
    CHECK(!LookOf(Kind::kButton).box && LookOf(Kind::kButton).arrow_r && !LookOf(Kind::kButton).arrow_l);
    CHECK(!LookOf(Kind::kInfo).box && LookOf(Kind::kInfo).value && !LookOf(Kind::kInfo).arrow_r);
    CHECK(LookOf(Kind::kChoice).box && LookOf(Kind::kChoice).arrow_l && LookOf(Kind::kChoice).arrow_r);
    CHECK(LookOf(Kind::kToggle).box && LookOf(Kind::kToggle).arrow_l && LookOf(Kind::kToggle).arrow_r);
    CHECK(LookOf(Kind::kField).box && !LookOf(Kind::kField).arrow_r);
    CHECK(!LookOf(Kind::kNote).strip && !LookOf(Kind::kNote).box);
    CHECK(KindOf(true, true, true, true, true) == Kind::kNote);
    CHECK(KindOf(false, true, false, true, true) == Kind::kField);
    CHECK(KindOf(false, false, true, true, true) == Kind::kToggle);
    CHECK(KindOf(false, false, false, true, true) == Kind::kChoice);
    CHECK(KindOf(false, false, false, false, true) == Kind::kInfo);
    CHECK(KindOf(false, false, false, false, false) == Kind::kButton);
}

static PageIn Rows(int n, bool note = false, bool paged = false, bool typed = false) {
    PageIn in;
    for (int i = 0; i < n; ++i) in.rows.push_back({Kind::kButton, i == 1});
    in.note = note, in.paged = paged, in.typed = typed;
    return in;
}

static void Looks() {
    // a short page: rows from slot 1, no FOOT
    PageOut a = Look(Rows(3));
    CHECK(a.rows_shown == 3 && !a.foot && !a.keys && a.slots[0].shown && a.slots[2].shown && !a.slots[3].shown);
    CHECK(a.slots[1].alpha == kFixedAlpha && a.slots[0].alpha == 1.0f);
    // 7 rows fill every slot
    PageOut b = Look(Rows(7));
    CHECK(b.rows_shown == 7 && b.slots[6].shown && !b.foot && b.rows_cut == 0);
    // a paged list: 6 rows + FOOT, never row 7 and FOOT together
    for (int n = 0; n <= 9; ++n) {
        for (int f = 0; f < 4; ++f) {
            const PageOut o = Look(Rows(n, false, (f & 1) != 0, (f & 2) != 0));
            CHECK(!(o.foot && o.slots[6].shown));
            if (n > 7 || (o.foot && n > 6)) CHECK(o.rows_cut > 0);
        }
    }
    PageOut c = Look(Rows(8, false, true));
    CHECK(c.foot && c.keys && c.rows_shown == 6 && c.rows_cut == 2 && !c.slots[6].shown);
    PageOut t = Look(Rows(6, false, false, true));
    CHECK(t.foot && !t.keys && t.rows_shown == 6);
    // a note: slots 1-2 are the note's, rows from slot 3
    PageOut d = Look(Rows(1, true));
    CHECK(d.note && !d.slots[0].shown && !d.slots[1].shown && d.slots[2].shown && d.slots[2].row == 0);
    CHECK(SlotRoom(true, false) == 5 && SlotRoom(false, true) == 6 && SlotRoom(true, true) == 4);
    // the old-pack case draws from the same Look(): the rows stand at the same places (2.1), nothing else needed
    CHECK(std::strcmp(kNoPanelLine, "tabs: no N_CoopPanel_00, old pack: rows only") == 0);
}

static void Hits() {
    const PageOut a = Look(Rows(3));
    CHECK(HitRow(a, 540.0f, 420.0f) == 0);
    CHECK(HitRow(a, -400.0f, 248.0f) == 1);
    CHECK(HitRow(a, 540.0f, -96.0f) == -1);    // (slot 4 not shown)
    CHECK(HitRow(a, -1330.0f, 338.0f) == -1);  // (a button of the column: not a row)
    CHECK(HitRow(a, 540.0f, 334.0f) == -1);    // (between slots 1 and 2)
    const PageOut d = Look(Rows(2, true));
    CHECK(HitRow(d, 540.0f, 420.0f) == -1);    // (the note's place)
    CHECK(HitRow(d, 540.0f, 76.0f) == 0);
}

static void Windows() {
    // PANEL inside the window and clear of the column at every size (local co-op's 960 x 1032 too)
    const int sizes[][2] = {{960, 1032}, {1280, 720}, {1920, 1080}, {2560, 1080}};
    for (const auto& s : sizes) {
        const Px tl = WindowPoint(kPanel.Left(), kPanel.Top(), s[0], s[1]);
        const Px br = WindowPoint(kPanel.Right(), kPanel.Bottom(), s[0], s[1]);
        CHECK(tl.x >= 0.0f && tl.y >= 0.0f && br.x <= static_cast<float>(s[0]) && br.y <= static_cast<float>(s[1]));
        const Px col = WindowPoint(kButtons[0].Right(), 0.0f, s[0], s[1]);
        CHECK(col.x < tl.x);
        CHECK(FitScale(s[0], s[1]) > 0.0f);
    }
    CHECK(FitScale(1920, 1080) == 0.5f);
}

static void Probe() {
    const std::string l = ProbeLine("main", Look(Rows(5)), 0.5f);
    CHECK(l == "tabs: page=main rows=5 panel=540,-96,2560,1360 first=540,420,1920,126 fit=0.500");
    const std::string n = ProbeLine("lobby", Look(Rows(1, true)), 0.25f);
    CHECK(n == "tabs: page=lobby rows=1 panel=540,-96,2560,1360 first=540,76,1920,126 fit=0.250");
}

int main() {
    TableRules();
    RowLooks();
    Looks();
    Hits();
    Windows();
    Probe();
    if (g_fail == 0) std::printf("tab_layout_test: OK\n");
    return g_fail == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
