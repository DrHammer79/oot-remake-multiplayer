// fix-ganon-intro-guest-black-0152: a way out of Ganon's intro (docs/dungeons-boss.md, "Black in Ganon's intro").
//
// The intro (InsideGanonCastle_Dungeon_BossAppear_2) fades out, puts the Master Sword on our Link and then asks each frame,
// for ever, whether his BODY holds it. The step that puts it on goes by the flag PlayerStatus.EquipWeapon: a flag that
// already names it, with another sword sheathed on the body, is no work to do, so the picture stayed black for good.
//
// Pure: the hook reads, equips and skips (CoopHook, FollowGanonIntro). One thread.
#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace CoopGanonIntro {

inline constexpr std::string_view kMaster = "Weapon_Sword_Master";

struct Look {
    bool runs = false;       // our own intro of his runs in our game
    bool walk_read = false;  // our actors were read just now: `here` says something
    bool here = false;       // Ganon stands in our game
    bool still = false;      // a menu holds the world: its time does not count
    std::optional<std::string_view> flag;  // PlayerStatus.EquipWeapon
    std::optional<std::string_view> body;  // the sword on our Link's body (equipment slot 0)
};

struct Did {
    bool equip = false;  // the game's own equip of the sword its flag names
    bool skip = false;   // the game's own skip of the event
    std::string line;    // for the log; empty: nothing new
};

class Watch {
public:
    // The intro's own time, not the wall's: a frame counts for at most this, so a pause of the whole game or a long load
    // is one frame, and a PC under 20 fps gets longer.
    static constexpr std::uint64_t kFrameMs = 50;
    static constexpr std::uint64_t kSwordMs = 2'000;        // the wrong sword this long: no swap on its way
    static constexpr std::uint64_t kSwordAgainMs = 4'000;   // the equip is asked again
    static constexpr std::uint64_t kOutMs = 60'000;         // no Ganon this long: skipped (a slow load is far shorter)
    static constexpr std::uint64_t kOutAgainMs = 10'000;
    static constexpr unsigned kOuts = 3;

    Did Step(const Look& look, std::uint64_t wall_ms) {
        Did did;
        if (!look.runs) {
            *this = {};
            return did;
        }
        if (runs_ && !look.still && wall_ms > wall_ms_) {
            clock_ms_ += std::min(wall_ms - wall_ms_, kFrameMs);
        }
        runs_ = true;
        wall_ms_ = wall_ms;
        const std::uint64_t now_ms = clock_ms_;  // since our intro began
        if (look.here || made_) {
            if (!made_ && said_) {
                did.line = "he stands in our game now, " + Seconds(now_ms) + " after our intro began";
            }
            made_ = true;  // (his own cutscene from here on: never touched)
            return did;
        }
        // Once the flow took the sword away the flag is empty: only a flag that names it is the wait for it.
        const bool wrong = look.flag == kMaster && look.body && *look.body != kMaster;
        if (!wrong) {
            wrong_since_.reset();
            asked_.reset();
        } else {
            if (!wrong_since_) wrong_since_ = now_ms;
            if (now_ms - *wrong_since_ >= kSwordMs && (!asked_ || now_ms - *asked_ >= kSwordAgainMs)) {
                did.equip = true;
                if (!asked_) {
                    did.line = "it waits for the Master Sword on our Link, his body has '" + std::string(*look.body) +
                               "': the game's own equip is asked";
                    said_ = true;
                }
                asked_ = now_ms;
            }
        }
        // Never while it asks for the sword: that loop has no end a skip could run to.
        if (now_ms < kOutMs || !look.walk_read || !look.flag || (look.flag == kMaster && look.body != kMaster)) {
            if (now_ms >= kOutMs && !stuck_said_) {
                stuck_said_ = said_ = true;
                did.line = "no Ganon " + Seconds(now_ms) + " after our intro began, not skipped: " +
                           (!look.walk_read ? "our actors are not read"
                            : !look.flag    ? "our sword is not read"
                                            : "it still waits for the Master Sword") + Sword(look);
            }
            return did;
        }
        if (outs_ < kOuts && (outs_ == 0 || now_ms - out_ms_ >= kOutAgainMs)) {
            ++outs_;
            out_ms_ = now_ms;
            did.skip = true;
            said_ = true;
            did.line = "no Ganon " + Seconds(now_ms) + " after our intro began, past the sword: it waits for " +
                       "Zelda, Navi, the sky or Ganon himself; the game's own skip is asked (" + std::to_string(outs_) +
                       " of " + std::to_string(kOuts) + ")" + Sword(look);
        }
        return did;
    }

private:
    static std::string Seconds(std::uint64_t ms) { return std::to_string(ms / 1000) + " s"; }
    static std::string Sword(const Look& look) {
        return " (weapon flag '" + std::string(look.flag.value_or("?")) + "', on the body '" +
               std::string(look.body.value_or("?")) + "')";
    }
    bool runs_ = false;
    bool made_ = false;
    bool said_ = false;
    bool stuck_said_ = false;
    std::uint64_t wall_ms_ = 0;   // the last step
    std::uint64_t clock_ms_ = 0;  // kFrameMs
    std::optional<std::uint64_t> wrong_since_;
    std::optional<std::uint64_t> asked_;
    unsigned outs_ = 0;
    std::uint64_t out_ms_ = 0;
};

}  // namespace CoopGanonIntro
