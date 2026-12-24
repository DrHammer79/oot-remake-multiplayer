// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop_rogue_chest.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <limits>

namespace CoopRogueChest {

namespace lv = CoopRogueLevel;
namespace rp = CoopRogueProp;

namespace {
std::atomic<bool> g_opening{false};

void Put16(Bytes& b, std::uint16_t v) {
    b.push_back(static_cast<std::uint8_t>(v & 0xffu));
    b.push_back(static_cast<std::uint8_t>(v >> 8));
}
void PutF(Bytes& b, float f) {
    const auto v = std::bit_cast<std::uint32_t>(f);
    for (unsigned i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xffu));
}
std::uint16_t Get16(std::span<const std::uint8_t> b, std::size_t at) {
    return static_cast<std::uint16_t>(b[at] | (b[at + 1] << 8));
}
float GetF(std::span<const std::uint8_t> b, std::size_t at) {
    std::uint32_t v = 0;
    for (unsigned i = 0; i < 4; ++i) v |= static_cast<std::uint32_t>(b[at + i]) << (8 * i);
    return std::bit_cast<float>(v);
}
}  // namespace

bool Opening() noexcept { return g_opening.load(std::memory_order_relaxed); }
void SetOpening(bool on) noexcept { g_opening.store(on, std::memory_order_relaxed); }

// ---- the values ----

Bytes PackChest(const Chest& c) {
    Bytes b;
    b.reserve(kChestBody);
    b.push_back(static_cast<std::uint8_t>(c.size));
    Put16(b, c.number);
    Put16(b, c.wave);
    b.push_back(static_cast<std::uint8_t>(c.state));
    b.push_back(c.opener);
    b.push_back(c.seat);
    b.push_back(0);
    for (const float f : c.at) PutF(b, f);
    return b;
}

std::optional<Chest> UnpackChest(std::span<const std::uint8_t> b) {
    if (b.size() < kChestBody) return std::nullopt;
    Chest c;
    c.size = static_cast<Size>(b[0]);
    c.number = Get16(b, 1);
    c.wave = Get16(b, 3);
    c.state = static_cast<State>(b[5]);
    c.opener = b[6];
    c.seat = b[7];
    for (std::size_t i = 0; i < 3; ++i) c.at[i] = GetF(b, 9 + 4 * i);
    const bool known = (c.size == Size::small || c.size == Size::big) && c.number != 0 && c.state != State::none &&
                       c.state <= State::gone;
    if (!known || !std::all_of(c.at.begin(), c.at.end(), [](float f) { return std::isfinite(f); })) {
        return std::nullopt;
    }
    return c;
}

Bytes PackAsk(const Ask& a) {
    Bytes b;
    b.reserve(kAskBody);
    Put16(b, a.number);
    b.push_back(a.seat);
    for (const auto& [row, level] : a.got) {
        b.push_back(row);
        b.push_back(level);
    }
    b.push_back(a.opening ? 1 : 0);
    return b;
}

std::optional<Ask> UnpackAsk(std::span<const std::uint8_t> b) {
    if (b.size() < kAskLeast) return std::nullopt;
    Ask a;
    a.number = Get16(b, 0);
    a.seat = b[2];
    a.got[0] = {b[3], b[4]};
    if (b.size() >= 7) a.got[1] = {b[5], b[6]};
    if (b.size() >= kAskBody) a.opening = b[7] != 0;
    return a.number == 0 ? std::nullopt : std::optional<Ask>(a);
}

// ---- the content ----

std::vector<std::uint8_t> Content(std::uint64_t seed, std::uint16_t number, std::uint8_t player, const Mine& mine,
                                  Size size, std::span<const lv::Row> table) {
    std::uint64_t state = seed ^ (static_cast<std::uint64_t>(number) * lv::kGolden) ^ player;
    lv::Picks picks = mine.picks;
    std::vector<std::uint8_t> out;
    const int count = size == Size::big ? 2 : 1;
    for (int i = 0; i < count; ++i) {
        const lv::Me me = lv::MeOf(picks, mine.age, mine.hearts_low, mine.held, mine.items);
        std::vector<lv::Offer> pool, again;
        for (const lv::Row& r : table) {
            if (picks.Level(r.id) <= 0 || r.held_only) continue;
            const std::uint32_t w = lv::Weight(r, me, table);
            if (w == 0) continue;
            (std::find(out.begin(), out.end(), r.id) == out.end() ? pool : again).push_back({r.id, w});
        }
        if (pool.empty()) pool = std::move(again);
        if (pool.empty()) break;
        std::uint64_t total = 0;
        for (const lv::Offer& o : pool) total += o.weight;
        std::uint64_t at = lv::SplitMix64(state) % total;
        std::size_t p = 0;
        for (; p + 1 < pool.size() && at >= pool[p].weight; ++p) at -= pool[p].weight;
        const std::uint8_t id = pool[p].id;
        out.push_back(id);
        int held = 0;
        for (const auto& [row, level] : mine.held) {
            if (row == id) held = level;
        }
        lv::Take(picks, id, held);
    }
    if (out.empty()) out = {lv::kFillerHeart, lv::kFillerMagic};
    return out;
}

// ---- the place ----

std::optional<Point> PlaceFor(const Point& fell, const Ground& g) {
    const auto good = [&g](const Point& p) {
        if (g.free && !g.free(p)) return false;
        if (g.circle && rp::Flat(p, g.circle->first) > g.circle->second - kEdgeInsideM) return false;
        return std::none_of(g.players.begin(), g.players.end(),
                            [&p](const Point& at) { return rp::Flat(p, at) < kClearM; });
    };
    if (good(fell)) return fell;
    std::optional<Point> best;
    float best_m = rp::kSnapM;
    for (const Marker& m : g.floor) {
        const float d = rp::Flat(m.at, fell);
        if (d <= best_m && std::abs(m.at[1] - fell[1]) <= rp::kSnapM && good(m.at)) {
            best = m.at;
            best_m = d;
        }
    }
    return best;
}

// ---- one game's side ----

void Chests::Reset() { *this = Chests{}; }

std::optional<Point> Chests::Where() const {
    if (making_) return making_->at;
    if (chest_.state == State::none) return std::nullopt;
    return chest_.at;
}

void Chests::Hear(std::span<const std::uint8_t> body) {
    const auto c = UnpackChest(body);
    if (!c) {   // (cleared, or no value of ours: the number goes on, so no later chest is taken for this one)
        chest_ = seen_ = Chest{};
        waiting_.reset();
        return;
    }
    if (chest_.state == State::none && (c->number <= number_ || c->state != State::standing)) {
        seen_ = *c;   // (we came after it, or it was cleared for a moment: no line, no lid)
    }
    chest_ = *c;
    number_ = std::max(number_, c->number);
}

void Chests::HearAsk(std::uint8_t player, std::span<const std::uint8_t> body) {
    if (const auto a = UnpackAsk(body)) {
        asks_[player] = *a;
    } else {
        asks_.erase(player);
    }
}

void Chests::TakeOver() {
    present_ = chest_.state != State::none;
    last_wave_ = chest_.wave;
    making_.reset();
    drop_.reset();
    missing_ms_.reset();
    remakes_ = 0;
}

void Chests::Granted(std::uint16_t number, const Got& got) {
    if (ask_.number == number) ask_.got = got;
    ++opened_by_me_;
}

bool Chests::Gave(std::uint8_t player, std::uint8_t row, std::uint64_t now_ms) const {
    if (chest_.state != State::opened && chest_.state != State::gone) return false;
    if (chest_.opener == 0 || chest_.opener != player || opened_ms_ == 0) return false;
    if (const auto a = asks_.find(player); a != asks_.end() && a->second.number == chest_.number &&
                                           a->second.got[0].first != 0) {
        return row == a->second.got[0].first || row == a->second.got[1].first;
    }
    return now_ms - opened_ms_ < 2 * kGotWaitMs;   // (his picks came before his ask: the chest's line is on its way)
}

bool Chests::OpenerBusy(const In& in) const {
    if (chest_.opener == in.self) return opening_.has_value();
    const auto a = asks_.find(chest_.opener);
    return a != asks_.end() && a->second.number == chest_.number && a->second.opening;
}

// Our own copy opened by our Link or a seat of ours: the ask, and nobody hurts him meanwhile.
void Chests::OurOpening(const In& in) {
    if (chest_.state != State::none && ask_.number != chest_.number && in.lid == Lid::left && in.here && in.in_arena) {
        std::optional<std::uint8_t> who;
        float best = kReachM;
        const auto look = [&](std::uint8_t seat, const Point& at) {
            if (const float d = rp::Flat(at, chest_.at); d <= best) {
                who = seat;
                best = d;
            }
        };
        if (in.link) look(0, *in.link);
        for (const auto& [seat, at] : in.seats) look(seat, at);
        if (who) {
            ask_ = Ask{};
            ask_.number = chest_.number;
            ask_.seat = *who;
            opening_ = Open{in.now_ms, kOpeningMs, false};
        }
    }
    if (opening_) {
        opening_->event_seen = opening_->event_seen || in.event;
        const std::uint64_t since = in.now_ms - opening_->since_ms;
        if (!in.waves || since >= opening_->most_ms || (opening_->event_seen && !in.event) ||
            (!opening_->event_seen && since >= kNoEventMs)) {
            opening_.reset();
        }
    }
    ask_.opening = opening_.has_value();
}

// The deaths of this step, and the chest one of them leaves.
void Chests::Drops(const In& in, Out& out) {
    for (const Fell& f : in.fell) {
        if (in.boss_wave || last_wave_ == in.wave) continue;
        // (a champion's wave: its one chest is the champion's)
        if (in.champion_wave && !f.champion) continue;
        // One at a time: an elite's is lost, a champion's waits in its wave for the standing one to go.
        if ((present_ || making_ || drop_) && !f.champion) continue;
        drop_ = Drop{f.at, f.champion, in.wave};
    }
    if (drop_ && drop_->wave != in.wave) {
        out.log.push_back("no room for this wave's chest where the elite fell");
        drop_.reset();
    }
    if (!drop_ || present_ || making_) return;
    const bool big_actor = drop_->champion && in.big_works;   // (an arena without the big one: the small, same content)
    if (!big_actor && !in.small_works) {
        out.log.push_back("no chest: this arena cannot make one");
        last_wave_ = in.wave;
        drop_.reset();
        return;
    }
    const auto at = PlaceFor(drop_->at, in.ground);
    if (!at) return;   // (a player stands there: a moment later, in this wave)
    making_ = Making{drop_->champion ? Size::big : Size::small, big_actor, *at, in.wave, false};
    out.make = Make{big_actor, *at};
    last_wave_ = in.wave;
    drop_.reset();
}

// The first ask heard names the opener (two in one step: the nearer, then the lower number).
void Chests::NameOpener(const In& in) {
    if (chest_.state != State::standing && chest_.state != State::gone) return;
    if (chest_.opener != 0 || !present_) return;
    struct Best {
        std::uint8_t player = 0;
        std::uint8_t seat = 0;
        float m = 0.0f;
    };
    std::optional<Best> best;
    const auto take = [&](std::uint8_t player, std::uint8_t seat, const std::optional<Point>& at) {
        const float m = at ? rp::Flat(*at, chest_.at) : std::numeric_limits<float>::max();
        if (!best || m < best->m || (m == best->m && player < best->player)) best = Best{player, seat, m};
    };
    if (ask_.number == chest_.number && in.in_arena) take(in.self, ask_.seat, in.link);
    for (const auto& [player, a] : asks_) {
        if (a.number == chest_.number && in.player_in && in.player_in(player)) {
            take(player, a.seat, in.player_at ? in.player_at(player) : std::nullopt);
        }
    }
    if (!best) return;
    chest_.state = State::opened;
    chest_.opener = best->player;
    chest_.seat = best->seat;
}

void Chests::Own(const In& in, Out& out) {
    if (!in.waves || !in.allowed) {   // (the run is over, or a game that knows no chests came in)
        if (present_ || making_) out.remove = true;
        chest_ = seen_ = Chest{};
        present_ = false;
        making_.reset();
        drop_.reset();
        return;
    }
    if (making_) {
        if (in.here) {
            if (!making_->again) {
                chest_ = Chest{making_->size, ++number_, making_->wave, State::standing, 0, 0, making_->at};
                remakes_ = 0;
            }
            present_ = true;
            making_.reset();
            missing_ms_.reset();
        } else if (in.refused) {
            out.log.push_back("the game made no chest");
            if (making_->again && chest_.state == State::standing) missing_ms_ = in.now_ms;
            making_.reset();
        }
    }
    Drops(in, out);
    NameOpener(in);
    if (chest_.state == State::standing && !making_) {
        if (in.wave >= chest_.wave + 2 || (in.boss_wave && in.wave > chest_.wave)) {
            chest_.state = State::gone;
        } else if (in.here) {
            missing_ms_.reset();
        } else if (!missing_ms_) {
            missing_ms_ = in.now_ms;
        } else if (in.now_ms - *missing_ms_ >= kRemakeMs) {   // (its maker left, or the game took it)
            missing_ms_.reset();
            if (++remakes_ > kRemakes) {
                chest_.state = State::gone;
            } else {
                making_ = Making{chest_.size, chest_.size == Size::big && in.big_works, chest_.at, chest_.wave, true};
                out.make = Make{making_->big_actor, chest_.at};
                out.log.push_back("the chest is not here: made again");
            }
        }
    }
}

// What changed since the last step, for every game: the lines, the lid, our gift.
void Chests::Edges(const In& in, Out& out) {
    const bool news = chest_.number != seen_.number;
    if (news || chest_.state != seen_.state) {
        state_run_ms_ = in.run_ms;
        const bool was_open = !news && (seen_.state == State::opened || seen_.opener != 0);
        const bool opened = chest_.state == State::opened || chest_.opener != 0;
        if (chest_.state == State::standing && news) {
            out.lines.push_back({Line::What::left, chest_.size, 0, 0, {}});
        } else if (opened && !was_open) {
            opened_ms_ = in.now_ms;
            const bool asked = ask_.number == chest_.number;
            if (chest_.opener == in.self) {
                if (asked) grant_ = Grant{chest_.number, chest_.size};   // (not asked: we came back to our old one)
            } else if (asked) {
                out.lines.push_back({Line::What::first, chest_.size, chest_.opener, chest_.seat, {}});
            } else {
                waiting_ = Waiting{in.now_ms, chest_.opener, chest_.seat, chest_.number};
            }
        } else if (chest_.state == State::gone && !opened) {
            out.lines.push_back({Line::What::gone, chest_.size, 0, 0, {}});
        }
        seen_ = chest_;
    }
    // Opened, and not here: our copy opens too, also one a joiner finds, so nobody opens it a second time.
    if (chest_.state == State::opened && ask_.number != chest_.number && lid_told_ != chest_.number) {
        lid_told_ = chest_.number;
        out.show_lid = true;
    }
    if (waiting_) {
        const auto a = asks_.find(waiting_->player);
        const bool known = a != asks_.end() && a->second.number == waiting_->number && a->second.got[0].first != 0;
        if (known || in.now_ms - waiting_->since_ms >= kGotWaitMs) {
            out.lines.push_back({Line::What::opened, chest_.size, waiting_->player, waiting_->seat,
                                 known ? a->second.got : Got{}});
            waiting_.reset();
        }
    }
}

Out Chests::Step(const In& in) {
    Out out;
    OurOpening(in);
    if (in.owner) Own(in, out);
    Edges(in, out);
    if (in.owner && present_ && !out.remove) {
        const std::uint32_t since = in.run_ms > state_run_ms_ ? in.run_ms - state_run_ms_ : 0;
        const bool opened = chest_.state == State::opened && since >= kDeleteMs &&
                            (!OpenerBusy(in) || since >= kDeleteMostMs);
        const bool gone = chest_.state == State::gone && since >= kGoneMs && !opening_;
        if (opened || gone) {
            out.remove = true;
            present_ = false;
            chest_.state = seen_.state = State::gone;
        }
    }
    return out;
}

}  // namespace CoopRogueChest
