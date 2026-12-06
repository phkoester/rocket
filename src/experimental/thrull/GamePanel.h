// GamePanel.h
//
// A panel that runs the platformer: it drives the game with a timer, feeds it keyboard and gamepad input and
// paints it.

#pragma once

#include "Audio.h"
#include "Gamepad.h"
#include "Game.h"

#include <wx/panel.h>
#include <wx/timer.h>

#include <chrono>

namespace thrull {

// `GamePanel` ----------------------------------------------------------------------------------------------

struct GamePanel : wxPanel {
  /// @param parent the parent window
  /// @param audio plays the sounds of the game. It must outlive the panel's game loop.
  GamePanel(wxWindow* parent, Audio& audio);

  /// Restarts the level.
  void restart();

  /// Starts or resumes the game and takes the keyboard focus.
  void start();

  /// Stops the game, for example when the panel is hidden.
  void stop();

private:

  /// The game's keys held on the keyboard.
  struct Keys {
    bool attack = false;
    bool down = false;
    bool jump = false;
    bool left = false;
    bool right = false;
    bool up = false;
  };

  void onKeyDown(wxKeyEvent& event);

  void onKeyUp(wxKeyEvent& event);

  void onKillFocus(wxFocusEvent& event);

  void onLeftDown(wxMouseEvent& event);

  void onPaint(wxPaintEvent& event);

  void onSetFocus(wxFocusEvent& event);

  void onTimer(wxTimerEvent& event);

  /// Updates the held keys. Returns whether the key is one of the game's.
  bool setKey(wxKeyEvent& event, bool down);

  /// Combines the keyboard and the gamepad into the input of the game.
  void updateInput();

  rocket::f64 accumulator_ = 0;
  Audio& audio_;
  Game game_;
  Gamepad gamepad_;
  GamepadState gamepadState_;
  Input input_;
  Keys keys_;
  std::chrono::steady_clock::time_point lastTick_;
  bool paused_ = false;
  wxTimer timer_;
};

} // namespace thrull

// EOF
