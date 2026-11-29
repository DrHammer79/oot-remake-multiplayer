// SPDX-License-Identifier: GPL-3.0-or-later
// Row 11 G1: the remote native copies' component tables (coop_native_guard.h).
#include "coop_native_guard.h"

#include <atomic>

namespace CoopNativeGuard {
namespace {

// Plain words (Hookshot's C reads them with __atomic_load_n); written here only through std::atomic_ref.
alignas(64) std::uint64_t g_words[kSlots] = {};

std::atomic_ref<std::uint64_t> Word(std::size_t i) { return std::atomic_ref<std::uint64_t>(g_words[i]); }

}  // namespace

bool Set(std::uint8_t number, std::uint64_t table, std::uint64_t local_table) {
    if (number < 1 || number > kSlots) return false;
    if (table == 0 || table == local_table) {
        Word(number - 1u).store(0, std::memory_order_relaxed);
        return false;
    }
    Word(number - 1u).store(table, std::memory_order_relaxed);
    return true;
}

void Clear(std::uint8_t number) {
    if (number >= 1 && number <= kSlots) Word(number - 1u).store(0, std::memory_order_relaxed);
}

void ClearAll() {
    for (std::size_t i = 0; i < kSlots; ++i) Word(i).store(0, std::memory_order_relaxed);
}

bool IsCopy(std::uint64_t table) {
    if (table == 0) return false;
    for (std::size_t i = 0; i < kSlots; ++i) {
        if (Word(i).load(std::memory_order_relaxed) == table) return true;
    }
    return false;
}

const std::uint64_t* Words() { return g_words; }

}  // namespace CoopNativeGuard
