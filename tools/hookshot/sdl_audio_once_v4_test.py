#!/usr/bin/env python3
"""patches-v4 0023's part from v3 0033 (tracker row 156; design-v3-to-v4-test-move-0145 P1-A): Longshot's microphones
start SDL's audio once, not at every list and open. Run on Longshot 4's source with patches-v4 applied
(tools/ci/longshot_v4_tree.sh), on Linux with gcc:
    python -I -B sdl_audio_once_v4_test.py <patched source> [--cc gcc] [--patches hookshot/patches-v4]
host/hos_sdl.c is compiled as the Linux build compiles it (host/posix's Win32 layer) and linked with a stand-in SDL built
into the same program: its LoadLibraryA / GetProcAddress hand out the stand-in's functions, which count
SDL_InitSubSystem's audio callers in 8 bits and, when the count is 0 again, start SDL's audio from scratch the way SDL
3.4's SDL_InitAudio does: the running audio quits first and every SDL_AudioStream is destroyed. A microphone is opened
and kept, then 1000 rounds of what host/nn_audio_in.c and the co-op module do: list the microphones, open and close
another one (the co-op voice's push to talk), read the kept one. Longshot 4.2's own hos_sdl_init starts each subsystem
once too (its `started` mask), so four builds of the file:
  with-0023               (as shipped)                                    must pass;
  with-0023-alone         (upstream's mask taken out: 0023 holds alone)   must pass;
  without-0023-or-mask    (0023's hos_sdl.c hunks reversed, git apply -R, and the mask out) must FAIL: the stand-in shows
                          the crash;
  without-0023            (reversed, upstream's mask kept)                printed only.
Exit status 0 when all hold.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PATCH = "0023-coop-v4-voice.patch"
ROUNDS = 1000
MASK = "const uint32_t want = subsystems & ~started;"   # (Longshot 4.2's hos_sdl_init: each subsystem started once)

# The stand-in SDL: what SDL 3.4 does for the calls the microphones make.
FAKE_SDL = r'''
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef struct Stream { uint32_t magic; struct Stream *next; } Stream;
static Stream *streams;                 /* (SDL's existing streams) */
static uint8_t audio_count;             /* (SDL_SubsystemRefCount[audio]: 8 bits, as SDL's) */
static int driver_running, inits, quits, freed_uses, live;
static int valid(void *s) {
    for (Stream *p = streams; p; p = p->next)
        if (p == s && p->magic == 0x5354524du) return 1;
    return 0;
}
static void quit_audio(void) {          /* (SDL_QuitAudio: every stream destroyed, kept allocated: a use is counted) */
    while (streams) {
        Stream *s = streams;
        streams = s->next, s->magic = 0, live--;
    }
    quits++;
}
_Bool SDL_InitSubSystem(uint32_t flags) {
    if (flags & 0x10) {
        if (audio_count == 0) {          /* (SDL_ShouldInitSubsystem) */
            audio_count++;
            if (driver_running) quit_audio();   /* (SDL_InitAudio: "shutdown driver if already running") */
            driver_running = 1, inits++;
        } else {
            audio_count++;               /* (SDL_IncSubsystemRefCount: wraps at 256) */
        }
    }
    return 1;
}
void SDL_QuitSubSystem(uint32_t flags) { (void)flags; }
void *SDL_malloc(size_t n) { return malloc(n); }
void SDL_free(void *p) { free(p); }
const char *SDL_GetError(void) { return ""; }
uint32_t *SDL_GetAudioRecordingDevices(int *count) {
    uint32_t *ids = (uint32_t *)malloc(2 * sizeof *ids);
    ids[0] = 7, ids[1] = 0;
    if (count) *count = 1;
    return ids;
}
const char *SDL_GetAudioDeviceName(uint32_t id) { return id == 7 ? "Test microphone" : NULL; }
void *SDL_OpenAudioDeviceStream(uint32_t id, const void *spec, void *cb, void *user) {
    (void)id, (void)spec, (void)cb, (void)user;
    Stream *s = (Stream *)calloc(1, sizeof *s);
    s->magic = 0x5354524du, s->next = streams, streams = s, live++;
    return s;
}
_Bool SDL_ResumeAudioStreamDevice(void *s) { return valid(s); }
int SDL_GetAudioStreamAvailable(void *s) {
    if (!valid(s)) { freed_uses++; return -1; }
    return 64;
}
int SDL_GetAudioStreamData(void *s, void *buf, int len) {
    if (!valid(s)) { freed_uses++; return -1; }
    memset(buf, 0, (size_t)len);
    return len;
}
_Bool SDL_ClearAudioStream(void *s) {
    if (!valid(s)) { freed_uses++; return 0; }
    return 1;
}
void SDL_DestroyAudioStream(void *s) {
    if (!s) return;
    if (!valid(s)) { freed_uses++; return; }
    Stream **p = &streams;
    while (*p != s) p = &(*p)->next;
    *p = ((Stream *)s)->next, ((Stream *)s)->magic = 0, live--;
    free(s);
}
void fake_sdl_counts(int *out) {
    out[0] = inits, out[1] = quits, out[2] = freed_uses, out[3] = live, out[4] = audio_count;
}
'''

# The Win32 calls hos_sdl.c loads SDL with (host/posix's are dlopen's): the stand-in, by name.
HARNESS = r'''
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include "hos_sdl.h"
struct Sym { const char *name; void *fn; };
extern const struct Sym fake_syms[];
void fake_sdl_counts(int *out);
void hos_log(const char *fmt, ...) { (void)fmt; }
void Sleep(DWORD ms) { (void)ms; }
DWORD GetModuleFileNameA(HMODULE m, LPSTR out, DWORD cap) { (void)m; snprintf(out, cap, "/stand-in/longshot"); return (DWORD)strlen(out); }
HMODULE LoadLibraryA(LPCSTR name) {
    const size_t n = strlen(name);
    return n >= 8 && !strcmp(name + n - 8, "SDL3.dll") ? (HMODULE)fake_syms : NULL;   /* (SDL3 only: no SDL2) */
}
FARPROC GetProcAddress(HMODULE m, LPCSTR name) {
    if (m != (HMODULE)fake_syms) return NULL;
    for (const struct Sym *s = fake_syms; s->name; s++)
        if (!strcmp(s->name, name)) return (FARPROC)s->fn;
    return NULL;
}
int main(void) {
    int c[5];
    uint32_t ids[64];
    char names[64][128];
    unsigned char buf[256];
    if (hos_sdl_mic_list(ids, names, 64) != 1) { puts("no microphone listed"); return 2; }
    void *kept = hos_sdl_mic_open(7, 48000, 1, 0x8010);
    if (!kept) { puts("the microphone did not open"); return 2; }
    for (int i = 0; i < %ROUNDS%; i++) {
        hos_sdl_mic_list(ids, names, 64);
        void *other = hos_sdl_mic_open(7, 48000, 1, 0x8010);
        hos_sdl_mic_close(other);
        if (hos_sdl_mic_available(kept) > 0) hos_sdl_mic_read(kept, buf, sizeof buf);
    }
    fake_sdl_counts(c);
    printf("rounds %d: audio started %d, quit %d, freed streams used %d, live streams %d, count %d\n", %ROUNDS%, c[0], c[1],
           c[2], c[3], c[4]);
    return c[0] == 1 && c[1] == 0 && c[2] == 0 && c[3] == 1 ? 0 : 1;
}
'''


def build_and_run(name, sdl_c, src, cc, work):
    """hos_sdl.c (sdl_c's text) with the stand-in SDL in work/name: the harness's exit status"""
    d = work / name
    d.mkdir()
    (d / "hos_sdl.c").write_text(sdl_c, encoding="utf-8")
    wanted = sorted(set(re.findall(r'"(SDL_[A-Za-z0-9_]+)"', sdl_c)))
    defined = set(re.findall(r"^[\w *]*?\b(SDL_\w+)\(", FAKE_SDL, re.M))
    table = FAKE_SDL + "".join("static void *stub_%s(void) { return 0; }\n" % n for n in wanted if n not in defined)
    table += "struct Sym { const char *name; void *fn; };\nconst struct Sym fake_syms[] = {\n"
    table += "".join('    {"%s", (void *)%s},\n' % (n, n if n in defined else "stub_" + n) for n in wanted)
    table += "    {0, 0}};\n"
    (d / "fake_sdl.c").write_text(table, encoding="utf-8")
    (d / "harness.c").write_text(HARNESS.replace("%ROUNDS%", str(ROUNDS)), encoding="utf-8")
    # (as Longshot's Linux build compiles host/*.c: builder/crates/build-compile/src/plan.rs plan_host)
    inc = ["-I", str(src / "host" / "posix"), "-D_GNU_SOURCE", "-I", str(src / "host"), "-I", str(src / "builder" / "rt"),
           "-mcx16", "-DA64_RUNTIME"]
    run = lambda args: subprocess.run(args, cwd=d, capture_output=True, text=True)
    objs = []
    for c in ("hos_sdl.c", "harness.c", "fake_sdl.c"):
        o = c[:-2] + ".o"
        r = run([cc, "-c", "-O1", "-w", "-std=gnu11", *inc, "-o", o, c])
        if r.returncode:
            sys.exit("FAIL: %s did not compile:\n%s" % (c, r.stderr[-3000:]))
        objs.append(o)
    # (hos_sdl.c's other parts (window, pads, sound output) call more of Longshot: stand-ins for whatever the link finds
    # missing, never the microphones' own (those are in hos_sdl.c), then link again)
    for _ in range(3):
        r = run([cc, "-o", "harness", *objs, "-lpthread", "-ldl", "-lm"])
        if r.returncode == 0:
            break
        missing = sorted(set(re.findall(r"undefined reference to `(\w+)'", r.stdout + r.stderr)))
        if not missing:
            sys.exit("FAIL: the harness did not link:\n" + (r.stdout + r.stderr)[-3000:])
        with open(d / "stubs.c", "a", encoding="utf-8") as f:
            f.writelines("void *%s(void) { return 0; }\n" % m for m in missing)
        rs = run([cc, "-c", "-O1", "-w", "-o", "stubs.o", "stubs.c"])
        if rs.returncode:
            sys.exit("FAIL: stand-ins did not compile:\n" + rs.stderr[-3000:])
        if "stubs.o" not in objs:
            objs.append("stubs.o")
    else:
        sys.exit("FAIL: the harness did not link:\n" + (r.stdout + r.stderr)[-3000:])
    r = run([str(d / "harness")])
    line = (r.stdout.strip().splitlines() or ["(no output)"])[-1]
    print("%s: %s (exit %d)" % (name, line, r.returncode), flush=True)
    return r.returncode


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("source", type=Path)
    ap.add_argument("--cc", default="gcc")
    ap.add_argument("--patches", type=Path, default=REPO / "hookshot" / "patches-v4")
    a = ap.parse_args()
    src = a.source.resolve()
    patched = (src / "host" / "hos_sdl.c").read_text(encoding="utf-8")
    if "rec.audio_on" not in patched:
        sys.exit("FAIL: host/hos_sdl.c has no audio-once start (patches-v4 0023 not applied)")
    git = shutil.which("git")
    if not git:
        sys.exit("FAIL: git not found (the reversed file is made with git apply -R)")
    with tempfile.TemporaryDirectory(prefix="sdl-audio-once-v4-") as t:
        work = Path(t)
        old = work / "old"
        (old / "host").mkdir(parents=True)
        (old / "host" / "hos_sdl.c").write_text(patched, encoding="utf-8")
        r = subprocess.run([git, "apply", "-R", "--include=host/hos_sdl.c", str(a.patches.resolve() / PATCH)], cwd=old,
                           capture_output=True, text=True)
        if r.returncode:
            sys.exit("FAIL: patches-v4 0023's hos_sdl.c hunks did not reverse:\n" + r.stderr)
        reversed_c = (old / "host" / "hos_sdl.c").read_text(encoding="utf-8")
        if patched.count(MASK) != 1 or reversed_c.count(MASK) != 1:
            sys.exit("FAIL: hos_sdl_init has no `%s` (Longshot's own start-once changed: read it again)" % MASK)
        unmask = lambda c: c.replace(MASK, "const uint32_t want = subsystems; (void)started;")
        now = build_and_run("with-0023", patched, src, a.cc, work)
        alone = build_and_run("with-0023-alone", unmask(patched), src, a.cc, work)
        before = build_and_run("without-0023-or-mask", unmask(reversed_c), src, a.cc, work)
        build_and_run("without-0023", reversed_c, src, a.cc, work)
    if now != 0 or alone != 0:
        sys.exit("FAIL: with patches-v4 0023 SDL's audio restarted or a stream was used freed")
    if before == 0:
        sys.exit("FAIL: without 0023 and the mask the rounds passed too: the stand-in shows nothing")
    print("sdl_audio_once_v4_test: ok (%d rounds: one start with 0023, also alone; without both the restart frees the "
          "kept stream)" % ROUNDS)


if __name__ == "__main__":
    main()
