// Music.cc

#include "Music.h"

#include <rocket/assert.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <numbers>
#include <random>
#include <string_view>

using namespace rocket;
using namespace std;

namespace thrull {

namespace {

// Constants ------------------------------------------------------------------------------------------------

constexpr f64 BEATS_PER_BAR = 3;
constexpr f64 BPM = 63;

/// One chord per bar. Qualities: major, `m` minor, `7` dominant seventh, `m7`, `maj7`, `m7b5`
/// half-diminished, with an optional bass note after `/`.
constexpr array<string_view, 32> CHORDS = {
  // A: a calm theme in D-flat major
  "Db", "Bbm", "Gb", "Ab7", "Db", "Fm", "Ebm7", "Ab7",
  // A': the theme again, darkened by G-flat minor
  "Db", "Bbm", "Gb", "Gbm", "Db/Ab", "Ab7", "Db", "Db",
  // B: in B-flat minor
  "Bbm", "Ebm", "Ab7", "Dbmaj7", "Gbmaj7", "Cm7b5", "F7", "Bbm",
  // A'': the return
  "Db", "Bbm", "Ebm7", "Ab7", "Gb", "Gbm", "Ab7", "Db"
};

/// The right hand, one bar each, as `pitch:beats`.
constexpr array<string_view, 32> MELODY = {
  "F5:2 Eb5:0.5 F5:0.5",
  "Db6:1.5 C6:0.5 Bb5:1",
  "Bb5:1 Ab5:0.5 Gb5:0.5 F5:0.5 Gb5:0.5",
  "Ab5:2 Gb5:0.5 Eb5:0.5",
  "F5:1.5 Ab5:0.5 Db6:1",
  "C6:1 Ab5:1 F5:1",
  "Gb5:1 F5:0.5 Eb5:0.5 Db5:0.5 Eb5:0.5",
  "Eb5:1.5 Db5:0.5 C5:1",

  "F5:2 Eb5:0.5 F5:0.5",
  "Db6:1.5 Eb6:0.5 Db6:0.5 Bb5:0.5",
  "Bb5:1.5 Db6:0.5 Bb5:0.5 Gb5:0.5",
  "A5:2 Gb5:1",
  "F5:1 Ab5:1 Db6:1",
  "C6:1 Bb5:0.5 Ab5:0.5 Gb5:0.5 Eb5:0.5",
  "F5:0.25 Gb5:0.25 F5:0.25 Eb5:0.25 F5:2", // A turn
  "Db5:2 Ab4:1",

  "Db5:1 F5:1 Bb5:1",
  "Bb5:1.5 Gb5:0.5 Eb5:1",
  "Eb5:0.5 F5:0.5 Gb5:0.5 Ab5:0.5 C6:1",
  "C6:2 Ab5:1",
  "F5:1.5 Gb5:0.5 Bb5:1",
  "Gb5:1.5 Eb5:0.5 C5:1",
  "A4:1 C5:0.5 Eb5:0.5 Db5:0.5 C5:0.5",
  "Db5:2 Eb5:1",

  "F5:2 Eb5:0.5 F5:0.5",
  "Db6:1.5 C6:0.5 Bb5:1",
  "Gb5:1.5 Bb5:0.5 Db6:1",
  "C6:1.5 Bb5:0.25 Ab5:0.25 Gb5:0.5 Eb5:0.5",
  "Bb5:2 Ab5:0.5 Gb5:0.5",
  "A5:1.5 Gb5:0.5 Eb5:1",
  "Eb5:1.5 F5:0.5 Eb5:0.5 C5:0.5",
  "Db5:3"
};

// `Note` ---------------------------------------------------------------------------------------------------

struct Note {
  /// In seconds.
  f64 duration;
  /// As a MIDI note number.
  i32 pitch;
  /// In seconds.
  f64 start;
  /// From 0 to 1.
  f64 velocity;
};

// `Chord` --------------------------------------------------------------------------------------------------

struct Chord {
  i32 bass;
  /// Above the root, ascending.
  vector<i32> intervals;
  i32 root;
};

// Local functions ------------------------------------------------------------------------------------------

/// Parses a note name such as `Bb` from the front of `str` and returns its pitch class.
i32
parsePitchClass(string_view& str) {
  ROCKET_ASSERT(not str.empty(), "missing note name");
  static constexpr array<i32, 7> CLASSES = { 9, 11, 0, 2, 4, 5, 7 }; // A to G
  ROCKET_ASSERT(str[0] >= 'A' && str[0] <= 'G', "invalid note name `{}`", str);
  i32 ret = CLASSES[static_cast<size_t>(str[0] - 'A')];
  str.remove_prefix(1);
  if (not str.empty() && (str[0] == 'b' || str[0] == '#')) {
    ret += str[0] == 'b' ? -1 : 1;
    str.remove_prefix(1);
  }
  return (ret + 12) % 12;
}

/// Parses a pitch such as `Bb4` and returns its MIDI note number.
i32
parsePitch(string_view str) {
  const i32 pitchClass = parsePitchClass(str);
  i32 octave = 0;
  const auto [ptr, ec] = from_chars(str.data(), str.data() + str.size(), octave);
  ROCKET_ASSERT(ec == errc() && ptr == str.data() + str.size(), "invalid octave `{}`", str);
  return 12 * (octave + 1) + pitchClass;
}

Chord
parseChord(string_view str) {
  Chord ret;
  ret.root = parsePitchClass(str);
  ret.bass = ret.root;
  string_view quality = str;
  if (const auto slash = str.find('/'); slash != string_view::npos) {
    quality = str.substr(0, slash);
    string_view bass = str.substr(slash + 1);
    ret.bass = parsePitchClass(bass);
  }
  if (quality.empty()) {
    ret.intervals = { 0, 4, 7 };
  } else if (quality == "m") {
    ret.intervals = { 0, 3, 7 };
  } else if (quality == "7") {
    ret.intervals = { 0, 4, 7, 10 };
  } else if (quality == "m7") {
    ret.intervals = { 0, 3, 7, 10 };
  } else if (quality == "maj7") {
    ret.intervals = { 0, 4, 7, 11 };
  } else if (quality == "m7b5") {
    ret.intervals = { 0, 3, 6, 10 };
  } else {
    ROCKET_ASSERT(false, "invalid chord quality `{}`", quality);
  }
  return ret;
}

/// Writes the score as notes. Returns the length of the piece in seconds.
f64
compose(vector<Note>& notes) {
  mt19937 rng(1849);
  uniform_real_distribution<f64> jitter(-1, 1);
  f64 t = 0;

  for (size_t bar = 0; bar < CHORDS.size(); ++bar) {
    const Chord chord = parseChord(CHORDS[bar]);
    // A little rubato: phrases broaden towards their ends
    const bool phraseEnd = bar % 8 == 7;
    const f64 beat = 60 / BPM * (phraseEnd ? 1.15 : 1.0);
    const f64 barLen = beat * BEATS_PER_BAR;

    // Left hand: a wide arpeggio, held by the pedal until the end of the bar
    const i32 root = 36 + chord.root;
    i32 bass = 36 + chord.bass;
    if (bass > root + 4) {
      bass -= 12;
    }
    const i32 top = chord.intervals.size() > 3 ? chord.intervals[3] : chord.intervals[2];
    const array<i32, 6> arpeggio = {
      bass, root + chord.intervals[2], root + 12 + chord.intervals[1], root + 12 + top,
      root + 12 + chord.intervals[1], root + chord.intervals[2]
    };
    for (size_t i = 0; i < arpeggio.size(); ++i) {
      const f64 offset = static_cast<f64>(i) * beat / 2;
      const f64 velocity = i == 0 ? 0.5 : (i == 3 ? 0.33 : 0.27);
      notes.push_back({
        .duration=barLen - offset + 0.05,
        .pitch=arpeggio[i],
        .start=t + offset + jitter(rng) * 0.006,
        .velocity=velocity * (1 + jitter(rng) * 0.08)
      });
    }

    // Right hand: the melody, a touch behind the bass, with a soft second voice under long notes
    f64 pos = 0;
    string_view rest = MELODY[bar];
    while (not rest.empty()) {
      const size_t end = min(rest.find(' '), rest.size());
      const string_view token = rest.substr(0, end);
      rest.remove_prefix(min(end + 1, rest.size()));
      const size_t colon = token.find(':');
      ROCKET_ASSERT(colon != string_view::npos, "invalid melody note `{}`", token);
      const i32 pitch = parsePitch(token.substr(0, colon));
      // `from_chars`, unlike `stod`, ignores the locale, which may use a decimal comma
      const string_view beatsStr = token.substr(colon + 1);
      f64 beats = 0;
      const auto [beatsEnd, beatsEc] = from_chars(beatsStr.data(), beatsStr.data() + beatsStr.size(), beats);
      ROCKET_ASSERT(
        beatsEc == errc() && beatsEnd == beatsStr.data() + beatsStr.size(), "invalid beats `{}`", beatsStr);

      const f64 start = t + pos * beat + 0.015 + jitter(rng) * 0.008;
      const f64 velocity = clamp(0.6 + (pitch - 77) * 0.01 + jitter(rng) * 0.04, 0.3, 0.85);
      notes.push_back({ .duration=beats * beat * 1.1, .pitch=pitch, .start=start, .velocity=velocity });
      if (beats >= 1.5) {
        for (i32 below = pitch - 3; below >= pitch - 9; --below) {
          const i32 interval = ((below - chord.root) % 12 + 12) % 12;
          if (ranges::find(chord.intervals, interval) != chord.intervals.end()) {
            notes.push_back({
              .duration=beats * beat, .pitch=below, .start=start + 0.02, .velocity=velocity * 0.45 });
            break;
          }
        }
      }
      pos += beats;
    }
    ROCKET_ASSERT(abs(pos - BEATS_PER_BAR) < 1e-9, "bar {} of the melody has {} beats", bar + 1, pos);
    t += barLen;
  }
  return t;
}

/// Adds a piano-like tone to `buf`, which wraps around so that the piece loops without a seam.
void
renderNote(vector<f32>& buf, const Note& note) {
  const f64 freq = 440 * pow(2.0, (note.pitch - 69) / 12.0);
  // Lower strings ring longer
  const f64 tau = clamp(2.5 * sqrt(261.6 / freq), 0.5, 5.0);
  const f64 release = note.pitch < 48 ? 0.4 : 0.25;
  const f64 inharmonicity = 0.0001 * pow(2.0, (note.pitch - 60) / 12.0);
  const auto start = static_cast<size_t>(llround(note.start * SAMPLE_RATE));
  const auto releaseAt = static_cast<size_t>(note.duration * SAMPLE_RATE);
  const auto length = static_cast<size_t>((note.duration + 6 * release) * SAMPLE_RATE);
  const auto attack = static_cast<size_t>(0.004 * SAMPLE_RATE);
  const f64 loudness = pow(note.velocity, 1.5);
  const size_t n = buf.size();

  for (i32 k = 1; k <= 10 && k * freq < 7000; ++k) {
    const f64 fk = k * freq * sqrt(1 + inharmonicity * k * k);
    // Softer notes are darker
    const f64 amp = loudness * pow(k, -1.1) * exp(-(k - 1) * (0.6 - 0.35 * note.velocity)) * 0.25;
    const f64 tauK = tau / (1 + 0.35 * (k - 1));
    const f64 slowDecay = exp(-1 / (tauK * SAMPLE_RATE));
    const f64 fastDecay = exp(-1 / (tauK * 0.12 * SAMPLE_RATE));
    const f64 releaseDecay = exp(-1 / (release * SAMPLE_RATE));
    const f64 w = 2 * numbers::pi * fk / SAMPLE_RATE;
    const f64 cw = cos(w);
    const f64 sw = sin(w);

    // A rotating phasor is much cheaper than `sin` per sample
    f64 x = 1;
    f64 y = 0;
    f64 slow = 0.4;
    f64 fast = 0.6;
    f64 damper = 1;
    for (size_t i = 0; i < length; ++i) {
      const f64 env = (slow + fast) * damper * (i < attack ? static_cast<f64>(i) / attack : 1.0);
      buf[(start + i) % n] += static_cast<f32>(amp * env * y);
      const f64 nx = x * cw - y * sw;
      y = x * sw + y * cw;
      x = nx;
      slow *= slowDecay;
      fast *= fastDecay;
      if (i >= releaseAt) {
        damper *= releaseDecay;
      }
      if ((i & 1023) == 1023) {
        const f64 norm = 1 / hypot(x, y);
        x *= norm;
        y *= norm;
        if ((slow + fast) * damper < 1e-4) {
          break;
        }
      }
    }
  }
}

/// A small Schroeder reverb. Runs twice over the looping buffer, so that the tail of the end flows into the
/// start.
vector<f32>
reverberate(const vector<f32>& dry) {
  struct Comb {
    vector<f32> line;
    size_t pos = 0;
    f32 store = 0;
  };
  struct Allpass {
    vector<f32> line;
    size_t pos = 0;
  };
  array<Comb, 4> combs;
  const array<size_t, 4> combLengths = { 557, 593, 641, 677 };
  for (size_t i = 0; i < combs.size(); ++i) {
    combs[i].line.assign(combLengths[i], 0);
  }
  array<Allpass, 2> allpasses;
  allpasses[0].line.assign(225, 0);
  allpasses[1].line.assign(170, 0);

  const size_t n = dry.size();
  vector<f32> ret(n);
  for (i32 pass = 0; pass < 2; ++pass) {
    for (size_t i = 0; i < n; ++i) {
      const f32 in = dry[i] * 0.3f;
      f32 wet = 0;
      for (Comb& comb : combs) {
        const f32 out = comb.line[comb.pos];
        comb.store = out * 0.75f + comb.store * 0.25f; // Damping
        comb.line[comb.pos] = in + comb.store * 0.82f;
        comb.pos = (comb.pos + 1) % comb.line.size();
        wet += out;
      }
      for (Allpass& allpass : allpasses) {
        const f32 buffered = allpass.line[allpass.pos];
        allpass.line[allpass.pos] = wet + buffered * 0.5f;
        allpass.pos = (allpass.pos + 1) % allpass.line.size();
        wet = buffered - wet;
      }
      ret[i] = dry[i] * 0.8f + wet * 0.35f;
    }
  }
  return ret;
}

} // namespace

// Functions ------------------------------------------------------------------------------------------------

vector<f32>
renderNocturne(stop_token stop) {
  vector<Note> notes;
  const f64 length = compose(notes);

  vector<f32> dry(static_cast<size_t>(length * SAMPLE_RATE), 0);
  for (const Note& note : notes) {
    if (stop.stop_requested()) {
      return {};
    }
    renderNote(dry, note);
  }
  if (stop.stop_requested()) {
    return {};
  }

  vector<f32> wet = reverberate(dry);
  // A gentle low-pass for warmth, also around the loop
  f32 state = 0;
  for (i32 pass = 0; pass < 2; ++pass) {
    for (f32& s : wet) {
      state += 0.7f * (s - state);
      if (pass == 1) {
        s = state;
      }
    }
  }
  f32 peak = 1e-6f;
  for (const f32 s : wet) {
    peak = max(peak, abs(s));
  }
  for (f32& s : wet) {
    s /= peak;
  }
  return wet;
}

} // namespace thrull

// EOF
