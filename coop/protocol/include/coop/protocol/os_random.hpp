// Random bytes from the OS's cryptographic source (BCryptGenRandom, getrandom,
// arc4random_buf): the one source for keys, tokens, codes and ids.
// Not std::random_device: on Linux it can read the CPU's own generator, which
// was seen to give 0 far too often on one PC.
// Each call stops the program if there is no random source: a guessable key is
// worse than stopping.
#pragma once

#include <cstdint>
#include <span>

namespace coop::protocol {

void os_random(std::span<std::uint8_t> out);  // fills all of out
std::uint32_t os_random_u32();
std::uint64_t os_random_u64();

}  // namespace coop::protocol
