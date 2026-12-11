// SPDX-License-Identifier: GPL-3.0-or-later
// The Linux part of local co-op started from the game (hookshot/src/coop_local_start_os.cpp, design-linux-local-coop
// phase 4): a free UDP port by bind, the running seats from a fake /proc tree, this game's exe and pid, and Launch
// (fork + exec of ShellLine's words in a session of its own, none of this game's files open in it) and LastLauncher.
// Linux only (tests/CMakeLists.txt: NOT WIN32).
#include <doctest/doctest.h>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include "coop_local_start.h"

using namespace CoopLocalStart;
namespace fs = std::filesystem;

namespace {

fs::path TempDir(const char* name) {
    const fs::path d = fs::temp_directory_path() / (std::string(name) + "-" + std::to_string(::getpid()));
    std::error_code ec;
    fs::remove_all(d, ec);
    fs::create_directories(d);
    return d;
}

void Put(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

std::string Get(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

// One fake /proc/<pid>: exe a link to "program", environ the NUL-separated items.
void FakeProcess(const fs::path& proc, int pid, const fs::path& program, const std::string& environ) {
    const fs::path d = proc / std::to_string(pid);
    fs::create_directories(d);
    if (!program.empty()) fs::create_symlink(program, d / "exe");
    Put(d / "environ", environ);
}

bool WaitEnded(int ms) {
    for (int i = 0; i < ms / 20; ++i) {
        if (LastLauncher() == Launcher::kEnded) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

}  // namespace

TEST_CASE("local start (Linux): a free UDP port from 27560 is free, one held on 127.0.0.1 is not") {
    const std::uint16_t port = FreePort();
    REQUIRE(port >= kFirstPort);
    CHECK(port < kFirstPort + 40);
    CHECK(PortFree(port));
    const int s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    REQUIRE(s >= 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(::bind(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) == 0);
    CHECK_FALSE(PortFree(port));
    CHECK(FreePort() != port);
    ::close(s);
    CHECK(PortFree(port));
    CHECK_FALSE(PortFree(0));
}

TEST_CASE("local start (Linux): the running seats from /proc: a longshot program playing profileB.. beside this profile") {
    const fs::path t = TempDir("local-start-proc");
    const fs::path proc = t / "proc", home = t / "sq", other = t / "other";
    const fs::path game = t / "bin" / "longshot-game", builder = t / "bin" / "squadala-longshot", bash = t / "bin" / "bash";
    for (const fs::path& p : {home / "profile", home / "profileB", home / "profileC", home / "profileD", other / "profileC"}) {
        fs::create_directories(p);
    }
    const std::string b = "LONGSHOT_PROFILE=" + (home / "profileB").string();
    FakeProcess(proc, 100, game, std::string("A=1\0", 4) + b + std::string("\0Z=2\0", 5));   // seat 2
    FakeProcess(proc, 101, builder, "LONGSHOT_PROFILE=" + (home / "profileD/").string());       // seat 4 (a slash)
    FakeProcess(proc, 102, bash, "LONGSHOT_PROFILE=" + (home / "profileC").string());         // not a longshot program
    FakeProcess(proc, 103, game, "LONGSHOT_PROFILE=" + (other / "profileC").string());        // another home
    FakeProcess(proc, 104, game, "LONGSHOT_PROFILE=" + (home / "profile").string());          // player 1 (this game)
    FakeProcess(proc, 105, game, "XLONGSHOT_PROFILE=" + (home / "profileC").string());        // not the name
    FakeProcess(proc, 106, {}, "LONGSHOT_PROFILE=" + (home / "profileC").string());           // no exe (gone, a kernel thread)
    FakeProcess(proc, 107, game, b);                                                         // this game itself
    FakeProcess(proc, 108, game, b);                                                         // seat 2 again (its builder)
    fs::create_directories(proc / "self");
    Put(proc / "uptime", "1 2");
    CHECK(RunningSeatsIn(proc, home / "profile", 107) == std::vector<int>{2, 4});
    CHECK(RunningSeatsIn(proc, home / "profile/", 107) == std::vector<int>{2, 4});
    CHECK(RunningSeatsIn(proc, home / "profileB", 0) == std::vector<int>{2, 4});   // (asked from any seat's profile)
    CHECK(RunningSeatsIn(t / "none", home / "profile", 0).empty());
    CHECK(RunningPlayers(t, nullptr).empty());   // (a v3 game: none on Linux)
    std::error_code ec;
    fs::remove_all(t, ec);
}

TEST_CASE("local start (Linux): this game's exe and pid, Offered only for game 1 of a kit with local-coop.sh") {
    CHECK(ThisPid() == static_cast<std::uint32_t>(::getpid()));
    CHECK(ThisExe() == fs::read_symlink("/proc/self/exe"));
    const fs::path t = TempDir("local-start-offered");
    const fs::path kit = t / "kit" / "data", prof = t / "sq" / "profile";
    fs::create_directories(kit);
    fs::create_directories(prof);
    CHECK_FALSE(Offered(kit, t, prof.c_str()));   // (no launcher in the kit)
    Put(t / "kit" / "scripts" / "local-coop.sh", "#");
    CHECK(Offered(kit, t, prof.c_str()));
    CHECK_FALSE(Offered(kit, t, nullptr));                                   // (not a Longshot 4 game)
    CHECK_FALSE(Offered(kit, t, (t / "sq" / "profileB").c_str()));          // (an extra game)
    CHECK_FALSE(Offered(std::nullopt, t, prof.c_str()));
    Put(prof / "squadala" / "coop-player.ini", "LICHII_COOP_PAD=1\n");      // (a Nucleus-style instance)
    CHECK_FALSE(Offered(kit, t, prof.c_str()));
    std::error_code ec;
    fs::remove_all(t, ec);
}

TEST_CASE("local start (Linux): Launch runs the words (no shell), in a session of its own, with none of this game's files") {
    const fs::path t = TempDir("local-start-launch");
    const fs::path out = t / "out.txt";
    const int held = ::open((t / "held").c_str(), O_CREAT | O_RDWR, 0600);   // (no O_CLOEXEC: as a game's socket may be)
    REQUIRE(held >= 3);
    // the child lists its own open files and its session; a word with $ and quotes stays one word
    const std::string script = "ls /proc/$$/fd > \"$1\"; ps -o sid= -p $$ >> \"$1\"; echo \"$2\" >> \"$1\"";
    const std::vector<std::string> words = {"sh", "-c", script, "sh", out.string(), "a 'b' $(c)"};
    REQUIRE(Launch(ShellLine(words)));
    REQUIRE(WaitEnded(10000));
    CHECK(LastLauncher() == Launcher::kEnded);   // (it stays ended, reaped once)
    const std::string got = Get(out);
    CHECK(got.find("a 'b' $(c)\n") != std::string::npos);
    CHECK(got.find(std::to_string(held) + "\n") == std::string::npos);   // (the held file is not open in it)
    CHECK(got.find(std::to_string(::getsid(0)) + "\n") == std::string::npos);   // (its own session)
    ::close(held);
    CHECK_FALSE(Launch(ShellLine({"no-such-program-squadala"})));
    CHECK_FALSE(Launch("'open"));
    CHECK_FALSE(Launch(""));
    std::error_code ec;
    fs::remove_all(t, ec);
}
