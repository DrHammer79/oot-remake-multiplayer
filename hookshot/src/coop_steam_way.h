#pragma once
// Steam ways (reports/design-direct-connection-0144 phase 1): beside any join that is not a Steam code join, this
// game's co-op runs its Steam helper (steam_link/, a separate program, CoopSteamLink::Helper) in MEET mode: no lobby.
// Its "ME <member>" goes to the server (STEAM_HERE, sealed); the server's STEAM_PATH names the host's member, and the
// helper DIALs it over Steam's relays. Its "OPEN <game port> <link port>" gives the client a second way to the same
// server (probed and logged, phase 1 moves nothing) and the port for Steam guest links. Steam closed, the helper
// missing or LICHII_COOP_STEAM off: one log line, nothing on screen, the session as before.
#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

#include "coop_steam_link.h"

namespace CoopSteamLink {

// The running client's side (CoopHook::SetSteamHere, TakeSteamHost, SetSteamWay, SteamNoHost, SetSteamLinkPort), from
// the way's own thread.
struct WayHooks {
    std::function<void(std::uint64_t member)> here;
    std::function<std::optional<std::uint64_t>()> host;   // the newest STEAM_PATH's host member (0: withdrawn)
    std::function<void(std::uint16_t game_port, std::uint16_t link_port)> way;
    std::function<void(const std::string&)> log;
    // Addendum 0151 (the official game): true once the server said it has no hosting game (LOBBY_BANS no_host). Nobody
    // can be dialled there, so the Way asks its helper for a guest link port alone (LINK) and hands it to link (0: gone).
    std::function<bool()> no_host;
    std::function<void(std::uint16_t link_port)> link;
};

// Where a Way may run (design-direct-connection-0144 Addendum 0151, owner 12-20: Steam first, our relay the fallback):
// any game, public and official ones too, unless LICHII_COOP_STEAM (steam_switch, null: not set) is off. The cost, in
// docs/play-online.md: linked players' games learn each other's Steam id, a public game's strangers too.
bool WayForGame(const char* steam_switch);
// The same for a session that came with the game's start (coop.ini's server line, the kit's Join.bat or a line typed
// there): also never toward this PC, which is Host.bat's own server or player 1's local co-op game. The one real host
// behind 127.0.0.1 is an invite code's, through the kit's join helper (join_helper).
bool WayForStart(std::string_view server, bool join_helper, const char* steam_switch);

class Way {
public:
    // program: HelperFile(); protocol: this game's (MEET's); spawn empty: the real program.
    Way(std::string program, int protocol, WayHooks hooks, Spawn spawn = {});
    ~Way();   // Stop()
    Way(const Way&) = delete;
    Way& operator=(const Way&) = delete;
    // Starts the helper on a thread of its own.
    void Start();
    // QUIT and the thread joined. Call it before the client goes away (outside any lock the hooks take).
    void Stop();

private:
    void Run();
    std::string program_;
    int protocol_ = 0;
    WayHooks hooks_;
    Spawn spawn_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
};

}  // namespace CoopSteamLink
