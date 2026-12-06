// SoundEffects.cc

#include "SoundEffects.h"

#include "Music.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

using namespace rocket;
using namespace std;

namespace thrull {

namespace {

// Constants ------------------------------------------------------------------------------------------------

constexpr f64 PI = numbers::pi;

// `BandPass` -----------------------------------------------------------------------------------------------

/// A state-variable filter, used as a band-pass whose center may change from sample to sample.
struct BandPass {
  f64
  process(f64 in, f64 center, f64 q) {
    const f64 f = 2 * sin(PI * min(center, SAMPLE_RATE / 4.0) / SAMPLE_RATE);
    low_ += f * band_;
    const f64 high = in - low_ - band_ / q;
    band_ += f * high;
    return band_;
  }

private:

  f64 band_ = 0;
  f64 low_ = 0;
};

// Local functions ------------------------------------------------------------------------------------------

/// A soft upward chirp with a breath of air.
f64
jump(f64 t, f64& phase, BandPass& filter, f64 noise) {
  const f64 freq = 260 + 420 * t / 0.16;
  phase += 2 * PI * freq / SAMPLE_RATE;
  const f64 tone = (sin(phase) + 0.3 * sin(2 * phase)) * min(1.0, t / 0.005) * exp(-t / 0.05);
  const f64 breath = filter.process(noise, 1800, 1.5) * exp(-t / 0.03);
  return tone * 0.6 + breath * 0.5;
}

/// The whoosh of the axe: noise through a band that sweeps up and down.
f64
swing(f64 t, BandPass& filter, f64 noise) {
  const f64 duration = 0.22;
  const f64 arc = sin(PI * t / duration);
  return filter.process(noise, 500 + 2200 * arc, 2.5) * arc * arc;
}

/// The blade striking a creature: a thud, a crunch and a faint ring.
f64
hit(f64 t, f64& phase, BandPass& filter, f64 noise) {
  const f64 freq = 150 * exp(-t / 0.06) + 55;
  phase += 2 * PI * freq / SAMPLE_RATE;
  const f64 thud = sin(phase) * min(1.0, t / 0.002) * exp(-t / 0.09);
  const f64 crunch = filter.process(noise, 1200, 0.8) * exp(-t / 0.02);
  const f64 ring = (sin(2 * PI * 880 * t) + 0.6 * sin(2 * PI * 1370 * t)) * exp(-t / 0.12);
  return thud + crunch * 1.2 + ring * 0.12;
}

} // namespace

// Functions ------------------------------------------------------------------------------------------------

vector<f32>
renderSound(Sound sound) {
  f64 duration = 0;
  switch (sound) {
  case Sound::Jump: duration = 0.18; break;
  case Sound::Swing: duration = 0.22; break;
  case Sound::Hit: duration = 0.32; break;
  }

  mt19937 rng(static_cast<u32>(sound) + 7);
  uniform_real_distribution<f64> noise(-1, 1);
  BandPass filter;
  f64 phase = 0;
  vector<f32> ret(static_cast<size_t>(duration * SAMPLE_RATE));
  for (size_t i = 0; i < ret.size(); ++i) {
    const f64 t = static_cast<f64>(i) / SAMPLE_RATE;
    f64 s = 0;
    switch (sound) {
    case Sound::Jump: s = jump(t, phase, filter, noise(rng)); break;
    case Sound::Swing: s = swing(t, filter, noise(rng)); break;
    case Sound::Hit: s = hit(t, phase, filter, noise(rng)); break;
    }
    ret[i] = static_cast<f32>(s);
  }

  // Normalizes, and fades out the last 5 ms against clicks
  f32 peak = 1e-6f;
  for (const f32 s : ret) {
    peak = max(peak, abs(s));
  }
  const auto fade = static_cast<size_t>(0.005 * SAMPLE_RATE);
  for (size_t i = 0; i < ret.size(); ++i) {
    const size_t left = ret.size() - i;
    ret[i] = ret[i] / peak * (left < fade ? static_cast<f32>(left) / fade : 1.0f);
  }
  return ret;
}

} // namespace thrull

// EOF
