// Gamepad.cc

#include "Gamepad.h"

#include <wx/joystick.h>

#include <algorithm>

using namespace rocket;
using namespace std;

namespace guy::platformer {

namespace {

// Constants ------------------------------------------------------------------------------------------------

// The button numbers of an Xbox controller, with the Linux `xpad` driver as well as with Windows
constexpr unsigned BUTTON_A = 0;
constexpr unsigned BUTTON_X = 2;

/// How often to look for an attached or detached controller.
constexpr chrono::seconds SCAN_INTERVAL(2);

// Local functions ------------------------------------------------------------------------------------------

/// Maps an axis position to [-1, 1].
f64
normalize(int pos, int min, int max) {
  if (max <= min) {
    return 0;
  }
  return clamp(static_cast<f64>(pos - min) * 2 / (max - min) - 1, -1.0, 1.0);
}

} // namespace

// `Gamepad` ------------------------------------------------------------------------------------------------

Gamepad::Gamepad() = default;

Gamepad::~Gamepad() = default;

GamepadState
Gamepad::poll() {
  const auto now = chrono::steady_clock::now();
  if (now >= nextScan_) {
    nextScan_ = now + SCAN_INTERVAL;
    scan();
  }

  GamepadState ret;
  if (joystick_ == nullptr) {
    return ret;
  }
  const wxPoint pos = joystick_->GetPosition();
  ret.a = joystick_->GetButtonState(BUTTON_A);
  ret.connected = true;
  ret.stickX = normalize(pos.x, joystick_->GetXMin(), joystick_->GetXMax());
  ret.stickY = normalize(pos.y, joystick_->GetYMin(), joystick_->GetYMax());
  ret.x = joystick_->GetButtonState(BUTTON_X);
  return ret;
}

// Private ..................................................................................................

void
Gamepad::scan() {
  if (wxJoystick::GetNumberJoysticks() == 0) {
    // Also stops the reader thread of a detached device, which would otherwise keep failing to read
    joystick_.reset();
    return;
  }
  if (joystick_ == nullptr) {
    joystick_ = make_unique<wxJoystick>(wxJOYSTICK1);
    if (not joystick_->IsOk()) {
      joystick_.reset();
    }
  }
}

} // namespace guy::platformer

// EOF
