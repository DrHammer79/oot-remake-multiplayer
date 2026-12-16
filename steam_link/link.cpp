// SPDX-License-Identifier: MIT
// squadala-steam-link: a separate program, MIT-licensed (steam_link/LICENSE), not part of the GPL co-op code.
#include "link.hpp"

#include <chrono>
#include <sstream>

#include "code.hpp"

namespace sqsl {

std::vector<std::string> split_words(const std::string& line) {
  std::vector<std::string> out;
  std::istringstream in(line);
  std::string w;
  while (in >> w) out.push_back(w);
  return out;
}

namespace {
constexpr std::size_t kMaxDatagram = 4096;
constexpr int kReceiveBatch = 64;

bool parse_port(const std::string& s, std::uint16_t& out) {
  if (s.empty() || s.size() > 5) return false;
  unsigned v = 0;
  for (const char c : s) {
    if (c < '0' || c > '9') return false;
    v = v * 10 + static_cast<unsigned>(c - '0');
  }
  if (v == 0 || v > 65535) return false;
  out = static_cast<std::uint16_t>(v);
  return true;
}

bool parse_lobby_type(const std::string& s, LobbyType& out) {
  if (s == "friends") out = LobbyType::kFriends;
  else if (s == "public") out = LobbyType::kPublic;
  else if (s == "invisible") out = LobbyType::kInvisible;
  else if (s == "private") out = LobbyType::kPrivate;
  else return false;
  return true;
}
}  // namespace

Link::Link(SteamPort& steam, LinkConfig config) : steam_(steam), config_(std::move(config)), buf_(kMaxDatagram) {}

Link::~Link() {
  if (!done_) quit("");
}

std::uint64_t Link::now() const {
  if (config_.now_ms) return config_.now_ms();
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                        std::chrono::steady_clock::now().time_since_epoch())
                                        .count());
}

void Link::say(const std::string& line) const {
  if (config_.say) config_.say(line);
}

void Link::log(const std::string& line) const {
  if (config_.log) config_.log(line);
}

void Link::send_text(SteamId peer, const std::string& text, bool reliable) {
  steam_.send(peer, kControlChannel, text.data(), text.size(), reliable);
}

void Link::fail(const std::string& why) {
  say("FAIL " + why);
  log("fail: " + why);
  quit("");
}

void Link::quit(const std::string& why) {
  if (done_) return;
  for (auto& [id, p] : peers_) {
    send_text(id, "BYE", true);
    steam_.close(id);
  }
  peers_.clear();
  if (owner_ != 0) {
    send_text(owner_, "BYE", true);
    steam_.close(owner_);
  }
  if (lobby_ != 0) steam_.leave_lobby(lobby_);
  steam_.clear_status();
  game_sock_.close();
  if (!why.empty()) log(why);
  say("BYE");
  done_ = true;
}

void Link::command(const std::string& line) {
  const std::vector<std::string> words = split_words(line);
  if (words.empty() || done_) return;
  if (words[0] == "QUIT") {
    quit("the game said QUIT");
  } else if (words[0] == "HOST") {
    host(words);
  } else if (words[0] == "JOIN") {
    join(words);
  }
}

void Link::host(const std::vector<std::string>& words) {
  if (mode_ != Mode::kIdle) return;
  if (words.size() < 4 || !parse_port(words[1], server_port_) || !parse_lobby_type(words[2], lobby_type_)) {
    fail("bad HOST line");
    return;
  }
  proto_ = words[3];
  for (std::size_t i = 4; i < words.size(); ++i) {
    if (!host_name_.empty()) host_name_ += ' ';
    host_name_ += words[i];
  }
  mode_ = Mode::kCreating;
  steam_.create_lobby(lobby_type_, static_cast<int>(config_.max_peers) + 1);
  log("asking Steam for a lobby");
}

void Link::join(const std::vector<std::string>& words) {
  if (mode_ != Mode::kIdle) return;
  const auto lobby = words.size() >= 2 ? parse_steam_code(words[1]) : std::nullopt;
  if (!lobby) {
    fail("that is not a Steam code (S- and 13 letters or digits)");
    return;
  }
  if (words.size() >= 3) want_proto_ = words[2];
  lobby_ = *lobby;
  mode_ = Mode::kEntering;
  steam_.join_lobby(lobby_);
  log("entering the lobby of " + words[1]);
}

void Link::on_event(const SteamEvent& e) {
  switch (e.kind) {
    case SteamEvent::Kind::kLobbyCreated:
      if (mode_ != Mode::kCreating) return;
      if (!e.ok || e.id == 0) {
        fail("Steam did not make a lobby");
        return;
      }
      lobby_ = e.id;
      steam_.set_lobby_data(lobby_, kLobbyTag, "1");
      steam_.set_lobby_data(lobby_, "proto", proto_);
      if (!host_name_.empty()) steam_.set_lobby_data(lobby_, "name", host_name_);
      steam_.set_status("Squadala co-op: hosting");
      mode_ = Mode::kHosting;
      say("READY " + steam_code(lobby_));
      log("lobby ready");
      return;
    case SteamEvent::Kind::kLobbyEntered: {
      if (mode_ != Mode::kEntering) return;
      if (!e.ok) {
        lobby_ = 0;
        fail("Steam did not let this game into that lobby (a wrong code, the host left, or not friends)");
        return;
      }
      if (steam_.lobby_data(lobby_, kLobbyTag) != "1") {
        fail("that Steam code is not a Squadala co-op game");
        return;
      }
      const std::string proto = steam_.lobby_data(lobby_, "proto");
      if (!want_proto_.empty() && !proto.empty() && proto != want_proto_) {
        fail("the host plays another co-op version (protocol " + proto + ", this game " + want_proto_ + ")");
        return;
      }
      owner_ = steam_.lobby_owner(lobby_);
      if (owner_ == 0 || owner_ == steam_.self()) {
        fail("that lobby has no host");
        return;
      }
      steam_.set_status("Squadala co-op: playing");
      mode_ = Mode::kHello;
      hello_since_ = now();
      hello_at_ = 0;
      log("in the lobby: saying hello to the host");
      return;
    }
    case SteamEvent::Kind::kSessionRequest:
      if (mode_ == Mode::kHosting && steam_.lobby_member(lobby_, e.id)) {
        steam_.accept(e.id);
      } else if (mode_ == Mode::kHosting) {
        pending_[e.id] = now() + config_.pending_ms;
      } else if ((mode_ == Mode::kHello || mode_ == Mode::kOpen) && e.id == owner_) {
        steam_.accept(e.id);
      }
      return;
    case SteamEvent::Kind::kSessionFailed:
      if (e.id == owner_) log("the Steam session to the host broke; it restarts with the next datagram");
      return;
  }
}

void Link::on_control(SteamId peer, const std::string& text) {
  const std::uint64_t t = now();
  if (text.rfind("PING ", 0) == 0) {
    send_text(peer, "PONG " + text.substr(5), false);
    return;
  }
  if (mode_ == Mode::kHosting) {
    auto it = peers_.find(peer);
    if (text == kHello) {
      if (it == peers_.end()) {
        if (!steam_.lobby_member(lobby_, peer)) return;   // only this lobby's members
        if (peers_.size() >= config_.max_peers) {
          send_text(peer, "FULL", true);
          return;
        }
        Peer p;
        std::string why;
        if (!p.sock.open(0, why)) {
          log("no socket for a Steam player: " + why);
          return;
        }
        p.number = next_number_++;
        p.last_ms = t;
        it = peers_.emplace(peer, std::move(p)).first;
        say("PEER " + std::to_string(it->second.number) + " in");
      }
      it->second.last_ms = t;
      send_text(peer, kWelcome, true);
    } else if (it != peers_.end()) {
      it->second.last_ms = t;
      if (text.rfind("PONG ", 0) == 0) {
        pong(it->second.ping, text, t);
      } else if (text == "BYE") {
        say("PEER " + std::to_string(it->second.number) + " out");
        steam_.close(peer);
        peers_.erase(it);
      }
    }
    return;
  }
  if (peer != owner_) return;
  host_heard_ = t;
  if (text == kWelcome && mode_ == Mode::kHello) {
    std::string why;
    if (!game_sock_.open(config_.guest_port, why)) {
      fail(why);
      return;
    }
    mode_ = Mode::kOpen;
    say("OPEN " + std::to_string(game_sock_.port()));
    log("the host let this game in");
  } else if (text == "FULL") {
    fail("the host's game is full");
  } else if (text == "BYE") {
    fail("the host ended the game");
  } else if (text.rfind("PONG ", 0) == 0) {
    pong(host_ping_, text, t);
  }
}

void Link::pong(Ping& ping, const std::string& text, std::uint64_t t) {
  if (ping.sent_at == 0 || text != "PONG " + std::to_string(ping.serial)) return;   // (a late answer to an older one)
  ping.total_ms += t - ping.sent_at;
  ++ping.count;
  ping.sent_at = 0;
}

void Link::ping_step(SteamId peer, Ping& ping, const std::string& who, std::uint64_t t) {
  if (ping.said_at == 0) ping.said_at = t;
  const bool waiting = ping.sent_at != 0 && t - ping.sent_at <= 5000;   // (one lost: a new one after 5 s)
  if (!waiting && (ping.last_sent == 0 || t - ping.last_sent >= config_.ping_every_ms)) {
    ping.sent_at = ping.last_sent = t;
    send_text(peer, "PING " + std::to_string(++ping.serial), false);
  }
  if (t - ping.said_at >= config_.ping_say_ms) {
    ping.said_at = t;
    if (ping.count > 0) say("PING " + who + " " + std::to_string(ping.total_ms / ping.count));
    ping.total_ms = ping.count = 0;
  }
}

void Link::host_step(std::uint64_t t) {
  // Sessions asked before the asker showed in the lobby.
  for (auto it = pending_.begin(); it != pending_.end();) {
    if (steam_.lobby_member(lobby_, it->first)) {
      steam_.accept(it->first);
      it = pending_.erase(it);
    } else if (t > it->second) {
      it = pending_.erase(it);
    } else {
      ++it;
    }
  }
  std::vector<SteamMessage> got;
  steam_.receive(kDataChannel, got, kReceiveBatch);
  for (const SteamMessage& m : got) {
    auto it = peers_.find(m.peer);
    if (it == peers_.end()) continue;   // no HELLO yet: nothing goes to the server
    it->second.last_ms = t;
    it->second.sock.send_to(server_port_, m.data.data(), m.data.size());
  }
  for (auto it = peers_.begin(); it != peers_.end();) {
    Peer& p = it->second;
    std::uint16_t from = 0;
    for (int n = 0; n < kReceiveBatch; ++n) {
      const int size = p.sock.receive(buf_.data(), buf_.size(), from);
      if (size == -1) break;
      if (size < 0 || from != server_port_) continue;
      steam_.send(it->first, kDataChannel, buf_.data(), static_cast<std::size_t>(size), false);
    }
    ping_step(it->first, p.ping, std::to_string(p.number), t);
    if (t - p.last_ms > config_.peer_idle_ms) {
      say("PEER " + std::to_string(p.number) + " out");
      steam_.close(it->first);
      it = peers_.erase(it);
    } else {
      ++it;
    }
  }
}

void Link::guest_step(std::uint64_t t) {
  if (mode_ == Mode::kHello) {
    if (t - hello_since_ > config_.hello_give_up_ms) {
      fail("the host's game did not answer through Steam");
      return;
    }
    if (hello_at_ == 0 || t - hello_at_ >= config_.hello_every_ms) {
      hello_at_ = t;
      send_text(owner_, kHello, true);
    }
    return;
  }
  if (mode_ != Mode::kOpen) return;
  std::vector<SteamMessage> got;
  steam_.receive(kDataChannel, got, kReceiveBatch);
  for (const SteamMessage& m : got) {
    if (m.peer != owner_) continue;
    host_heard_ = t;
    if (game_port_ != 0) game_sock_.send_to(game_port_, m.data.data(), m.data.size());
  }
  std::uint16_t from = 0;
  for (int n = 0; n < kReceiveBatch; ++n) {
    const int size = game_sock_.receive(buf_.data(), buf_.size(), from);
    if (size == -1) break;
    if (size < 0) continue;
    if (game_port_ == 0) game_port_ = from;   // the game's client: the first to send here
    if (from != game_port_) continue;
    steam_.send(owner_, kDataChannel, buf_.data(), static_cast<std::size_t>(size), false);
  }
  ping_step(owner_, host_ping_, "host", t);
  if (host_heard_ != 0 && t - host_heard_ > config_.host_gone_ms) {
    fail("nothing from the host through Steam for a minute");
  }
}

void Link::step() {
  if (done_) return;
  std::vector<SteamEvent> events;
  steam_.poll(events);
  for (const SteamEvent& e : events) {
    on_event(e);
    if (done_) return;
  }
  std::vector<SteamMessage> control;
  steam_.receive(kControlChannel, control, kReceiveBatch);
  for (const SteamMessage& m : control) {
    on_control(m.peer, std::string(m.data.begin(), m.data.end()));
    if (done_) return;
  }
  const std::uint64_t t = now();
  if (mode_ == Mode::kHosting) {
    host_step(t);
  } else if (mode_ == Mode::kHello || mode_ == Mode::kOpen) {
    guest_step(t);
  }
}

std::vector<const Udp*> Link::sockets() const {
  std::vector<const Udp*> out;
  if (game_sock_.is_open()) out.push_back(&game_sock_);
  for (const auto& [id, p] : peers_) out.push_back(&p.sock);
  return out;
}

}  // namespace sqsl
