#include "coop_camera.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>

namespace CoopCamera {
namespace {

std::atomic<bool> g_wanted{false};       // the hook: name tags while Ocarina runs with co-op on
std::atomic<bool> g_tool_wanted{false};  // the play-test bridge's `move` (coop_playtest.cpp)
std::mutex g_mutex;
std::optional<Frame> g_pending;  // the frame the renderer is drawing
std::optional<Frame> g_latest;   // the last finished one

// Forgets the camera once neither side wants it, so a stale one is never steered or drawn by.
void Turned(std::atomic<bool>& mine, const std::atomic<bool>& other, bool wanted) {
    if (mine.exchange(wanted) && !wanted && !other.load()) {
        std::lock_guard lock(g_mutex);
        g_pending.reset();
        g_latest.reset();
    }
}

} // namespace

void SetWanted(bool wanted) {
    Turned(g_wanted, g_tool_wanted, wanted);
}

void SetToolWanted(bool wanted) {
    Turned(g_tool_wanted, g_wanted, wanted);
}

bool Wanted() {
    return g_wanted.load(std::memory_order_relaxed) || g_tool_wanted.load(std::memory_order_relaxed);
}

bool Better(std::uint64_t frame, float width, float height) {
    std::lock_guard lock(g_mutex);
    return !g_pending || g_pending->frame != frame ||
           width * height > g_pending->width * g_pending->height;
}

void Publish(std::uint64_t frame, const float* clip_from_world, float width, float height,
             bool y_down) {
    Frame f;
    std::copy_n(clip_from_world, 16, f.clip_from_world.begin());
    f.width = width;
    f.height = height;
    f.y_down = y_down;
    f.frame = frame;
    f.at = std::chrono::steady_clock::now();
    std::lock_guard lock(g_mutex);
    if (g_pending && g_pending->frame != frame) {
        g_latest = g_pending;  // a new frame began: the last one is finished
    }
    g_pending = f;
}

std::optional<Frame> Latest() {
    std::lock_guard lock(g_mutex);
    return g_latest;
}

namespace {

struct View {
    std::array<double, 3> eye{}, target{};
    std::chrono::steady_clock::time_point at{};
};
std::mutex g_view_mutex;
std::optional<View> g_view;

using Rows = std::array<std::array<double, 4>, 4>;

// Hookshot's gameplay view rows for a camera facing away from `back` (unit, eye minus target): patch 0019's
// oot_coop_view (yaw atan2(x, z), pitch atan2(y, hypot(x, z))) without the trigonometry.
std::optional<std::array<std::array<double, 3>, 3>> Axes(const std::array<double, 3>& back) {
    const double h = std::hypot(back[0], back[2]);
    if (!(h > 1e-6)) return std::nullopt;
    const double sy = back[0] / h, cy = back[2] / h, sp = back[1], cp = h;
    return std::array<std::array<double, 3>, 3>{{{cy, 0.0, -sy}, {-sp * sy, cp, -sp * cy}, {cp * sy, sp, cp * cy}}};
}

std::optional<std::array<double, 3>> Unit(const std::array<double, 3>& v) {
    const double n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (!(n > 1e-9) || !std::isfinite(n)) return std::nullopt;
    return std::array<double, 3>{v[0] / n, v[1] / n, v[2] / n};
}

double Det3(double a, double b, double c, double d, double e, double f, double g, double h, double i) {
    return a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
}

} // namespace

std::optional<std::array<float, 16>> Rebase(const std::array<float, 16>& clip_from_world,
                                            const std::array<double, 3>& eye, const std::array<double, 3>& target) {
    Rows m{};
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) m[r][c] = clip_from_world[r * 4 + c];
    }
    // The frame's eye: x, y and w are all 0 there (rows 0, 1, 3 at (e, 1)), by Cramer's rule.
    const int rows[3] = {0, 1, 3};
    double a[3][3], b[3];
    for (int i = 0; i < 3; ++i) {
        for (int c = 0; c < 3; ++c) a[i][c] = m[rows[i]][c];
        b[i] = -m[rows[i]][3];
    }
    const double det = Det3(a[0][0], a[0][1], a[0][2], a[1][0], a[1][1], a[1][2], a[2][0], a[2][1], a[2][2]);
    if (!(std::fabs(det) > 1e-12) || !std::isfinite(det)) return std::nullopt;
    std::array<double, 3> e0{};
    for (int k = 0; k < 3; ++k) {
        double t[3][3];
        for (int i = 0; i < 3; ++i) {
            for (int c = 0; c < 3; ++c) t[i][c] = c == k ? b[i] : a[i][c];
        }
        e0[k] = Det3(t[0][0], t[0][1], t[0][2], t[1][0], t[1][1], t[1][2], t[2][0], t[2][1], t[2][2]) / det;
    }
    // Its facing: w grows in front of the eye, so `back` is against the w row.
    const auto back0 = Unit({-m[3][0], -m[3][1], -m[3][2]});
    const auto back1 = Unit({eye[0] - target[0], eye[1] - target[1], eye[2] - target[2]});
    if (!back0 || !back1) return std::nullopt;
    const double moved = std::hypot(eye[0] - e0[0], eye[1] - e0[1], eye[2] - e0[2]);
    const double turned = (*back0)[0] * (*back1)[0] + (*back0)[1] * (*back1)[1] + (*back0)[2] * (*back1)[2];
    if (!(moved <= kRebaseMoveM) || !(turned >= kRebaseTurnCos)) return std::nullopt;
    const auto r0 = Axes(*back0);
    const auto r1 = Axes(*back1);
    if (!r0 || !r1) return std::nullopt;
    // t = V(frame)^-1 * V(now): a world point p goes to the point that sits, for the frame's camera, where p sits for
    // the camera now. V^-1 = [R^T | e]; V = [R | -R e].
    Rows v1{}, inv0{};
    for (int r = 0; r < 3; ++r) {
        double d = 0.0;
        for (int c = 0; c < 3; ++c) {
            v1[r][c] = (*r1)[r][c];
            d += (*r1)[r][c] * eye[c];
            inv0[r][c] = (*r0)[c][r];
        }
        v1[r][3] = -d;
        inv0[r][3] = e0[r];
    }
    v1[3] = {0.0, 0.0, 0.0, 1.0};
    inv0[3] = {0.0, 0.0, 0.0, 1.0};
    auto mul = [](const Rows& x, const Rows& y) {
        Rows z{};
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                double s = 0.0;
                for (int k = 0; k < 4; ++k) s += x[r][k] * y[k][c];
                z[r][c] = s;
            }
        }
        return z;
    };
    const Rows out = mul(m, mul(inv0, v1));
    std::array<float, 16> f{};
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            if (!std::isfinite(out[r][c])) return std::nullopt;
            f[r * 4 + c] = static_cast<float>(out[r][c]);
        }
    }
    return f;
}

void NoteView(const double eye[3], const double target[3]) {
    View v;
    std::copy_n(eye, 3, v.eye.begin());
    std::copy_n(target, 3, v.target.begin());
    v.at = std::chrono::steady_clock::now();
    std::lock_guard lock(g_view_mutex);
    g_view = v;
}

void ForgetView() {
    std::lock_guard lock(g_view_mutex);
    g_view.reset();
}

std::optional<Frame> Now(Rebased* how) {
    if (how) *how = Rebased::none;
    auto frame = Latest();
    if (!frame) return frame;
    std::optional<View> view;
    {
        std::lock_guard lock(g_view_mutex);
        view = g_view;
    }
    if (!view || std::chrono::steady_clock::now() - view->at >= kViewStale) return frame;
    const auto moved = Rebase(frame->clip_from_world, view->eye, view->target);
    if (!moved) {
        if (how) *how = Rebased::refused;
        return frame;
    }
    frame->clip_from_world = *moved;
    if (how) *how = Rebased::rebased;
    return frame;
}

} // namespace CoopCamera
