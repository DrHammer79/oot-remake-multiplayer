// The Squadala window's tests, run with `Longshot.exe mod test` in game/mods/squadala of a v4 tree (tools/
// squadala_ui_mod.py puts it there). game.ipc puts a fake module at the window's endpoint that speaks the module's side
// of "squadala-ui" v1 (hookshot/src/coop_ui_ipc_codec.h): hello_r, a page, input_r, want.
import type { FakeGame, Tests } from "longshot/testing";
import { Frames, frame } from "../src/proto.ts";

type Msg = Record<string, unknown> & { t: string };

const PAGE = {
  t: "page", tab: 0, rev: 1, selected: 0, typing: 0,
  rows: [
    { name: "Host a game", value: "", kind: 0, on: 0, left: 0, right: 1, fixed: 0 },
    { name: "Players", value: "4", kind: 1, on: 0, left: 1, right: 1, fixed: 0 },
    { name: "Co-op", value: "", kind: 3, on: 0, left: 0, right: 0, fixed: 0 },
    { name: "Your name", value: "dauro", kind: 0, on: 0, left: 0, right: 0, fixed: 0 },
  ],
  help_title: "Host a game", help: "Others join with your code.", hint: "", gold: "", change: "Change",
  confirm: "OK", back: "Back",
};

/** The fake module: every message the mod sent, and send() to answer */
interface Fake {
  got: Msg[];
  send(m: object): void;
  backTaken: number;
}

/** The mod connected to a fake module on Windows' pipe (the first endpoint it tries); hello answered */
async function connected(game: FakeGame): Promise<Fake> {
  game.ipc.platform = "windows";
  await game.frames(1);
  const pipe = game.ipc.attempts.map((a) => a.endpoint).find((e) => e.startsWith("pipe:"));
  if (!pipe) throw new Error("the mod asked for no pipe");
  const fake: Fake = { got: [], send: () => {}, backTaken: 1 };
  game.ipc.listen(pipe, (conn) => {
    const f = new Frames();
    fake.send = (m) => conn.send(frame(m)!);
    conn.on("data", (bytes: Uint8Array) => {
      for (const m of f.push(bytes) as Msg[]) {
        fake.got.push(m);
        if (m.t === "hello") fake.send({ t: "hello_r", v: 1, module: "test", tabs: ["Multiplayer", "Mods"], title: "Squadala" });
        if (m.t === "show" && m.tab === 0) fake.send(PAGE);
        if (m.t === "input") fake.send({ t: "input_r", seq: m.seq, taken: m.ev === "back" ? fake.backTaken : 1 });
      }
    });
  });
  await game.frames(10, { dt: 1 });   // (the round of endpoints ends, then the retry, every 2 s, reaches it)
  if (!fake.got.some((m) => m.t === "hello"))
    throw new Error(`no hello: ${JSON.stringify(game.ipc.attempts)} ${game.ipc.connections(pipe).length}`);
  return fake;
}

/** The module wants the window open on tab 0, and the page is drawn */
async function opened(game: FakeGame, fake: Fake): Promise<void> {
  fake.send({ t: "want", what: "open", tab: 0 });
  await game.frames(4);
}

const inputs = (fake: Fake, ev?: string) => fake.got.filter((m) => m.t === "input" && (!ev || m.ev === ev));

export default {
  "is a system mod: ipc, its window and its key granted": async (game, assert) => {
    assert.equal(game.system, true);
    assert.ok(game.granted.has("ipc") && game.granted.has("ui.window"));
  },

  "connects to the module's endpoint and says hello, version 1; no window until one is wanted": async (game, assert) => {
    const fake = await connected(game);
    const hello = fake.got.find((m) => m.t === "hello")!;
    assert.equal(hello.v, 1);
    assert.equal(typeof hello.pid, "number");
    assert.equal(game.ui.windows().length, 0);
  },

  "want open: the window shows the tabs, the page's rows, its help and prompts; show is sent": async (game, assert) => {
    const fake = await connected(game);
    await opened(game, fake);
    const w = game.ui.window("Squadala");
    assert.ok(w && w.open && w.focused);
    assert.ok(fake.got.some((m) => m.t === "show" && m.tab === 0));
    const t = game.ui.text();
    assert.ok(game.ui.find({ kind: "Tabs" }), "the tabs (their titles the engine's)");
    for (const s of ["Host a game", "Players", "Co-op", "Your name", "dauro",
      "Others join with your code.", "Change", "OK", "Back"])
      assert.ok(t.includes(s), `shows ${s}`);
  },

  "each press is sent: Down selects the next row, Right steps a choice, A does an action": async (game, assert) => {
    const fake = await connected(game);
    await opened(game, fake);
    game.ui.nav("confirm");
    await game.frames(2);
    assert.ok(inputs(fake, "confirm").length >= 1, "A on Host a game: confirm");
    game.ui.nav("down");
    await game.frames(2);
    assert.ok(inputs(fake, "select").some((m) => m.arg === 1), "the focus on Players: select 1");
    game.ui.nav("right");
    await game.frames(2);
    assert.equal(inputs(fake, "right").length, 1);
    game.ui.nav("left");
    await game.frames(2);
    assert.equal(inputs(fake, "left").length, 1);
    game.ui.nav("down");
    await game.frames(2);
    assert.ok(inputs(fake, "select").some((m) => m.arg === 3), "the heading is passed: select 3");
  },

  "a typed row is a text field: its text goes to the module whole": async (game, assert) => {
    const fake = await connected(game);
    await opened(game, fake);
    fake.send({ ...PAGE, rev: 2, selected: 3, typing: 1 });
    await game.frames(3);
    const field = game.ui.find({ kind: "TextInput" });
    assert.ok(field, "a text field");
    game.ui.change(field!, "Zelda");
    await game.frames(2);
    const sent = fake.got.filter((m) => m.t === "text");
    assert.ok(sent.length >= 1);
    assert.equal(sent[sent.length - 1].value, "Zelda");
    assert.equal(sent[sent.length - 1].row, 3);
  },

  "Back with nowhere to go closes the window and hides the tab; Back taken keeps it": async (game, assert) => {
    const fake = await connected(game);
    await opened(game, fake);
    fake.backTaken = 1;
    game.ui.nav("back");
    await game.frames(4);
    assert.equal(inputs(fake, "back").length, 1);
    assert.ok(game.ui.window("Squadala")?.open, "taken: open again");
    fake.backTaken = 0;
    game.ui.nav("back");
    await game.frames(4);
    assert.equal(inputs(fake, "back").length, 2);
    assert.ok(!game.ui.window("Squadala")?.open, "not taken: closed");
    assert.ok(fake.got.some((m) => m.t === "hide" && m.tab === 0));
  },

  "a pad reaches every row: no control missed": async (game, assert) => {
    const fake = await connected(game);
    await opened(game, fake);
    const r = game.ui.reachable({ surface: "window" });
    assert.equal(r.missed.length, 0, JSON.stringify(r.missed));
  },

  "invalid UTF-8 in a frame is U+FFFD, never a broken link": async (_game, assert) => {
    const body = [0x7b, 0x22, 0x74, 0x22, 0x3a, 0x22, 0xf7, 0xbf, 0xbf, 0xbf, 0xed, 0xa0, 0x80, 0x80, 0x22, 0x7d];
    const f = new Frames();
    const got = f.push(Uint8Array.from([body.length, 0, 0, 0, ...body])) as Msg[];
    assert.equal(f.broken, false);
    assert.equal(got.length, 1);
    assert.ok(/^�+$/.test(got[0].t));
  },

  "want close closes it with no Back": async (game, assert) => {
    const fake = await connected(game);
    await opened(game, fake);
    fake.send({ t: "want", what: "close" });
    await game.frames(3);
    assert.ok(!game.ui.window("Squadala")?.open);
    assert.equal(inputs(fake, "back").length, 0);
  },

  // ---- group G2: the picture, its live place, the wants (rows 0019, 0037, 0039, 0072) ----

  "a flat picture is drawn in a square, in order; its colours and outlines as the module says": async (game, assert) => {
    const fake = await connected(game);
    await opened(game, fake);
    fake.send({ t: "picture", tab: 0, rev: 1, live: 0, shapes: [
      [0x204080ff, 0, 0, 0, 1, 0, 1, 1, 0, 1],
      [0xffffff80, 1, 0.25, 0.25, 0.75, 0.25, 0.5, 0.75],
      [0x11223344, 0, 0.5, 0.5, 0.6, 0.6],   // (two points: left out)
    ] });
    await game.frames(3);
    const paths = (game.ui.canvas() as { op: string; fill?: unknown; stroke?: unknown; points?: number[][] }[])
      .filter((c) => c.op === "path");
    assert.equal(paths.length, 2, JSON.stringify(paths));
    assert.ok(paths[0].fill != null && paths[0].stroke == null, `the first filled: ${JSON.stringify(paths[0])}`);
    assert.ok(paths[1].stroke != null && paths[1].fill == null, `the second an outline: ${JSON.stringify(paths[1])}`);
    assert.deepEqual(paths[0].points![2], [320, 320], "the unit square is the 320 px picture");
  },

  "a live picture draws no square, and the window tells the module the game's picture right of it": async (game, assert) => {
    const fake = await connected(game);
    await opened(game, fake);
    await game.frames(3);
    const rects = () => fake.got.filter((m) => m.t === "rect");
    const last = () => rects()[rects().length - 1];
    assert.ok(rects().length >= 1, "a rect once the window is laid out");
    const r = last();
    assert.equal(r.open, true);
    assert.equal(r.tab, 0);
    assert.ok((r.x0 as number) > 0 && (r.x0 as number) <= 0.9, `x0 ${r.x0}: the window's right edge`);
    assert.equal(r.x1, 1);
    assert.equal(r.y0, 0);
    assert.equal(r.y1, 1);
    assert.ok((r.aspect as number) > 0.5 && (r.aspect as number) < 4, `aspect ${r.aspect}`);
    fake.send({ t: "picture", tab: 0, rev: 1, live: 0, shapes: [[0xff0000ff, 0, 0, 0, 1, 0, 1, 1]] });
    await game.frames(2);
    assert.equal(game.ui.findAll({ kind: "Canvas" }).length, 1, "flat: the square");
    fake.send({ t: "picture", tab: 0, rev: 2, live: 1, shapes: [] });
    await game.frames(2);
    assert.equal(game.ui.findAll({ kind: "Canvas" }).length, 0, "live: no square (the game shows beside the window)");
    const n = rects().length;
    await game.frames(40, { dt: 0.05 });
    assert.equal(rects().length, n, "the same place is not sent again");
    fake.send({ t: "want", what: "close" });
    await game.frames(3);
    assert.equal(last().open, false, "closed: the place is gone");
  },

  "want longshot opens Longshot's own menu and leaves the window as it is": async (game, assert) => {
    const fake = await connected(game);
    await opened(game, fake);
    fake.send({ t: "want", what: "longshot" });
    await game.frames(3);
    assert.ok(game.ui.window("Squadala")?.open, "the window stays");
    assert.equal(inputs(fake).length, 0, "no press of the module's");
  },

  "want restart asks once more; Restart now answers yes, through the kit": async (game, assert) => {
    const fake = await connected(game);
    await opened(game, fake);
    fake.send({ t: "want", what: "restart", how: "kit", text: "Restart the game now?" });
    await game.frames(3);
    const t = game.ui.text();
    assert.ok(t.includes("Restart the game now?") && t.includes("Restart now") && t.includes("Not now"));
    game.ui.nav("confirm");   // (Restart now has the focus)
    await game.frames(3);
    const answers = fake.got.filter((m) => m.t === "restart");
    assert.equal(answers.length, 1);
    assert.equal(answers[0].answer, "yes");
    assert.ok(!game.modsTab.edits().includes("restartToApply"), "the kit's restart is the module's");
    assert.ok(game.ui.text().includes("Host a game"), "the page again");
  },

  "a game the kit did not start: yes restarts through Longshot's builder; B is not now": async (game, assert) => {
    const fake = await connected(game);
    await opened(game, fake);
    fake.send({ t: "want", what: "restart", how: "longshot", text: "Restart the game now?" });
    await game.frames(3);
    game.ui.nav("back");
    await game.frames(4);
    let answers = fake.got.filter((m) => m.t === "restart");
    assert.equal(answers.length, 1);
    assert.equal(answers[0].answer, "no");
    assert.equal(inputs(fake, "back").length, 0, "B on the question is not the module's Back");
    assert.ok(game.ui.window("Squadala")?.open, "the window stays, on its page");
    fake.send({ t: "want", what: "restart", how: "longshot", text: "Restart the game now?" });
    await game.frames(3);
    game.ui.press("Restart now");
    await game.frames(3);
    answers = fake.got.filter((m) => m.t === "restart");
    assert.equal(answers[answers.length - 1].answer, "yes");
    assert.ok(game.modsTab.edits().includes("restartToApply"), JSON.stringify(game.modsTab.edits()));
  },
} satisfies Tests;
