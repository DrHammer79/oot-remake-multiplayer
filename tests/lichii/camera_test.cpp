// Tests for the camera handoff between the renderer and the hook
// (lichii/hook/coop_camera.cpp). No emulator code.
#include <doctest/doctest.h>

#include <array>
#include <cmath>

#include "coop_camera.h"

namespace {

std::array<float, 16> filled(float v) {
  std::array<float, 16> m{};
  m.fill(v);
  return m;
}

}  // namespace

TEST_CASE("camera: nothing until a frame is finished") {
  CoopCamera::SetWanted(true);
  CHECK(CoopCamera::Wanted());
  CHECK_FALSE(CoopCamera::Latest());

  const auto a = filled(1.0f);
  CoopCamera::Publish(10, a.data(), 1280, 720, false);
  CHECK_FALSE(CoopCamera::Latest());  // frame 10 may still have a bigger target

  const auto b = filled(2.0f);
  CoopCamera::Publish(11, b.data(), 1280, 720, true);
  const auto latest = CoopCamera::Latest();
  REQUIRE(latest);
  CHECK(latest->frame == 10);
  CHECK(latest->clip_from_world == a);
  CHECK(latest->width == 1280);
  CHECK(latest->height == 720);
  CHECK_FALSE(latest->y_down);
  CoopCamera::SetWanted(false);
}

TEST_CASE("camera: the largest target of a frame wins") {
  CoopCamera::SetWanted(true);
  const auto half = filled(1.0f);
  const auto full = filled(2.0f);
  CHECK(CoopCamera::Better(20, 960, 540));
  CoopCamera::Publish(20, half.data(), 960, 540, false);
  CHECK(CoopCamera::Better(20, 1920, 1080));
  CoopCamera::Publish(20, full.data(), 1920, 1080, false);
  CHECK_FALSE(CoopCamera::Better(20, 960, 540));    // a smaller reflection pass
  CHECK_FALSE(CoopCamera::Better(20, 1920, 1080));  // the same size again
  CHECK(CoopCamera::Better(21, 960, 540));          // a new frame takes anything

  CoopCamera::Publish(21, half.data(), 960, 540, false);
  const auto latest = CoopCamera::Latest();
  REQUIRE(latest);
  CHECK(latest->frame == 20);
  CHECK(latest->clip_from_world == full);
  CoopCamera::SetWanted(false);
}

TEST_CASE("camera: turning it off forgets the camera") {
  CoopCamera::SetWanted(true);
  const auto m = filled(3.0f);
  CoopCamera::Publish(30, m.data(), 1280, 720, false);
  CoopCamera::Publish(31, m.data(), 1280, 720, false);
  REQUIRE(CoopCamera::Latest());
  CoopCamera::SetWanted(false);
  CHECK_FALSE(CoopCamera::Wanted());
  CHECK_FALSE(CoopCamera::Latest());
}

TEST_CASE("camera: the play-test bridge keeps it wanted when the hook lets go") {
  // `move` steers by the camera solo or before a session, when the hook (name tags) wants none.
  CoopCamera::SetToolWanted(true);
  CHECK(CoopCamera::Wanted());
  const auto m = filled(4.0f);
  CoopCamera::Publish(40, m.data(), 1280, 720, false);
  CoopCamera::Publish(41, m.data(), 1280, 720, false);
  REQUIRE(CoopCamera::Latest());

  CoopCamera::SetWanted(true);
  CoopCamera::SetWanted(false);  // the hook's frame at a title or a load: the bridge still wants it
  CHECK(CoopCamera::Wanted());
  CHECK(CoopCamera::Latest());

  CoopCamera::SetToolWanted(false);  // neither wants it now: forgotten
  CHECK_FALSE(CoopCamera::Wanted());
  CHECK_FALSE(CoopCamera::Latest());

  CoopCamera::SetWanted(true);  // and the other way round
  CoopCamera::SetToolWanted(true);
  CoopCamera::Publish(50, m.data(), 1280, 720, false);
  CoopCamera::Publish(51, m.data(), 1280, 720, false);
  CoopCamera::SetToolWanted(false);
  CHECK(CoopCamera::Latest());
  CoopCamera::SetWanted(false);
  CHECK_FALSE(CoopCamera::Latest());
}

// tags-jitter-0121: the name tags are placed by the finished frame's lens and the game's own view of this frame.
namespace {

using V3 = std::array<double, 3>;

// A world-to-clip matrix (row-major) as a game builds one: a perspective lens (fov, aspect, optional roll) times
// Hookshot's gameplay view rows (patch 0019 oot_coop_view) for `eye` looking at `target`.
std::array<float, 16> camera(const V3& eye, const V3& target, double roll = 0.0, bool y_down = false) {
  const double bx = eye[0] - target[0], by = eye[1] - target[1], bz = eye[2] - target[2];
  const double yaw = std::atan2(bx, bz), pitch = std::atan2(by, std::hypot(bx, bz));
  const double sy = std::sin(yaw), cy = std::cos(yaw), sp = std::sin(pitch), cp = std::cos(pitch);
  const double axes[3][3] = {{cy, 0, -sy}, {-sp * sy, cp, -sp * cy}, {cp * sy, sp, cp * cy}};
  double view[4][4] = {};
  for (int r = 0; r < 3; ++r) {
    for (int c = 0; c < 3; ++c) view[r][c] = axes[r][c];
    view[r][3] = -(axes[r][0] * eye[0] + axes[r][1] * eye[1] + axes[r][2] * eye[2]);
  }
  view[3][3] = 1;
  const double f = 1.0 / std::tan(0.4), aspect = 16.0 / 9.0, n = 0.1, fa = 1000.0;
  const double cr = std::cos(roll), sr = std::sin(roll);
  double lens[4][4] = {{f / aspect * cr, -f * sr / aspect, 0, 0},
                       {f * sr, f * cr, 0, 0},
                       {0, 0, (fa + n) / (n - fa), 2 * fa * n / (n - fa)},
                       {0, 0, -1, 0}};
  if (y_down) {
    for (double& v : lens[1]) v = -v;
  }
  std::array<float, 16> m{};
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) {
      double s = 0;
      for (int k = 0; k < 4; ++k) s += lens[r][k] * view[k][c];
      m[r * 4 + c] = static_cast<float>(s);
    }
  }
  return m;
}

// Where a world point lands, in clip x/w and y/w.
std::array<double, 2> screen(const std::array<float, 16>& m, const V3& p) {
  double o[4];
  for (int r = 0; r < 4; ++r) o[r] = m[r * 4] * p[0] + m[r * 4 + 1] * p[1] + m[r * 4 + 2] * p[2] + m[r * 4 + 3];
  return {o[0] / o[3], o[1] / o[3]};
}

}  // namespace

TEST_CASE("camera: a finished frame moved onto this frame's view places a point as this frame's camera does") {
  const V3 head{3.0, 1.6, -2.0};  // another player's head
  for (const double roll : {0.0, 0.05}) {
    for (const bool y_down : {false, true}) {
      // The finished frame: our camera 0.4 m back and a little turned from where the game draws now.
      const auto old_frame = camera({0.4, 2.5, 6.0}, {0.2, 1.0, 0.0}, roll, y_down);
      const V3 eye{0.0, 2.4, 5.6}, target{0.6, 1.1, -0.2};
      const auto now = camera(eye, target, roll, y_down);
      const auto moved = CoopCamera::Rebase(old_frame, eye, target);
      REQUIRE(moved);
      const auto want = screen(now, head);
      const auto got = screen(*moved, head);
      const auto stale = screen(old_frame, head);
      CHECK(got[0] == doctest::Approx(want[0]).epsilon(1e-4));
      CHECK(got[1] == doctest::Approx(want[1]).epsilon(1e-4));
      // (the stale frame's place is visibly off: the jitter of the owner's report)
      CHECK(std::fabs(stale[0] - want[0]) > 0.01);
    }
  }
}

TEST_CASE("camera: the same view gives the frame's matrix back") {
  const V3 eye{-4.0, 3.0, 2.0}, target{1.0, 1.0, -1.0};
  const auto m = camera(eye, target);
  const auto moved = CoopCamera::Rebase(m, eye, target);
  REQUIRE(moved);
  for (int i = 0; i < 16; ++i) CHECK((*moved)[i] == doctest::Approx(m[i]).epsilon(1e-4));
}

TEST_CASE("camera: a view that is not this camera a frame on is refused") {
  const auto m = camera({0.0, 2.0, 5.0}, {0.0, 1.0, 0.0});
  CHECK_FALSE(CoopCamera::Rebase(m, {30.0, 2.0, 5.0}, {30.0, 1.0, 0.0}));   // far off (another camera, other units)
  CHECK_FALSE(CoopCamera::Rebase(m, {0.0, 2.0, 5.0}, {0.0, 1.0, 10.0}));    // turned round
  CHECK_FALSE(CoopCamera::Rebase(m, {0.0, 5.0, 0.0}, {0.0, 1.0, 0.0}));     // straight down
  std::array<float, 16> flat{};
  CHECK_FALSE(CoopCamera::Rebase(flat, {0.0, 2.0, 5.0}, {0.0, 1.0, 0.0}));  // no eye in it
}

TEST_CASE("camera: Now is Latest without a fresh view, moved with one") {
  CoopCamera::SetWanted(true);
  CoopCamera::ForgetView();
  const V3 eye{0.0, 2.4, 5.6}, target{0.6, 1.1, -0.2};
  const auto a = camera({0.4, 2.5, 6.0}, {0.2, 1.0, 0.0});
  CoopCamera::Publish(50, a.data(), 1280, 720, false);
  CoopCamera::Publish(51, a.data(), 1280, 720, false);
  CoopCamera::Rebased how = CoopCamera::Rebased::rebased;
  auto now = CoopCamera::Now(&how);
  REQUIRE(now);
  CHECK(how == CoopCamera::Rebased::none);
  CHECK(now->clip_from_world == a);
  CoopCamera::NoteView(eye.data(), target.data());
  now = CoopCamera::Now(&how);
  REQUIRE(now);
  CHECK(how == CoopCamera::Rebased::rebased);
  const auto want = screen(camera(eye, target), {3.0, 1.6, -2.0});
  const auto got = screen(now->clip_from_world, {3.0, 1.6, -2.0});
  CHECK(got[0] == doctest::Approx(want[0]).epsilon(1e-4));
  CHECK(got[1] == doctest::Approx(want[1]).epsilon(1e-4));
  const V3 far{40.0, 2.0, 5.0}, far_target{40.0, 1.0, 0.0};
  CoopCamera::NoteView(far.data(), far_target.data());
  now = CoopCamera::Now(&how);
  CHECK(how == CoopCamera::Rebased::refused);
  CHECK(now->clip_from_world == a);
  CoopCamera::ForgetView();
  CoopCamera::SetWanted(false);
}
