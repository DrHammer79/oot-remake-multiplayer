// Host and player ids (coop/protocol/player_id.hpp, design-perma-ban-0144): signatures bound to the join, per-host
// player ids and PC parts, the PLAYER_ID body, filler PC ids.

#include <doctest/doctest.h>

#include <vector>

#include "coop/protocol/player_id.hpp"

using namespace coop::protocol;

namespace {

IdSeed seed_of(std::uint8_t b) {
  IdSeed s{};
  s.fill(b);
  return s;
}

JoinNonce nonce_of(std::uint8_t b) {
  JoinNonce n{};
  n.fill(b);
  return n;
}

KeyShare share_of(std::uint8_t b) {
  KeyShare k{};
  k.fill(b);
  return k;
}

}  // namespace

TEST_CASE("player id: the host's signature checks for its own join only") {
  const IdSeed host = seed_of(1);
  const IdPublicKey pub = id_public_key(host);
  const IdSignature sig = host_sign_join(host, nonce_of(2), share_of(3), share_of(4));
  CHECK(host_join_signed(pub, sig, nonce_of(2), share_of(3), share_of(4)));
  // Copied to another connection (another nonce or share): it does not check.
  CHECK_FALSE(host_join_signed(pub, sig, nonce_of(9), share_of(3), share_of(4)));
  CHECK_FALSE(host_join_signed(pub, sig, nonce_of(2), share_of(9), share_of(4)));
  CHECK_FALSE(host_join_signed(pub, sig, nonce_of(2), share_of(3), share_of(9)));
  // Another host's key with this signature: no.
  CHECK_FALSE(host_join_signed(id_public_key(seed_of(5)), sig, nonce_of(2), share_of(3), share_of(4)));
}

TEST_CASE("player id: a player's id and PC parts differ per host, and its signature is bound to the join and host") {
  const IdSeed player = seed_of(7);
  const IdPublicKey host_a = id_public_key(seed_of(1)), host_b = id_public_key(seed_of(2));
  const std::vector<PcHardened> pcs{PcHardened{1, 2, 3}, PcHardened{4, 5, 6}};
  PlayerKey old{};
  old.fill(0x42);
  const PlayerIdBody a = make_player_id(player, host_a, nonce_of(2), share_of(3), share_of(4), pcs, old);
  const PlayerIdBody b = make_player_id(player, host_b, nonce_of(2), share_of(3), share_of(4), pcs, old);
  CHECK(a.key != b.key);
  REQUIRE(a.pcs.size() == 2);
  CHECK(a.pcs[0] != b.pcs[0]);
  CHECK(a.old_key_tag != b.old_key_tag);
  CHECK(a.old_key_tag == old_key_tag(host_a, old));
  CHECK(player_tag(a.key) != player_tag(b.key));
  // The same player, host and PC: the same ids on every join.
  const PlayerIdBody again = make_player_id(player, host_a, nonce_of(8), share_of(8), share_of(8), pcs, old);
  CHECK(again.key == a.key);
  CHECK(again.pcs == a.pcs);
  CHECK(player_id_signed(a, host_a, nonce_of(2), share_of(3), share_of(4)));
  // Copied from another connection, or shown to another host: refused.
  CHECK_FALSE(player_id_signed(a, host_a, nonce_of(8), share_of(3), share_of(4)));
  CHECK_FALSE(player_id_signed(a, host_b, nonce_of(2), share_of(3), share_of(4)));
  // No old key: the tag is all 0.
  const PlayerIdBody none = make_player_id(player, host_a, nonce_of(2), share_of(3), share_of(4), {}, std::nullopt);
  CHECK(none.old_key_tag == OldKeyTag{});
  CHECK(none.pcs.empty());
}

TEST_CASE("player id: PLAYER_ID's body reads back, a wrong size or part count does not") {
  const PlayerIdBody body = make_player_id(seed_of(7), id_public_key(seed_of(1)), nonce_of(2), share_of(3),
                                           share_of(4), std::vector<PcHardened>{PcHardened{9}}, std::nullopt);
  const std::vector<std::uint8_t> bytes = player_id_bytes(body);
  CHECK(bytes.size() + 16 == kMinSealedPlayerIdBytes + kPcPartBytes);
  CHECK(read_player_id(bytes) == body);
  std::vector<std::uint8_t> bad = bytes;
  bad.pop_back();
  CHECK_FALSE(read_player_id(bad));
  bad = bytes;
  bad[kIdKeyBytes + kIdSignatureBytes] = 3;   // three parts: more than kMaxPcParts
  CHECK_FALSE(read_player_id(bad));
  CHECK_FALSE(read_player_id(std::vector<std::uint8_t>(10)));
}

TEST_CASE("player id: filler PC ids count as none, real ones harden the same way each time") {
  CHECK(filler_pc_text(""));
  CHECK(filler_pc_text("00000000-0000-0000-0000-000000000000"));
  CHECK(filler_pc_text("FFFFFFFF-FFFF-FFFF-FFFF-FFFFFFFFFFFF"));
  CHECK(filler_pc_text("03000200-0400-0500-0006-000700080009"));
  CHECK(filler_pc_text("{10101010-0101-1010-0101-010101010101}"));
  CHECK_FALSE(filler_pc_text("6f1c2a9e-4b7d-4e2a-9c3b-8d1e5f0a7b26"));
  CHECK_FALSE(harden_pc_text("uuid", "00000000-0000-0000-0000-000000000000"));
  const auto a = harden_pc_text("guid", "6f1c2a9e-4b7d-4e2a-9c3b-8d1e5f0a7b26");
  const auto b = harden_pc_text("guid", "6F1C2A9E-4B7D-4E2A-9C3B-8D1E5F0A7B26");
  const auto c = harden_pc_text("uuid", "6f1c2a9e-4b7d-4e2a-9c3b-8d1e5f0a7b26");
  REQUIRE(a);
  CHECK(a == b);   // (case and dashes do not matter)
  CHECK(a != c);   // (the kind is in the salt)
  CHECK(id_hex(*a).find("6f1c2a9e") == std::string::npos);
}
