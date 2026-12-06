// Renderer.h
//
// Draws the platformer with the 2D drawing primitives of wxWidgets.

#pragma once

#include "Game.h"

#include <wx/graphics.h>

namespace guy::platformer {

// Functions ------------------------------------------------------------------------------------------------

/// Draws the game into a view of `game.viewSize`.
///
/// @param gc the graphics context to draw into
/// @param game the game to draw
/// @param paused whether to draw the pause overlay
/// @param gamepad whether a gamepad is attached, to show its controls instead of the keyboard's
void render(wxGraphicsContext& gc, const Game& game, bool paused, bool gamepad);

} // namespace guy::platformer

// EOF
