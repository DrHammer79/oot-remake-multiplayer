// SPDX-License-Identifier: GPL-3.0-or-later
#include "coop/voice/echo.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

#include <speex/speex_echo.h>

#include "coop/voice/jitter.hpp"  // kSamplesPerFrame

namespace coop::voice {

namespace {

constexpr int kRate = 48000;
constexpr int kBlock = 240;                    // envelope blocks: 5 ms
constexpr int kFrame = kSamplesPerFrame;       // 20 ms
constexpr int kBlocksPerFrame = kFrame / kBlock;
constexpr int kSpeexFrame = 480;               // MDF's frame: 10 ms, two a frame (adapts twice as often as 20 ms)
constexpr int kTail = 4800;                    // the filter's 100 ms (converges about twice as fast as 200 ms;
                                               // the echo sits 40 ms in, so 60 ms of reflections; the gate takes the rest)
constexpr int kLagMin = -8;                    // the search's lags, blocks: -40 ms ...
constexpr int kLagMax = 120;                   // ... to +600 ms
constexpr int kLags = kLagMax - kLagMin + 1;
constexpr int kWindow = 200;                   // a 1 s window of blocks ...
constexpr int kHop = 50;                       // ... looked at every 250 ms
constexpr int kLockWindows = 3;                // the same lag (+-1 block) wins this many windows in a row
constexpr float kPeakOverMedian = 4.0f;        // and its score is this many times the median lag's
constexpr float kPeakFloor = 0.4f;             // and at least this (a correlation)
constexpr int kRefActiveBlocks = 30;           // a window needs 150 ms of the others' voices to count
constexpr int kMovedBlocks = 12;               // LOCKED: a peak 60 ms or more from the lock ...
constexpr int kMovedWindows = 3;               // ... in this many windows in a row: moved
constexpr int kHeadroom = 1920;                // the echo sits 40 ms into the tail ...
constexpr int kMargin = 960;                   // ... keeping 20 ms of the reference unneeded (the mixer runs late)
constexpr std::int64_t kSkewMax = 4800;        // the two clocks apart by 100 ms from the anchor: a break
constexpr int kNoGainFrames = 250;             // 5 s of heard voices ...
constexpr double kNoGainDb = 3.0;              // ... under 3 dB taken off on average: no gain
constexpr int kMissMax = 5;                    // LOCKED: 100 ms in a row without the reference: underrun
constexpr std::size_t kGuard = 8192;           // the ring's oldest samples the writer may be overwriting
constexpr double kHeardRms = 32768.0 * 0.00316;  // -50 dBFS: a reference frame "with the others' voices"

// Clips v[0..n) at 3 times its RMS (around its mean).
void clip3(float* v, int n) {
  double m = 0, s = 0;
  for (int i = 0; i < n; ++i) m += v[i];
  m /= n;
  for (int i = 0; i < n; ++i) s += (v[i] - m) * (v[i] - m);
  const auto lim = static_cast<float>(3.0 * std::sqrt(s / n));
  const auto mid = static_cast<float>(m);
  for (int i = 0; i < n; ++i) v[i] = std::clamp(v[i], mid - lim, mid + lim);
}

std::int16_t ToPcm(float v) {
  const float s = std::round(std::clamp(v, -1.0f, 1.0f) * 32767.0f);
  return static_cast<std::int16_t>(s);
}

}  // namespace

// --- RefRing ---

RefRing::RefRing()
    : left_(std::make_unique<std::atomic<float>[]>(kCapacity)), right_(std::make_unique<std::atomic<float>[]>(kCapacity)) {
  for (std::size_t i = 0; i < kCapacity; ++i) {
    left_[i].store(0.0f, std::memory_order_relaxed);
    right_[i].store(0.0f, std::memory_order_relaxed);
  }
}

void RefRing::push(const float* left, const float* right, int n) {
  if (n <= 0) return;
  const std::uint64_t at = count_.load(std::memory_order_relaxed);
  for (int i = 0; i < n; ++i) {
    const std::size_t k = static_cast<std::size_t>(at + static_cast<std::uint64_t>(i)) & (kCapacity - 1);
    left_[k].store(left[i], std::memory_order_relaxed);
    right_[k].store(right[i], std::memory_order_relaxed);
  }
  count_.store(at + static_cast<std::uint64_t>(n), std::memory_order_release);
}

RefRing::Read RefRing::read(std::uint64_t from, int n, float* left, float* right) const {
  if (n <= 0) return Read::ok;
  const std::uint64_t to = from + static_cast<std::uint64_t>(n);
  const std::uint64_t before = count_.load(std::memory_order_acquire);
  if (to > before) return Read::ahead;
  if (before > kCapacity - kGuard && from < before - (kCapacity - kGuard)) return Read::behind;
  for (int i = 0; i < n; ++i) {
    const std::size_t k = static_cast<std::size_t>(from + static_cast<std::uint64_t>(i)) & (kCapacity - 1);
    left[i] = left_[k].load(std::memory_order_relaxed);
    right[i] = right_[k].load(std::memory_order_relaxed);
  }
  // Overwritten while copying (the writer ran more than the guard ahead)?
  std::atomic_thread_fence(std::memory_order_acquire);
  const std::uint64_t after = count_.load(std::memory_order_relaxed);
  if (after > kCapacity - kGuard && from < after - (kCapacity - kGuard)) return Read::behind;
  return Read::ok;
}

// --- EchoCanceller ---

const char* EchoBreakName(EchoBreak why) {
  switch (why) {
    case EchoBreak::underrun: return "underrun";
    case EchoBreak::mic_overflow: return "mic overflow";
    case EchoBreak::mic_restart: return "mic restart";
    case EchoBreak::moved: return "moved";
    case EchoBreak::no_gain: return "no gain";
    default: return "none";
  }
}

struct EchoCanceller::Speex {
  SpeexEchoState* state = nullptr;
  Speex() {
    state = speex_echo_state_init_mc(kSpeexFrame, kTail, 1, 2);
    int rate = kRate;
    if (state != nullptr) speex_echo_ctl(state, SPEEX_ECHO_SET_SAMPLING_RATE, &rate);
  }
  ~Speex() {
    if (state != nullptr) speex_echo_state_destroy(state);
  }
  Speex(const Speex&) = delete;
  Speex& operator=(const Speex&) = delete;
};

EchoCanceller::EchoCanceller() = default;
EchoCanceller::~EchoCanceller() = default;

void EchoCanceller::drop(EchoBreak why, bool unanchor) {
  if (state_ == State::locked && why != EchoBreak::none) {
    ++probe_.drops;
    probe_.last_drop = why;
  }
  state_ = State::searching;
  probe_.locked = false;
  streak_ = 0;
  moved_ = 0;
  if (unanchor) {
    anchored_ = false;
    have_m0_ = false;
    mic_blocks_ = 0;
    ref_blocks_ = 0;
    next_window_ = kWindow + 1;
  }
}

void EchoCanceller::reset(EchoBreak why) { drop(why, true); }

void EchoCanceller::burst(std::uint64_t mic_newest, const RefRing& ring) {
  const std::uint64_t w = ring.written();
  const std::int64_t apart = static_cast<std::int64_t>(w) - static_cast<std::int64_t>(mic_newest);
  if (anchored_) {
    const std::int64_t skew = apart - offset_;
    if (skew >= -kSkewMax && skew <= kSkewMax) return;
    // The mixer stopped (the ring fell behind) or the microphone lost samples (it ran ahead).
    drop(skew < 0 ? EchoBreak::underrun : EchoBreak::mic_overflow, true);
  }
  anchored_ = true;
  offset_ = apart;
  fresh_from_ = w;
  have_m0_ = false;
  mic_blocks_ = 0;
  ref_blocks_ = 0;
  next_window_ = kWindow + 1;
}

RefRing::Read EchoCanceller::read_ref(std::int64_t from, int n, const RefRing& ring, float* left, float* right) const {
  // Before the anchor's count the ring holds no reference of ours: silence.
  const auto fresh = static_cast<std::int64_t>(fresh_from_);
  int skip = 0;
  if (from < fresh) skip = static_cast<int>(std::min<std::int64_t>(fresh - from, n));
  std::fill(left, left + skip, 0.0f);
  std::fill(right, right + skip, 0.0f);
  if (skip == n) return RefRing::Read::ok;
  return ring.read(static_cast<std::uint64_t>(from + skip), n - skip, left + skip, right + skip);
}

void EchoCanceller::fill_ref_env(const RefRing& ring) {
  std::array<float, kBlock> l{}, r{};
  while (ref_blocks_ < mic_blocks_ - kLagMin) {
    const std::int64_t from = static_cast<std::int64_t>(m0_) + offset_ + ref_blocks_ * kBlock;
    const RefRing::Read got = read_ref(from, kBlock, ring, l.data(), r.data());
    if (got == RefRing::Read::ahead) return;  // not played yet: later
    double e = 0;
    if (got == RefRing::Read::ok) {
      for (int i = 0; i < kBlock; ++i) e += static_cast<double>(l[static_cast<std::size_t>(i)]) * l[static_cast<std::size_t>(i)] +
                                            static_cast<double>(r[static_cast<std::size_t>(i)]) * r[static_cast<std::size_t>(i)];
    }
    const auto at = static_cast<std::size_t>(ref_blocks_ & (kHistory - 1));
    ref_env_[at] = static_cast<float>(std::sqrt(e / kBlock));
    ref_on_[at] = e > static_cast<double>(kBlock) * 1e-6;  // -60 dBFS
    ++ref_blocks_;
  }
}

void EchoCanceller::evaluate() {
  const std::int64_t ready = std::min(mic_blocks_, ref_blocks_ + kLagMin);
  while (next_window_ <= ready) {
    const std::int64_t e = next_window_;
    next_window_ += kHop;
    if (mic_blocks_ - (e - kWindow - 1) > kHistory || ref_blocks_ - (e - kWindow - kLagMax - 1) > kHistory) continue;
    auto mic_at = [this](std::int64_t j) { return mic_env_[static_cast<std::size_t>(j & (kHistory - 1))]; };
    auto ref_diff = [this](std::int64_t j) {
      if (j < 1) return 0.0f;
      return ref_env_[static_cast<std::size_t>(j & (kHistory - 1))] - ref_env_[static_cast<std::size_t>((j - 1) & (kHistory - 1))];
    };
    // The microphone's envelope steps (5 ms, linear amplitude) against the reference's at each lag,
    // each clipped at 3 sigma (a talk's start is one step, not the window), only lags with enough of the
    // reference's voice in them scored.
    constexpr int kSpan = kWindow + kLagMax - kLagMin;
    std::array<float, kWindow> x{};
    for (int i = 0; i < kWindow; ++i) {
      const std::int64_t j = e - kWindow + i;
      x[static_cast<std::size_t>(i)] = mic_at(j) - mic_at(j - 1);
    }
    clip3(x.data(), kWindow);
    double mx = 0;
    for (float v : x) mx += v;
    mx /= kWindow;
    double vx = 0;
    for (float& v : x) {
      v = static_cast<float>(v - mx);
      vx += static_cast<double>(v) * v;
    }
    // y[q]: the reference's step at block e - kWindow - kLagMax + q; on[q] its voice; prefix counts of on.
    std::array<float, kSpan> y{};
    std::array<int, kSpan + 1> on_before{};
    const std::int64_t y0 = e - kWindow - kLagMax;
    for (int q = 0; q < kSpan; ++q) {
      const std::int64_t j = y0 + q;
      y[static_cast<std::size_t>(q)] = ref_diff(j);
      const bool on = j >= 0 && ref_on_[static_cast<std::size_t>(j & (kHistory - 1))];
      on_before[static_cast<std::size_t>(q + 1)] = on_before[static_cast<std::size_t>(q)] + (on ? 1 : 0);
    }
    clip3(y.data(), kSpan);
    std::array<float, kLags> score{};
    for (int k = kLagMin; k <= kLagMax; ++k) {
      const int q0 = kLagMax - k;  // y index of block e - kWindow - k
      if (on_before[static_cast<std::size_t>(q0 + kWindow)] - on_before[static_cast<std::size_t>(q0)] < kRefActiveBlocks) continue;
      double sy = 0, syy = 0, sxy = 0;
      for (int i = 0; i < kWindow; ++i) {
        const double v = y[static_cast<std::size_t>(q0 + i)];
        sy += v;
        syy += v * v;
        sxy += x[static_cast<std::size_t>(i)] * v;
      }
      const double vy = syy - sy * sy / kWindow;
      score[static_cast<std::size_t>(k - kLagMin)] = vx > 1e-12 && vy > 1e-12 ? static_cast<float>(sxy / std::sqrt(vx * vy)) : 0.0f;
    }
    int best = 0;
    for (int i = 1; i < kLags; ++i) {
      if (score[static_cast<std::size_t>(i)] > score[static_cast<std::size_t>(best)]) best = i;
    }
    std::array<float, kLags> mag{};
    int scored = 0;
    for (int i = 0; i < kLags; ++i) {
      if (score[static_cast<std::size_t>(i)] != 0.0f) mag[static_cast<std::size_t>(scored++)] = std::fabs(score[static_cast<std::size_t>(i)]);
    }
    if (scored < kLags / 2) continue;  // the others hardly talked in this window: it does not count
    std::nth_element(mag.begin(), mag.begin() + scored / 2, mag.begin() + scored);
    const float med = mag[static_cast<std::size_t>(scored / 2)];
    const float peak = score[static_cast<std::size_t>(best)];
    const bool clear = peak >= kPeakFloor && peak >= kPeakOverMedian * med;
    const int k = best + kLagMin;
    if (state_ == State::locked) {
      if (!clear) continue;
      // Moved: one new place, far from the lock, wins windows in a row while the lock's own score is weak
      // (a strong reflection inside the tail is not a move).
      const int head_blocks = static_cast<int>((lag_ - play_back_) / kBlock);
      const bool far = k - lock_k_ >= kMovedBlocks || k - lock_k_ < -std::max(1, head_blocks - 1);
      float at_lock = 0.0f;
      for (int q = lock_k_ - 1; q <= lock_k_ + 1; ++q) {
        if (q >= kLagMin && q <= kLagMax) at_lock = std::max(at_lock, score[static_cast<std::size_t>(q - kLagMin)]);
      }
      if (far && at_lock < 0.5f * peak) {
        moved_ = moved_ > 0 && std::abs(k - moved_k_) <= 1 ? moved_ + 1 : 1;
        moved_k_ = k;
      } else {
        moved_ = 0;
      }
      if (moved_ >= kMovedWindows) {
        drop(EchoBreak::moved, false);
        candidate_ = k;
        streak_ = kLockWindows - 1;  // the new place has been seen already: one more window locks it
      }
      continue;
    }
    if (!clear) {
      streak_ = 0;
      continue;
    }
    if (streak_ > 0 && std::abs(k - candidate_) <= 1) {
      ++streak_;
    } else {
      streak_ = 1;
    }
    candidate_ = k;
    if (streak_ < kLockWindows) continue;
    if (k < 0) {
      // The echo before its reference: the anchor is off (the mixer ran late then). Anchor again.
      drop(EchoBreak::none, true);
      anchored_ = false;
      return;
    }
    lock(k);
  }
}

void EchoCanceller::lock(int k) {
  lock_k_ = k;
  lag_ = static_cast<std::int64_t>(k) * kBlock;
  const std::int64_t head = std::clamp<std::int64_t>(lag_ - kMargin, 0, kHeadroom);
  play_back_ = lag_ - head;
  if (!speex_) {
    speex_ = std::make_unique<Speex>();
  } else if (speex_->state != nullptr) {
    speex_echo_state_reset(speex_->state);
  }
  if (speex_->state == nullptr) return;  // (no memory: stays SEARCHING)
  state_ = State::locked;
  probe_.locked = true;
  ++probe_.locks;
  probe_.delay_ms = static_cast<int>(lag_ * 1000 / kRate);
  gain_db_sum_ = 0;
  gain_frames_ = 0;
  moved_ = 0;
  misses_ = 0;
}

bool EchoCanceller::process(std::span<const std::int16_t> mic, std::uint64_t mic_count, const RefRing& ring,
                            std::span<std::int16_t> out) {
  if (!anchored_ || mic.size() != static_cast<std::size_t>(kFrame) || out.size() < static_cast<std::size_t>(kFrame)) return false;
  const auto start = std::chrono::steady_clock::now();
  auto timed = [&](bool cleaned) {
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
    probe_.us_max = std::max(probe_.us_max, static_cast<std::uint32_t>(std::max<long long>(0, us)));
    return cleaned;
  };
  if (have_m0_ && mic_count != next_mic_) {
    drop(EchoBreak::mic_restart, true);  // samples went missing between frames
    return false;
  }
  if (!have_m0_) {
    have_m0_ = true;
    m0_ = mic_count;
  }
  next_mic_ = mic_count + kFrame;
  // The microphone's envelope.
  for (int b = 0; b < kBlocksPerFrame; ++b) {
    double e = 0;
    for (int i = 0; i < kBlock; ++i) {
      const double v = mic[static_cast<std::size_t>(b * kBlock + i)] / 32768.0;
      e += v * v;
    }
    mic_env_[static_cast<std::size_t>(mic_blocks_ & (kHistory - 1))] = static_cast<float>(std::sqrt(e / kBlock));
    ++mic_blocks_;
  }
  fill_ref_env(ring);
  evaluate();
  if (state_ != State::locked) return timed(false);
  // The reference that reaches this frame: lag_ back, minus the headroom.
  std::array<float, kFrame> l{}, r{};
  const std::int64_t at = static_cast<std::int64_t>(mic_count) + offset_ - play_back_;
  const RefRing::Read got = read_ref(at, kFrame, ring, l.data(), r.data());
  if (got != RefRing::Read::ok) {
    if (got == RefRing::Read::behind) {
      drop(EchoBreak::mic_overflow, true);
    } else if (++misses_ >= kMissMax) {
      drop(EchoBreak::underrun, true);
    }
    return timed(false);
  }
  misses_ = 0;
  std::array<std::int16_t, 2 * kFrame> play{};
  double ref_e = 0;
  for (int i = 0; i < kFrame; ++i) {
    const auto u = static_cast<std::size_t>(i);
    play[2 * u] = ToPcm(l[u]);
    play[2 * u + 1] = ToPcm(r[u]);
    ref_e += static_cast<double>(play[2 * u]) * play[2 * u] + static_cast<double>(play[2 * u + 1]) * play[2 * u + 1];
  }
  for (int o = 0; o < kFrame; o += kSpeexFrame) {
    speex_echo_cancellation(speex_->state, mic.data() + o, play.data() + 2 * o, out.data() + o);
  }
  // How much it took off while the others' voices played (the "no gain" rule, the log's dB).
  if (std::sqrt(ref_e / (2.0 * kFrame)) >= kHeardRms) {
    double ein = 1, eout = 1;
    for (int i = 0; i < kFrame; ++i) {
      const auto u = static_cast<std::size_t>(i);
      ein += static_cast<double>(mic[u]) * mic[u];
      eout += static_cast<double>(out[u]) * out[u];
    }
    const double db = std::clamp(10.0 * std::log10(ein / eout), 0.0, 40.0);
    probe_.cancel_db_sum += db;
    ++probe_.cancel_frames;
    gain_db_sum_ += db;
    if (++gain_frames_ >= kNoGainFrames) {
      const bool none = gain_db_sum_ / gain_frames_ < kNoGainDb;
      gain_db_sum_ = 0;
      gain_frames_ = 0;
      if (none) drop(EchoBreak::no_gain, false);
    }
  }
  return timed(true);
}

}  // namespace coop::voice
