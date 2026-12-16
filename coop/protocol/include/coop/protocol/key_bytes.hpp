#pragma once

// The fixed-size keys and nonces the messages carry (HELLO, JOIN_CHALLENGE,
// JOIN_PROOF, REJOIN_TOKEN): only their sizes and array types, so the message
// headers need neither the join password's rules (join_password.hpp) nor the
// traffic encryption (traffic_crypto.hpp).

#include <array>
#include <cstddef>
#include <cstdint>

namespace coop::protocol {

inline constexpr std::size_t kJoinNonceBytes = 32;
inline constexpr std::size_t kJoinProofBytes = 32;
using JoinNonce = std::array<std::uint8_t, kJoinNonceBytes>;
using JoinProofBytes = std::array<std::uint8_t, kJoinProofBytes>;

inline constexpr std::size_t kKeyShareBytes = 32;
using KeyShare = std::array<std::uint8_t, kKeyShareBytes>;

// A player's own key (protocol 11, the Lobby): 16 random bytes a kit makes
// once and keeps (player-key.txt beside coop.ini), so the host's mutes and
// bans follow the player, not the name. It goes to the server sealed in
// JOIN_PROOF (seal_player_key), never in the plain HELLO, so nobody on the
// way (a relay) reads it, and the server never relays it.
inline constexpr std::size_t kPlayerKeyBytes = 16;
using PlayerKey = std::array<std::uint8_t, kPlayerKeyBytes>;
inline constexpr std::size_t kSealedPlayerKeyBytes = kPlayerKeyBytes + 16;  // the key, then its tag
using SealedPlayerKey = std::array<std::uint8_t, kSealedPlayerKeyBytes>;

}  // namespace coop::protocol
