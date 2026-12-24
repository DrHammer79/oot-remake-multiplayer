"""The banner's drawn strip made as wide as co-op's wide line (owner-top-text-cut-short-0152: "The text should go across
the screen").

The game's banner (SimpleInfo_00) does not draw its line T_Text_00 on the screen itself: the line is a child of the
capture pane C_Capture_00 (1700 x 90), which is drawn into a texture, and the picture P_Capture_00 (1700 x 90) shows that
texture over the frame W_Bg_00. The module widens T_Text_00 and W_Bg_00 while a line of ours is up (coop_native_ui.cpp,
Banner::Widen), so all but the middle 1700 of a longer line was cut off at both ends (seen in the game 2026-12-23). Here
both panes are stored wide in the player's own copy of the layout, so the game makes the texture at that size itself.
The game's own lines look as before: both panes stay centred, and T_Text_00 (2100 at 0.8) and W_Bg_00 keep their sizes
(a long one is only no longer faded at its ends).

Only the two widths change. Any pane missing or not as expected is a BannerWideError and the layout is left as it is; the
module then sees no room and keeps its lines at the game's own width (Banner::FindWide).
"""
import struct

from . import coop_menu, pause_menu, ui_pack

LAYOUT = "SimpleInfo_00"
COMMON_ARCHIVE = pause_menu.COMMON_ARCHIVE
PANES = ("C_Capture_00", "P_Capture_00")
GAME_WIDTH = 1700.0
# The module's wide T_Text_00 is 2100 x 4000 / 2600 (kBannerWideWidth / kBannerWidth) at scale 0.8 = 2585 on screen.
TEXT_WIDTH = 2100 * 4000 / 2600 * 0.8
# P_Capture_00's material has a mask picture (SimpleInfoMask_00) stretched over the strip: its outer eighth on each side
# fades out, always (measured on three pictures of a 2606 wide strip, 2026-12-23: whole up to 975 from the middle, a
# quarter of the half faded; the first letter and the last were faint). So the line must fit between the fades.
FADE = 0.127                           # of the strip's width, each side
WIDTH = 3480.0
SIZE_AT = 0x2C                         # a pane record's f32 width, height


class BannerWideError(ValueError):
    pass


def width(d, name):
    p = next((p for p in ui_pack.read_layout(d)[0] if p.name == name), None)
    if p is None:
        raise BannerWideError("%s has no %s" % (LAYOUT, name))
    return struct.unpack_from("<f", d, p.record + SIZE_AT)[0]


def widen(d):
    """The banner's layout (.buil bytes) with both panes WIDTH wide."""
    if coop_menu.layout_name(d) != LAYOUT:
        raise BannerWideError("the layout is not %s" % LAYOUT)
    out = bytearray(d)
    for name in PANES:
        if width(d, name) != GAME_WIDTH:
            raise BannerWideError("%s is not %d wide" % (name, GAME_WIDTH))
        p = next(p for p in ui_pack.read_layout(d)[0] if p.name == name)
        struct.pack_into("<f", out, p.record + SIZE_AT, WIDTH)
    return bytes(out)


def make(reader, dicts, recompress):
    """({rel: file bytes}, growth), as coop_talk.make: the Common archive with every copy of the layout widened."""
    from . import sarc
    raw = reader.read(COMMON_ARCHIVE)
    plain = dicts.decompress(raw)
    entries = sarc.read_entries(plain)
    if LAYOUT + ".buil" not in dict(entries):
        raise BannerWideError("%s has no %s" % (COMMON_ARCHIVE, LAYOUT + ".buil"))
    entries = [(n, widen(d) if n == LAYOUT + ".buil" else d) for n, d in entries]
    archive = sarc.write(entries, data_align=16)
    return ({COMMON_ARCHIVE: recompress(dicts, raw, archive)},
            [(COMMON_ARCHIVE, len(plain), len(archive), True)])


def build(romfs, out_romfs, dicts, table, write, recompress, log=print, run=None):
    """The archive into out_romfs, its size-table entry kept right. Returns the files written."""
    run = run or ui_pack.PackRun(romfs, table)
    files, growth = make(run, dicts, recompress)
    run.check(growth)
    run.commit(files, growth)
    for rel, data in files.items():
        write(out_romfs, rel, data)
    log("the banner's line: %s wide (%s)" % (int(WIDTH), ", ".join(PANES)))
    return list(files)
