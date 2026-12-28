// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The calls a game Shooter took on its owner's game, for the other games to make on their copy: a boss part's
// (OBJECT_SAMPLE components 30 and 39) and a player's Mirror Shield's (PLAYER_SAMPLE components 14 and 15). A header of
// its own: objects.hpp includes player.hpp, and both need these.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace coop::protocol {

// Component 30 (rows 222 and 286, protocol 18; 0.12.0 is the first release with it, so no bump): the calls a boss
// part's Shooter took on its owner's game, the game's own three verbs (prepare wakes a kept bullet, shoot fires it,
// sleep puts it back; hos_coop_boss_shooter.h). A copy runs the same calls through the same verbs
// (lichii/hook/coop_boss_shooter.h), so the owner's game decides every shot. `asked`: the record the caller asked
// (-1: the first free one); `index`: the record prepare took (else as asked). `tail` holds the params' plain words:
// kBossShooterPrepareTail for prepare, kBossShooterShootTail for shoot (the rest 0), none for sleep; on the wire
// only those bytes. seq is the owner's count for this part, from 1; recent holds the newest kMaxBossShooterCalls,
// oldest first, seqs rising, nonzero, at most `seq`. An empty list with any seq (also 0) is valid: it tells a copy
// its owner shares shots.
// Protocol 28 (design-boss-rally-0151 P-A): kind 4, reflect: the owner's game sent the shot of record (key, asked)
// back to its maker (Shooter::RequestChangeStateReflected: its own Link's return, or another player's rally_return
// DAMAGE it took); a copy asks the same of its own record, so the ball flies back on every screen. No tail.
inline constexpr std::size_t kBossShooterTail = 0x48;
inline constexpr std::size_t kBossShooterPrepareTail = 0x48;
inline constexpr std::size_t kBossShooterShootTail = 0x20;
inline constexpr std::size_t kMaxBossShooterCalls = 8;
enum class BossShooterKind : std::uint8_t { prepare = 1, shoot = 2, sleep = 3, reflect = 4 };
struct BossShooterCall {
  std::uint32_t seq = 0;
  BossShooterKind kind = BossShooterKind::prepare;
  std::uint32_t key = 0;
  std::int32_t asked = -1;
  std::int32_t index = -1;
  std::array<std::uint8_t, kBossShooterTail> tail{};
  bool operator==(const BossShooterCall&) const = default;
};
struct BossShooterCalls {
  std::uint32_t seq = 0;  // the newest call's seq (0: none yet)
  std::vector<BossShooterCall> recent;
  bool operator==(const BossShooterCalls&) const = default;
};
// The bytes of a call's tail that go on the wire.
constexpr std::size_t BossShooterTailOnWire(BossShooterKind kind) {
  return kind == BossShooterKind::prepare ? kBossShooterPrepareTail
       : kind == BossShooterKind::shoot   ? kBossShooterShootTail
                                          : 0;
}

// Component 39 (design-ganon-copy-shots-0144, protocol 27): what differs from one node's params block to another's, for
// the prepare and shoot calls of component 30 (the same `seq`), so a copy builds the block itself
// (lichii/hook/coop_boss_shooter.h BuildPrepare, BuildShoot). `cls`: 0 a prepare, else the shoot params' class.
// `name`: a prepare's bone or socket ("": none). `plain`: a shoot's plain words from +0x1920 to its class's end (they
// hold the game's "none" NaNs: not checked). `list`: the block's overwrite list (the shot's own AI values).
inline constexpr std::size_t kMaxShooterBodyName = 63;
inline constexpr std::size_t kMaxShooterBodyValues = 12;
inline constexpr std::size_t kMaxShooterBodyValueName = 79;
inline constexpr std::size_t kMaxShooterBodyBytes = 1400;  // all of one sample's bodies on the wire
enum class ShooterValueType : std::uint8_t { s32 = 2, f32 = 3, boolean = 4, vec3 = 5 };  // the game's own numbers
struct ShooterValue {
  ShooterValueType type = ShooterValueType::s32;
  std::string name;
  std::array<std::uint8_t, 12> value{};  // ShooterValueBytes(type) of them, the rest 0
  bool operator==(const ShooterValue&) const = default;
};
struct BossShooterBody {
  std::uint32_t seq = 0;
  BossShooterKind kind = BossShooterKind::prepare;
  std::uint8_t cls = 0;  // 0 prepare; 1 OneShotShooterShoot's, 2 the ground shots' (coop_boss_shooter.h)
  std::string name;
  std::vector<std::uint8_t> plain;
  std::vector<ShooterValue> list;
  bool operator==(const BossShooterBody&) const = default;
};
struct BossShooterBodies {
  std::vector<BossShooterBody> recent;  // oldest first, seqs rising, at most kMaxBossShooterCalls
  bool operator==(const BossShooterBodies&) const = default;
};
constexpr std::size_t ShooterValueBytes(ShooterValueType t) {
  return t == ShooterValueType::vec3 ? 12 : t == ShooterValueType::boolean ? 1 : 4;
}
// The plain bytes of a kind and class (nothing: no such pair).
constexpr std::optional<std::size_t> ShooterPlainBytes(BossShooterKind kind, std::uint8_t cls) {
  if (kind == BossShooterKind::prepare && cls == 0) return 0;
  if (kind == BossShooterKind::shoot && cls == 1) return 0x1980 - 0x1920;
  if (kind == BossShooterKind::shoot && cls == 2) return 0x1998 - 0x1920;
  return std::nullopt;
}
// Whether a body may go on the wire (the limits above, printable names, finite floats in the list), and its bytes there.
bool ValidShooterBody(const BossShooterBody& b);
std::size_t ShooterBodyBytes(const BossShooterBody& b);

}  // namespace coop::protocol
