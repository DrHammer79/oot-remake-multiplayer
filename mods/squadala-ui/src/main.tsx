// The Squadala window (design-longshot4-ui section 2.1): co-op's tabs as the module says them, in a window docked at
// the screen's start edge. The mod is a renderer with no co-op logic: it connects to the module's endpoint
// (proto.ts endpoints), draws each `page`, and sends the player's presses back as `input` (hos_coop_menu_input).
//
// Selection (open point 2): the module owns `selected`; the engine owns the focus. Each row is one focus stop with a
// focusKey of its own; the row the focus reaches says `input select` to the module, and the page's selected row has
// autoFocus, so the page wins when the two disagree. HEADING and NOTE rows are text, never focused.
// CHOICE and TOGGLE rows (open point 1): the kit's Choice over three options, the value in the middle (proto.ts
// choiceStep): Left and Right are the module's Left and Right.
// Back: the engine closes a focused window on Esc and B. The mod then sends `input back`; when the module took it
// (a page to go back to, a field's typing to end), the window opens again on the page it now shows; when not, it
// stays closed and the tab is hidden, as Back with nowhere to go closed Hookshot's menu.
import ipc from "longshot/ipc";
import modsHost from "longshot/mods-host";
import { every } from "longshot/time";
import { action } from "longshot/input";
import { ButtonPrompt, Pressable, Text, Window, mount, styles } from "longshot/ui";
import type { Mounted, UiNode } from "longshot/ui";
import { Choice, Column, Row as KitRow, Tabs, TextInput } from "longshot/ui/kit";
import {
  CAPS, CHOICE, Frames, HEADING, NOTE, TOGGLE, VERSION, choiceStep, endpoints, frame,
} from "./proto.ts";
import { handle } from "./mods.ts";
import type { FromModule, InputEv, Page, Row } from "./proto.ts";

const MOD_VERSION = "0.1.0";
const TITLE = "Squadala";
const RETRY_SECONDS = 2;

const s = styles({
  body: { flexDirection: "column", gap: 12, padding: 16, size: { width: 720 } },
  row: { flexDirection: "row", alignItems: "center", justifyContent: "spaceBetween", padding: 8, gap: 16 },
  name: { flexGrow: 1 },
  value: { color: "$muted" },
  fixed: { opacity: 0.5 },
  heading: { color: "$accent", fontWeight: "bold" },
  note: { color: "$muted" },
  help: { flexDirection: "column", gap: 6, padding: 12, border: 2, borderColor: "$border", borderRadius: "$radius" },
  helpTitle: { fontWeight: "bold" },
  gold: { color: "#e8c050" },
  prompts: { flexDirection: "row", gap: 16, alignItems: "center" },
});

// ---- the link ----

interface State {
  connected: boolean;
  mismatch: boolean;
  tabs: string[];
  tab: number;
  pages: Map<number, Page>;
}
const state: State = { connected: false, mismatch: false, tabs: [], tab: 0, pages: new Map() };

let conn: ReturnType<typeof ipc.connect> | null = null;
let tried = 0;          // the endpoint tried now (endpoints()'s index)
let waiting = false;    // between two rounds of endpoints
let seq = 0;
const backs = new Map<number, number>();   // a Back's seq: its tab

function send(msg: object): void {
  const f = frame(msg);
  if (f && conn && !conn.send(f)) dropped();
}

function connectNext(): void {
  const list = endpoints(ipc.pid);
  if (tried >= list.length) {   // (none answered: again in a while; the module may not be up yet)
    tried = 0;
    waiting = true;
    return;
  }
  const c = ipc.connect(list[tried]);
  conn = c;
  const frames = new Frames();
  c.closed.on(() => {
    if (conn !== c) return;
    if (state.connected) {
      dropped();
    } else {
      conn = null;
      tried++;
      connectNext();
    }
  });
  c.data.on((bytes) => {
    if (conn !== c) return;
    for (const m of frames.push(bytes)) receive(m as FromModule);
    if (frames.broken) {
      c.close();
      dropped();
    }
  });
  send({ t: "hello", v: VERSION, mod: MOD_VERSION, lang: "", pid: ipc.pid, caps: CAPS });
  if (win?.isOpen) send({ t: "show", tab: state.tab });   // (a reconnect: the window still open)
}

function dropped(): void {
  const c = conn;
  conn = null;
  if (c) {
    try { c.close(); } catch { /* (already released) */ }
  }
  state.connected = false;
  tried = 0;
  waiting = true;
  render();
}

every(RETRY_SECONDS, () => {
  if (waiting && conn === null) {
    waiting = false;
    connectNext();
  }
});

function receive(m: FromModule): void {
  switch (m.t) {
    case "hello_r":
      state.connected = true;
      state.mismatch = m.v !== VERSION;
      state.tabs = m.tabs;
      break;
    case "tabs":
      state.tabs = m.tabs;
      if (state.tab >= m.tabs.length) state.tab = 0;
      break;
    case "page":
      state.pages.set(m.tab, m);
      break;
    case "input_r": {
      const tab = backs.get(m.seq);
      if (tab !== undefined) {
        backs.delete(m.seq);
        if (m.taken) openWindow(tab, true);   // (somewhere to go back to: the window stays)
        else send({ t: "hide", tab });
      }
      break;
    }
    case "want":
      if (m.what === "open" && m.tab !== undefined) openWindow(m.tab, true);
      else if (m.what === "close") closeWindow(false);
      // (longshot, restart: design-longshot4-ui group G2)
      break;
    case "mods_set":
    case "mods_move":
      // (the Mods page's edits through mods-host, src/mods.ts; the answer whenever it settles, never dropped)
      void handle(modsHost, m as unknown as Record<string, unknown>).then((r) => send(r));
      return;
    default:
      break;
  }
  render();
}

function press(ev: InputEv, arg = 0, arg2 = 0): number {
  const n = ++seq;
  send({ t: "input", seq: n, tab: state.tab, ev, arg, arg2 });
  return n;
}

// ---- the window ----

let win: Mounted | null = null;
let version = 0;
let closing = false;   // (the mod closes it itself: no Back)

function openWindow(tab: number, focus: boolean): void {
  if (tab < 0 || (state.tabs.length > 0 && tab >= state.tabs.length)) return;
  const changed = tab !== state.tab || !win?.isOpen;
  state.tab = tab;
  if (!win) win = mount(<Squadala v={++version} />, { open: true, focus });
  else if (!win.isOpen) win.open();
  if (changed) send({ t: "show", tab });
  render();
}

function closeWindow(hide: boolean): void {
  if (!win) return;
  closing = true;
  win.unmount();
  win = null;
  closing = false;
  if (hide) send({ t: "hide", tab: state.tab });
}

/** The engine closed it (Esc, B, its close box, the Open Squadala key): the module's Back */
function onClosed(): void {
  if (closing) return;
  win?.unmount();
  win = null;
  if (!state.connected) return;
  const n = press("back");
  backs.set(n, state.tab);
}

action("open").pressed.on(() => {
  if (win?.isOpen) closeWindow(true);
  else openWindow(state.tab, true);
});

function render(): void {
  if (win) win.update(<Squadala v={++version} />);   // (a new prop: the same props would not render again)
}

function Squadala(_: { v: number }): UiNode {
  return (
    <Window title={TITLE} dock="start" closeOn="open" onClose={onClosed}>
      <Column style={s.body}>
        {!state.connected ? <Text style={s.note}>Connecting to co-op...</Text>
          : state.mismatch ? <Text style={s.note}>Squadala needs its matching game build.</Text>
          : <Tabs titles={state.tabs} selected={state.tab} onChange={(i) => openWindow(i, false)}>
              {state.tabs.map((_, i) => (i === state.tab ? <PageView key={i} page={state.pages.get(i)} /> : <Column key={i} />))}
            </Tabs>}
      </Column>
    </Window>
  );
}

function PageView({ page }: { page: Page | undefined }): UiNode {
  if (!page) return <Text style={s.note}>...</Text>;
  return (
    <Column style={{ gap: 4 }}>
      {page.rows.map((r, i) => <RowView key={`${page.tab}:${i}`} row={r} index={i} page={page} />)}
      {(page.help_title || page.help || page.hint || page.gold) ? (
        <Column style={s.help}>
          {page.help_title ? <Text style={s.helpTitle}>{page.help_title}</Text> : null}
          {page.help ? <Text>{page.help}</Text> : null}
          {page.hint ? <Text style={s.note}>{page.hint}</Text> : null}
          {page.gold ? <Text style={s.gold}>{page.gold}</Text> : null}
        </Column>
      ) : null}
      <KitRow style={s.prompts}>
        {page.change ? <KitRow style={{ gap: 6 }}><ButtonPrompt action="leftright" /><Text>{page.change}</Text></KitRow> : null}
        {page.confirm ? <KitRow style={{ gap: 6 }}><ButtonPrompt action="confirm" /><Text>{page.confirm}</Text></KitRow> : null}
        {page.back ? <KitRow style={{ gap: 6 }}><ButtonPrompt action="back" /><Text>{page.back}</Text></KitRow> : null}
      </KitRow>
    </Column>
  );
}

function RowView({ row, index, page }: { row: Row; index: number; page: Page }): UiNode {
  if (row.kind === HEADING) return <Text style={s.heading}>{row.name}</Text>;
  if (row.kind === NOTE) return <Text style={s.note}>{row.name}</Text>;
  const key = `row:${page.tab}:${index}`;
  const selected = page.selected === index;
  const focus = () => {
    if (page.selected !== index) press("select", index);
  };
  const look = row.fixed ? [s.row, s.fixed] : s.row;
  if (page.typing && selected) {   // (the module's field: a real text field, IME and paste the engine's)
    return (
      <KitRow style={look}>
        <Text style={s.name}>{row.name}</Text>
        <TextInput value={row.value} label={row.name} focusKey={key} autoFocus
          onChange={(v) => send({ t: "text", seq: ++seq, tab: page.tab, row: index, value: v })}
          onSubmit={() => press("confirm")} />
      </KitRow>
    );
  }
  if (row.kind === CHOICE || row.kind === TOGGLE) {
    const value = row.kind === TOGGLE ? (row.on ? "On" : "Off") : row.value;
    return (
      <KitRow style={look}>
        <Text style={s.name}>{row.name}</Text>
        <Choice options={[`‹ ${value}`, value, `${value} ›`]} value={1} label={row.name} focusKey={key}
          autoFocus={selected} onFocus={focus}
          onChange={(i) => {
            const step = choiceStep(i);
            if (step) press(step);
            else press("confirm");
          }} />
      </KitRow>
    );
  }
  // ACTION (and any kind a newer module adds): Confirm does it; a value with `right` shows a chevron (row 0031)
  return (
    <Pressable style={look} focusKey={key} autoFocus={selected} label={row.name} onFocus={focus}
      onPress={() => {
        if (page.selected !== index) press("select", index);
        press("confirm");
      }}>
      <Text style={s.name}>{row.name}</Text>
      {row.value ? <Text style={s.value}>{row.right ? `${row.value} ›` : row.value}</Text>
        : row.right ? <Text style={s.value}>{"›"}</Text> : null}
    </Pressable>
  );
}

// An edit made anywhere (v4's own Mods tab too): the module reads profile.json again.
modsHost.profileChanged.on(() => send({ t: "mods_changed" }));

connectNext();
