"""The game's AI files (.ainb, `AIB `, version 0x408): just enough to make a one-shot xlink root.

Issue 166: a shot's spark and sound where it lands are played by the game's shootable code, which
the copies of another player's shots do not run. The game has an AI node that plays one xlink key
on an actor, `OneShotXLinkSearchAndEmit` (inputs `ELinkCall`, `SLinkCall`, `XLinkKeyName`). The
Business Scrub's seed has the smallest AI that uses it (`Shootable_ScrubBusinessSees_PostUpdateMatrix`,
1,806 bytes: a selector on the shootable's state, the emit node with the key
`ScrubBusinessSeed_HitGround`, and a do-nothing node). `oneshot_root` turns a copy of such a file
into a root that is the emit node alone, with our key and calls: an actor with that AI plays the
key once, when it is made. The game has roots that are one OneShot node (`Item_Dungeon_Map`,
`NavMeshDummyBox`, `BeltConveyor_Hole`).

Layout read from the files (not a full reader):
  header 0x74 bytes: +0x04 version, +0x08 file name (string offset), +0x0c commands, +0x10 nodes,
                     +0x24 the string pool's offset (the last section: strings are added at the end)
  commands from 0x74, 0x18 each: +0x00 name, +0x04 GUID, +0x14 the root node's index (s16)
  nodes after them, 0x3c each: +0x00 type, +0x02 index, +0x06 flags (ROOT_FLAG), +0x08 name
  immediate parameters, 0x10 each where the node's are: +0x00 name, +0x04 0x0000ffff,
                     +0x08 type bits, +0x0c the value (a bool's 0/1, a string's offset)
"""

import struct

MAGIC = b"AIB "
VERSION = 0x408
HEADER = 0x74
COMMAND = 0x18
NODE = 0x3C
EMIT = "OneShotXLinkSearchAndEmit"
# Issue 198: the node flag every command's root node has in the game's root files (a scan of every
# Pack/Actor pack of the dump, 2026-11-29: 7200 of 7200 `.root.ainb` command roots; the only roots
# without it are a few `.module.ainb` query entries). A root without it was never made: the game
# dropped every create of an actor with such an AI (CoopShot_Seed with its Tail, every CoopHit_*).
NODE_FLAGS = 0x06
ROOT_FLAG = 0x04


class AinbError(ValueError):
    pass


class _File:
    def __init__(self, data):
        if data[:4] != MAGIC:
            raise AinbError("not an AI file")
        (self.version,) = struct.unpack_from("<I", data, 4)
        if self.version != VERSION:
            raise AinbError(f"AI file version {self.version:#x}, not {VERSION:#x}")
        self.data = bytearray(data)
        self.commands, self.nodes = struct.unpack_from("<II", data, 0x0C)
        (self.pool,) = struct.unpack_from("<I", data, 0x24)
        if not HEADER + COMMAND * self.commands + NODE * self.nodes <= self.pool <= len(data):
            raise AinbError("AI file sections out of place")

    def string(self, offset):
        a = self.pool + offset
        end = self.data.find(b"\0", a)
        if offset < 0 or a >= len(self.data) or end < 0:
            raise AinbError(f"no string at {offset:#x}")
        return self.data[a:end].decode("utf-8")

    def find_string(self, text):
        """The offset of `text` as a whole string of the pool, or None."""
        want = text.encode("utf-8") + b"\0"
        a = self.pool
        while a < len(self.data):
            end = self.data.find(b"\0", a)
            if end < 0:
                break
            if self.data[a:end + 1] == want:
                return a - self.pool
            a = end + 1
        return None

    def add_string(self, text):
        found = self.find_string(text)
        if found is not None:
            return found
        if not self.data.endswith(b"\0"):
            raise AinbError("the string pool does not end the file")
        offset = len(self.data) - self.pool
        self.data += text.encode("utf-8") + b"\0"
        return offset

    def node_names(self):
        base = HEADER + COMMAND * self.commands
        return [self.string(struct.unpack_from("<I", self.data, base + NODE * i + 8)[0])
                for i in range(self.nodes)]

    def param(self, name):
        """Where the one immediate parameter called `name` keeps its value."""
        offset = self.find_string(name)
        if offset is None:
            raise AinbError(f"no parameter {name}")
        start = HEADER + COMMAND * self.commands + NODE * self.nodes
        hits = [a for a in range(start, self.pool - 0x0F, 4)
                if struct.unpack_from("<II", self.data, a) == (offset, 0xFFFF)]
        if len(hits) != 1:
            raise AinbError(f"parameter {name} found {len(hits)} times")
        return hits[0] + 0x0C


def oneshot_root(template, name, key, elink=True, slink=True):
    """A copy of `template` (an AI file with one OneShotXLinkSearchAndEmit node) whose first
    command runs that node alone, with XLinkKeyName `key` and the ELink/SLink calls on or off.
    `name` becomes the file's own name (`<actor>.root`)."""
    f = _File(template)
    if f.commands < 1:
        raise AinbError("the AI file has no command")
    names = f.node_names()
    if names.count(EMIT) != 1:
        raise AinbError(f"the AI file has {names.count(EMIT)} {EMIT} nodes")
    (old_root,) = struct.unpack_from("<h", f.data, HEADER + 0x14)
    emit = names.index(EMIT)
    struct.pack_into("<h", f.data, HEADER + 0x14, emit)
    # The root flag moves with the root (issue 198): on the emit node, off the template's old root
    # (a selector on the shootable's state, which a stand-in has none of).
    base = HEADER + COMMAND * f.commands
    if 0 <= old_root < f.nodes and old_root != emit:
        f.data[base + NODE * old_root + NODE_FLAGS] &= ~ROOT_FLAG & 0xFF
    f.data[base + NODE * emit + NODE_FLAGS] |= ROOT_FLAG
    places = {p: f.param(p) for p in ("ELinkCall", "SLinkCall", "XLinkKeyName")}
    struct.pack_into("<I", f.data, places["ELinkCall"], 1 if elink else 0)
    struct.pack_into("<I", f.data, places["SLinkCall"], 1 if slink else 0)
    struct.pack_into("<I", f.data, places["XLinkKeyName"], f.add_string(key))
    struct.pack_into("<I", f.data, 0x08, f.add_string(name))
    return bytes(f.data)


def root_flags(data):
    """{node index: True when it has ROOT_FLAG} of an AI file, and the first command's root index."""
    f = _File(data)
    base = HEADER + COMMAND * f.commands
    (root,) = struct.unpack_from("<h", f.data, HEADER + 0x14)
    return {i: bool(f.data[base + NODE * i + NODE_FLAGS] & ROOT_FLAG) for i in range(f.nodes)}, root


def describe(data):
    """(root node name, XLinkKeyName, ELinkCall, SLinkCall, file name) of a one-shot root."""
    f = _File(data)
    (root,) = struct.unpack_from("<h", f.data, HEADER + 0x14)

    def value(p):
        return struct.unpack_from("<I", f.data, f.param(p))[0]

    return (f.node_names()[root], f.string(value("XLinkKeyName")), bool(value("ELinkCall")),
            bool(value("SLinkCall")), f.string(struct.unpack_from("<I", f.data, 0x08)[0]))


def command_names(data):
    """The names of an AI file's commands (an action root's are the moves it plays: `BasicAttack`, `Jump:ToBehind`)."""
    f = _File(data)
    return [f.string(struct.unpack_from("<I", f.data, HEADER + COMMAND * i)[0]) for i in range(f.commands)]


def node_names(data):
    """The type names of an AI file's nodes, in order (e.g. `ExecuteBSAInvokeActionVerbWithArgs`)."""
    return list(_File(data).node_names())


def count_nodes(data, name):
    """How many nodes of an AI file are of type `name` (e.g. `ExecuteBSAInvokeActionVerbWithArgs`)."""
    return sum(1 for n in _File(data).node_names() if n == name)


def int_params(data, name):
    """The values of every immediate parameter called `name` (e.g. each node's `ActionVerb`, the game's action verb
    number), as a list."""
    f = _File(data)
    offset = f.find_string(name)
    if offset is None:
        return []
    start = HEADER + COMMAND * f.commands + NODE * f.nodes
    return [struct.unpack_from("<I", f.data, a + 0x0C)[0] for a in range(start, f.pool - 0x0F, 4)
            if struct.unpack_from("<II", f.data, a) == (offset, 0xFFFF)]


# A node's body (its +0x14 offset, row 342 rc17j): 6 immediate + 12 input/output parameter lists (8 bytes each), then
# 10 link kinds as (u8 count, u8 first), then one u32 offset per link. A link: u32 node index, u32 name (string
# offset), u32, u32 value. A SelectorBSABrainVerbUpdater's standard links (kind 2) are named `__CHILD_ENUM[k]` with the
# brain verb (the game's BrainVerb enum number) as value, and `__CHILD_ENUM_OTHER` (the child for any other verb).
NODE_BODY = 0x14
BODY_LINKS = 0x90
LINK_KINDS = 10
STANDARD_LINK = 2
BRAIN_SELECTOR = "SelectorBSABrainVerbUpdater"
CASE_PREFIX = "__CHILD_ENUM["


def brain_verb_cases(data):
    """[(selector node index, {brain verb: child node index})] for every SelectorBSABrainVerbUpdater of an AI file (a
    brain root): the brain verbs each one handles (any other takes its __CHILD_ENUM_OTHER child)."""
    f = _File(data)
    base = HEADER + COMMAND * f.commands
    names = f.node_names()
    out = []
    for i, name in enumerate(names):
        if name != BRAIN_SELECTOR:
            continue
        (body,) = struct.unpack_from("<I", f.data, base + NODE * i + NODE_BODY)
        counts = body + BODY_LINKS
        if not base + NODE * f.nodes <= body or counts + 2 * LINK_KINDS > f.pool:
            raise AinbError(f"node {i}'s body out of place")
        kinds = [(f.data[counts + 2 * k], f.data[counts + 2 * k + 1]) for k in range(LINK_KINDS)]
        total = sum(c for c, _ in kinds)
        offsets = struct.unpack_from(f"<{total}I", f.data, counts + 2 * LINK_KINDS)
        cases = {}
        at = 0
        for kind, (count, _) in enumerate(kinds):
            for link in offsets[at:at + count]:
                if not 0 <= link <= f.pool - 0x10:
                    raise AinbError(f"node {i}'s link out of place")
                child, label, _, value = struct.unpack_from("<IIII", f.data, link)
                if kind == STANDARD_LINK and f.string(label).startswith(CASE_PREFIX):
                    if child >= f.nodes:
                        raise AinbError(f"node {i}'s case {value} names no node")
                    cases[value] = child
            at += count
        out.append((i, cases))
    return out


# ---- Two mods that change one menu sequence (Sequence/*.module.ainb) ----
#
# fix-ootrr-menu-3: the game's menus are run by AI files too. Sequence/MinusMenu.module.ainb says which page the - menu
# opens from which. An OOTRR nightly seed changes it (the strip is loaded anew first: a new root and two nodes) and so
# does Character Select (a node that runs his CharacterMenu.module and the way to it from Key Items); the game read the
# seed's file whole, so L onto Characters went to a page nothing opens. merge_sequence puts the changes of each in one
# file: read_sequence takes a file apart with no index or offset left in it (nodes named by their GUID, texts as
# text), so the parts of two files can be put side by side, and write_sequence lays it out as the game's files are.
# A file is used only when it is written back byte for byte the same (read_sequence checks it), so a layout this does
# not know is refused, never guessed.
#
# Layout (header words by their offset; all the sections follow each other):
#   +0x20 the blackboard (0x38 zero bytes here), then the node bodies, +0x2c immediate parameters, +0x34 inputs and
#   outputs, +0x30 (+0x38, +0x50) transitions, +0x4c plug kinds, +0x5c the modules used, +0x68 +0x70 +0x48 +0x6c +0x28
#   small tables, +0x24 the string pool.
#   node (0x3c): u16 type, u16 index, u16, u16 flags, name, name hash, 0, body, 5 words, GUID
#   body: 6 x (first immediate, count) by value type, 6 x (first input, count, first output, count), 10 x (u8 links, u8
#   first) by link kind, an offset per link, the links: node index, then the name (or a transition's index: TRANSITION)
#   immediate: name, flags, value; input: name, s16 node it comes from, s16 output, flags, value;
#   output: name with flag bits; transition: 0x80000000 and its command's name, or 0x80000001
#   module: path, category, count
PLUGS = 10
TRANSITION = 3
STRING = 3   # (value types: int, bool, float, string, vector, pointer)
_SECTIONS = (0x20, 0x2C, 0x34, 0x30, 0x4C, 0x5C, 0x68, 0x70, 0x48, 0x6C, 0x28, 0x24)
_ALIASES = {0x38: 0x30, 0x3C: 0x2C, 0x40: 0x2C, 0x50: 0x30}
_FIXED = (0x4C, 0x68, 0x70, 0x48, 0x6C, 0x28)
_NAME_BITS = 0x3FFFFF   # (an output's name: the bits above are flags)


def _u32(data, at, n):
    return list(struct.unpack_from(f"<{n}I", data, at))


class Sequence:
    """A sequence file taken apart: header (the words that are no offset or count), name, commands [[name, guid, root
    guid, last]], nodes {guid: node}, modules [(path, category, count)], fixed {header offset: bytes}, pool (bytes)."""


def _parse(data):
    f = _File(data)
    data = bytes(data)
    at = {h: _u32(data, h, 1)[0] for h in _SECTIONS}
    places = [at[h] for h in _SECTIONS]
    if places != sorted(places) or places[-1] > len(data):
        raise AinbError("AI file sections in another order")
    if any(_u32(data, a, 1)[0] != at[h] for a, h in _ALIASES.items()):
        raise AinbError("AI file with sections this does not know")
    ends = dict(zip(_SECTIONS, places[1:] + [len(data)]))
    first = HEADER + COMMAND * f.commands
    if at[0x20] != first + NODE * f.nodes or any(data[at[0x20]:at[0x20] + 0x38]):
        raise AinbError("AI file with a blackboard")

    def text(offset):
        return f.string(offset)

    guids = [data[first + NODE * i + 0x2C:first + NODE * (i + 1)] for i in range(f.nodes)]
    if len(set(guids)) != len(guids):
        raise AinbError("two nodes with one GUID")

    def guid(i):
        if not 0 <= i < len(guids):
            raise AinbError(f"no node {i}")
        return guids[i]

    s = Sequence()
    s.version = f.version
    s.pool = data[at[0x24]:]
    s.name = text(_u32(data, 8, 1)[0])
    s.header = {a: _u32(data, a, 1)[0] for a in (0x14, 0x18, 0x1C, 0x44, 0x54, 0x58, 0x60, 0x64)}
    s.fixed = {h: data[at[h]:ends[h]] for h in _FIXED}
    s.commands = []
    for i in range(f.commands):
        a = HEADER + COMMAND * i
        root, last = struct.unpack_from("<hh", data, a + 0x14)
        s.commands.append((text(_u32(data, a, 1)[0]), data[a + 4:a + 0x14], guid(root), last))
    n, *_ = _u32(data, at[0x5C], 1)
    s.modules = []
    for i in range(n):
        path, category, count = _u32(data, at[0x5C] + 4 + 12 * i, 3)
        s.modules.append((text(path), text(category), count))
    imm = _u32(data, at[0x2C], 6)
    io = _u32(data, at[0x34], 12)

    def value(kind, v):
        return text(v) if kind == STRING else v

    def immediates(kind, start, count):
        out = []
        for i in range(start, start + count):
            name, flags, v = _u32(data, imm[kind] + 12 * i, 3)
            out.append((text(name), flags, value(kind, v)))
        return out

    def inputs(kind, start, count):
        out = []
        for i in range(start, start + count):
            a = io[2 * kind] + 16 * i
            name, flags, v = _u32(data, a, 1)[0], *_u32(data, a + 8, 2)
            node, output = struct.unpack_from("<hh", data, a + 4)
            out.append((text(name), guid(node) if node >= 0 else node, output, flags, value(kind, v)))
        return out

    def outputs(kind, start, count):
        words = _u32(data, io[2 * kind + 1] + 4 * start, count)
        return [(text(w & _NAME_BITS), w & ~_NAME_BITS) for w in words]

    def transition(i):
        a, = _u32(data, at[0x30] + 4 * i, 1)
        mark, = _u32(data, a, 1)
        return (mark, None if mark & 1 else text(_u32(data, a + 4, 1)[0]))

    bodies = [_u32(data, first + NODE * i + 0x14, 1)[0] for i in range(f.nodes)] + [at[0x2C]]
    s.nodes = {}
    for i in range(f.nodes):
        a = first + NODE * i
        kind, index, more, flags, name, hashed, zero = struct.unpack_from("<4H3I", data, a)
        if index != i or bodies[i] >= bodies[i + 1]:
            raise AinbError("AI file nodes out of order")
        b, end = bodies[i], bodies[i + 1]
        w = _u32(data, b, 36)
        node = {"kind": kind, "more": more, "flags": flags, "name": text(name), "hash": hashed, "zero": zero,
                "extra": tuple(_u32(data, a + 0x18, 5)),
                "immediates": [immediates(t, w[2 * t], w[2 * t + 1]) for t in range(6)],
                "inputs": [inputs(t, w[12 + 4 * t], w[13 + 4 * t]) for t in range(6)],
                "outputs": [outputs(t, w[14 + 4 * t], w[15 + 4 * t]) for t in range(6)],
                "links": [[] for _ in range(PLUGS)]}
        counts = [data[b + 0x90 + 2 * k] for k in range(PLUGS)]
        places = _u32(data, b + 0xA4, sum(counts)) + [end]
        at_link = 0
        for k in range(PLUGS):
            for _ in range(counts[k]):
                p, q = places[at_link], places[at_link + 1]
                at_link += 1
                if q - p < 8 or (q - p) % 4:
                    raise AinbError("a link this does not know")
                words = _u32(data, p, (q - p) // 4)
                node["links"][k].append((guid(words[0]), transition(words[1]) if k == TRANSITION else text(words[1]),
                                         tuple(words[2:])))
        s.nodes[guids[i]] = node
    return s


def write_sequence(s):
    """The bytes of a Sequence, laid out as the game's files are."""
    pool = bytearray(s.pool)
    known = {}
    a = 0
    while a < len(pool):
        end = pool.index(b"\0", a)
        known.setdefault(bytes(pool[a:end]), a)
        a = end + 1

    def text(t):
        raw = t.encode("utf-8")
        if raw not in known:
            known[raw] = len(pool)
            pool.extend(raw + b"\0")
        return known[raw]

    index = {g: i for i, g in enumerate(s.nodes)}

    def number(g):
        if g not in index:
            raise AinbError("a link to a node that is gone")
        return index[g]

    def value(kind, v):
        return text(v) if kind == STRING else v

    imm, ins, outs = ([bytearray() for _ in range(6)] for _ in range(3))
    transitions, records, bodies = [], bytearray(), bytearray()
    first = HEADER + COMMAND * len(s.commands)
    body_at = first + NODE * len(s.nodes) + 0x38
    for g, n in s.nodes.items():
        records += struct.pack("<4H4I5I", n["kind"], index[g], n["more"], n["flags"], text(n["name"]), n["hash"],
                               n["zero"], body_at + len(bodies), *n["extra"]) + g
        head = bytearray()
        for t in range(6):
            head += struct.pack("<2I", len(imm[t]) // 12, len(n["immediates"][t]))
            for name, flags, v in n["immediates"][t]:
                imm[t] += struct.pack("<3I", text(name), flags, value(t, v))
        for t in range(6):
            head += struct.pack("<4I", len(ins[t]) // 16, len(n["inputs"][t]), len(outs[t]) // 4, len(n["outputs"][t]))
            for name, source, output, flags, v in n["inputs"][t]:
                ins[t] += struct.pack("<I2h2I", text(name), source if isinstance(source, int) else number(source),
                                      output, flags, value(t, v))
            for name, flags in n["outputs"][t]:
                outs[t] += struct.pack("<I", text(name) | flags)
        total, links = 0, []
        for k in range(PLUGS):
            if total + len(n["links"][k]) > 0xFF:
                raise AinbError("too many links on one node")
            head += bytes((len(n["links"][k]), total))
            total += len(n["links"][k])
            for target, name, rest in n["links"][k]:
                if k == TRANSITION:
                    word = len(transitions)
                    transitions.append(name)
                else:
                    word = text(name)
                links.append(struct.pack(f"<{2 + len(rest)}I", number(target), word, *rest))
        at = body_at + len(bodies) + len(head) + 4 * len(links)
        for link in links:
            head += struct.pack("<I", at)
            at += len(link)
        bodies += head + b"".join(links)

    where, out = {0x20: first + len(records)}, bytearray(bytes(0x38) + bodies)

    def section(h):
        where[h] = first + len(records) + len(out)
        return where[h]

    def table(start, parts):
        at = start + 4 * len(parts)
        for p in parts:
            out.extend(struct.pack("<I", at))
            at += len(p)
        for p in parts:
            out.extend(p)

    table(section(0x2C), imm)
    table(section(0x34), [p for pair in zip(ins, outs) for p in pair])
    table(section(0x30), [struct.pack("<I", mark) if name is None else struct.pack("<2I", mark, text(name))
                          for mark, name in transitions])
    for h in _SECTIONS[4:-1]:
        section(h)
        if h == 0x5C:
            out += struct.pack("<I", len(s.modules))
            for path, category, count in s.modules:
                out += struct.pack("<3I", text(path), text(category), count)
        else:
            out += s.fixed[h]
    section(0x24)
    head = bytearray(HEADER)
    head[:4] = MAGIC
    words = {4: s.version, 8: text(s.name), 0x0C: len(s.commands), 0x10: len(s.nodes), **s.header, **where,
             **{a: where[h] for a, h in _ALIASES.items()}}
    commands = b"".join(struct.pack("<I", text(name)) + g + struct.pack("<hh", number(root), last)
                        for name, g, root, last in s.commands)
    for a, v in words.items():
        struct.pack_into("<I", head, a, v)
    return bytes(head + commands + records + out + pool)


def read_sequence(data):
    """The Sequence of an AI file; AinbError when it is not laid out in the way write_sequence writes."""
    try:
        s = _parse(data)
        same = write_sequence(s) == bytes(data)
    except (struct.error, IndexError, ValueError) as e:
        raise AinbError(f"an AI file this does not know ({e})") from e
    if not same:
        raise AinbError("an AI file laid out in a way this does not know")
    return s


def _pick(game, near, far, what):
    """A part both copies have: the one that changed it; AinbError when each changed it in its own way."""
    if far == game or far == near:
        return near
    if near == game:
        return far
    raise AinbError(f"both change {what}")


def _pick_list(game, near, far, what):
    """_pick for a list both may only have added to: the additions of each, the nearer copy's first."""
    n = len(game)
    if near[:n] == game and far[:n] == game:
        return near + [x for x in far[n:] if x not in near[n:]]
    return _pick(game, near, far, what)


def merge_sequence(win, game, theirs):
    """The winner's sequence file with what the other copies (theirs, the nearer mod first) changed from the game's: new
    nodes, new links, changed nodes, the modules used. Returns (bytes, how many copies went in); the winner's bytes as
    they are when none has a change it lacks. AinbError when two change one part in different ways."""
    g, out, put = read_sequence(game), read_sequence(win), 0
    for data in theirs:
        if data == game or data == win:
            continue
        t = read_sequence(data)
        if t.fixed != g.fixed or t.header != g.header or t.version != g.version:
            raise AinbError("a change in a part this does not merge")
        before = write_sequence(out)
        gone = [x for x in g.nodes if x not in t.nodes]
        if gone:
            raise AinbError("a node of the game's is taken out")
        for key, node in t.nodes.items():
            base, mine = g.nodes.get(key), out.nodes.get(key)
            if base is None:
                if mine is None:
                    if any(rest for k in node["links"] for _, _, rest in k) or any(node["extra"]):
                        raise AinbError(f"a new {node['name'] or 'node'} of a kind this does not merge")
                    out.nodes[key] = node
                elif mine != node:
                    raise AinbError(f"both add {node['name'] or 'a node'}")
                continue
            if node == base:
                continue
            if mine is None:
                raise AinbError(f"one changes {node['name'] or 'a node'}, the other takes it out")
            what = f"{node['name'] or 'node'} {list(g.nodes).index(key)}"
            made = {p: _pick(base[p], mine[p], node[p], what) for p in node if p != "links"}
            for k in range(PLUGS):
                if any(x not in base["links"][k] and x[2] for x in node["links"][k]):
                    raise AinbError(f"a link of {what} of a kind this does not merge")
            made["links"] = [_pick_list(base["links"][k], mine["links"][k], node["links"][k], what)
                             for k in range(PLUGS)]
            out.nodes[key] = made
        out.commands = _pick(g.commands, out.commands, t.commands, "where the menu starts")
        out.modules = _pick_list(g.modules, out.modules, t.modules, "the modules used")
        put += write_sequence(out) != before
    if not put:
        return bytes(win), 0
    made = write_sequence(out)
    read_sequence(made)   # (what is written can be read back the same)
    return made, put
