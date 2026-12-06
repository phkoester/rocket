// Gamepad.h
//
// Reads an attached game controller, such as an Xbox controller, through `wxJoystick`.

#pragma once

#include <rocket/rocket.h>

#include <chrono>
#include <memory>

class wxJoystick;

namespace guy::platformer {

// `GamepadState` -------------------------------------------------------------------------------------------

struct GamepadState {
  /// Whether button A, the lower face button, is held.
  bool a = false;
  bool connected = false;
  /// The left analog stick, from -1 (left) to 1 (right).
  rocket::f64 stickX = 0;
  /// The left analog stick, from -1 (up) to 1 (down).
  rocket::f64 stickY = 0;
  /// Whether button X, the left face button, is held.
  bool x = false;
};

// `Gamepad` ------------------------------------------------------------------------------------------------

/// The first attached game controller. Controllers may be attached and detached at any time.
struct Gamepad {
  Gamepad();

  ~Gamepad();

  Gamepad(const Gamepad&) = delete;

  Gamepad& operator=(const Gamepad&) = delete;

  /// Returns the current state of the controller. Looks for a newly attached or a detached controller every
  /// now and then.
  GamepadState poll();

private:

  void scan();

  std::unique_ptr<wxJoystick> joystick_;
  std::chrono::steady_clock::time_point nextScan_;
};

} // namespace guy::platformer

// EOF
