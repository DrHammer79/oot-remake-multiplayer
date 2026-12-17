"""Installed custom models ("coop-models", design-custom-models-0145): the player's own model folders, checked
before any build and made into skins (skin.py) on the player's own PC. Nothing here is ever sent or downloaded:
another player's model shows only when this PC has the same files (the same hash, folder_hash).

Two forms of a model folder:

- the pack form: a character model mod with its own Pack/Actor/Player_<Age>.pack (skin.py, as before);
- the model-only form: no Pack/Actor, only the game's own player model names, romfs/Model/Player_<Age>.Player_<Age>
  .bfres.zs, with textures of its own in romfs/Tex. Such a folder put into mods would replace Link for everyone; as a
  skin the builder copies the GAME's player pack with a ModelInfo of its own naming the model under a project of its
  own, CoopSkin_<id>_<Age> (FmdbName stays Player_<Age>), and takes the mod's model under that project's file name
  (synth_members, skin.load). The mod's bytes are never changed.

The checks (K1-K10) refuse a folder with a plain line before anything of it is built; a refused folder is left out
alone (write_skins), every other model and the pack are built.
"""
import hashlib
import json
import os
import struct

from . import bfres, byml, zs

HASH_FORMAT = b"coop-model/1\0"
META_FILE = "coop-model.json"
MAX_TOTAL = 400 * 1000 * 1000   # K2: a folder's bytes
MAX_FILES = 2000                # K2: a folder's files
MAX_MODEL_RAW = 32 * 1024 * 1024  # K2: a model's declared unpacked size (zip-bomb guard)
MAX_TEX_RAW = 64 * 1024 * 1024    # K2: a texture's
MAX_SKIN_COUNT = 8              # K5: skin indices per vertex
ROUND = 0x1000                  # K10
TEX_MARGIN = 0x1000             # K10: a texture's entry over its unpacked size (the game's own: +280..288 bytes)
# K1: never in a model folder, anywhere (code, patches, scripts).
CODE_EXTS = (".dll", ".exe", ".nro", ".nso", ".nsp", ".ips", ".pchtxt", ".bat", ".cmd", ".ps1", ".psm1", ".vbs",
             ".js", ".jse", ".wsf", ".py", ".pyc", ".sh", ".lnk", ".scr", ".com", ".msi", ".jar", ".lua", ".so",
             ".dylib", ".elf", ".kip", ".npdm", ".reg", ".hta")
CODE_DIRS = ("exefs", "cheats")
# Beside romfs (the folder's top only): the model's own description and its maker's notes, never read as anything.
TOP_DOCS = (".md", ".txt")


class ModelError(ValueError):
    """A model folder refused (the reason is the player's line)."""


def project(skin_id, variant):
    """The model-only form's project: never Player_<Age> (no hook rewrites a CoopSkin_ project) and never the
    numbered-character pattern Player_<Age>_C<nnn>."""
    return f"CoopSkin_{skin_id}_{variant}"


def player_model(variant):
    return f"Model/Player_{variant}.Player_{variant}.bfres.zs"


def skin_model(skin_id, variant):
    """The mod's player model under the skin's project (a pack path; the file is the mod's, unchanged)."""
    return f"Model/{project(skin_id, variant)}.Player_{variant}.bfres.zs"


def model_info_path(skin_id, variant):
    return f"Component/ModelInfo/{project(skin_id, variant)}.engine__component__ModelInfo.bgyml"


def scan(mod_dir):
    """K1/K2 on the whole folder, before anything is read: [(path from the folder, size)]. ModelError for a link,
    a code file or folder, more than MAX_FILES files or MAX_TOTAL bytes."""
    out = []
    total = 0
    for root, dirs, names in os.walk(mod_dir):
        for d in list(dirs):
            p = os.path.join(root, d)
            if os.path.islink(p):
                raise ModelError(f"{os.path.relpath(p, mod_dir)} is a link: a model folder is plain files")
            if d.lower() in CODE_DIRS:
                raise ModelError(f"it has a {d} folder: code and cheat mods can't be models")
        dirs.sort()
        for n in sorted(names):
            p = os.path.join(root, n)
            rel = os.path.relpath(p, mod_dir).replace(os.sep, "/")
            if os.path.islink(p):
                raise ModelError(f"{rel} is a link: a model folder is plain files")
            if n.lower().endswith(CODE_EXTS):
                raise ModelError(f"{rel} is code or a script: a model folder holds only game data")
            size = os.path.getsize(p)
            total += size
            out.append((rel, size))
            if len(out) > MAX_FILES:
                raise ModelError(f"more than {MAX_FILES} files")
            if total > MAX_TOTAL:
                raise ModelError(f"more than {MAX_TOTAL // 1000000} MB")
    return out


def model_only_romfs(mod_dir):
    """The romfs folder of a model-only form (<folder>/romfs or the folder itself: no Pack/Actor, a player model of
    the game's name), else None."""
    for cand in (os.path.join(mod_dir, "romfs"), mod_dir):
        if os.path.isdir(os.path.join(cand, "Pack", "Actor")):
            return None
        if any(os.path.isfile(os.path.join(cand, *player_model(v).split("/"))) for v in ("Child", "Adult")):
            return cand
    return None


def check_layout(mod_dir, romfs, files):
    """K1 for the model-only form: only romfs/Model/Player_<Age>.Player_<Age>.bfres.zs, romfs/Tex/*.bntx.zs, and at
    the folder's top coop-model.json and notes (.md/.txt). 'files': scan()'s list."""
    top = os.path.relpath(romfs, mod_dir).replace(os.sep, "/")
    head = "" if top == "." else top + "/"
    models = {player_model(v) for v in ("Child", "Adult")}

    def top_doc(name):
        return "/" not in name and (name == META_FILE or name.lower().endswith(TOP_DOCS))
    bad = []
    for rel, _ in files:
        if head and not rel.startswith(head):
            if not top_doc(rel):
                bad.append(rel)
            continue
        r = rel[len(head):]
        if r in models or (r.startswith("Tex/") and r.count("/") == 1 and r.endswith(".bntx.zs")):
            continue
        if not head and top_doc(r):
            continue
        bad.append(rel)
    if bad:
        raise ModelError(", ".join(bad[:5]) + (f" and {len(bad) - 5} more" if len(bad) > 5 else "")
                         + ": not a model's file (only romfs/Model/Player_<Age>.Player_<Age>.bfres.zs and romfs/Tex/"
                         "*.bntx.zs; a tunic comes later)")


def romfs_files(romfs, files=None, mod_dir=None):
    """The romfs paths under 'romfs', sorted (scan() refused links already). With scan()'s 'files' of 'mod_dir', from
    that list (no second walk)."""
    if files is not None:
        top = os.path.relpath(romfs, mod_dir).replace(os.sep, "/")
        head = "" if top == "." else top + "/"
        return sorted(rel[len(head):] for rel, _ in files if rel.startswith(head) and (head or "/" in rel))
    out = []
    for root, dirs, names in os.walk(romfs):
        dirs.sort()
        for n in sorted(names):
            out.append(os.path.relpath(os.path.join(root, n), romfs).replace(os.sep, "/"))
    return out


def folder_hash(romfs, files, read):
    """The model's identity on the wire (MOD_DATA coop/skin): sha256 over "coop-model/1\0" and, for each romfs file
    sorted by its lower-case path, its path, a 0 and the sha256 of its bytes. Over the mod's own files only, so it is
    the same on every PC whatever the other installed models or the game build."""
    h = hashlib.sha256(HASH_FORMAT)
    for rel in sorted(files, key=lambda p: (p.lower(), p)):
        h.update(rel.encode("utf-8") + b"\0")
        h.update(hashlib.sha256(read(os.path.join(romfs, *rel.split("/")))).digest())
    return h.hexdigest()


def frame_content_size(raw):
    """A zstd frame's declared unpacked size (its header), None when the frame does not say."""
    if raw[:4] != zs.ZSTD_MAGIC or len(raw) < 6:
        raise ModelError("not a zstd file")
    fhd = raw[4]
    single = (fhd >> 5) & 1
    did = (0, 1, 2, 4)[fhd & 3]
    fcs = (1 if single else 0, 2, 4, 8)[fhd >> 6]
    at = 5 + (0 if single else 1) + did
    if fcs == 0 or len(raw) < at + fcs:
        return None
    value = int.from_bytes(raw[at:at + fcs], "little")
    return value + 256 if fcs == 2 else value


def unpack(rel, raw, dicts, limit):
    """K2/K3: the frame's dictionary is 0 or one of the game's, its declared size at most 'limit', and the unpacked
    bytes exactly that long. The unpacked bytes."""
    try:
        did = zs.frame_dict_id(raw)
    except ValueError as e:
        raise ModelError(f"{rel}: {e}")
    if did != 0 and did not in dicts.by_id:
        raise ModelError(f"{rel}: packed with a dictionary the game does not have ({did})")
    size = frame_content_size(raw)
    if size is None:
        raise ModelError(f"{rel}: its packed header gives no size")
    if size > limit:
        raise ModelError(f"{rel}: {size} bytes unpacked, more than {limit}")
    try:
        data = dicts.decompress(raw)
    except ValueError as e:
        raise ModelError(f"{rel}: {e}")
    if len(data) != size:
        raise ModelError(f"{rel}: unpacks to {len(data)} bytes, not the {size} its header says")
    return data


def _textures(model):
    return {t for m in model.materials for t in m.textures if t}


def check_model(rel, mine, game, variant):
    """K4/K5: 'mine', 'game': bfres.Bfres of the mod's and the game's Player_<variant>."""
    want = f"Player_{variant}"
    if mine.model.name != want:
        raise ModelError(f"{rel}: its model is named {mine.model.name}, not {want}")
    ours, theirs = mine.skeleton(), game.skeleton()
    if [(b.name, b.parent) for b in ours] != [(b.name, b.parent) for b in theirs]:
        diff = next((i for i, (a, b) in enumerate(zip(ours, theirs)) if (a.name, a.parent) != (b.name, b.parent)),
                    min(len(ours), len(theirs)))
        what = ours[diff].name if diff < len(ours) else "(none)"
        raise ModelError(f"{rel}: its skeleton is not Link's (bone {diff}: {what}): the game's animations, sword and "
                         "shield would not fit")
    n = len(ours)
    if any(i >= n for i in mine.model.matrix_bones):
        raise ModelError(f"{rel}: a skin index names a bone it does not have")
    if any(s.skin_count > MAX_SKIN_COUNT for s in mine.model.shapes):
        raise ModelError(f"{rel}: a shape with more than {MAX_SKIN_COUNT} skin indices per vertex")
    if len(mine.model.shapes) != len(game.model.shapes):
        raise ModelError(f"{rel}: {len(mine.model.shapes)} shapes, not the game's {len(game.model.shapes)} (the game "
                         "hides and shows Link's parts by them)")
    if [m.name for m in mine.model.materials] != [m.name for m in game.model.materials]:
        raise ModelError(f"{rel}: its material names are not the game's (the game hides and shows Link's parts by them)")


def round_up(n):
    return (n + ROUND - 1) // ROUND * ROUND


def check_model_only(romfs, files, dicts, read, game_read, game_has, game_table, ours=()):
    """K3-K8 and K10 for a model-only folder (after check_layout). 'files': its romfs paths; 'game_read(path)' the
    game's raw file, 'game_has(path)', 'game_table.get(path without .zs)'; 'ours': paths other models of this build
    wrote (in the table now, not the game's: K9 decides those). Returns ({variant: mod model path},
    {mod tex path: size entry}, {variant: size entry of the model}). ModelError on any refusal."""
    models = {v: player_model(v) for v in ("Child", "Adult") if player_model(v) in files}
    if not models:
        raise ModelError("no romfs/Model/Player_Adult.Player_Adult.bfres.zs or Player_Child")
    texes = [f for f in files if f.startswith("Tex/")]
    # K6: nothing the game has (it would change every player's look), the drop-in player models aside (renamed).
    shadow = [f for f in texes if f not in ours and (game_has(f) or game_table.get(f[:-3]) is not None)]
    if shadow:
        raise ModelError(", ".join(shadow[:5]) + (f" and {len(shadow) - 5} more" if len(shadow) > 5 else "")
                         + ": the game has a texture of that name (it would change every player's look); a model's "
                         "textures need names of their own")
    tex_names = set()
    tex_sizes = {}
    for f in texes:
        data = unpack(f, read(os.path.join(romfs, *f.split("/"))), dicts, MAX_TEX_RAW)
        if data[:4] != b"BNTX":   # K8
            raise ModelError(f"{f}: not a texture (BNTX)")
        tex_names.add(f[len("Tex/"):-len(".bntx.zs")])
        tex_sizes[f] = len(data) + TEX_MARGIN
    model_sizes = {}
    for v, rel in models.items():
        data = unpack(rel, read(os.path.join(romfs, *rel.split("/"))), dicts, MAX_MODEL_RAW)
        try:
            mine = bfres.Bfres(data)   # K4 (bounds-checked reads)
        except (ValueError, struct.error, IndexError) as e:
            raise ModelError(f"{rel}: not a model the game reads ({e})")
        entry = game_table.get(rel[:-3])
        if not game_has(rel) or entry is None:
            raise ModelError(f"{rel}: the game has no such model (or no size for it) to measure it by")
        game_data = dicts.decompress(game_read(rel))
        try:
            game = bfres.Bfres(game_data)
            check_model(rel, mine, game, v)   # K5
        except (ValueError, struct.error, IndexError) as e:
            if isinstance(e, ModelError):
                raise
            raise ModelError(f"{rel}: not a model the game reads ({e})")
        # K7: every texture its materials name is the mod's, the game's, or one the game's own Player names too.
        known = _textures(game.model)
        missing = sorted(t for t in _textures(mine.model)
                         if t not in tex_names and t not in known and not game_has(f"Tex/{t}.bntx.zs")
                         and game_table.get(f"Tex/{t}.bntx") is None)
        if missing:
            raise ModelError(f"{rel}: {len(missing)} textures are in neither the model nor the game ("
                             + ", ".join(missing[:5]) + (" ..." if len(missing) > 5 else "")
                             + "): another mod's or co-op's own colour copies? a model ships every texture it names")
        # K10: the game's entry grown by what the model grew, rounded up (never raw + a margin: a model's entry is
        # ~320 KB over its raw size).
        model_sizes[v] = round_up(entry + max(0, len(data) - len(game_data)))
    return models, tex_sizes, model_sizes


def read_meta(mod_dir):
    """coop-model.json ({"id", "name", "version"}), {} when none or unreadable (never refused for it)."""
    try:
        with open(os.path.join(mod_dir, META_FILE), encoding="utf-8") as f:
            doc = json.load(f)
        return doc if isinstance(doc, dict) else {}
    except (OSError, ValueError):
        return {}


def synth_members(game_members, variant, skin_id):
    """The model-only form's player pack: the game's Player_<variant> pack, its ActorParam naming a ModelInfo of the
    skin's own (model_info_path) with the game's FmdbName and the project CoopSkin_<id>_<variant>, as a pack-form mod
    names its own. The game's own ModelInfo member is left byte for byte (no other actor sees a change)."""
    from .build import actor_param_path, flatten_actor_param, ref_to_member
    player = f"Player_{variant}"
    comps = flatten_actor_param(game_members, player)
    src = ref_to_member(comps.get("ModelInfoRef"))
    if src not in game_members:
        raise ModelError(f"the game's {player} pack names no ModelInfo")
    info = byml.loads(game_members[src])
    if not isinstance(info, dict):
        raise ModelError(f"the game's {player} ModelInfo is not read")
    info = {k: v for k, v in info.items() if k != "$parent"}
    info["FmdbName"] = player   # (the file is Model/<project>.Player_<Age>.bfres: the mod's model, the game's name)
    info["ModelProjectName"] = project(skin_id, variant)
    ap = actor_param_path(player)
    if ap not in game_members:
        raise ModelError(f"the game's {player} pack has no {ap}")
    doc = byml.loads(game_members[ap])
    doc.setdefault("Components", {})["ModelInfoRef"] = "?" + model_info_path(skin_id, variant)
    out = dict(game_members)
    out[ap] = byml.dumps(doc)
    out[model_info_path(skin_id, variant)] = byml.dumps(info)
    return out
