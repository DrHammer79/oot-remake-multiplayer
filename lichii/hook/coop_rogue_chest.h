// SPDX-License-Identifier: GPL-3.0-or-later
//
// Trial of Courage, the spoils chests (design-design-trial-spoils-chests-0153; design-trial-six-merge-0153 wins): an
// elite that falls leaves one of the game's own chests where it fell. Whoever opens it, by the game's own A, gets one
// level on a pick he already has, with no pick page: nobody's world stops. A champion leaves the big chest: two levels.
// Pure: no game memory, no emulator code (tests/lichii/rogue_chest_test.cpp). The glue: hookshot/src/coop_rogue_chest_game.
//
//  - The run's owner decides: which death leaves a chest (at most one a wave, one standing), who opened it (the first
//    ask it hears; two at once: the nearer, then the lower number), when it goes (kDeleteMs after it was opened; not
//    opened: at the end of the wave after its own, or at a boss wave's start). It says so in the value "chest".
//  - Every player's game sees its own copy opened by its own Link and asks (the value "ask"). The named opener's game
//    rolls the content itself (it holds the rows) and says in its ask what it got.
//  - The times of the chest run on the run's clock (RunInfo::elapsed_ms: a pause stops it); the opener's
//    invincibility and the lines on the wall's.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "coop_rogue_level.h"
#include "coop_rogue_prop.h"

namespace CoopRogueChest {

using Bytes = std::vector<std::uint8_t>;
using CoopRogueProp::Marker;
using CoopRogueProp::Point;

// ---- the rule's numbers ----
inline constexpr float kClearM = 1.5f;                 // never made this near a player (it is solid)
inline constexpr float kReachM = 3.0f;                 // our Link opened it: he is this near
inline constexpr float kSameM = 2.0f;                  // a chest standing this near the value's place is that chest
inline constexpr float kEdgeInsideM = 3.0f;            // a circle arena: this far inside its edge
inline constexpr std::uint32_t kDeleteMs = 4000;       // after it was opened
inline constexpr std::uint32_t kDeleteMostMs = 75000;  // ... and while its opener's opening still plays, at most
inline constexpr std::uint32_t kGoneMs = 2000;         // from "gone" to its delete: an ask on its way still wins
inline constexpr std::uint64_t kRemakeMs = 3000;       // it should stand here and does not: made again
inline constexpr int kRemakes = 2;
inline constexpr std::uint64_t kGotWaitMs = 2000;      // the line waits this long for what the opener got
inline constexpr std::uint64_t kNoEventMs = 1500;      // an opening with no event of our Link's
inline constexpr std::uint64_t kOpeningMs = 60000;     // the invincibility at most: the opening's box waits for A, and
                                                       // the other players' enemies go on meanwhile

enum class Size : std::uint8_t { none = 0, small = 1, big = 2 };
enum class State : std::uint8_t { none = 0, standing = 1, opened = 2, gone = 3 };

// ---- the values (mod "coop.trial"; the bodies, coop_rogue_wire.h adds the heads) ----
struct Chest {
    Size size = Size::none;
    std::uint16_t number = 0;  // the run's n-th chest, from 1
    std::uint16_t wave = 0;    // made in
    State state = State::none;
    std::uint8_t opener = 0;   // the player's session number (0: nobody, or ourselves alone)
    std::uint8_t seat = 0;     // his split-screen seat (0: the PC's first Link)
    Point at{};
    bool operator==(const Chest&) const = default;
};
inline constexpr std::size_t kChestBody = 21;
Bytes PackChest(const Chest& c);
std::optional<Chest> UnpackChest(std::span<const std::uint8_t> body);

using Got = std::array<std::pair<std::uint8_t, std::uint8_t>, 2>;  // (row id, its level now); id 0: none
struct Ask {
    std::uint16_t number = 0;  // the chest this player opened
    std::uint8_t seat = 0;
    Got got{};                 // the first is the design's; a big chest's second and 'opening' are added at the end
    bool opening = false;      // his opening still plays: the chest is not deleted under him
    bool operator==(const Ask&) const = default;
};
inline constexpr std::size_t kAskLeast = 5;
inline constexpr std::size_t kAskBody = 8;
Bytes PackAsk(const Ask& a);
std::optional<Ask> UnpackAsk(std::span<const std::uint8_t> body);

// ---- the content ----
// What the chest gives: the row ids that each go one level up, in order. A row of my picks the roll would still offer
// (CoopRogueLevel::Weight: the age, its top level, a combo that replaced it), by its weight; a big chest: two rows when
// I have two, else the same one twice. Nothing of mine can go up: the heart and the magic refill.
// The same seed, number, player and picks give the same rows.
struct Mine {
    CoopRogueLevel::Picks picks{};
    std::uint8_t age = CoopRogueLevel::kAgeChild;
    bool hearts_low = false;
    std::vector<std::pair<std::uint8_t, int>> held{};  // (coop_rogue_grants)
    std::uint32_t items = 0;
};
std::vector<std::uint8_t> Content(std::uint64_t seed, std::uint16_t number, std::uint8_t player, const Mine& mine,
                                  Size size, std::span<const CoopRogueLevel::Row> table);

// ---- the place ----
struct Ground {
    std::span<const Marker> floor{};                     // the arena's floor points
    std::vector<Point> players{};                        // every player's place in the arena
    std::function<bool(const Point&)> free{};            // no other prop too near (CoopRogueProp::Places::Free)
    std::optional<std::pair<Point, float>> circle{};     // a circle arena: its middle, its radius
};
// Where it fell; else the nearest floor point within CoopRogueProp::kSnapM of it; else nothing (now: a player stands there).
std::optional<Point> PlaceFor(const Point& fell, const Ground& ground);

// ---- one game's side of the run's chest ----
struct Fell {
    Point at{};
    bool champion = false;
};
// How our own copy's lid reads (coop_rogue_chest_lid.h). left: it left its closed pose by itself (our Link, or a seat).
enum class Lid : std::uint8_t { unread, closed, left };

struct In {
    std::uint64_t now_ms = 0;        // the wall
    std::uint32_t run_ms = 0;        // the run's clock
    bool waves = false;
    bool owner = false;
    bool allowed = true;             // every game in the run knows the chests
    bool in_arena = false;
    std::uint8_t self = 0;           // our session number (alone: 0)
    std::uint16_t wave = 0;
    bool boss_wave = false;
    bool champion_wave = false;
    std::vector<Fell> fell{};        // the elites that died since the last step (the owner's count)
    bool small_works = true;         // the arena can make the actor (or it is not known yet)
    bool big_works = true;
    Ground ground{};
    bool here = false;               // a chest stands at Where() in this game
    bool refused = false;            // the last Make is lost: the game made none
    Lid lid = Lid::unread;
    bool event = false;              // our Link is in an event
    std::optional<Point> link{};     // our Link (none: not read, or he is a form or down: he opens nothing)
    std::vector<std::pair<std::uint8_t, Point>> seats{};  // our split-screen seats (1 and up)
    std::function<bool(std::uint8_t)> player_in{};        // that player is in the arena
    std::function<std::optional<Point>(std::uint8_t)> player_at{};
};
struct Line {
    enum class What : std::uint8_t {
        left,        // an elite left a chest (size)
        opened,      // 'player' opened it: got (none: not known)
        ours,        // we opened it: got
        first,       // we opened it too: 'player' was first
        gone,        // nobody opened it
    };
    What what = What::left;
    Size size = Size::small;
    std::uint8_t player = 0;
    std::uint8_t seat = 0;
    Got got{};
};
struct Make {
    bool big = false;  // the actor: Obj_TBox_A_02
    Point at{};
};
struct Out {
    std::optional<Make> make{};
    bool remove = false;     // the chest at Where()
    bool show_lid = false;   // another player opened it: play the lid on our copy
    std::vector<Line> lines{};
    std::vector<std::string_view> log{};
};
struct Grant {
    std::uint16_t number = 0;
    Size size = Size::small;
};

class Chests {
public:
    Out Step(const In& in);
    // The owner's value as a guest reads it (empty: cleared); another player's ask (empty: none, or he left).
    void Hear(std::span<const std::uint8_t> body);
    void HearAsk(std::uint8_t player, std::span<const std::uint8_t> body);
    void TakeOver();   // we own the run from here: the last value heard is ours
    void Reset();      // the run is over for us
    Bytes Value() const { return chest_.state == State::none ? Bytes{} : PackChest(chest_); }
    Bytes AskValue() const { return ask_.number == 0 ? Bytes{} : PackAsk(ask_); }
    const Chest& Now() const { return chest_; }
    // Where a chest of ours should stand now, or is being made; nothing: none.
    std::optional<Point> Where() const;
    // We are the opener: once. Granted: what it gave (kept in our ask for the others' line).
    std::optional<Grant> TakeGrant() { return std::exchange(grant_, std::nullopt); }
    void Granted(std::uint16_t number, const Got& got);
    bool Looking() const { return drop_.has_value(); }   // a chest has no place yet: Step reads In::ground
    bool Opening() const { return opening_.has_value(); }
    int OpenedByMe() const { return opened_by_me_; }
    // Another player's row that went up is this chest's gift: its own line says it, not the picks' notice.
    bool Gave(std::uint8_t player, std::uint8_t row, std::uint64_t now_ms) const;

private:
    struct Drop {
        Point at{};
        bool champion = false;
        std::uint16_t wave = 0;
    };
    struct Making {
        Size size = Size::small;
        bool big_actor = false;
        Point at{};
        std::uint16_t wave = 0;
        bool again = false;  // the standing one, made once more
    };
    struct Open {
        std::uint64_t since_ms = 0;
        std::uint64_t most_ms = 0;
        bool event_seen = false;
    };
    struct Waiting {  // the line of another player's opening
        std::uint64_t since_ms = 0;
        std::uint8_t player = 0;
        std::uint8_t seat = 0;
        std::uint16_t number = 0;
    };
    void OurOpening(const In& in);
    void Own(const In& in, Out& out);
    void Drops(const In& in, Out& out);
    void NameOpener(const In& in);
    void Edges(const In& in, Out& out);
    bool OpenerBusy(const In& in) const;

    Chest chest_{};
    Chest seen_{};                    // as the last step's lines had it
    std::uint16_t number_ = 0;        // the last number of this run
    std::uint32_t state_run_ms_ = 0;  // chest_'s state since, on the run's clock
    std::uint64_t opened_ms_ = 0;     // ... opened, on the wall
    std::uint16_t lid_told_ = 0;   // the opened chest whose lid this game was told to show
    bool present_ = false;            // (the owner) not deleted yet
    std::uint16_t last_wave_ = 0;     // (the owner) the last wave that left one
    std::optional<Drop> drop_{};
    std::optional<Making> making_{};
    std::optional<std::uint64_t> missing_ms_{};
    int remakes_ = 0;
    Ask ask_{};
    std::map<std::uint8_t, Ask> asks_{};
    std::optional<Open> opening_{};
    std::optional<Grant> grant_{};
    std::optional<Waiting> waiting_{};
    int opened_by_me_ = 0;
};

// Our Link's opening plays, any thread: he cannot be hurt (the down-but-not-out frame, the one writer of the game's own
// no-reaction invincibility key: coop_dbno_game.cpp) and Momentum's clock stands (coop_rogue_effects_game.cpp).
bool Opening() noexcept;
void SetOpening(bool on) noexcept;

}  // namespace CoopRogueChest
