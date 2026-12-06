// GamePanel.cc

#include "GamePanel.h"

#include "Renderer.h"

#include <wx/dcbuffer.h>
#include <wx/graphics.h>

#include <algorithm>
#include <memory>

using namespace rocket;
using namespace std;

namespace thrull {

namespace {

// Constants ------------------------------------------------------------------------------------------------

/// How far the left stick must be pushed sideways to run, from 0 to 1.
constexpr f64 STICK_THRESHOLD_X = 0.4;

/// How far the left stick must be pushed up or down to climb, from 0 to 1. Higher than sideways, so running
/// diagonally does not grab ladders.
constexpr f64 STICK_THRESHOLD_Y = 0.55;

/// The fixed time step of the simulation, in seconds.
constexpr f64 STEP = 1.0 / 120;

/// The interval of the timer that drives the game, in milliseconds.
constexpr int TIMER_INTERVAL = 15;

} // namespace

// `GamePanel` ----------------------------------------------------------------------------------------------

GamePanel::GamePanel(wxWindow* parent, Audio& audio) :
  wxPanel(
    parent,
    wxID_ANY,
    wxDefaultPosition,
    wxDefaultSize,
    wxWANTS_CHARS | wxFULL_REPAINT_ON_RESIZE | wxBORDER_NONE),
  audio_(audio),
  game_(makeLevel1()),
  timer_(this) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);

  Bind(wxEVT_KEY_DOWN, &GamePanel::onKeyDown, this);
  Bind(wxEVT_KEY_UP, &GamePanel::onKeyUp, this);
  Bind(wxEVT_KILL_FOCUS, &GamePanel::onKillFocus, this);
  Bind(wxEVT_LEFT_DOWN, &GamePanel::onLeftDown, this);
  Bind(wxEVT_PAINT, &GamePanel::onPaint, this);
  Bind(wxEVT_SET_FOCUS, &GamePanel::onSetFocus, this);
  Bind(wxEVT_TIMER, &GamePanel::onTimer, this, timer_.GetId());
}

void
GamePanel::restart() {
  game_.reset();
  Refresh(false);
}

void
GamePanel::start() {
  paused_ = false;
  accumulator_ = 0;
  lastTick_ = chrono::steady_clock::now();
  if (not timer_.IsRunning()) {
    timer_.Start(TIMER_INTERVAL);
  }
  SetFocus();
}

void
GamePanel::stop() {
  timer_.Stop();
  input_ = {};
  keys_ = {};
}

// Private ..................................................................................................

void
GamePanel::onKeyDown(wxKeyEvent& ev) {
  if (ev.GetKeyCode() == WXK_ESCAPE) {
    paused_ = not paused_;
    Refresh(false);
    return;
  }
  if (not setKey(ev, true)) {
    ev.Skip();
  }
}

void
GamePanel::onKeyUp(wxKeyEvent& ev) {
  if (not setKey(ev, false)) {
    ev.Skip();
  }
}

void
GamePanel::onKillFocus(wxFocusEvent& ev) {
  // Key-up events go elsewhere now: forget the held keys rather than have them stick
  input_ = {};
  keys_ = {};
  paused_ = true;
  Refresh(false);
  ev.Skip();
}

void
GamePanel::onLeftDown(wxMouseEvent& ev) {
  SetFocus();
  paused_ = false;
  ev.Skip();
}

void
GamePanel::onPaint([[maybe_unused]] wxPaintEvent& ev) {
  wxAutoBufferedPaintDC dc(this);
  const unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::CreateFromUnknownDC(dc));
  if (gc == nullptr) {
    return;
  }
  const wxSize size = GetClientSize();
  game_.setViewSize(size.x, size.y);
  render(*gc, game_, paused_, gamepadState_.connected);
}

void
GamePanel::onSetFocus(wxFocusEvent& ev) {
  paused_ = false;
  lastTick_ = chrono::steady_clock::now();
  Refresh(false);
  ev.Skip();
}

void
GamePanel::onTimer([[maybe_unused]] wxTimerEvent& ev) {
  const auto now = chrono::steady_clock::now();
  const f64 elapsed = chrono::duration<f64>(now - lastTick_).count();
  lastTick_ = now;

  updateInput();
  const wxSize size = GetClientSize();
  game_.setViewSize(size.x, size.y);
  if (paused_) {
    // Presses while paused do not count
    input_.attackPressed = false;
    input_.confirmPressed = false;
    input_.jumpPressed = false;
  } else {
    // A fixed step keeps the physics independent of the timer's jitter
    accumulator_ = min(accumulator_ + elapsed, 0.25);
    while (accumulator_ >= STEP) {
      game_.update(STEP, input_);
      accumulator_ -= STEP;
    }
    for (const Sound sound : game_.sounds) {
      audio_.play(sound);
    }
    game_.sounds.clear();
  }
  Refresh(false);
}

bool
GamePanel::setKey(wxKeyEvent& ev, bool down) {
  const int code = ev.GetKeyCode();
  // On macOS, `WXK_CONTROL` is the Command key and `WXK_RAW_CONTROL` the Control key. Elsewhere, they are
  // equal
  if (code == WXK_CONTROL || code == WXK_RAW_CONTROL) {
    // Ignores the repeated key-down events of a held key
    if (down && not keys_.attack) {
      input_.attackPressed = true;
    }
    keys_.attack = down;
    return true;
  }

  switch (code) {
  case WXK_LEFT:
  case WXK_NUMPAD_LEFT: keys_.left = down; return true;
  case WXK_RIGHT:
  case WXK_NUMPAD_RIGHT: keys_.right = down; return true;
  case WXK_UP:
  case WXK_NUMPAD_UP: keys_.up = down; return true;
  case WXK_DOWN:
  case WXK_NUMPAD_DOWN: keys_.down = down; return true;
  case WXK_SPACE:
    if (down && not keys_.jump) {
      input_.jumpPressed = true;
    }
    keys_.jump = down;
    return true;
  case WXK_RETURN:
  case WXK_NUMPAD_ENTER:
    if (down) {
      input_.confirmPressed = true;
    }
    return true;
  default: return false;
  }
}

void
GamePanel::updateInput() {
  const GamepadState pad = gamepad_.poll();
  // A also confirms, so that the game can be replayed without the keyboard
  if (pad.a && not gamepadState_.a) {
    input_.confirmPressed = true;
    input_.jumpPressed = true;
  }
  if (pad.x && not gamepadState_.x) {
    input_.attackPressed = true;
  }
  if (pad.connected != gamepadState_.connected) {
    Refresh(false);
  }
  gamepadState_ = pad;

  input_.down = keys_.down || pad.stickY > STICK_THRESHOLD_Y;
  input_.jumpHeld = keys_.jump || pad.a;
  input_.left = keys_.left || pad.stickX < -STICK_THRESHOLD_X;
  input_.right = keys_.right || pad.stickX > STICK_THRESHOLD_X;
  input_.up = keys_.up || pad.stickY < -STICK_THRESHOLD_Y;
}

} // namespace thrull

// EOF
