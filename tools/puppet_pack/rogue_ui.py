"""Trial of Courage's pick screen, CoopRoguePick_00 (reports/design-rogue-levelup.md section 2, phase P0): the pick of
3 offers in the look of the game's own item choice, built from the player's own files at pack time. Nothing of the game
is in this file. It takes form_swap_ui's helpers (the same layout, list and slot reads) and never changes them.

What the pack makes (all or nothing: any file not as expected is a RogueUiError and the screen is left out; the module
then finds no CoopRoguePick_00 and the dev trigger says so):
  UI/Layout2Archive/Common: CoopRoguePick_00.buil, ShortCut_01 under our name with
      - the sort window and the Sort guide (A_Guide_00) stored hidden, as CoopFormSwap_00;
      - SLOTS slot parts Pa_RogueSlot_00.. of the game's PaItemBtn_00 in a row, the middle one under the list's fixed
        cursor (form_swap_ui.slot_places' rule for SLOTS slots: one cursor frame apart, at N_SlideList_00's height);
      - two lines of the game's text PaEnemyLocation_00 (T_Text_00, T_Text_01), placed from the files' own sizes:
        Pa_RogueLine_0 (the heading) in the hidden Sort guide's place above the slots, Pa_RogueLine_1 (the timer)
        under the list, centred in the gap between the name under the cursor (the list's T_Text_00) and the Select
        guide (A_Guide_01); refused when a line does not fit that gap. Each line's size is PaEnemyLocation_00's own
        T_Text_00 size. (The design asked for both lines under the list; in the 1.1.1 files that gap is 126 high, one
        76-high line: the second goes where the hidden Sort guide was.)
      Every copy is a part of the screen's root (ui_pack.clone_parts), so nothing the layout had moves.
  UI/LayoutArchiveCategory: CoopRoguePick_00 under Common (name order).
  RSDB/UIScreen: its row (section 2 row keys): ArchiveCategory [Common], Class UISimpleInfoScreen, Name =
      BodyLayoutFile, DrawUnitId from ShortCut_00, SortKey ShortCut_00's - 2 (CoopFormSwap_00 holds - 1; refused when
      the gap to ShortCutBG_00 is under 3), and NO LifetimeGroup, HeapInitialSize, IsEnableControl, IsPauseLower or
      IsAllocTextureDataOnInitialize: the game never makes it by itself (25 of its 62 rows have no LifetimeGroup); the
      module makes it for a pick through the game's own make and unloads it after (hookshot/src/coop_rogue_screens.h),
      so with the mode off it takes no byte of the screens' heap.
  Mals/*: LayoutMsg/CoopRoguePick_00.msbt, a copy of ShortCut_01.msbt in each language with the Select guide's letter
      the A button's (form_swap_ui.make_messages: A picks); the game's own words, no new text.
Every file already in the Common archive stays byte for byte (we add files, edit none: the layout-insert rule).
"""
import copy

from . import form_swap_ui as fs
from . import ui_pack

SCREEN = "CoopRoguePick_00"            # hookshot/src/coop_rogue_pick_ui.h kScreen
SLOT_NAME = "Pa_RogueSlot_%02d"        # hookshot/src/coop_rogue_pick_ui.h SlotPath
SLOTS = 3                              # CoopRoguePick::kSlots
LINE_NAME = "Pa_RogueLine_%d"          # hookshot/src/coop_rogue_pick_ui.h LinePath
LINE = "PaEnemyLocation_00"            # a line of the game's text (party_hud.LABEL)
LINE_TEXT = "T_Text_00"                # its text pane, whose size a line takes
NAME = "T_Text_00"                     # the list's name under the cursor (PaShortCutSlideList_00)
SELECT_GUIDE = "A_Guide_01"            # the Select guide under the list
SORT_GUIDE = "A_Guide_00"              # the Sort guide, stored hidden: its place takes the heading
SORT_BELOW_FORM_SWAP = 2               # SortKey = ShortCut_00's - 2 (CoopFormSwap_00 holds - 1)
MIN_GAP = 3                            # to ShortCutBG_00
ROW_KEYS_FROM_SOURCE = ("DrawUnitId",)
NEVER_KEYS = ("LifetimeGroup", "HeapInitialSize", "IsEnableControl", "IsPauseLower", "IsAllocTextureDataOnInitialize")


class RogueUiError(ValueError):
    pass


def _err(e):
    return RogueUiError(str(e))


def slot_places(screen, slide, slot):
    """[(x, y)] of the SLOTS slots: form_swap_ui.slot_places' 7 places (its checks: the needed panes, the arrows
    marking the cursor frame, the row inside the list's edges), the SLOTS middle ones (the middle under the cursor)."""
    try:
        places = fs.slot_places(screen, slide, slot)
    except fs.FormSwapError as e:
        raise _err(e) from e
    mid = len(places) // 2
    return places[mid - SLOTS // 2:mid - SLOTS // 2 + SLOTS]


def line_size(line):
    """(w, h) of PaEnemyLocation_00's own text pane."""
    try:
        _, _, w, h = fs.pane(line, LINE_TEXT, LINE)
    except fs.FormSwapError as e:
        raise _err(e) from e
    if not (w > 0 and h > 0):
        raise RogueUiError("%s's %s has no size" % (LINE, LINE_TEXT))
    return w, h


def line_places(screen, slide, line):
    """[(x, y)] of the two lines in the screen layout's root frame (see the notes)."""
    try:
        _, h = line_size(line)
        lx, ly = fs.origin(screen, fs.LIST_PART, fs.SOURCE)
        nx, ny = fs.origin(slide, NAME, fs.LIST)
        _, _, _, nh = fs.pane(slide, NAME, fs.LIST)
        gx, gy = fs.origin(screen, SELECT_GUIDE, fs.SOURCE)
        _, _, _, gh = fs.pane(screen, SELECT_GUIDE, fs.SOURCE)
        sx, sy = fs.origin(screen, SORT_GUIDE, fs.SOURCE)
    except fs.FormSwapError as e:
        raise _err(e) from e
    top = ly + ny - nh / 2          # the name's lower edge
    bottom = gy + gh / 2            # the Select guide's upper edge
    if top - bottom < h:
        raise RogueUiError("no room for a %.0f-high line between the name (%.1f) and the Select guide (%.1f)" %
                           (h, top, bottom))
    return [(sx, sy), (lx + nx, (top + bottom) / 2)]


def make_layout(screen, slide, slot, holder, line):
    """CoopRoguePick_00.buil from the item choice's layout (see the notes)."""
    try:
        if fs.coop_menu.layout_name(screen) != fs.SOURCE:
            raise RogueUiError("the layout is not %s" % fs.SOURCE)
        places = slot_places(screen, slide, slot)
        size = fs.slot_size(holder)
        lines = line_places(screen, slide, line)
        lsize = line_size(line)
        tx, ty, _, _ = fs.pane(screen, fs.SLOT_SOURCE, fs.SOURCE)
        copies = [ui_pack.Copy(fs.SLOT_SOURCE, SLOT_NAME % i, move=(x - tx, y - ty), parent="RootPane",
                               part_layout=fs.SLOT, size=size) for i, (x, y) in enumerate(places)]
        copies += [ui_pack.Copy(fs.SLOT_SOURCE, LINE_NAME % i, move=(x - tx, y - ty), parent="RootPane",
                                part_layout=LINE, size=lsize) for i, (x, y) in enumerate(lines)]
        d = fs.coop_menu.hide(fs.coop_menu.rename(screen, SCREEN), fs.HIDE)
        return ui_pack.clone_parts(d, copies)
    except (fs.FormSwapError, fs.coop_menu.CoopMenuError, ui_pack.UiPackError) as e:
        raise _err(e) from e


def add_category(cat):
    names = cat.get("Common") if isinstance(cat, dict) else None
    if not isinstance(names, list) or fs.SOURCE not in names:
        raise RogueUiError("the layout category table has no Common list with %s" % fs.SOURCE)
    if SCREEN not in names:
        at = next((i for i, n in enumerate(names) if str(n).lower() > SCREEN.lower()), len(names))
        names.insert(at, SCREEN)
    return cat


def add_row(rows):
    """The screens table with our row (section 2 row keys; see the notes)."""
    if not isinstance(rows, list):
        raise RogueUiError("the screens table is not a list")
    by = {r.get("Name"): r for r in rows if isinstance(r, dict)}
    src = by.get(fs.SOURCE_ROW)
    if not src or src.get("BodyLayoutFile") != fs.SOURCE or src.get("Class") != fs.SOURCE_CLASS:
        raise RogueUiError("the screens table has no %s row of %s on %s" % (fs.SOURCE_ROW, fs.SOURCE_CLASS, fs.SOURCE))
    banner = by.get(fs.BANNER)
    if not banner or banner.get("Class") != fs.CLASS:
        raise RogueUiError("the screens table has no %s row of %s" % (fs.BANNER, fs.CLASS))
    back = by.get(fs.BACKDROP_ROW)
    top, low = src.get("SortKey"), back.get("SortKey") if back else None
    if not isinstance(top, int) or not isinstance(low, int) or top - low < MIN_GAP:
        raise RogueUiError("no sort key %d below %s above %s" % (SORT_BELOW_FORM_SWAP, fs.SOURCE_ROW, fs.BACKDROP_ROW))
    row = {"ArchiveCategory": ["Common"], "BodyLayoutFile": SCREEN, "Class": fs.CLASS, "Name": SCREEN,
           "SortKey": top - SORT_BELOW_FORM_SWAP}
    for k in ROW_KEYS_FROM_SOURCE:
        if k in src:
            row[k] = copy.deepcopy(src[k])
    rows = [r for r in rows if r.get("Name") != SCREEN] + [row]
    rows.sort(key=lambda r: str(r.get("Name", "")).encode())
    return rows


def make(reader, dicts, recompress):
    """({rel: file bytes as the game reads them}, growth, (Common's plain size before, after)); raises RogueUiError
    (or UiPackError) when any one cannot be made."""
    from . import byml, sarc
    files, growth = {}, []
    raw = reader.read(fs.COMMON_ARCHIVE)
    plain = dicts.decompress(raw)
    entries = sarc.read_entries(plain)
    have = dict(entries)
    for n in (fs.SOURCE, fs.LIST, fs.SLOT, fs.SLOT_HOLDER, LINE):
        if n + ".buil" not in have:
            raise RogueUiError("%s has no %s" % (fs.COMMON_ARCHIVE, n + ".buil"))
    if SCREEN + ".buil" in have:
        raise RogueUiError("%s has %s already" % (fs.COMMON_ARCHIVE, SCREEN + ".buil"))
    ours = make_layout(have[fs.SOURCE + ".buil"], have[fs.LIST + ".buil"], have[fs.SLOT + ".buil"],
                       have[fs.SLOT_HOLDER + ".buil"], have[LINE + ".buil"])
    ui_pack.check_own_parts(entries, entries + [(SCREEN + ".buil", ours)], fs.COMMON_ARCHIVE)
    entries = entries + [(SCREEN + ".buil", ours)] * fs.COPIES
    archive = sarc.write(entries, data_align=16)
    growth.append((fs.COMMON_ARCHIVE, len(plain), len(archive), True))
    sizes = (len(plain), len(archive))
    files[fs.COMMON_ARCHIVE] = recompress(dicts, raw, archive)
    raw = reader.read(fs.CATEGORY)
    cplain = dicts.decompress(raw)
    made = byml.dumps(add_category(byml.loads(cplain)))
    growth.append((fs.CATEGORY, len(cplain), len(made), True))
    files[fs.CATEGORY] = recompress(dicts, raw, made)
    rel, data, grew = ui_pack.edit_screens(reader, dicts, recompress, add_row)
    files[rel] = data
    growth.append(grew)
    langs = 0
    for rel in sorted(reader.glob(fs.MALS_GLOB)):
        raw = reader.read(rel)
        mplain = dicts.decompress(raw)
        msgs = sarc.read_entries(mplain)
        names = {n for n, _ in msgs}
        if fs.MSG % fs.SOURCE not in names or fs.MSG % SCREEN in names:
            continue
        try:
            msgs.append((fs.MSG % SCREEN, fs.make_messages(dict(msgs)[fs.MSG % fs.SOURCE])))
        except fs.FormSwapError as e:
            raise _err(e) from e
        packed = sarc.write(msgs, data_align=16)
        growth.append((rel, len(mplain), len(packed), True))
        files[rel] = recompress(dicts, raw, packed)
        langs += 1
    if langs == 0:
        raise RogueUiError("no language has %s" % (fs.MSG % fs.SOURCE))
    return files, growth, sizes


def build(romfs, out_romfs, dicts, table, write, recompress, log=print, run=None):
    """The files into out_romfs, their size-table entries grown; all or nothing. Returns the files written."""
    run = run or ui_pack.PackRun(romfs, table)
    files, growth, (before, after) = make(run, dicts, recompress)
    run.check(growth)
    run.commit(files, growth)
    for rel, data in files.items():
        write(out_romfs, rel, data)
    log("Trial of Courage's pick screen: %s, the item choice's layout with %d slots and 2 lines (%d files; Common "
        "archive %d -> %d bytes plain, no LifetimeGroup: made only for a pick)" % (SCREEN, SLOTS, len(files), before,
                                                                                 after))
    return list(files)
