// SPDX-License-Identifier: GPL-3.0-or-later
// The local pace's OS side (coop_local_pace.h, design-unfocus-436 phase 1): the block the games of this PC share, this
// game's slot in it, the frame count, this game's own cap, and the log lines. Phase 1 sets no cap: it says what it
// would do. Windows only; elsewhere every game is alone (phase 4: the POSIX form).
#include "coop_local_pace.h"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>

#include "common/logging.h"
#include "coop_longshot_settings.h"
#include "coop_window_brand.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace CoopLocalPace {

#ifdef _WIN32
namespace {

// One slot as it sits in the shared block: plain aligned 32/64-bit fields (x64 reads and writes them whole); the pid is
// claimed by InterlockedCompareExchange. Never reordered or grown: every game of the PC reads the same layout ("-v1").
struct Slot {   // (8-aligned by its LONG64)
    volatile LONG pid;
    volatile LONG fps_x10;
    volatile LONG own_cap;
    volatile LONG in_play;
    volatile LONG front;
    volatile LONG spare;
    volatile LONG64 beat_ms;
};
static_assert(sizeof(Slot) == 32, "the shared block's layout is fixed (squadala-local-pace-v1)");
constexpr wchar_t kBlockName[] = L"Local\\squadala-local-pace-v1";

Sample Read(const Slot& s) {
    Sample out;
    out.pid = static_cast<std::uint32_t>(s.pid);
    out.fps_x10 = static_cast<std::uint32_t>(s.fps_x10);
    out.own_cap = s.own_cap;
    out.in_play = static_cast<std::uint32_t>(s.in_play);
    out.front = static_cast<std::uint32_t>(s.front);
    out.beat_ms = static_cast<std::uint64_t>(s.beat_ms);
    return out;
}

// The block, made by the first game of the PC and opened by the others (CreateFileMappingW does both). nullptr: it
// cannot be made (logged once): this game counts as alone, as before.
Slot* Block() {
    static Slot* block = [] () -> Slot* {
        HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                      static_cast<DWORD>(sizeof(Slot) * kSlots), kBlockName);
        if (h == nullptr) {
            LOG_WARNING(Core, "coop: local pace: the block the games of this PC share cannot be made (error {}): this "
                              "game counts as alone", GetLastError());
            return nullptr;
        }
        void* view = MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Slot) * kSlots);
        if (view == nullptr) {
            LOG_WARNING(Core, "coop: local pace: the shared block cannot be mapped (error {}): this game counts as alone",
                        GetLastError());
            CloseHandle(h);
            return nullptr;
        }
        return static_cast<Slot*>(view);   // (the handle stays open for the process's life: the block lives while one does)
    }();
    return block;
}

// This process's game window (CoopWindowBrand's classes), kept while it lives.
struct Found {
    HWND hwnd = nullptr;
};
BOOL CALLBACK Each(HWND h, LPARAM l) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    char cls[64] = {};
    GetClassNameA(h, cls, sizeof cls);
    if (!CoopWindowBrand::IsGameWindowClass(cls)) return TRUE;
    reinterpret_cast<Found*>(l)->hwnd = h;
    return FALSE;
}
HWND GameWindow() {
    static HWND window = nullptr;
    if (window == nullptr || !IsWindow(window)) {
        Found f;
        EnumWindows(Each, reinterpret_cast<LPARAM>(&f));
        window = f.hwnd;
    }
    return window;
}

bool InFront() {
    DWORD pid = 0;
    const HWND front = GetForegroundWindow();
    return front != nullptr && (GetWindowThreadProcessId(front, &pid), pid) == GetCurrentProcessId();
}

// The menu row's index, found once by key and checked at every read (rows come and go only with another Hookshot).
std::optional<int> FrameRateCapRow() {
    static int index = -1;
    if (index >= 0) {
        if (auto s = CoopLongshotSettings::At(index); s && s->key == "frame_rate_cap") return s->value;
    }
    index = -1;
    for (int i = 0; i < CoopLongshotSettings::kMaxRows; ++i) {
        auto s = CoopLongshotSettings::At(i);
        if (!s) break;
        if (s->key == "frame_rate_cap") {
            index = i;
            return s->value;
        }
    }
    return std::nullopt;
}

// This game's own cap, re-read each window (the Insert menu changes the row in play).
int ReadOwnCap() {
    static const char* env = std::getenv("HOS_FPS_MAX");
    if (env != nullptr) return OwnCap(env, nullptr);
    const std::optional<int> row = FrameRateCapRow();
    static bool said = false;
    if (!row && !said) {
        said = true;
        LOG_INFO(Core, "coop: local pace: this Hookshot does not hand the frame_rate_cap row: own cap taken as 60");
    }
    return row ? OwnCap(nullptr, &*row) : 60;
}

bool Off() {
    static const bool off = [] {
        const char* v = std::getenv("LICHII_COOP_LOCAL_PACE");
        if (v == nullptr) return false;
        std::string s(v);
        for (char& c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        return s == "0" || s == "no" || s == "off" || s == "false";
    }();
    return off;
}

std::atomic<std::uint32_t> g_frames{0};
std::atomic<bool> g_busy{false};

void Window(bool (*in_play)()) {
    static const Tuning tuning;
    static std::uint64_t window_start = 0;
    static int slot = -2;   // -2: not claimed yet, -1: no free slot (logged once)
    static LogClock clock;
    static int would = 0;
    const std::uint64_t now = GetTickCount64();
    if (window_start == 0) {
        window_start = now;
        g_frames.store(0);
        return;
    }
    if (now - window_start < tuning.window_ms) return;
    const std::uint32_t frames = g_frames.exchange(0);
    const std::uint64_t elapsed = now - window_start;
    window_start = now;
    Slot* block = Block();
    if (block == nullptr || slot == -1) return;
    const std::uint32_t pid = GetCurrentProcessId();
    if (slot == -2) {
        slot = Claim(
            kSlots, pid, now, [block](int i) { return Read(block[i]); },
            [block](int i, std::uint32_t expected, std::uint32_t mine) {
                return InterlockedCompareExchange(&block[i].pid, static_cast<LONG>(mine), static_cast<LONG>(expected)) ==
                       static_cast<LONG>(expected);
            },
            tuning);
        if (slot < 0) {
            LOG_INFO(Core, "coop: local pace: {} games already share this PC's block: this game is not counted", kSlots);
            return;
        }
    }
    Slot& mine = block[slot];
    if (static_cast<std::uint32_t>(mine.pid) != pid) {   // (taken over: we did not beat for alive_ms; claim again)
        slot = -2;
        return;
    }
    Sample me;
    me.pid = pid;
    me.fps_x10 = static_cast<std::uint32_t>((static_cast<std::uint64_t>(frames) * 10000 + elapsed / 2) / elapsed);
    me.own_cap = ReadOwnCap();
    const HWND window = GameWindow();
    me.in_play = in_play != nullptr && in_play() && !(window != nullptr && IsIconic(window)) ? 1 : 0;
    me.front = InFront() ? 1 : 0;
    me.beat_ms = now;
    mine.fps_x10 = static_cast<LONG>(me.fps_x10);
    mine.own_cap = me.own_cap;
    mine.in_play = static_cast<LONG>(me.in_play);
    mine.front = static_cast<LONG>(me.front);
    mine.beat_ms = static_cast<LONG64>(now);

    Sample all[kSlots];
    for (int i = 0; i < kSlots; ++i) all[i] = Read(block[i]);
    const int others = Others(now, all, kSlots, pid, tuning);
    if (LineDue(clock, others + 1, now, tuning)) {
        LOG_INFO(Core, "{}", LogLine(now, all, kSlots, me, tuning));
    }
    const int cap = CapFor(others, me.own_cap, Off(), tuning);
    if (cap != 0 && cap != would) {
        LOG_INFO(Core, "{}", WouldLine(cap, me.own_cap));
    }
    would = cap;
}

}  // namespace

void Tick(bool frame_site, bool (*in_play)()) {
    if (frame_site) g_frames.fetch_add(1, std::memory_order_relaxed);
    // (the frame and the present sites can come on two threads: one of them does the window's work)
    if (g_busy.exchange(true, std::memory_order_acquire)) return;
    Window(in_play);
    g_busy.store(false, std::memory_order_release);
}
#else
void Tick(bool, bool (*)()) {}
#endif

}  // namespace CoopLocalPace
