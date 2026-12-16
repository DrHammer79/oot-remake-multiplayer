// SPDX-License-Identifier: GPL-3.0-or-later
// Steam guest links on the game's side (coop/net/peer_links.hpp; design-steam-relay-0144 phase 5): frames to the
// guest helper, the pair-key seal, up after 8, down after 1 s, the player number from the link, doubles, tiers.
#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "coop/net/peer_links.hpp"
#include "coop/protocol/codec.hpp"

using namespace coop::net;
using namespace coop::protocol;

namespace {
using Frame = std::vector<std::uint8_t>;

struct Side {
  std::vector<Frame> frames;
  std::vector<PeerLink> told;
  std::vector<std::string> logs;
  PeerLinks links;
  Side()
      : links([this] {
          PeerLinksConfig c;
          c.to_helper = [this](std::span<const std::uint8_t> f) { frames.emplace_back(f.begin(), f.end()); };
          c.to_server = [this](const PeerLink& l) { told.push_back(l); };
          c.log = [this](const std::string& s) { logs.push_back(s); };
          return c;
        }()) {}
  std::vector<Frame> take(std::uint8_t kind) {
    std::vector<Frame> out, rest;
    for (Frame& f : frames) (f[0] == kind ? out : rest).push_back(std::move(f));
    frames = std::move(rest);
    return out;
  }
};

PeerOffer offer_of(std::uint8_t other, std::uint64_t member, std::uint8_t key_byte = 7) {
  PeerOffer o;
  o.other = other;
  o.link = 9;
  o.member = member;
  o.pair_key.fill(key_byte);
  o.near_distance = 100.0f;
  o.far_pose_every = 3;
  return o;
}

PlayerSample sample(std::uint32_t seq, Vec3 at = {0, 0, 0}) {
  PlayerSample s;
  s.time = {1, seq};
  s.position = at;
  return s;
}
}  // namespace

TEST_CASE("peer links: an offer opens a link to the offered member, and streams cross it sealed") {
  Side a, b;   // players 2 and 3
  a.links.offer(offer_of(3, 0xB0B), 2);
  b.links.offer(offer_of(2, 0xA11), 3);
  const auto open = a.take(static_cast<std::uint8_t>(LinkFrame::open));
  REQUIRE(open.size() == 1);
  CHECK(open[0] == Frame{1, 9, 0, 0x0B, 0x0B, 0, 0, 0, 0, 0, 0});
  b.take(static_cast<std::uint8_t>(LinkFrame::open));

  a.links.send(Message{sample(1)});
  auto data = a.take(static_cast<std::uint8_t>(LinkFrame::data));
  REQUIRE(data.size() == 1);
  // Sealed: the plain message is not in the frame.
  Frame plain;
  REQUIRE(encode(Message{sample(1)}, plain) == Error::none);
  CHECK(std::search(data[0].begin(), data[0].end(), plain.begin(), plain.end()) == data[0].end());
  const auto got = b.links.receive(data[0], 1000);
  REQUIRE(got);
  REQUIRE(std::holds_alternative<PlayerSample>(*got));
  CHECK(std::get<PlayerSample>(*got).player_number == 2);   // from the link, not the message

  // Other types never cross; a wrong key or link number opens nothing.
  Side c;
  c.links.offer(offer_of(2, 0xA11, /*key*/ 8), 3);
  a.links.send(Message{sample(2)});
  data = a.take(static_cast<std::uint8_t>(LinkFrame::data));
  REQUIRE(data.size() == 1);
  CHECK_FALSE(c.links.receive(data[0], 1000));
  Frame other_link = data[0];
  other_link[1] = 8;
  CHECK_FALSE(b.links.receive(other_link, 1000));
  Chat chat;
  chat.text = "hi";
  a.links.send(Message{chat});
  CHECK(a.frames.empty());
}

TEST_CASE("peer links: up after 8 streams, down after a quiet second, the sender's own player field is overwritten") {
  Side a, b;
  a.links.offer(offer_of(3, 0xB0B), 2);
  b.links.offer(offer_of(2, 0xA11), 3);
  a.frames.clear();
  for (std::uint32_t i = 1; i <= 8; ++i) {
    PlayerSample s = sample(i);
    s.player_number = i == 1 ? 4 : 0;   // a lie about who it is: the link says 2
    a.links.send(Message{s});
    for (const Frame& f : a.take(static_cast<std::uint8_t>(LinkFrame::data))) {
      const auto m = b.links.receive(f, 1000 * i);
      REQUIRE(m);
      CHECK(std::get<PlayerSample>(*m).player_number == 2);
    }
    CHECK(b.told.size() == (i < 8 ? 0u : 1u));
  }
  REQUIRE(b.told.size() == 1);
  CHECK(b.told[0] == PeerLink{2, 9, true});
  CHECK(b.links.up(2));
  b.links.tick(8000 + 999'000);
  CHECK(b.told.size() == 1);
  b.links.tick(8000 + 1'000'000);
  REQUIRE(b.told.size() == 2);
  CHECK(b.told[1] == PeerLink{2, 9, false});
  CHECK_FALSE(b.links.up(2));
  bool said_up = false;
  for (const std::string& l : b.logs) said_up = said_up || l == "coop: net: Steam link with P2 up";
  CHECK(said_up);
}

TEST_CASE("peer links: doubles by either path are dropped by sequence, ends and drops close links") {
  Side b;
  b.links.offer(offer_of(2, 0xA11), 3);
  PlayerSample s = sample(5);
  s.player_number = 2;
  CHECK(b.links.fresh(Message{s}));
  CHECK_FALSE(b.links.fresh(Message{s}));   // the same one by the other path
  s.time.sequence = 4;
  CHECK_FALSE(b.links.fresh(Message{s}));   // older
  s.time.sequence = 6;
  CHECK(b.links.fresh(Message{s}));
  s.player_number = 4;   // a player with no link: never judged
  CHECK(b.links.fresh(Message{s}));
  CHECK(b.links.fresh(Message{s}));

  b.frames.clear();
  b.links.end(PeerEnd{2, 8});   // another link's number: nothing
  CHECK(b.frames.empty());
  b.links.end(PeerEnd{2, 9});
  REQUIRE(b.frames.size() == 1);
  CHECK(b.frames[0] == Frame{3, 9, 0});
  CHECK(b.links.empty());
  b.links.offer(offer_of(2, 0xA11), 3);
  b.frames.clear();
  b.links.clear();
  CHECK(b.frames.size() == 1);
  CHECK(b.links.empty());
  // No offer while not joined, or for ourselves.
  b.links.offer(offer_of(2, 0xA11), 0);
  b.links.offer(offer_of(3, 0xA11), 3);
  CHECK(b.links.empty());
}

TEST_CASE("peer links: poses go every one while near, every far_pose_every-th while far") {
  Side a, b;
  a.links.offer(offer_of(3, 0xB0B), 2);
  b.links.offer(offer_of(2, 0xA11), 3);
  // B says where it is, over the link.
  b.links.send(Message{sample(1, {1000.0f, 0, 0})});
  for (const Frame& f : b.take(static_cast<std::uint8_t>(LinkFrame::data))) REQUIRE(a.links.receive(f, 1000));
  a.links.send(Message{sample(1, {0, 0, 0})});   // far: 1000 > 100
  a.frames.clear();
  PlayerPose pose;
  pose.skeleton = 7;
  PoseBone bone;
  bone.bone = 3;
  bone.rotation = std::uint32_t{0xDFF7FDFFu};
  pose.bones.push_back(bone);
  for (int i = 0; i < 9; ++i) a.links.send(Message{pose});
  CHECK(a.take(static_cast<std::uint8_t>(LinkFrame::data)).size() == 3);
  a.links.send(Message{sample(2, {990.0f, 0, 0})});   // near now
  a.frames.clear();
  for (int i = 0; i < 9; ++i) a.links.send(Message{pose});
  CHECK(a.take(static_cast<std::uint8_t>(LinkFrame::data)).size() == 9);
}

TEST_CASE("peer links: PEER_OFFER, PEER_LINK and PEER_END round-trip, by their senders and channel only") {
  PeerOffer o = offer_of(3, 0x0110000100000B0Bull);
  for (const Message& m : {Message{o}, Message{PeerLink{3, 9, true}}, Message{PeerLink{3, 9, false}},
                           Message{PeerEnd{3, 9}}}) {
    Frame bytes;
    REQUIRE(encode(m, bytes) == Error::none);
    Message back;
    REQUIRE(decode(bytes, back) == Error::none);
    CHECK(back == m);
    CHECK(channel_of(type_of(m)) == kChannelSession);
  }
  CHECK(static_cast<int>(MessageType::peer_offer) == 665);
  CHECK(static_cast<int>(MessageType::peer_link) == 666);
  CHECK(static_cast<int>(MessageType::peer_end) == 667);
  CHECK(may_send(Sender::server, MessageType::peer_offer));
  CHECK_FALSE(may_send(Sender::client, MessageType::peer_offer));
  CHECK_FALSE(may_send(Sender::client, MessageType::peer_end));
  CHECK(may_send(Sender::client, MessageType::peer_link));
  CHECK_FALSE(may_send(Sender::server, MessageType::peer_link));
  CHECK_FALSE(allowed_on_channel(MessageType::peer_offer, kChannelPlayerSamples));
  // Refused: no member, no link, no player, a bad tier.
  Frame bytes;
  PeerOffer bad = o;
  bad.member = 0;
  CHECK(encode(Message{bad}, bytes) != Error::none);
  bad = o;
  bad.link = 0;
  CHECK(encode(Message{bad}, bytes) != Error::none);
  bad = o;
  bad.other = 0;
  CHECK(encode(Message{bad}, bytes) != Error::none);
  bad = o;
  bad.far_pose_every = 0;
  CHECK(encode(Message{bad}, bytes) != Error::none);
  CHECK(encode(Message{PeerLink{0, 9, true}}, bytes) != Error::none);
  CHECK(encode(Message{PeerEnd{3, 0}}, bytes) != Error::none);
}
