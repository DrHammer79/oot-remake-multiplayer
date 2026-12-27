#pragma once

// How late another player's game is shown, from how old its samples are when
// they come (player report #37: puppets and the enemies they own "super
// laggy" at 150-350 ms ping).
//
// A sample carries the server time its game made it at; we draw a player at
// our server time minus a delay and interpolate between the two samples
// around that time. With a fixed 100 ms delay that only works while samples
// come younger than 100 ms less one send interval. Over the internet a
// sample from another game is its trip to the server plus the server's trip
// to us old (150-300 ms at the players' pings): the shown time was always
// past the newest sample, so the puppet was carried on by its velocity for
// up to 150 ms, then held, and jumped at each new sample.
//
// ShowDelay keeps the ages of the last kAges samples from one player and
// aims at their 90th percentile plus kMarginUs (one send interval, so the
// sample after the shown time is in too), never under the floor (the old
// fixed delay: nothing changes on a LAN) nor over kMaxUs. It moves toward
// that aim at most kRise of the time passed when it grows (the player plays
// at half speed for a moment, never backwards) and kFall when it shrinks.
// Pure; Presence keeps one per player.
//
// fix-players-choppy-0144 (owner 5-player play 2026-12-14: "other players were pretty choppy"):
// the same delay draws that player's limbs (CoopPose::Track, coop_show_delay.h), and their
// PLAYER_POSE stream is slower than the samples the aim came from: 15 a second at 4+ watchers
// (the plan's floor), every 3rd of those past the server's near_distance. A pose is shown by
// blending the two around the shown time and held past the newest, so the delay must cover a
// pose's age plus the time until the bones it lacks come again. At 4+ watchers a pose carries ~60
// of Link's ~120 moving bones, so a fast bone comes every 2nd-4th pose (130-200 ms); the track
// blends each bone between the poses that carried it (CoopPose::Track::SpanBones) only while the
// delay covers that gap, else it is held and jumped (the log's "limbs: uneven 0.3-0.6, jumps
// 17-220/s"). seen_pose() keeps the poses' ages and their bones' resend gaps; the aim is the larger
// of the samples' (as before) and the poses' 90th percentile age plus their 90th percentile gap
// plus kPoseMarginUs (a frame). A player whose poses are not heard of
// (none sent, another scene) keeps the samples' aim alone.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace coop::presence {

// design-sync-all-0152 S1 (one delay per player): what the other things of a player that are drawn now need, on top of
// what its own samples say. The game tells Presence each frame (Presence::need); all 0: nothing of theirs is drawn.
struct DelayNeed {
  std::uint64_t want_us = 0;   // its enemies' copies, as measured (0: not known, they need what its body needs)
  std::uint64_t extra_us = 0;  // on top of that: the copies were drawn past their newest sample too often
  std::uint64_t step_us = 0;   // the widest send step of a slower stream of its (things it moves)
};

class ShowDelay {
 public:
  static constexpr std::size_t kAges = 32;           // about 1.5 s of samples at 20 a second
  static constexpr std::size_t kFewest = 8;          // fewer: the floor
  static constexpr std::uint64_t kMarginUs = 60'000;  // a 20 Hz send interval and a frame
  static constexpr std::uint64_t kMaxUs = 600'000;
  static constexpr double kRise = 0.5;
  static constexpr double kFall = 0.05;
  // S1: everything of the player moves with it, so near its aim it shrinks 5 ms a second; far over it (a stall or a
  // spike is over) a quarter of the rest a second, at most kFall, or one bad second would keep the player late for 40.
  static constexpr double kFallOne = 0.005;
  static constexpr double kFallShare = 0.25;
  static constexpr std::uint64_t kClockStepUs = 250'000;  // S1: further back than this the clock was set anew
  static constexpr std::uint64_t kPoseMarginUs = 20'000;  // a frame at 50+ fps; the gap is measured
  static constexpr std::uint64_t kMaxPoseGapUs = 250'000;  // a longer gap is a pause, not the stream's rate
  // Only a bone that really moves sets the gap: a step over these a second (CoopPose's kRampRad, kRampUnit). A slower
  // one (idle breathing) goes every 100-500 ms in every session, and the track eases it: it needs no delay.
  static constexpr float kFastRad = 0.35f;
  static constexpr float kFastUnit = 0.2f;
  static constexpr std::uint64_t kPoseStaleUs = 2'000'000;  // no pose this long (none sent, another scene): forgotten

  // A sample made at `sample_us` came at `now_us` (both server time). A time
  // of 0 (the sender's clock not known yet) is left out.
  void seen(std::uint64_t sample_us, std::uint64_t now_us) {
    if (sample_us == 0 || now_us == 0) return;
    if (pose_count_ != 0 && now_us > pose_seen_us_ + kPoseStaleUs) {
      pose_count_ = 0;
      gap_count_ = 0;
    }
    const std::uint64_t age = now_us > sample_us ? now_us - sample_us : 0;
    ages_[next_] = (std::min)(age, kMaxUs);
    next_ = (next_ + 1) % kAges;
    if (count_ < kAges) ++count_;
  }

  // A PLAYER_POSE made at `sample_us` came at `now_us` (both server time). Its age as seen(); `gap_us`: how long
  // since the moving bones it carries were last sent (Presence::seen_pose: the longest of them, so the one the
  // budget sends least often), over kMaxPoseGapUs or 0 left out. Times of 0 are left out.
  void seen_pose(std::uint64_t sample_us, std::uint64_t now_us, std::uint64_t gap_us) {
    if (sample_us == 0 || now_us == 0) return;
    const std::uint64_t age = now_us > sample_us ? now_us - sample_us : 0;
    pose_ages_[pose_next_] = (std::min)(age, kMaxUs);
    pose_next_ = (pose_next_ + 1) % kAges;
    if (pose_count_ < kAges) ++pose_count_;
    if (gap_us != 0 && gap_us <= kMaxPoseGapUs) {
      pose_gaps_[gap_next_] = gap_us;
      gap_next_ = (gap_next_ + 1) % kAges;
      if (gap_count_ < kAges) ++gap_count_;
    }
    pose_seen_us_ = now_us;
  }

  // S1: see DelayNeed; kept until told again.
  void need(const DelayNeed& need) { need_ = need; }

  // The delay to draw with at `now_us` (server time), at least `floor_us`. `one` (S1): everything of the player is
  // drawn with it, so it shrinks slower (kFallOne, kFallShare), and a caller a moment behind the last one only reads it (stepping from
  // that caller's time again would count the time between the two twice).
  std::uint64_t step(std::uint64_t now_us, std::uint64_t floor_us, bool one = false) {
    if (one && current_us_ != 0 && now_us < last_us_ && last_us_ - now_us <= kClockStepUs) {
      return current_us_ = (std::max)(current_us_, floor_us);
    }
    const std::uint64_t aim = target(floor_us);
    if (current_us_ == 0 || last_us_ == 0 || now_us < last_us_) {
      current_us_ = (std::max)(current_us_, floor_us);
    } else {
      const double dt = static_cast<double>(now_us - last_us_);
      if (aim > current_us_) {
        current_us_ += (std::min)(aim - current_us_, static_cast<std::uint64_t>(dt * kRise));
      } else {
        const std::uint64_t over = current_us_ - aim;
        const double fall = one ? std::clamp(static_cast<double>(over) / 1e6 * kFallShare, kFallOne, kFall) : kFall;
        current_us_ -= (std::min)(over, static_cast<std::uint64_t>(dt * fall));
      }
    }
    current_us_ = (std::max)(current_us_, floor_us);
    last_us_ = now_us;
    return current_us_;
  }

  // Where step() is heading: the samples' 90th percentile age plus kMarginUs, or the poses'
  // 90th percentile age plus their 90th percentile gap plus kPoseMarginUs when that is later.
  // S1: or what the player's other things need (DelayNeed), when that is later still.
  std::uint64_t target(std::uint64_t floor_us) const {
    std::uint64_t aim = 0;
    if (count_ >= kFewest) aim = Nth(ages_, count_, 9, 10) + kMarginUs;
    if (pose_count_ >= kFewest && gap_count_ >= kFewest) {
      aim = (std::max)(aim, Nth(pose_ages_, pose_count_, 9, 10) + Nth(pose_gaps_, gap_count_, 9, 10) + kPoseMarginUs);
    }
    if (need_.step_us != 0 && count_ >= kFewest) {
      aim = (std::max)(aim, Nth(ages_, count_, 9, 10) + need_.step_us + kPoseMarginUs);
    }
    if (need_.want_us != 0 || need_.extra_us != 0) {
      const std::uint64_t base = need_.want_us != 0 ? need_.want_us : (std::max)(aim, floor_us);
      aim = (std::max)(aim, base + need_.extra_us);
    }
    if (aim == 0) return floor_us;
    return std::clamp(aim, floor_us, (std::max)(floor_us, kMaxUs));
  }

  std::uint64_t current_us() const { return current_us_; }

 private:
  // The num/den-th smallest of the first `count` values.
  static std::uint64_t Nth(const std::array<std::uint64_t, kAges>& values, std::size_t count, std::size_t num,
                           std::size_t den) {
    std::array<std::uint64_t, kAges> sorted{};
    std::copy_n(values.begin(), count, sorted.begin());
    const std::size_t at = (count * num) / den;
    std::nth_element(sorted.begin(), sorted.begin() + at, sorted.begin() + count);
    return sorted[at];
  }

  std::array<std::uint64_t, kAges> ages_{};
  std::size_t next_ = 0;
  std::size_t count_ = 0;
  std::array<std::uint64_t, kAges> pose_ages_{};
  std::size_t pose_next_ = 0;
  std::size_t pose_count_ = 0;
  std::array<std::uint64_t, kAges> pose_gaps_{};
  std::size_t gap_next_ = 0;
  std::size_t gap_count_ = 0;
  std::uint64_t pose_seen_us_ = 0;  // when the last pose came
  std::uint64_t current_us_ = 0;
  std::uint64_t last_us_ = 0;
  DelayNeed need_{};
};

// interactions-smooth P6 (design 6, Phase 6): the floor under every
// player's delay. It was 100 ms; on a LAN (ages of a few ms) the delay sat
// on that floor although the aim (90th percentile age + kMarginUs) was
// 65-80 ms. 60 ms (kLanFloorUs) lets a LAN show each copy 20-40 ms sooner;
// over the internet the aim is over 100 ms anyway (nothing changes). Pose
// evenness: poses come every 33 ms (30 a second), so a 60 ms floor still
// has the next pose in hand at a few ms age plus 25 ms of jitter.
// LICHII_COOP_SHOW_DELAY_MS sets it (30..600 ms; "100": the old delay, the
// fallback if a LAN stutters); anything else: kLanFloorUs.
inline constexpr std::uint64_t kLanFloorUs = 60'000;
inline constexpr std::uint64_t kOldFloorUs = 100'000;
inline constexpr std::uint64_t kFloorMinUs = 30'000;
inline constexpr std::uint64_t kFloorMaxUs = 600'000;
inline std::uint64_t floor_from_ms(const char* ms) {
  if (ms == nullptr || *ms == '\0') return kLanFloorUs;
  std::uint64_t v = 0;
  for (const char* c = ms; *c != '\0'; ++c) {
    if (*c < '0' || *c > '9' || v > kFloorMaxUs) return kLanFloorUs;
    v = v * 10 + static_cast<std::uint64_t>(*c - '0');
  }
  v *= 1000;
  return v < kFloorMinUs || v > kFloorMaxUs ? kLanFloorUs : v;
}

}  // namespace coop::presence
