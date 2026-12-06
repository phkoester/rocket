// Audio.cc

#include "Audio.h"

#include "Music.h"
#include "SoundEffects.h"

#include <miniaudio.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <random>
#include <thread>
#include <vector>

using namespace rocket;
using namespace std;

namespace thrull {

namespace {

// Constants ------------------------------------------------------------------------------------------------

constexpr f32 MUSIC_GAIN = 0.35f;

/// How fast the music fades in or out: the fraction of the way per sample.
const f32 MUSIC_FADE = static_cast<f32>(1 - exp(-1 / (0.15 * SAMPLE_RATE)));

/// The gains of the sound effects, by `Sound`.
constexpr array<f32, 3> SOUND_GAINS = { 0.25f, 0.3f, 0.45f };

constexpr size_t SOUND_COUNT = SOUND_GAINS.size();

// `Request` ------------------------------------------------------------------------------------------------

/// A sound effect to start, sent from the main thread to the audio thread.
struct Request {
  /// The playback speed, which also changes the pitch.
  f32 rate = 1;
  Sound sound = Sound::Jump;
};

// `Voice` --------------------------------------------------------------------------------------------------

/// A playing sound effect.
struct Voice {
  bool active = false;
  f32 gain = 0;
  /// In samples, with a fraction.
  f64 pos = 0;
  f32 rate = 1;
  const vector<f32>* samples = nullptr;
};

} // namespace

// `Audio::Impl` --------------------------------------------------------------------------------------------

struct Audio::Impl {
  Impl() {
    for (size_t i = 0; i < SOUND_COUNT; ++i) {
      sounds[i] = renderSound(static_cast<Sound>(i));
    }

    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = 1;
    config.sampleRate = SAMPLE_RATE;
    config.dataCallback = &Impl::dataCallback;
    config.pUserData = this;
    deviceOk = ma_device_init(nullptr, &config, &device) == MA_SUCCESS;
    if (deviceOk && ma_device_start(&device) != MA_SUCCESS) {
      ma_device_uninit(&device);
      deviceOk = false;
    }
    if (not deviceOk) {
      return;
    }

    renderer = jthread([this](const stop_token& stop) {
      musicSamples = renderNocturne(stop);
      if (not stop.stop_requested() && not musicSamples.empty()) {
        // Publishes the samples to the audio thread
        music.store(&musicSamples, memory_order_release);
      }
    });
  }

  ~Impl() {
    renderer.request_stop();
    if (renderer.joinable()) {
      renderer.join();
    }
    if (deviceOk) {
      ma_device_uninit(&device);
    }
  }

  Impl(const Impl&) = delete;

  Impl& operator=(const Impl&) = delete;

  static void
  dataCallback(ma_device* device, void* output, [[maybe_unused]] const void* input, ma_uint32 frameCount) {
    static_cast<Impl*>(device->pUserData)->mix(static_cast<f32*>(output), frameCount);
  }

  /// Runs on the audio thread.
  void
  mix(f32* out, u32 frameCount) {
    // Starts the requested sound effects
    u32 tail = requestTail.load(memory_order_relaxed);
    while (tail != requestHead.load(memory_order_acquire)) {
      const Request& request = requests[tail % requests.size()];
      Voice* voice = ranges::find(voices, false, &Voice::active);
      if (voice == voices.end()) {
        // Replaces the voice closest to its end
        voice = ranges::max_element(voices, {}, [](const Voice& v) {
          return v.pos / static_cast<f64>(v.samples->size());
        });
      }
      const auto index = static_cast<size_t>(request.sound);
      *voice = {
        .active=true, .gain=SOUND_GAINS[index], .pos=0, .rate=request.rate, .samples=&sounds[index] };
      tail += 1;
      requestTail.store(tail, memory_order_release);
    }

    const vector<f32>* musicNow = music.load(memory_order_acquire);
    const f32 target = musicOn.load(memory_order_relaxed) ? MUSIC_GAIN : 0.0f;
    for (u32 i = 0; i < frameCount; ++i) {
      f32 s = 0;
      musicGain += (target - musicGain) * MUSIC_FADE;
      // Silent music pauses, so that it continues where it left off
      if (musicNow != nullptr && musicGain > 1e-4f) {
        s += (*musicNow)[musicPos] * musicGain;
        musicPos = (musicPos + 1) % musicNow->size();
      }
      for (Voice& voice : voices) {
        if (not voice.active) {
          continue;
        }
        const auto index = static_cast<size_t>(voice.pos);
        if (index + 1 >= voice.samples->size()) {
          voice.active = false;
          continue;
        }
        const auto frac = static_cast<f32>(voice.pos - static_cast<f64>(index));
        const vector<f32>& samples = *voice.samples;
        s += (samples[index] + (samples[index + 1] - samples[index]) * frac) * voice.gain;
        voice.pos += voice.rate;
      }
      out[i] = clamp(s, -1.0f, 1.0f);
    }
  }

  /// Runs on the main thread.
  void
  play(Sound sound) {
    if (not deviceOk) {
      return;
    }
    const u32 head = requestHead.load(memory_order_relaxed);
    if (head - requestTail.load(memory_order_acquire) >= requests.size()) {
      return; // The audio thread is behind: drop the sound
    }
    // A slightly different pitch each time keeps repeated sounds from tiring the ear
    requests[head % requests.size()] = { .rate=static_cast<f32>(pitch(rng)), .sound=sound };
    requestHead.store(head + 1, memory_order_release);
  }

  ma_device device {};
  bool deviceOk = false;
  atomic<const vector<f32>*> music = nullptr;
  f32 musicGain = 0;
  atomic<bool> musicOn = true;
  size_t musicPos = 0;
  vector<f32> musicSamples;
  uniform_real_distribution<f64> pitch { 0.94, 1.06 };
  array<Request, 32> requests;
  atomic<u32> requestHead = 0;
  atomic<u32> requestTail = 0;
  mt19937 rng { 1810 };
  array<vector<f32>, SOUND_COUNT> sounds;
  array<Voice, 8> voices;
  /// Last, so that it is joined before the other members are destroyed.
  jthread renderer;
};

// `Audio` --------------------------------------------------------------------------------------------------

Audio::Audio() : impl_(make_unique<Impl>()) {}

Audio::~Audio() = default;

bool
Audio::musicEnabled() const {
  return impl_->musicOn.load(memory_order_relaxed);
}

void
Audio::play(Sound sound) {
  impl_->play(sound);
}

void
Audio::setMusicEnabled(bool enabled) {
  impl_->musicOn.store(enabled, memory_order_relaxed);
}

} // namespace thrull

// EOF
