#include "coop/net/path_pair.hpp"

#include <algorithm>
#include <utility>

namespace coop::net {

namespace proto = coop::protocol;

PathPair::PathPair(std::uint32_t path, const proto::PathKey& key, std::string first_name, std::uint64_t now_us)
    : path_(path), key_(key), first_name_(std::move(first_name)), line_at_us_(now_us + kLineUs) {
  WayState& first = state(Way::first);
  first.open = true;
  first.opened_us = first.next_us = now_us;
}

void PathPair::set_steam(bool open, std::uint64_t now_us) {
  WayState& s = state(Way::steam);
  if (s.open == open) return;
  s = WayState{};
  s.open = open;
  s.opened_us = s.next_us = now_us;
  std::erase_if(out_, [](const auto& o) { return o.second.way == Way::steam; });
}

std::vector<PathPair::Probe> PathPair::tick(std::uint64_t now_us) {
  for (auto it = out_.begin(); it != out_.end();) {
    if (now_us - it->second.sent_us >= kLostUs) {
      ++state(it->second.way).lost;
      it = out_.erase(it);
    } else {
      ++it;
    }
  }
  std::vector<Probe> out;
  for (const Way way : {Way::first, Way::steam}) {
    WayState& s = state(way);
    if (!s.open || now_us < s.next_us) continue;
    s.next_us = now_us + (now_us - s.opened_us < kFastForUs ? kFastUs : kSlowUs);
    if (++serial_ == 0) ++serial_;
    proto::PathProbe p;
    p.kind = proto::ProbeKind::ask;
    p.path = path_;
    p.serial = serial_;
    p.time = now_us;
    out.push_back(Probe{way, proto::encode_probe(p, key_)});
    out_[serial_] = Out{way, now_us};
    ++s.sent;
  }
  return out;
}

bool PathPair::receive(Way way, std::span<const std::uint8_t> datagram, std::uint64_t now_us) {
  const auto p = proto::read_probe(datagram, key_);
  if (!p || p->kind != proto::ProbeKind::answer || p->path != path_) return false;
  const auto it = out_.find(p->serial);
  // Only an ask of ours still waiting, answered on the way it went, with the time it carried.
  if (it == out_.end() || it->second.way != way || it->second.sent_us != p->time || now_us < p->time) return false;
  out_.erase(it);
  WayState& s = state(way);
  s.rtt_ms.push_back(static_cast<std::uint32_t>((now_us - p->time + 500) / 1000));
  if (s.rtt_ms.size() > kKept) s.rtt_ms.pop_front();
  ++s.answered;
  return true;
}

PathPair::WayStats PathPair::stats(Way way) const {
  const WayState& s = state(way);
  WayStats w;
  w.open = s.open;
  w.sent = s.sent;
  w.answered = s.answered;
  w.lost = s.lost;
  if (!s.rtt_ms.empty()) {
    std::vector<std::uint32_t> v(s.rtt_ms.begin(), s.rtt_ms.end());
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2), v.end());
    w.median_ms = v[v.size() / 2];
  }
  return w;
}

std::string PathPair::text() const {
  const auto part = [this](Way way, const std::string& name) {
    const WayStats w = stats(way);
    std::string out = name + " ";
    if (!w.open) return out + "not open";
    out += w.median_ms ? std::to_string(*w.median_ms) + " ms" : std::string("no answer");
    if (w.lost > 0) out += " (" + std::to_string(w.lost) + " of " + std::to_string(w.sent) + " lost)";
    return out;
  };
  // Phase 1: the session stays on the first way whatever the figures say.
  return "coop: net: ways: " + part(Way::first, first_name_) + ", " + part(Way::steam, "Steam") + ": using " + first_name_;
}

std::optional<std::string> PathPair::line(std::uint64_t now_us) {
  if (now_us < line_at_us_) return std::nullopt;
  line_at_us_ = now_us + kLineUs;
  return text();
}

}  // namespace coop::net
