// SPDX-License-Identifier: GPL-3.0-or-later
//
// The other players hear a player's Ocarina (issue 152 part 2, docs/puppet.md
// "Ocarina"). The sending side is here: while our own Link plays the Ocarina
// (its AS command DemoOcarina), a note button pressed sends OCARINA_NOTE with
// the note, and letting the last one go sends note 0. The other games play
// the note's SLink asset Ocarina_<note> on our puppet (coop_puppet_sound.h).
//
// The note comes from the button, not from game memory: where the game keeps
// the note was not found (reports/ocarina-probe.md). Which note each key plays
// was read from the game's own sound emits (run epona-seen-keys-fec750ad,
// 2026-11-26; tools/autotest/ocarina_notes.py): L the low D, R F, Y B, X the
// high D, A A (the N64 layout: A, C-down, C-left, C-up, C-right). The prompt's
// "Play a note: L R Y X A" is not low to high.
// No pitch bend is sent.
#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace coop::host {
class Session;
}
namespace Core {
class System;
}

namespace CoopOcarinaSound {

// The game's own note table (OcarinaMgr + 0x40, set up in its constructor at
// main + 0xe7c570), in that order; OCARINA_NOTE's note is the index plus one.
inline constexpr std::size_t kNoteCount = 19;
const char* NoteName(std::uint8_t note);  // 1..19: "D" for Ocarina_D; else ""
// Our own pad's buttons this frame (Hookshot: HosCoopApi::pad_buttons; the emulator: Player1/Handheld's
// GetNpadButtons().raw; 0 when none is read). The same bits as CoopEnemyFormsGame::pad (ZL bit 8).
std::uint64_t OwnPadButtons(Core::System& system);
std::string AssetName(std::uint8_t note); // "Ocarina_D"; "" for no note

// The emulator's NpadButton bits (hid_core/hid_types.h), as CoopTestInput.
inline constexpr std::uint64_t kButtonA = 1u << 0;
inline constexpr std::uint64_t kButtonX = 1u << 2;
inline constexpr std::uint64_t kButtonY = 1u << 3;
inline constexpr std::uint64_t kButtonL = 1u << 6;
inline constexpr std::uint64_t kButtonR = 1u << 7;
inline constexpr std::uint64_t kNoteButtons = kButtonA | kButtonX | kButtonY | kButtonL | kButtonR;

// The note a button plays: L 4 (D), R 7 (F), Y 11 (A), X 13 (B), A 16
// (HighD); 0 for any other single button.
std::uint8_t NoteOf(std::uint64_t button);

// Whether our Link's AS command (PLAYER_SAMPLE's animation) is the Ocarina
// being played: DemoOcarina, not the song-learnt pose DemoOcarinaMelodyGet.
bool Playing(std::string_view command);

// Turns our Link's command and the pad into notes to send.
class NoteSender {
public:
    // Each frame. Returns the note to send now, if any: a new note when a
    // note button is pressed while playing (the newest press wins), 0 when
    // the note sounding is let go (or playing stops) with no other note held.
    std::optional<std::uint8_t> Update(bool playing, std::uint64_t buttons);
    std::uint8_t sounding() const { return sounding_; }

private:
    std::uint64_t held_ = 0;     // note buttons held last frame
    std::uint8_t sounding_ = 0;  // the note last sent; 0 none
    std::uint64_t button_ = 0;   // the button of that note
};

// --- design-ocarina-songs-heard phase 1: listen, do not guess --------------------------------------------------
// While our Link is in an Ocarina session, every emit the game makes is looked at in the emit wrap
// (CoopLinkSound::OnEmit -> Caught): a name on the Ocarina list whose asset cell is the game's own (not in a puppet
// block: CoopPuppetSound::InBlock) goes out as OCARINA_SOUND by its fixed id; when it leaves the user's running
// list (Watch, the walk) a stop goes; when the session closes a stop all. Notes (ids 1 to 19) are caught and
// logged only: the pad path above still sends them in this phase.

// The Ocarina list (kOcarinaSounds), ids fixed forever: 1 to 19 the notes (= OCARINA_NOTE's), 32 to 43 the twelve
// song playbacks (Ocarina_<Song>, the SLink Ocarina user's assets), 48 on kept for the jingle (phase 2).
// Never on it: System_Ocarina_* (the player's own score window), ExampleMelody_* (the song book's example),
// Piccolo_* (the scarecrow), Ocarina_Finger_* (no sound asset).
inline constexpr std::uint8_t kSongFirst = 32;
inline constexpr std::size_t kSongCount = 12;
std::uint8_t SoundId(std::string_view name);  // 0: not on the list
std::string SoundName(std::uint8_t id);       // "" for no listed id
inline bool IsNote(std::uint8_t id) { return id >= 1 && id <= kNoteCount; }

// The session: open while our command plays the Ocarina (Playing: DemoOcarina but not the song-learnt MelodyGet,
// or a command starting "Ocarina"), and for kTailMs after; closed at once by a scene change, a form, down, or
// co-op idle (`blocked`).
inline constexpr std::uint64_t kTailMs = 12000;
bool OpensSession(std::string_view command);
class SessionRule {
public:
    struct Step {
        bool open = false;
        bool closed_now = false;  // was open until this frame: send a stop all
    };
    Step Update(const std::optional<std::string>& command, const std::string& scene, bool blocked,
                std::uint64_t now_ms);
    bool open() const { return open_; }

private:
    bool open_ = false;
    std::uint64_t last_ms_ = 0;  // when a command last opened it
    std::string scene_;
};

// The sent long sounds and their ends. A start is matched to its entry in the user's running list (the event
// address, not the name: the Ocarina user is game-wide and also plays the others' replays): the first entry of
// that name new since the last read; none new after kBindMs, any unbound one of that name; none at all: ended.
inline constexpr std::uint64_t kRepeatMs = 300;        // the same id again this soon: not sent
inline constexpr std::uint32_t kStartsPerSecond = 8;
inline constexpr std::uint64_t kBindMs = 1000;
inline constexpr std::uint64_t kTrackLongestMs = 30000;  // a tracked sound is ended after this, whatever the list says
inline constexpr std::size_t kTrackedMax = 8;
using Events = std::vector<std::pair<std::uint64_t, std::string>>;  // (event address, asset name)
class SongTracker {
public:
    // A listed long sound (id >= kSongFirst) caught on `user`. True: send its start.
    bool Catch(std::uint8_t id, std::uint64_t user, std::uint64_t now_ms);
    // `user`'s running list read now: the ids that ended (send a stop each).
    std::vector<std::uint8_t> Watch(std::uint64_t user, const Events& events, std::uint64_t now_ms);
    std::vector<std::uint64_t> Users() const;  // the users with tracked sounds
    bool empty() const { return tracked_.empty(); }
    void Clear();

private:
    struct Tracked {
        std::uint8_t id = 0;
        std::uint64_t user = 0;
        std::uint64_t caught_ms = 0;
        std::uint64_t event = 0;  // its list entry, 0 not bound yet
    };
    std::vector<Tracked> tracked_;
    std::map<std::uint64_t, std::set<std::uint64_t>> known_;  // per user, the entries of the last read
    std::deque<std::uint64_t> starts_;                        // when starts were sent (the last second)
    std::map<std::uint8_t, std::uint64_t> last_;              // per id, the last catch
};

// The module's one sender (thread-safe: the emit wrap on game threads, the walk, the frame).
inline constexpr std::size_t kHeardLinesMax = 40;  // "ocarina heard" lines per session
bool SessionOpen();  // one atomic read: OnEmit's first check
// The emit wrap: an emit while the session is open. `replay`: its asset cell is inside a puppet block.
void Caught(const std::string& name, std::uint64_t user, bool replay, std::uint64_t now_ms);
// The user our own game's Ocarina_* emits went to (0: none seen): the receiver's "one user" line.
std::uint64_t OwnOcarinaUser();
// The walk: the users to read, then each one's list.
std::vector<std::uint64_t> WatchedUsers();
void Watch(std::uint64_t user, const Events& events, std::uint64_t now_ms);
struct Send {
    std::uint8_t id = 0;
    std::uint8_t what = 0;  // coop::protocol::ocarina_sound
};
struct FrameOut {
    std::vector<Send> sends;
    std::vector<std::string> lines;
};
// The frame: the session updated from our command; what to send and log now.
FrameOut Step(const std::optional<std::string>& command, const std::string& scene, bool blocked,
              std::uint64_t now_ms);
void ResetSender();  // tests

// The emulator side (present thread): reads player 1's pad and our Link's
// command, sends what NoteSender gives. `command`: our own reading's
// animation, nullopt if none. Logs each note sent (one line, "coop: ocarina
// note ... sent").
// `scene`: ours ("" not known); `blocked`: our Link is in a form or down (the songs' session closes).
void Frame(Core::System& system, const std::optional<std::string>& command,
           coop::host::Session* session, const std::string& scene = {}, bool blocked = false);

} // namespace CoopOcarinaSound
