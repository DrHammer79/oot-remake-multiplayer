// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop/net/peer_links.hpp"

#include <string>
#include <utility>

#include "coop/protocol/codec.hpp"

namespace coop::net {

namespace proto = coop::protocol;

namespace {
// Newer than `last`, by sender sequence (wraps at 2^32).
bool newer(std::uint32_t seq, const std::optional<std::uint32_t>& last) {
  return !last || static_cast<std::int32_t>(seq - *last) > 0;
}

bool carried(const proto::Message& m) {
  return std::holds_alternative<proto::PlayerSample>(m) || std::holds_alternative<proto::PlayerPose>(m) ||
         std::holds_alternative<proto::NaviSample>(m);
}
}  // namespace

PeerLinks::PeerLinks(PeerLinksConfig config) : config_(std::move(config)) {}

PeerLinks::~PeerLinks() = default;

void PeerLinks::say(const std::string& line) const {
  if (config_.log) config_.log(line);
}

void PeerLinks::frame(LinkFrame kind, std::uint16_t link, std::span<const std::uint8_t> rest) {
  if (!config_.to_helper) return;
  std::vector<std::uint8_t> out;
  out.reserve(3 + rest.size());
  out.push_back(static_cast<std::uint8_t>(kind));
  out.push_back(static_cast<std::uint8_t>(link & 0xff));
  out.push_back(static_cast<std::uint8_t>(link >> 8));
  out.insert(out.end(), rest.begin(), rest.end());
  config_.to_helper(out);
}

bool PeerLinks::up(std::uint8_t other) const {
  const auto it = links_.find(other);
  return it != links_.end() && it->second.up;
}

void PeerLinks::offer(const proto::PeerOffer& offer, std::uint8_t own_number) {
  if (own_number == 0 || offer.other == own_number || offer.link == 0 || offer.member == 0) return;
  if (links_.count(offer.other) != 0) close(offer.other, "a new offer");
  Link l;
  l.number = offer.link;
  l.member = offer.member;
  l.cipher = std::make_unique<proto::TrafficCipher>(proto::derive_peer_keys(offer.pair_key, own_number < offer.other));
  l.near_distance = offer.near_distance;
  l.far_pose_every = offer.far_pose_every == 0 ? 1 : offer.far_pose_every;
  std::array<std::uint8_t, 8> member{};
  for (std::size_t i = 0; i < member.size(); ++i) member[i] = static_cast<std::uint8_t>(offer.member >> (8 * i));
  frame(LinkFrame::open, offer.link, member);
  links_.emplace(offer.other, std::move(l));
  say("coop: net: Steam link with P" + std::to_string(offer.other) + " offered");
}

void PeerLinks::close(std::uint8_t other, const char* why) {
  const auto it = links_.find(other);
  if (it == links_.end()) return;
  frame(LinkFrame::close, it->second.number, {});
  say("coop: net: Steam link with P" + std::to_string(other) + " closed (" + why + ")");
  links_.erase(it);
}

void PeerLinks::end(const proto::PeerEnd& end) {
  const auto it = links_.find(end.other);
  if (it == links_.end() || it->second.number != end.link) return;
  close(end.other, "the server ended it");
}

void PeerLinks::clear() {
  while (!links_.empty()) close(links_.begin()->first, "the server link dropped");
  own_position_.reset();
}

void PeerLinks::send(const proto::Message& message) {
  if (links_.empty() || !carried(message)) return;
  const bool pose = std::holds_alternative<proto::PlayerPose>(message);
  if (const auto* s = std::get_if<proto::PlayerSample>(&message); s != nullptr && s->position) {
    own_position_ = s->position;
  }
  std::vector<std::uint8_t> plain;
  if (proto::encode(message, plain) != proto::Error::none) return;
  for (auto& [other, l] : links_) {
    if (pose) {
      bool near = true;
      if (own_position_ && l.position) {
        const auto& a = *own_position_;
        const auto& b = *l.position;
        const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
        near = dx * dx + dy * dy + dz * dz <= l.near_distance * l.near_distance;
      }
      const bool take = near || l.far_pose_every <= 1 || l.pose_count % l.far_pose_every == 0;
      ++l.pose_count;
      if (!take) continue;
    }
    const auto sealed = l.cipher->seal(proto::kChannelPlayerSamples, plain);
    if (!sealed) continue;
    frame(LinkFrame::data, l.number, *sealed);
  }
}

std::optional<proto::Message> PeerLinks::receive(std::span<const std::uint8_t> bytes, std::uint64_t now_us) {
  if (bytes.size() < 3 || bytes[0] != static_cast<std::uint8_t>(LinkFrame::data)) return std::nullopt;
  const std::uint16_t number = static_cast<std::uint16_t>(bytes[1] | (bytes[2] << 8));
  auto it = links_.begin();
  while (it != links_.end() && it->second.number != number) ++it;
  if (it == links_.end()) return std::nullopt;
  Link& l = it->second;
  std::vector<std::uint8_t> plain;
  if (l.cipher->open(proto::kChannelPlayerSamples, bytes.subspan(3), plain) != proto::OpenError::none) {
    return std::nullopt;
  }
  proto::Message m;
  if (proto::decode(plain, m) != proto::Error::none || !carried(m)) return std::nullopt;
  // The sender's own player field is never trusted: the link says who it is (as the server's set_sender).
  if (!proto::set_sender(m, it->first)) return std::nullopt;
  if (const auto* s = std::get_if<proto::PlayerSample>(&m); s != nullptr && s->position) l.position = s->position;
  l.last_us = now_us;
  if (!l.up && ++l.received >= config_.up_after) {
    l.up = true;
    if (config_.to_server) config_.to_server(proto::PeerLink{it->first, l.number, true});
    say("coop: net: Steam link with P" + std::to_string(it->first) + " up");
  }
  return m;
}

void PeerLinks::tick(std::uint64_t now_us) {
  for (auto& [other, l] : links_) {
    if (!l.up || now_us < l.last_us + config_.silent_us) continue;
    l.up = false;
    l.received = 0;
    if (config_.to_server) config_.to_server(proto::PeerLink{other, l.number, false});
    say("coop: net: Steam link with P" + std::to_string(other) + " down (quiet 1 s): through the server again");
  }
}

bool PeerLinks::fresh(const proto::Message& message) {
  const auto from = proto::sender_of(message);
  if (!from) return true;
  const auto it = links_.find(*from);
  if (it == links_.end()) return true;
  Link& l = it->second;
  if (const auto* s = std::get_if<proto::PlayerSample>(&message)) {
    if (!newer(s->time.sequence, l.sample_seq)) return false;
    l.sample_seq = s->time.sequence;
  } else if (const auto* p = std::get_if<proto::PlayerPose>(&message)) {
    if (!newer(p->time.sequence, l.pose_seq)) return false;
    l.pose_seq = p->time.sequence;
  }
  return true;
}

}  // namespace coop::net
