// SPDX-License-Identifier: GPL-3.0-or-later
// tooling-crash-record-boss-brains-0144 (row 1313, reports/rca-crash-null-node-800e9a54-0144.md): the boss table's brain
// state (CoopBossNative::Table::CrashNote) kept in the crash block, so the next crash record names the copy and its brain
// verb (its coop_note lines; patch-v4 0068 hos_crash_note, a host_sym row of Longshot 4 only: a v3 game has neither the
// row nor such an export, and finds nothing). Rebuilt every kFrames frames and handed over only when it changed; co-op
// off: the note emptied once (a later solo crash names no stale boss). Not found: asked again every kRetry frames while
// co-op is on. Called from the module's frame (coop_hookshot.cpp Frame, HOS_COOP_SITE_FRAME), one thread.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "coop_boss_native.h"
#include "coop_host_sym.h"

namespace CoopCrashNote {

inline constexpr std::size_t kCap = 1536;       // (host/hos_crash_record.h HOS_CRASH_NOTE_CAP)
inline constexpr std::uint32_t kFrames = 10;
inline constexpr std::uint32_t kRetry = 600;

inline void Frame(bool on) {
    using NoteFn = void (*)(const char*, std::uint32_t);
    static NoteFn note = nullptr;
    static std::uint32_t frame = 0;
    static std::string last;
    ++frame;
    if (note == nullptr) {
        if (!on || frame % kRetry != 1) return;
        note = reinterpret_cast<NoteFn>(CoopHostSym::Find("hos_crash_note"));
        if (note == nullptr) return;
    }
    if (!on) {
        if (!last.empty()) {
            note("", 0);
            last.clear();
        }
        return;
    }
    if (frame % kFrames != 0) return;
    std::string text = CoopBossNative::TheTable().CrashNote(kCap);
    if (text == last) return;
    note(text.data(), static_cast<std::uint32_t>(text.size()));
    last = std::move(text);
}

} // namespace CoopCrashNote
