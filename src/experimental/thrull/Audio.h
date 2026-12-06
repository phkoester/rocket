// Audio.h
//
// Mixes the background music and the sound effects and plays them through miniaudio.

#pragma once

#include "Game.h"

#include <memory>

namespace thrull {

// `Audio` --------------------------------------------------------------------------------------------------

/// The audio output. Without an audio device, it stays silent.
///
/// The music is rendered in the background and starts once it is ready. Call all functions from the main
/// thread.
struct Audio {
  Audio();

  ~Audio();

  Audio(const Audio&) = delete;

  Audio& operator=(const Audio&) = delete;

  bool musicEnabled() const;

  /// Plays a sound effect over the music.
  void play(Sound sound);

  /// Fades the music in or out. It continues where it left off.
  void setMusicEnabled(bool enabled);

private:

  struct Impl;

  std::unique_ptr<Impl> impl_;
};

} // namespace thrull

// EOF
