// Music.h
//
// Composes and synthesizes the background music, independent of wxWidgets.

#pragma once

#include <rocket/rocket.h>

#include <stop_token>
#include <vector>

namespace thrull {

// Constants ------------------------------------------------------------------------------------------------

/// The sample rate of the music and the sound effects, in hertz.
inline constexpr rocket::i32 SAMPLE_RATE = 22050;

// Functions ------------------------------------------------------------------------------------------------

/// Renders a calm piano nocturne as mono samples at `SAMPLE_RATE`, with a peak of 1, made to be played in a
/// loop without a seam.
///
/// This takes a while, so call it from a worker thread.
///
/// @param stop a token to cancel the rendering
/// @return the samples, or nothing if cancelled
std::vector<rocket::f32> renderNocturne(std::stop_token stop);

} // namespace thrull

// EOF
