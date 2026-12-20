"""Trial of Courage weapon looks (design-trial-weapon-looks-0144, phase 1): the keys the pack adds to the weapons' own
ELink users, so a weapon with an element upgrade can wear it (the module starts `Coop_Look_<Element>` on the drawn
piece's user, as the game starts the Deku Stick's own `Chemical_Fire`).

Every set named here is in the game's always-loaded effect file (Effect/static.*.vsetb.byml: EffectFileInfo
StaticEsetb), so no effect file, model or texture is added or loaded. A key is a blend container (every leaf plays
together); each leaf is one emitter set on the weapon model's `Skl_Root` (the bone the Master Sword's own blade glow,
`覚醒_常時_抜刀`, uses), pushed along the blade (+Z, as the Master Sword's own SpearAttack / demo sets are) by a share
of the blade's length. Lengths, shares and scales are first values, tuned on the owner's shots (design N3).
"""
from . import elink

KEY = "Coop_Look_%s"
ELEMENTS = ("Frost", "Flame", "Storm")
BONE = "Skl_Root"
BITFLAG = 0x05000004   # (the BitFlag ResParam 9,992 of the game's 10,366 assets carry)

# Weapon user -> blade length (m, along +Z from Skl_Root).
SWORDS = {
    "Weapon_Sword_Kokiri": 0.45,
    "Weapon_Sword_Master": 0.8,
    "Weapon_Sword_Biggoron": 1.1,
    "Weapon_Sword_Giant": 1.1,
    "Weapon_Sword_BrokenGiant": 0.45,
}

# Element -> [(static set, share of the blade where it sits, scale)]: at most 3 sets a look (design 3, budget).
LOOKS = {
    "Frost": [("Ply_Frozen_Adult_13", 0.55, 0.35), ("Wpn_ItemArrowIce_ChargeLoop_01", 0.6, 1.0)],
    "Flame": [("Wpn_NormalArrow_Burn_Loop_00", 0.55, 1.0), ("Ply_Fire_Burn_S_00", 0.5, 0.5)],
    "Storm": [("Ply_ElectricShock_00", 0.55, 0.45), ("Wpn_ItemArrowLight_ChargeLoop_01", 0.6, 1.0)],
}


def leaves(length, element):
    """The leaf asset params of one key: {param define name: value}."""
    out = []
    for eset, share, scale in LOOKS[element]:
        out.append({"RuntimeAssetName": eset, "Bone": BONE, "Scale": scale, "PositionZ": round(length * share, 4),
                    "BitFlag": elink.Raw(BITFLAG), "ModelAlphaLink": 1})
    return out


def table():
    """{weapon user: {key: [leaf params]}}."""
    return {u: {KEY % el: leaves(length, el) for el in ELEMENTS} for u, length in SWORDS.items()}


def sets():
    return sorted({s for looks in LOOKS.values() for s, _, _ in looks})


def apply(e, static_sets=None, log=print):
    """Adds every key of table() to the ELink e (an elink.ELink). static_sets: the always-loaded file's set names; a
    set not in it is a hard error (it would play nothing, or another file's set). A user the game lacks is skipped
    with a line. Returns [(user, key)] added."""
    if static_sets is not None:
        missing = [s for s in sets() if s not in static_sets]
        if missing:
            raise elink.ELinkError("weapon looks: not in the static effect file: " + ", ".join(missing))
    added = []
    for user, keys in table().items():
        try:
            e.user(user)
        except KeyError:
            log(f"weapon looks: no ELink user {user} in this game: its piece shows no look")
            continue
        for key, lv in keys.items():
            e.add_blend_key(user, key, lv)
            added.append((user, key))
    return added
