"""Enemy forms (row 342, phase 1; design: coord report enemy-forms-342, docs/enemy-forms.md): a player can play as an
enemy kind they killed. The body is the game's own enemy, made from the player's own romfs at pack time:
`CoopForm_<Enemy>` is the enemy's ActorParam (its `$parent` chain merged) and its pack's files, with:

- its own action sequences kept, but never run: the enemy's BSA scheduler (`SchedulerParam`, read from the romfs)
  maps each brain verb to an action-sequence container; the form's copy keeps the containers in FORM_KEEP_BRAIN_VERBS:
  its fight (`Enemy_Stalchild_LandBattle`, whose AI asks its moves through 13 `ExecuteBSAInvokeActionVerbWithArgs`
  nodes) and the event one (`EnemyBase_EventAIAndHidden`). The hook needs one node of the form's own AI that asks a
  move (the game's request function keeps the asking node in the move's slot and reads its name: coop_boss_native.h
  RequestFromAction), so it sets the fight's brain verb, refuses the form's own brain changing it, and answers every
  move the fight asks as taken without running it (as a boss copy's own are skipped); the moves (walk, attack, sink)
  come from the player's pad through the BSA's own request function (main+0xc08f0) with that node. The event
  container alone asks nothing: its only AI, AI.Global `EnemyCommon.Brain.EventAIAndHidden.module.ainb`, has brain
  verb setters, model alpha and a dummy action, no action-verb ask (the cause of 0.12.1 rc2's "back to Link after
  ~7 s": no node within Session::kMakeMs + kNodeMs). The action root, its modules, the hit reactions
  (InterruptSeqParam), animations, shapes, effects and sounds stay the game's own.
- the player's affiliation (`AffiliationRef` of the player's ActorParam): enemies take it for a foe and its attacks
  hit enemies, as Link's do.
- no `ActorGameDataSetting` (never in the save: a game-made actor) and no `DropRef` (a form drops nothing).

No AI file is added (issue 198: actors with a new AI root made by us were refused by the game). Off by default:
`build.py --enemy-forms`; the default pack is byte-identical. Nothing from the game is in this file.
"""
from . import byml

# (the enemy's actor, the form's actor). The hook (coop_enemy_forms.h) makes these same ones.
FORMS = (
    ("Enemy_Stalchild", "CoopForm_Stalchild"),
)
# Brain verbs whose action-sequence container the form keeps (murmur3 of the verb names, read from
# BSA/SchedulerParam/Enemy_Stalchild: 860217336 -> Enemy_Stalchild_LandBattle, the fight, whose AI names the node the
# hook asks with (coop_enemy_forms_game.h kDrivenBrainVerb); 1811304898 -> EnemyBase_EventAIAndHidden, the container
# every enemy has for events and hiding).
FORM_KEEP_BRAIN_VERBS = (860217336, 1811304898)
FORM_DROP_COMPONENTS = ("ActorGameDataSetting", "DropRef")

BSA_PARAM_DIR = "Component/BSAParam/"
BSA_PARAM_SUFFIX = ".game__component__BSAParam.bgyml"
SCHEDULER_DIR = "BSA/SchedulerParam/"
SCHEDULER_SUFFIX = ".game__bsa__SchedulerParam.bgyml"


class FormError(ValueError):
    pass


def _work(member):
    """A pack member path as a `Work/...gyml` reference (as the game's BSAParam names its scheduler)."""
    return "Work/" + (member[:-6] + ".gyml" if member.endswith(".bgyml") else member)


def _num(v):
    return v.v if isinstance(v, byml._Num) else v


def form_scheduler(scheduler):
    """The enemy's SchedulerParam with only the FORM_KEEP_BRAIN_VERBS containers."""
    if not isinstance(scheduler, dict) or not isinstance(scheduler.get("BrainVerbs"), list):
        raise FormError("the enemy's SchedulerParam has no BrainVerbs list")
    out = dict(scheduler)
    out["BrainVerbs"] = [v for v in scheduler["BrainVerbs"]
                         if isinstance(v, dict) and _num(v.get("BrainVerb")) in FORM_KEEP_BRAIN_VERBS]
    return out


def build_form(members, source, name, player_members, player_components, flatten, collect, ref_to_member,
               actor_param_path):
    """{member path: bytes} of form `name` made from enemy `source` (its pack `members`). Every file of the enemy's
    pack is kept (its AI roots and modules are named as `Work/AI/Root/*.ain` and loaded from the actor's own pack),
    less its own ActorParam; the form's ActorParam (flat, no `$parent`), BSAParam and SchedulerParam are its own.
    `player_members` and `player_components` are the player's pack and merged ActorParam (for its affiliation).
    The other arguments are build.py's readers (passed in: build.py imports this file)."""
    comps = dict(flatten(members, source))
    for k in FORM_DROP_COMPONENTS:
        comps.pop(k, None)
    aff = player_components.get("AffiliationRef")
    if not aff:
        raise FormError("the player's ActorParam has no AffiliationRef")
    comps["AffiliationRef"] = aff

    bsa_member = ref_to_member(comps.get("BSARef"))
    if not bsa_member or bsa_member not in members:
        raise FormError(f"{source} has no BSAParam in its pack")
    bsa = dict(byml.loads(members[bsa_member]))
    sched_member = ref_to_member(bsa.get("SchedulerParamPath"))
    if not sched_member or sched_member not in members:
        raise FormError(f"{source}'s BSAParam names no SchedulerParam in its pack")
    sched = form_scheduler(byml.loads(members[sched_member]))

    files = {k: v for k, v in members.items() if k != actor_param_path(source)}
    aff_member = ref_to_member(aff)
    if aff_member in player_members:
        for k, v in collect(player_members, {"r": aff}).items():
            files.setdefault(k, v)
    own_sched = f"{SCHEDULER_DIR}{name}{SCHEDULER_SUFFIX}"
    own_bsa = f"{BSA_PARAM_DIR}{name}{BSA_PARAM_SUFFIX}"
    bsa["SchedulerParamPath"] = _work(own_sched)
    files[own_sched] = byml.dumps(sched)
    files[own_bsa] = byml.dumps(bsa)
    comps["BSARef"] = "?" + own_bsa
    files[actor_param_path(name)] = byml.dumps({"Components": comps})
    return files


def form_row(source_row, name, overrides):
    """The form's ActorInfo row: the enemy's (model, heaps, its ELink and SLink users so its effects and sounds
    play), calculated wherever it is (`overrides`: build.INFO_OVERRIDES, as the puppet)."""
    row = dict(source_row)
    row.update(overrides)
    row["__RowId"] = name
    return row
