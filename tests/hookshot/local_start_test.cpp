// SPDX-License-Identifier: GPL-3.0-or-later
// Local co-op started from the game (hookshot/src/coop_local_start.h): this game's player number, the session an extra
// game was started into, the launcher's answer and the line the page shows for it, and the launcher's command line.
#include <doctest/doctest.h>

#include <set>
#include <string>

#include "coop_local_start.h"
#include "hos_coop_restart.h"

using namespace CoopLocalStart;

TEST_CASE("local start: the player number comes from the game's folder") {
    CHECK(PlayerOf(std::filesystem::path("C:/kit/hookshot/game")) == 1);
    CHECK(PlayerOf(std::filesystem::path("C:/kit/hookshot/game/local-players/player2")) == 2);
    CHECK(PlayerOf(std::filesystem::path("C:/kit/hookshot/game/local-players/Player4/")) == 4);   // (case, a slash)
    CHECK(PlayerOf(std::filesystem::path("C:/kit/hookshot/game/local-players/player1")) == 1);   // (game 1 is the kit's)
    CHECK(PlayerOf(std::filesystem::path("C:/kit/hookshot/game/nucleus-players/player2")) == 1);   // (Nucleus: not ours)
    CHECK(PlayerOf(std::filesystem::path("C:/kit/hookshot/game/local-players/player22")) == 1);
}

// fix-v4-local-restart (audit-0140-game finding 1, audit-0140-kit F1): on Longshot v4 every player's game is the same
// program and game folder (the module's game folder is <version>\squadala for all of them), played with its own
// profile: <home>\profile is player 1, profileB-D players 2-4 (kit-paths.ps1 Get-KitV4ProfileDir).
TEST_CASE("local start: v4: the player number comes from the game's profile, not its folder") {
    CHECK(PlayerOfProfile("C:\\Users\\p\\AppData\\Local\\Squadala\\profile") == 1);
    CHECK(PlayerOfProfile("C:\\Users\\p\\AppData\\Local\\Squadala\\profileB") == 2);
    CHECK(PlayerOfProfile("C:/Squadala/ProfileD/") == 4);   // (case, a slash)
    CHECK(PlayerOfProfile("C:\\Squadala\\profileI") == 9);
    CHECK(PlayerOfProfile("C:\\Squadala\\profileA") == 0);   // (player 1 is "profile")
    CHECK(PlayerOfProfile("C:\\Squadala\\profileJ") == 0);
    CHECK(PlayerOfProfile("C:\\Squadala\\profiles") == 0);
    CHECK(PlayerOfProfile("C:\\Squadala\\myprofile") == 0);
    CHECK(PlayerOfProfile("") == 0);
    const std::filesystem::path module_home("C:/Squadala/versions/4.0.1/squadala");   // (every v4 game's GameDir)
    CHECK(ThisPlayer(module_home, "C:\\Squadala\\profileC") == 3);
    CHECK(ThisPlayer(module_home, "C:\\Squadala\\profile") == 1);
    CHECK(ThisPlayer(module_home, "C:\\Squadala\\other") == 1);   // (a profile that is not one of the kit's: game 1)
    CHECK(ThisPlayer(module_home, "") == 1);                        // (unset: v3's rule)
    CHECK(ThisPlayer(std::filesystem::path("C:/kit/game/local-players/player3"), nullptr) == 3);   // (v3 unchanged)
}

TEST_CASE("local start: v4: the session's other players are found by their profiles' coop.ini") {
    const std::filesystem::path p1("C:/Squadala/profile");
    CHECK(ProfileOf(p1, 1) == std::filesystem::path("C:/Squadala/profile"));
    CHECK(ProfileOf(p1, 2) == std::filesystem::path("C:/Squadala/profileB"));
    CHECK(ProfileOf(std::filesystem::path("C:/Squadala/profileC/"), 4) == std::filesystem::path("C:/Squadala/profileD"));
    const std::filesystem::path module_home("C:/Squadala/versions/4.0.1/squadala");
    // (the kit's Write-KitLocalPlayer -V4 writes <profileN>\squadala\coop.ini; the old code read
    // <module home>\local-players\playerN\coop.ini, which no v4 start writes, so a restarted game 1 made a new session)
    CHECK(PlayerCoopIni(module_home, "C:/Squadala/profile", 3) == std::filesystem::path("C:/Squadala/profileC/squadala/coop.ini"));
    CHECK(PlayerCoopIni(std::filesystem::path("C:/kit/game"), nullptr, 2) ==
          std::filesystem::path("C:/kit/game/local-players/player2/coop.ini"));   // (v3 unchanged)
    CHECK(PlayerCoopIni(std::filesystem::path("C:/kit/game"), "", 2) == std::filesystem::path("C:/kit/game/local-players/player2/coop.ini"));
}

TEST_CASE("local start: v4: games 2-4 of a local session restart as game 1 does, never through Start Squadala.bat") {
    // (coop_ui_restart_os.cpp LocalMark: OOT_COOP_LOCAL_HOST for game 1, a local seat's mark for games 2-4)
    const auto how = [](const char* local_host, const char* profile) {
        const char* mark = local_host != nullptr && *local_host != 0 ? local_host : LocalSeat(profile) ? "local-seat" : nullptr;
        return hos_coop_restart_how("1", "C:\\Squadala", mark, nullptr, 1, 1);
    };
    CHECK(LocalSeat("C:\\Squadala\\profileB"));
    CHECK(LocalSeat("C:\\Squadala\\profileD"));
    CHECK_FALSE(LocalSeat("C:\\Squadala\\profile"));
    CHECK_FALSE(LocalSeat(nullptr));
    CHECK_FALSE(LocalSeat(""));
    CHECK(how("50123:pw", "C:\\Squadala\\profile") == HOS_COOP_RESTART_DIRECT);    // (game 1: as before)
    CHECK(how(nullptr, "C:\\Squadala\\profileB") == HOS_COOP_RESTART_DIRECT);      // (game 2: was KIT_SPAWN)
    CHECK(how(nullptr, "C:\\Squadala\\profileD") == HOS_COOP_RESTART_DIRECT);
    CHECK(how(nullptr, "C:\\Squadala\\profile") == HOS_COOP_RESTART_KIT_SPAWN);   // (a game alone: the kit's start)
    CHECK(how(nullptr, nullptr) == HOS_COOP_RESTART_KIT_SPAWN);
}

TEST_CASE("local start: an extra game's session is its coop.ini's 127.0.0.1, port and password") {
    const auto s = SessionOf("# Local co-op\r\nserver = 127.0.0.1\r\nport = 27561\r\nname = Player 2\r\npassword = abc\r\n");
    REQUIRE(s);
    CHECK(s->port == 27561);
    CHECK(s->password == "abc");
    const auto colon = SessionOf("server = localhost:27562\npassword = x\n");
    REQUIRE(colon);
    CHECK(colon->port == 27562);
    CHECK_FALSE(SessionOf("server = 203.0.113.5\nport = 27561\npassword = abc\n"));   // (a friend's: not this PC's)
    CHECK_FALSE(SessionOf("server = 127.0.0.1\nport = 27561\n"));                     // (no password: not the launcher's)
    CHECK_FALSE(SessionOf(""));
}

TEST_CASE("local start: instances.txt gives the session's games") {
    CHECK(GamesListed("2=C:\\g\\local-players\\player2\r\n3=C:\\g\\local-players\\player3\r\n") == 3);
    CHECK(GamesListed("2=a\n") == 2);
    CHECK(GamesListed("") == 0);
    CHECK(GamesListed("x=1\n") == 0);
}

TEST_CASE("local start: the launcher's answer and the page's line for it") {
    CHECK_FALSE(ParseResult(""));   // (not written yet)
    const auto all = ParseResult("started=2,3\r\nrunning=\r\nfailed=\r\nproblem=\r\n");
    REQUIRE(all);
    CHECK(all->started == std::vector<int>{2, 3});
    CHECK(ResultNote(*all) == "Started: player 2 and 3. They join soon.");
    // fewer than asked: one did not start (the most important line), one ran already
    const auto some = ParseResult("started=2\r\nrunning=4\r\nfailed=3\r\nproblem=Player 3's game did not start: x\r\n");
    REQUIRE(some);
    CHECK(some->running == std::vector<int>{4});
    CHECK(some->failed == std::vector<int>{3});
    CHECK(some->problem == "Player 3's game did not start: x");
    CHECK(ResultNote(*some) == "Did not start: player 3.");
    // a game closed and started again: only the missing one; all running already
    const auto none = ParseResult("started=\r\nrunning=2,3\r\nfailed=\r\nproblem=\r\n");
    REQUIRE(none);
    CHECK(ResultNote(*none) == "Every game runs already.");
    const auto stopped = ParseResult("started=\r\nrunning=\r\nfailed=\r\nproblem=The launcher stopped: x\r\n");
    REQUIRE(stopped);
    CHECK(ResultNote(*stopped) == "Not started: see Start's help.");
    // every line fits a native list line (CoopPauseTab::kListLineChars, 46)
    auto worst = ParseResult("started=2,3,4\nrunning=\nfailed=2,3,4\nproblem=\n");
    REQUIRE(worst);
    CHECK(ResultNote(*worst).size() <= 46);
    worst->failed.clear();
    CHECK(ResultNote(*worst).size() <= 46);
}

TEST_CASE("local start: a session password is 12 letters and digits, another each time") {
    std::set<std::string> seen;
    for (std::uint64_t seed : {1ull, 2ull, 0ull, 0xdeadbeefull, 1ull << 40}) {
        const std::string p = NewPassword(seed);
        CHECK(p.size() == 12);
        for (const char c : p) CHECK(((c >= 'a' && c <= 'z') || (c >= '2' && c <= '9')));
        seen.insert(p);
    }
    CHECK(seen.size() == 5);
}

TEST_CASE("local start: the launcher's command line keeps a folder with spaces one argument") {
    Session s;
    s.port = 27560;
    s.password = "pw2abc";
    const std::string cmd = CommandLine(std::filesystem::path("C:/OOT REMAKE/kit"),
                                        std::filesystem::path("C:/OOT REMAKE/kit/hookshot/game/longshot.exe"), 3, s,
                                        4242, std::filesystem::path("C:/OOT REMAKE/kit/hookshot/game/local-players/r.txt"));
    CHECK(cmd.rfind("powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -File \"", 0) == 0);
    CHECK(cmd.find("local-coop-start.ps1\"") != std::string::npos);
    CHECK(cmd.find(" -Kit \"C:") != std::string::npos);
    CHECK(cmd.find("OOT REMAKE") != std::string::npos);
    CHECK(cmd.find(" -Players 3 -Port 27560 -Password \"pw2abc\" -HostPid 4242 -Result \"") != std::string::npos);
    // more than the most: the most
    CHECK(CommandLine("k", "e", 9, s, 0, "r").find(" -Players 4 ") != std::string::npos);
}

TEST_CASE("local start: row 446: a game started alone restarts at Start to fill its part, a kit-started one never") {
    CHECK(RestartWanted(nullptr, nullptr));                  // (started alone: no shape, no local session)
    CHECK(RestartWanted("", ""));
    CHECK_FALSE(RestartWanted("938:984", "27560:pw"));       // (the kit's game 1 of a local session)
    CHECK_FALSE(RestartWanted(nullptr, "27560:pw"));         // (the kit's game 1 on a screen too small for a shape)
    CHECK_FALSE(RestartWanted("2.3889", nullptr));           // (the player's own HOS_ASPECT: kept, no restart)
    Session s;
    s.port = 27560;
    s.password = "pw";
    const std::string with = CommandLine("k", "e", 2, s, 4242, "r", true);
    CHECK(with.size() >= 9);
    CHECK(with.compare(with.size() - 9, 9, " -Restart") == 0);
    CHECK(CommandLine("k", "e", 2, s, 4242, "r").find("-Restart") == std::string::npos);
    CHECK(CommandLine("k", "e", 2, s, 0, "r", true).find("-Restart") == std::string::npos);   // (no pid: nothing to restart)
}
