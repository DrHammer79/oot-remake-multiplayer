// Tests for the chat's wait before "X left" after a drop (lichii/hook/coop_left_hold.h).
#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "coop_left_hold.h"

namespace {

using CoopLeftHold::kHoldMs;
using CoopLeftHold::LeftHold;
using coop::protocol::LeaveReason;
using Names = std::vector<std::string>;

constexpr std::uint64_t kT0 = 5'000;
bool Nobody(const std::string&) { return false; }

}  // namespace

TEST_CASE("left hold: a drop and the same name back in time say nothing") {
    LeftHold hold;
    CHECK_FALSE(hold.Left("Saria", LeaveReason::timed_out, kT0));
    CHECK(hold.Due(kT0 + kHoldMs - 1, true, Nobody).empty());
    CHECK_FALSE(hold.Joined("Saria"));
    CHECK(hold.Due(kT0 + 10 * kHoldMs, true, Nobody).empty());
    CHECK(hold.Joined("Saria"));   // (only that one return is hidden)
}

TEST_CASE("left hold: not back in time says left once, then joined") {
    LeftHold hold;
    CHECK_FALSE(hold.Left("Saria", LeaveReason::timed_out, kT0));
    CHECK(hold.Due(kT0 + kHoldMs, true, Nobody) == Names{"Saria"});
    CHECK(hold.Due(kT0 + kHoldMs + 1, true, Nobody).empty());
    CHECK(hold.Joined("Saria"));
}

TEST_CASE("left hold: a Leave, a kick and a reason we do not know are said at once") {
    LeftHold hold;
    CHECK(hold.Left("Saria", LeaveReason::left, kT0));
    CHECK(hold.Left("Ruto", LeaveReason::kicked, kT0));
    CHECK(hold.Left("Darunia", static_cast<LeaveReason>(9), kT0));
    CHECK(hold.Due(kT0 + kHoldMs, true, Nobody).empty());
    CHECK(hold.Joined("Saria"));
}

TEST_CASE("left hold: two drops at once each have their own time") {
    LeftHold hold;
    CHECK_FALSE(hold.Left("Saria", LeaveReason::timed_out, kT0));
    CHECK_FALSE(hold.Left("Ruto", LeaveReason::timed_out, kT0 + 1'000));
    CHECK_FALSE(hold.Left("Darunia", LeaveReason::timed_out, kT0 + 1'000));
    CHECK_FALSE(hold.Joined("Ruto"));
    CHECK(hold.Joined("Malon"));   // somebody new
    CHECK(hold.Due(kT0 + kHoldMs, true, Nobody) == Names{"Saria"});
    CHECK(hold.Due(kT0 + kHoldMs + 1'000, true, Nobody) == Names{"Darunia"});
}

TEST_CASE("left hold: a second drop starts the time over, a Leave after a drop is said once") {
    LeftHold hold;
    CHECK_FALSE(hold.Left("Saria", LeaveReason::timed_out, kT0));
    CHECK_FALSE(hold.Left("Saria", LeaveReason::timed_out, kT0 + 20'000));   // (back while we were away ourselves)
    CHECK(hold.Due(kT0 + kHoldMs, true, Nobody).empty());
    CHECK(hold.Left("Saria", LeaveReason::left, kT0 + kHoldMs + 1));
    CHECK(hold.Due(kT0 + 10 * kHoldMs, true, Nobody).empty());
}

TEST_CASE("left hold: our own reconnect: nothing is due while away, nor for a friend the room lists again") {
    LeftHold hold;
    CHECK_FALSE(hold.Left("Saria", LeaveReason::timed_out, kT0));
    CHECK_FALSE(hold.Left("Ruto", LeaveReason::timed_out, kT0));
    CHECK(hold.Due(kT0 + 2 * kHoldMs, false, Nobody).empty());
    CHECK(hold.Due(kT0 + 2 * kHoldMs, true, [](const std::string& n) { return n == "Saria"; }) == Names{"Ruto"});
    CHECK(hold.Due(kT0 + 3 * kHoldMs, true, Nobody).empty());
}

TEST_CASE("left hold: the session's end drops what waits") {
    LeftHold hold;
    CHECK_FALSE(hold.Left("Saria", LeaveReason::timed_out, kT0));
    hold.Clear();
    CHECK(hold.Due(kT0 + kHoldMs, true, Nobody).empty());
    CHECK(hold.Joined("Saria"));
}
