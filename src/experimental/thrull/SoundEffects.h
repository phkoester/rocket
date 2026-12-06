// SoundEffects.h
//
// Synthesizes the sound effects, independent of wxWidgets.

#pragma once

#include "Game.h"

#include <vector>

namespace thrull {

// Functions ------------------------------------------------------------------------------------------------

/// Renders a sound effect as mono samples at `SAMPLE_RATE`, with a peak of 1.
std::vector<rocket::f32> renderSound(Sound sound);

} // namespace thrull

// EOF
