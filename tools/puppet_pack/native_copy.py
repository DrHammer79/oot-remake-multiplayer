"""Row 11 G2: the native copy's own actor, `CoopNative_<Age>` (docs/native-player.md, "World effects").

A remote player's native copy is a real Player (`Player_<Age>`). Made as it is, its physics is the player's:
the game's areas, loading zones, items and enemies see it as this game's Link. This module makes, from the
game's own `Player_<Age>` pack, an actor that is that Player in everything (its ActorParam is the player's with
the `$parent` chain merged, so the same class, AI, AS, model, equipment and components) except:

- **Sensors** (Phive/RigidBodySensorParam, the ControllerSet's RigidBodySensorNamePathAry): every one of them is a
  copy of its own on the sensor layer `NoHit` (Bootup Phive/Config/PhiveConfig.byml LayerSensorCollection[18];
  its row of LayerSensorFilterTable is all 0), with its own Enable*HitMask keys dropped. The player's are
  `Player_ForArea` / `Player_ForArea_Horse` (LayerSensor `Player`, EnableSubLayerHitMask `HitToArea`: area and
  loading-zone triggers), `Player_Tgt_Body` (`Player`, `PlayerTgt`: what attacks, pickups and contact triggers
  hit), `Player_Atk_AtkPlayerBody` / `_Punch` / `_Elbow` (`PlayerAttack`: its body attacks) and
  `Player_Chemical_Body` (`ChemicalObject`: fire, ice, electricity). On `NoHit` nothing in this game hits them
  and they hit nothing.
- **Contact collections** (Phive/ContactCollectionSensorParam, CColSensorNamePathAry `Tgt`, `Atk`, `ForArea`): the
  player's `PlayerReceipt` / `PlayerAttackReceipt` (LayerHitMask `PlayerReceipt` / ...) become copies with
  LayerHitMask `NoHit` (LayerHitMaskSensorCollection: MaskValue 0), so the copy's own code collects no contact.
- **Body entities that are not its ground body** (RigidBodyEntityNamePathAry): `Player_ElasticBody*` (hands and
  feet: grass, cloth, small objects), `Player_ReflectShield` (reflects beams) and `Player_RideAstride` (riding)
  are copies on the entity layer `NoHit` (LayerEntityCollection[14]). The liftable sweep (`Object`) stays the
  player's (G1, patch 0053, keeps the step switches and pots from taking it for the player).
- **Matter bodies** (G3, MatterRigidBodyNamePathAry, all three LayerEntity `Player`): `MainMatterRigidBody` is the
  pack puppet's body (build.npc_matter_body: Npc_Default, LayerEntity Character / SubLayer NPC, Mass 60, with
  Link's own shapes and water values), so this game's Link bumps into the copy as into the puppet and the
  entity-layer queries for `Player` never find it. `ClimbMatterRigidBody` (SubLayer ClimbingPlayer) and
  `WeightBody` (Mass 90: what weighs scales and platforms down) are copies on `NoHit`: the copy's own Player code
  turns them on when it climbs or stands on something, and in this game they would press, tilt or count as the
  player. The character controller (its preset `Player` with the ragdoll it is built for) stays the player's.
- **Damage** (G3, LifeParam DamageParameters): a copy of the player's with every damage amount 0 (DamageRates,
  the internal burn/fall/lava/frozen/poison/scorching/underwater/electric amounts) and IsForbidInstaKill, so
  nothing in this game, nor its own falls, takes the copy's hearts (the puppet has none to take).
- **Death** (G3, DeathRef): the player's DeathParam with its own DeathProcedures table,
  `System/CombinationDataTableData/CoopNative_Player_game__death__DeathReasonProcedures...` (a loose romfs file as
  the game's own): the player's rows (Player_game__death__DeathReasonProcedures) with every reason ignored and no
  procedure. The player's table runs procedure 1645062411 (used by no other actor's table: its game over) on
  LifeDepleted, SideCrushed and UpperCrushed; the copy never dies on its own, as the puppet.
- **Life** (LifeRef -> LifeParameters): the player's `LifeGameDataSyncParam` (GameData hashes 833312128 / 4225768865:
  the save's current and max hearts) is dropped, so the copy's life is its own and never this game's save.
- **Perception** (PerceptionEmitterRef), as the pack puppet's (build.py puppet_emitter / add_perception, on since
  the perception-on-a lane proof): the player's own emitter (resident, SubLayerSensor `PerceptionPlayer`) without
  EMITTER_DROP (`AdvancedEmitters`: AimTerror), with the player's own AffiliationRef (kept: the merged ActorParam
  has it). Enemies see, turn to and swing at the copy as they do at the puppet; their swings pass through (its
  `Tgt` sensor is on NoHit) and its life is not the save's. Stealth-guard scenes never get a real Player at all
  (Planner::ActorFor: a quiet scene gives the quiet puppet).

Read from the pack, never guessed: build() calls this with the members of the romfs's own `Player_<Age>.pack.zs`.

**G4, a Character Select character's real Player** (`CoopNative_<Age>_C<nnn>`, only in a pack made with that mod): the
same copy, made from the same game pack with three of the character's own pieces, the ones its puppet
`CoopPuppet_<Age>_C<nnn>` has (build.py): its ModelInfo names the character's model project `Player_<Age>_C<nnn>`
(the mod's model; its hook only redirects the exact project `Player_<Age>`, so the viewer's own pick never replaces
it), its AnimationParams are the mod's retargeted ones with the character's own clip sets (build.character_own_sets),
and its ControllerSet's ClothList names the character's cloth (build.character_cloth) when the mod has one. Its
ActorInfo row has at least the mod's heaps (characters.json actor_heaps: up to 685 bones); a heap still too small makes
the game refuse or time out the actor, and the module then shows that character as its puppet (Director::NativeFails).
"""

from . import byml

NATIVE_PREFIX = "CoopNative_"
AGES = ("Adult", "Child")

NOHIT_SENSOR = "NoHit"     # PhiveConfig LayerSensorCollection[18]
NOHIT_ENTITY = "NoHit"     # PhiveConfig LayerEntityCollection[14]
NOHIT_MASK = "NoHit"       # PhiveConfig LayerHitMaskSensorCollection: MaskValue 0
HIT_MASK_KEYS = ("EnableLayerHitMask", "EnableSubLayerHitMask", "BlockableLayerHitMask",
                 "BlockableSubLayerHitMask")
# The entity bodies moved off the player's layer: the ones whose LayerEntity is "Player" (the ground bodies are
# in MatterRigidBodyNamePathAry, not here).
PLAYER_ENTITY = "Player"
LIFE_SYNC_KEY = "LifeGameDataSyncParam"
# Damage (G3): every damage amount in the copy's DamageParameters is 0; heights and angles stay.
DAMAGE_KEEP_SUFFIXES = ("Height", "Start", "Deg", "DegForToggle")
DEATH_TABLE_DIR = "System/CombinationDataTableData/"
DEATH_TABLE_SUFFIX = "_game__death__DeathReasonProcedures.pp__CombinationDataTableData.bgyml"
PLAYER_DEATH_TABLE = DEATH_TABLE_DIR + "Player" + DEATH_TABLE_SUFFIX
NATIVE_DEATH_TABLE = DEATH_TABLE_DIR + NATIVE_PREFIX + "Player" + DEATH_TABLE_SUFFIX
DEATH_CELL_DROP = ("DeathProcedure",)

PHYSICS_SUFFIX = ".engine__component__PhysicsParam.bgyml"
CONTROLLER_SET_SUFFIX = ".phive__ControllerSetParam.bgyml"


class NativeCopyError(Exception):
    pass


def native_name(age, file=None):
    """`CoopNative_<age>`, or a Character Select character's `CoopNative_<age>_C<file:03d>` (G4)."""
    return f"{NATIVE_PREFIX}{age}" if file is None else f"{NATIVE_PREFIX}{age}_C{file:03d}"


def _ref(ref):
    """`?Component/X.bgyml` or `Work/Component/X.gyml` -> the pack member path (build.ref_to_member)."""
    if not isinstance(ref, str) or not ref:
        return None
    p = ref[1:] if ref.startswith("?") else ref
    if p.startswith("Work/"):
        p = p[5:]
        if p.endswith(".gyml"):
            p = p[:-5] + ".bgyml"
    return p


def _work(member):
    """A pack member path -> the `Work/... .gyml` form the Phive params use for their file paths."""
    return "Work/" + (member[:-6] + ".gyml" if member.endswith(".bgyml") else member)


def _merged(members, path):
    """A member with its in-pack `$parent` chain merged (child wins); a parent outside the pack is kept as
    the result's `$parent` (the game finds it by the ref)."""
    chain, seen, outside = [], set(), None
    while path and path not in seen:
        if path not in members:
            outside = path
            break
        seen.add(path)
        doc = byml.loads(members[path])
        if not isinstance(doc, dict):
            raise NativeCopyError(f"{path} is not a dictionary")
        chain.append(doc)
        parent = doc.get("$parent")
        path = _ref(parent)
        if path and path not in members:
            outside = parent
            break
    if not chain:
        raise NativeCopyError(f"{path} is not in the pack")
    out = {}
    for doc in reversed(chain):
        out.update({k: v for k, v in doc.items() if k != "$parent"})
    if outside:
        out = {"$parent": outside, **out}
    return out


def _own_path(member, actor):
    """`Phive/RigidBodySensorParam/Player_Tgt_Body.phive__X.bgyml` -> `.../CoopNative_Adult_Player_Tgt_Body...`."""
    folder, _, file = member.rpartition("/")
    return f"{folder}/{actor}_{file}" if folder else f"{actor}_{file}"


def _sensor(doc):
    out = {k: v for k, v in doc.items() if k not in HIT_MASK_KEYS}
    out["LayerSensor"] = NOHIT_SENSOR
    return out


def _entity(doc):
    out = {k: v for k, v in doc.items() if k not in HIT_MASK_KEYS}
    out["LayerEntity"] = NOHIT_ENTITY
    return out


def _collection(doc):
    out = dict(doc)
    out["LayerHitMask"] = NOHIT_MASK
    out.pop("SubLayerHitMask", None)
    return out


def _retarget(members, actor, entries, make, files, keep=None):
    """The ControllerSet list `entries` with each FilePath pointing at a copy of its own (made by `make`)
    in `files`; an entry `keep(doc)` says True for stays the player's. Returns (new list, changed names)."""
    out, changed = [], []
    for e in entries or ():
        if not isinstance(e, dict) or not e.get("FilePath"):
            out.append(e)
            continue
        src = _ref(e["FilePath"])
        if src not in members:
            raise NativeCopyError(f"{e['FilePath']} is not in the pack")
        doc = _merged(members, src)
        if keep is not None and keep(doc):
            out.append(e)
            continue
        dst = _own_path(src, actor)
        files[dst] = byml.dumps(make(doc))
        out.append({**e, "FilePath": _work(dst)})
        changed.append(e.get("Name"))
    return out, changed


def native_controller_set(members, cs_src, actor, files):
    """The player's ControllerSet (merged) with the sensors, the contact collections and the non-ground entity
    bodies on their own NoHit copies. Returns (the set, {list key: changed names})."""
    cs = _merged(members, cs_src)
    changes = {}
    if not cs.get("RigidBodySensorNamePathAry"):
        raise NativeCopyError(f"the player's ControllerSet {cs_src} has no RigidBodySensorNamePathAry")
    cs["RigidBodySensorNamePathAry"], changes["sensors"] = _retarget(
        members, actor, cs["RigidBodySensorNamePathAry"], _sensor, files)
    cs["CColSensorNamePathAry"], changes["collections"] = _retarget(
        members, actor, cs.get("CColSensorNamePathAry"), _collection, files)
    cs["RigidBodyEntityNamePathAry"], changes["entities"] = _retarget(
        members, actor, cs.get("RigidBodyEntityNamePathAry"), _entity, files,
        keep=lambda d: d.get("LayerEntity") != PLAYER_ENTITY)
    return cs, changes


def native_life(members, life_src, actor, files):
    """The player's LifeParam (merged) whose LifeParameters is a copy without the save sync and whose
    DamageParameters takes no hearts (native_damage). Returns the LifeParam document."""
    life = _merged(members, life_src)
    dmg_src = _ref(life.get("DamageParameters"))
    if not dmg_src or dmg_src not in members:
        raise NativeCopyError(f"the player's LifeParam {life_src} has no DamageParameters in the pack")
    dmg_dst = _own_path(dmg_src, actor)
    files[dmg_dst] = byml.dumps(native_damage(_merged(members, dmg_src)))
    life["DamageParameters"] = _work(dmg_dst)
    params_src = _ref(life.get("LifeParameters"))
    if not params_src or params_src not in members:
        raise NativeCopyError(f"the player's LifeParam {life_src} has no LifeParameters in the pack")
    params = _merged(members, params_src)
    params.pop(LIFE_SYNC_KEY, None)
    dst = _own_path(params_src, actor)
    files[dst] = byml.dumps(params)
    life["LifeParameters"] = _work(dst)
    return life


def native_emitter(members, src):
    """The puppet's emitter (build.puppet_emitter): the player's without build.EMITTER_DROP."""
    from .build import EMITTER_DROP  # build imports this module: its table at call time, never a copy
    return {k: v for k, v in _merged(members, src).items() if k not in EMITTER_DROP}


def native_matter(members, entries, actor, files):
    """The ControllerSet's MatterRigidBodyNamePathAry for the copy: the main body is the puppet's
    (build.npc_matter_body), every other one (climb, weight) a NoHit copy. Returns (new list, changed names)."""
    from .build import MATTER_MAIN, npc_matter_body
    out, changed = [], []
    for e in entries or ():
        src = _ref(e.get("FilePath")) if isinstance(e, dict) else None
        if not src:
            out.append(e)
            continue
        if src not in members:
            raise NativeCopyError(f"{e['FilePath']} is not in the pack")
        doc = _merged(members, src)
        made = npc_matter_body(doc) if e.get("Name") == MATTER_MAIN else _entity(doc)
        dst = _own_path(src, actor)
        files[dst] = byml.dumps(made)
        out.append({**e, "FilePath": _work(dst)})
        changed.append(e.get("Name"))
    if MATTER_MAIN not in changed:
        raise NativeCopyError(f"the player's ControllerSet has no {MATTER_MAIN}")
    return out, changed


def _no_damage(value, key=""):
    """`value` with every plain number > 0 set to 0, except under a key ending in DAMAGE_KEEP_SUFFIXES. A dict keeps
    its type (byml.Hash32: DamageRates' hash keys); typed numbers (byml.UInt: hashes) and bools stay."""
    if isinstance(value, dict):
        return type(value)({k: _no_damage(v, str(k)) for k, v in value.items()})
    if type(value) not in (int, float) or key.endswith(DAMAGE_KEEP_SUFFIXES):
        return value
    return type(value)(0) if value > 0 else value


def native_damage(params):
    """The player's merged DamageParameters with every damage amount 0 (rates, the internal amounts; a negative
    value such as FallDamageInstaKillHeight -1 = off stays) and insta-kills forbidden."""
    out = dict(params)
    for key in ("ExternalDamageParameters", "InternalDamageParameters"):
        if isinstance(out.get(key), dict):
            out[key] = _no_damage(out[key])
    ext = dict(out.get("ExternalDamageParameters") or {})
    ext["IsForbidInstaKill"] = True
    out["ExternalDamageParameters"] = ext
    return out


def native_death_table(table):
    """The copy's DeathReasonProcedures table from the player's: every row's reason ignored, no procedure."""
    out = dict(table)
    cells = {}
    for key, cell in (table.get("CellList") or {}).items():
        c = {k: v for k, v in cell.items() if k not in DEATH_CELL_DROP}
        c["IsIgnoreThisDeathReason"] = True
        cells[key] = c
    if not cells:
        raise NativeCopyError("the player's death table has no rows")
    out["CellList"] = cells
    return out


def _put(files, src, actor, doc):
    dst = _own_path(src, actor)
    files[dst] = byml.dumps(doc)
    return "?" + dst


def native_cloth(cs, cloth_path):
    """G4: the merged ControllerSet `cs` with every ClothList path on `cloth_path` (a character's own cloth)."""
    entries = [e for e in cs.get("ClothList") or () if isinstance(e, dict) and "Path" in e]
    if not entries:
        raise NativeCopyError("the player's ControllerSet has no ClothList path for the character's cloth")
    cs["ClothList"] = [{**e, "Path": cloth_path} if isinstance(e, dict) and "Path" in e else e
                       for e in cs["ClothList"]]
    return cs


def build_native_copy(members, age, collect, flatten, file=None, cloth_path=None):
    """(files {member: bytes}, the ActorParam document, report {what: names}) for `CoopNative_<age>` from the
    members of the game's `Player_<age>` pack. `collect` / `flatten` are build.collect_members /
    build.flatten_actor_param (passed in: build imports this module). G4: `file`, a character's copy
    `CoopNative_<age>_C<file>` (`members` then carry the character's AnimationParams); `cloth_path`, its own cloth."""
    if age not in AGES:
        raise NativeCopyError(f"no such age {age!r}")
    actor = native_name(age, file)
    comps = dict(flatten(members, f"Player_{age}"))
    for key in ("PhysicsRef", "LifeRef", "PerceptionEmitterRef", "AffiliationRef", "DeathRef"):
        if not _ref(comps.get(key)) or _ref(comps[key]) not in members:
            raise NativeCopyError(f"Player_{age}'s ActorParam has no {key} in the pack")
    doc = {"Components": comps}
    files = collect(members, doc)
    report = {}

    phys_src = _ref(comps["PhysicsRef"])
    phys = _merged(members, phys_src)
    cs_src = _ref(phys.get("ControllerSetPath"))
    if not cs_src or cs_src not in members:
        raise NativeCopyError(f"the player's physics param {phys_src} has no ControllerSet in the pack")
    cs, report = native_controller_set(members, cs_src, actor, files)
    if cloth_path:
        cs = native_cloth(cs, cloth_path)
        report["cloth"] = [cloth_path]
    cs["MatterRigidBodyNamePathAry"], report["matter"] = native_matter(
        members, cs.get("MatterRigidBodyNamePathAry"), actor, files)
    cs_dst = _own_path(cs_src, actor)
    files[cs_dst] = byml.dumps(cs)
    phys["ControllerSetPath"] = _work(cs_dst)
    comps["PhysicsRef"] = _put(files, phys_src, actor, phys)

    life_src = _ref(comps["LifeRef"])
    comps["LifeRef"] = _put(files, life_src, actor, native_life(members, life_src, actor, files))
    em_src = _ref(comps["PerceptionEmitterRef"])
    comps["PerceptionEmitterRef"] = _put(files, em_src, actor, native_emitter(members, em_src))
    death_src = _ref(comps["DeathRef"])
    death = _merged(members, death_src)
    if _ref(death.get("DeathProcedures")) != PLAYER_DEATH_TABLE:
        raise NativeCopyError(f"the player's DeathParam {death_src} does not name {PLAYER_DEATH_TABLE}")
    death["DeathProcedures"] = _work(NATIVE_DEATH_TABLE)
    comps["DeathRef"] = _put(files, death_src, actor, death)
    report["components"] = ["PhysicsRef", "LifeRef", "PerceptionEmitterRef", "DeathRef"]
    return files, doc, report


def native_info_row(player_row, age, drop=("ActorName",), project=None, file=None, heaps=None):
    """The copy's ActorInfo row: the player's (same heap and class), with its own row id; `project`: the model project
    it names instead of the player's (build.link_project, R1; a character's, G4). G4: `file`, a character's copy;
    `heaps` ({field: bytes}, characters.json actor_heaps): each at least that big, as the character's puppet row."""
    from .build import _num
    from . import byml as _byml
    row = {k: v for k, v in player_row.items() if k not in drop}
    row["__RowId"] = native_name(age, file)
    if project:
        row["ModelProjectName"] = project
    for key, size in (heaps or {}).items():
        old = row.get(key)
        size = max(int(size), int(_num(old or 0)))
        row[key] = type(old)(size) if isinstance(old, _byml._Num) else size
    return row


def _entry(table, members, src_paths, data, margin):
    """A size-table entry for a file made from the game's `src_paths` (build.chain_entry's rule): the sum of their
    entries, plus build.grown_room when the file is longer than they are (rc17, crash-age-0130: CoopNative_Adult's
    ControllerSet and PhysicsParam are the game's Player ones with longer paths, on Player's own entries: the
    first adult copy ran out of its parse heap in GeneralFormatAsync_), or its bytes and the margin."""
    from . import build as b
    entries = sum(table.get(p) or 0 for p in src_paths)
    room = entries + b.grown_room(members, src_paths, data) if entries else 0
    return max(room, len(data) + margin)


def add_native_copies(romfs, out_romfs, dicts, table, ai_rows, new_ai, new_gai, log=print, projects=None,
                      characters=None):
    """Writes `Pack/Actor/CoopNative_<Age>.pack.zs` for each age the romfs has, with its ActorInfo / GameActorInfo
    rows and size-table entries (as the stand-ins: build.py). `projects` ({age: project}, build.write_link_projects):
    R1, a pack made with the Character Select mod: the copy's ModelInfo names that project, the game's Link model under
    a name the mod's hook never gives the viewer's own pick (it redirects the project Player_<Age>).
    G4: `characters` ({age: [{"file", "project", "params", "cloth_path", "heaps"}]}, build.build): each character's
    copy `CoopNative_<Age>_C<file>`, made after that age's Link copy; `params` ({member: bytes}) are its AnimationParams
    (their size-table entries are the puppets', set before). Without its age's Link copy no character copy is made.
    Returns the manifest's "native_copies" list
    [{"actor", "from", "pack", "pack_bytes", "changed"}]; an age whose player pack lacks a piece is left out
    with a log line (the module then keeps that age's copies on the puppet)."""
    import os
    from . import build as b
    out = []
    table_src = os.path.join(romfs, *PLAYER_DEATH_TABLE.split("/"))
    if not os.path.isfile(table_src):
        log(f"{NATIVE_DEATH_TABLE}: no {PLAYER_DEATH_TABLE} in this romfs; native copies left out")
        return out
    death = byml.dumps(native_death_table(byml.loads(b.read(table_src))))
    b.write(os.path.join(out_romfs, *NATIVE_DEATH_TABLE.split("/")), death)
    table.add_new(NATIVE_DEATH_TABLE, _entry(table, None, [PLAYER_DEATH_TABLE], death, b.PACK_SIZE_MARGIN))
    for age in AGES:
        player = f"Player_{age}"
        src = os.path.join(romfs, "Pack", "Actor", f"{player}.pack.zs")
        name = native_name(age)
        if not os.path.isfile(src) or player not in ai_rows:
            log(f"{name}: no {player} in this romfs, left out")
            continue
        members = b.sarc.read(dicts.decompress(b.read(src)))
        made = _add_copy(out_romfs, dicts, table, ai_rows, new_ai, new_gai, log, members, age,
                         (projects or {}).get(age))
        if made is None:
            continue
        out.append(made)
        for c in (characters or {}).get(age, ()):
            made = _add_copy(out_romfs, dicts, table, ai_rows, new_ai, new_gai, log,
                             {**members, **(c.get("params") or {})}, age, c["project"], file=c["file"],
                             cloth_path=c.get("cloth_path"), heaps=c.get("heaps"))
            if made is not None:
                out.append(made)
    return out


def _add_copy(out_romfs, dicts, table, ai_rows, new_ai, new_gai, log, members, age, project, file=None,
              cloth_path=None, heaps=None):
    """One copy's pack, rows and size-table entries (add_native_copies); its manifest entry, or None (left out)."""
    import os
    from . import build as b
    player = f"Player_{age}"
    name = native_name(age, file)
    try:
        files, doc, changed = build_native_copy(members, age, b.collect_members, b.flatten_actor_param, file=file,
                                                cloth_path=cloth_path)
    except NativeCopyError as e:
        log(f"{name}: {e}; left out (" + ("that age's copies stay the puppet)" if file is None
                                          else "that character stays its puppet)"))
        return None
    info_path = None
    if project:
        info_path, info = b.tunic_model_info(name, age, project)
        files[info_path] = info
        doc["Components"]["ModelInfoRef"] = "?" + info_path
        table.add_new(info_path, len(info) + b.PACK_SIZE_MARGIN)
    ap = byml.dumps(doc)
    ap_path = b.actor_param_path(name)
    files[ap_path] = ap
    pack = b.sarc.write(files)
    dst_rel = f"Pack/Actor/{name}.pack.zs"
    b.write(os.path.join(out_romfs, dst_rel), dicts.compress(pack, b.PACK_DICT))
    new_ai.append(native_info_row(ai_rows[player], age, project=project, file=file, heaps=heaps))
    new_gai.append({"__RowId": name})
    table.add_new(b.strip_zs(dst_rel), ((len(pack) + 0x1F) & ~0x1F) + b.PACK_SIZE_MARGIN)
    chain = [p for p, _ in b.actor_param_chain(members, player)]
    table.add_new(ap_path, _entry(table, members, chain, ap, b.PACK_SIZE_MARGIN))
    for path, data in files.items():  # our own params: the room of the game files each was made from
        if path in (ap_path, info_path) or not path.split("/")[-1].startswith(name + "_"):
            continue
        game = path.replace(name + "_", "", 1)
        table.add_new(path, _entry(table, members, b.chain_paths(members, game), data, b.PACK_SIZE_MARGIN))
    log(f"{name}: {len(files)} files, {len(pack)} bytes -> {dst_rel} (sensors, contact collections and "
        f"non-ground bodies on NoHit, the puppet's ground body, life off the save, no damage or death, "
        f"perceived as the puppet" + (f"; the character's model {project}" if file is not None else "") + ")")
    return {"actor": name, "from": player, "pack": dst_rel, "pack_bytes": len(pack), "changed": changed}
