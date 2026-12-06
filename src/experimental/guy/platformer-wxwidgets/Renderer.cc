// Renderer.cc

#include "Renderer.h"

#include <fmt/format.h>

#include <wx/brush.h>
#include <wx/font.h>
#include <wx/pen.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string_view>

using namespace rocket;
using namespace std;

namespace guy::platformer {

namespace {

// Constants ------------------------------------------------------------------------------------------------

constexpr f64 PI = numbers::pi;
constexpr f64 T = TILE_SIZE;

// `Scene` --------------------------------------------------------------------------------------------------

/// What all drawing functions need.
struct Scene {
  wxGraphicsContext& gc;
  const Game& game;
  /// The world position of the top-left corner of the view.
  f64 left;
  f64 top;
  f64 w;
  f64 h;
  /// Whether a gamepad is attached.
  bool gamepad;
};

// Local functions ------------------------------------------------------------------------------------------

wxColour
rgba(u32 rgb, f64 alpha = 1) {
  const auto a = static_cast<unsigned char>(clamp(alpha, 0.0, 1.0) * 255);
  return { static_cast<unsigned char>((rgb >> 16) & 0xff), static_cast<unsigned char>((rgb >> 8) & 0xff),
           static_cast<unsigned char>(rgb & 0xff), a };
}

/// Returns a pseudo-random number in [0, 1) that depends on the arguments only.
f64
hash01(i32 x, i32 y, i32 seed = 0) {
  auto h = static_cast<u32>(x) * 0x8da6b343u ^ static_cast<u32>(y) * 0xd8163841u
         ^ static_cast<u32>(seed) * 0xcb1ab31fu;
  h ^= h >> 13;
  h *= 0x5bd1e995u;
  h ^= h >> 15;
  return (h & 0xffffff) / static_cast<f64>(0x1000000);
}

/// Smooth one-dimensional value noise in [0, 1).
f64
noise1(f64 x, i32 seed) {
  const f64 fl = floor(x);
  const f64 t = x - fl;
  const f64 s = t * t * (3 - 2 * t);
  const auto i = static_cast<i32>(fl);
  return hash01(i, 0, seed) * (1 - s) + hash01(i + 1, 0, seed) * s;
}

void
noPen(wxGraphicsContext& gc) {
  gc.SetPen(*wxTRANSPARENT_PEN);
}

void
setPen(wxGraphicsContext& gc, const wxColour& colour, f64 width) {
  gc.SetPen(gc.CreatePen(wxGraphicsPenInfo(colour, width).Cap(wxCAP_ROUND)));
}

void
fillCircle(wxGraphicsContext& gc, f64 x, f64 y, f64 r, const wxColour& colour) {
  noPen(gc);
  gc.SetBrush(wxBrush(colour));
  gc.DrawEllipse(x - r, y - r, 2 * r, 2 * r);
}

/// Draws a soft round light that fades out towards its rim.
void
glow(wxGraphicsContext& gc, f64 x, f64 y, f64 r, u32 rgb, f64 alpha) {
  noPen(gc);
  gc.SetBrush(gc.CreateRadialGradientBrush(x, y, x, y, r, rgba(rgb, alpha), rgba(rgb, 0)));
  gc.DrawEllipse(x - r, y - r, 2 * r, 2 * r);
}

void
drawText(
  wxGraphicsContext& gc, string_view text, const wxFont& font, const wxColour& colour, f64 cx, f64 y) {
  const wxString str = wxString::FromUTF8(text.data(), text.size());
  gc.SetFont(font, colour);
  wxDouble width = 0;
  wxDouble height = 0;
  gc.GetTextExtent(str, &width, &height);
  gc.DrawText(str, cx - width / 2, y);
}

wxFont
titleFont(i32 size) {
  return wxFont(wxFontInfo(size).Family(wxFONTFAMILY_ROMAN).Bold());
}

wxFont
uiFont(i32 size) {
  return wxFont(wxFontInfo(size).Family(wxFONTFAMILY_SWISS));
}

// Background ...............................................................................................

/// Draws a parallax layer of tall trunks that span the whole view.
void
drawTrunks(const Scene& s, f64 factor, f64 spacing, f64 width, u32 rgb, i32 seed) {
  wxGraphicsContext& gc = s.gc;
  const f64 offset = s.left * factor;
  const f64 offsetY = s.top * factor;
  const auto first = static_cast<i32>(floor((offset - width * 2) / spacing));
  const auto last = static_cast<i32>(ceil((offset + s.w + width * 2) / spacing));
  noPen(gc);
  gc.SetBrush(wxBrush(rgba(rgb)));
  for (i32 i = first; i <= last; ++i) {
    const f64 x = i * spacing + hash01(i, 1, seed) * spacing * 0.6 - offset;
    const f64 trunkW = width * (0.5 + hash01(i, 2, seed));
    wxGraphicsPath path = gc.CreatePath();
    // Wobbly edges, sampled every 40 layer pixels
    const f64 step = 40;
    const f64 y0 = -fmod(offsetY, step) - step;
    path.MoveToPoint(x + (noise1((y0 + offsetY) / 90, seed + i) - 0.5) * 18, y0);
    for (f64 y = y0; y <= s.h + step; y += step) {
      path.AddLineToPoint(x + (noise1((y + offsetY) / 90, seed + i) - 0.5) * 18, y);
    }
    for (f64 y = s.h + step; y >= y0; y -= step) {
      path.AddLineToPoint(x + trunkW + (noise1((y + offsetY) / 90, seed + i + 7) - 0.5) * 18, y);
    }
    path.CloseSubpath();
    gc.FillPath(path);
  }
}

void
drawBackground(const Scene& s) {
  wxGraphicsContext& gc = s.gc;
  const Game& game = s.game;
  noPen(gc);

  // Deep blue cavern air, a little lighter higher up in the level
  const f64 depth = s.top / max(1.0, game.level.heightPx() - s.h);
  const wxColour top = rgba(depth < 0.5 ? 0x12385a : 0x0d2a45);
  gc.SetBrush(gc.CreateLinearGradientBrush(0, 0, 0, s.h, top, rgba(0x050a14)));
  gc.DrawRectangle(0, 0, s.w, s.h);

  // Slanted shafts of light
  const f64 spacing = 360;
  const f64 offset = s.left * 0.1;
  const auto first = static_cast<i32>(floor((offset - 300) / spacing));
  const auto last = static_cast<i32>(ceil((offset + s.w + 300) / spacing));
  for (i32 i = first; i <= last; ++i) {
    const f64 x = i * spacing + hash01(i, 3) * 120 - offset;
    const f64 alpha = 0.10 + 0.06 * sin(game.time * 0.5 + i * 1.7);
    gc.SetBrush(gc.CreateLinearGradientBrush(0, 0, 0, s.h, rgba(0xa8ecff, alpha), rgba(0xa8ecff, 0)));
    wxGraphicsPath path = gc.CreatePath();
    path.MoveToPoint(x, -10);
    path.AddLineToPoint(x + 70, -10);
    path.AddLineToPoint(x - 120, s.h + 10);
    path.AddLineToPoint(x - 300, s.h + 10);
    path.CloseSubpath();
    gc.FillPath(path);
  }

  drawTrunks(s, 0.2, 150, 30, 0x0e243a, 11);
  drawTrunks(s, 0.45, 280, 55, 0x0a1a2b, 23);
}

// Tiles ....................................................................................................

void
drawSolid(const Scene& s, i32 col, i32 row) {
  wxGraphicsContext& gc = s.gc;
  const Level& level = s.game.level;
  const auto isRock = [&](i32 c, i32 r) { return level.at(c, r) == Tile::Solid; };
  const bool openUp = not isRock(col, row - 1);
  const bool openDown = not isRock(col, row + 1);
  const bool openLeft = not isRock(col - 1, row);
  const bool openRight = not isRock(col + 1, row);
  const bool edge = openUp || openDown || openLeft || openRight;
  const f64 x = col * T;
  const f64 y = row * T;

  noPen(gc);
  const f64 shade = hash01(col, row) * 0.12;
  const u32 base = edge ? 0x1b2536 : 0x0e1520;
  gc.SetBrush(wxBrush(rgba(base)));
  gc.DrawRectangle(x, y, T, T);
  if (shade > 0.06) {
    gc.SetBrush(wxBrush(rgba(0x000000, shade)));
    gc.DrawRectangle(x, y, T, T);
  }
  if (not edge) {
    return;
  }

  // Pebbles
  gc.SetBrush(wxBrush(rgba(0x2a3850)));
  for (i32 i = 0; i < 2; ++i) {
    const f64 px = x + 4 + hash01(col, row, 10 + i) * (T - 8);
    const f64 py = y + 6 + hash01(col, row, 20 + i) * (T - 10);
    const f64 pr = 1.5 + hash01(col, row, 30 + i) * 2;
    gc.DrawEllipse(px - pr, py - pr * 0.7, 2 * pr, 1.4 * pr);
  }

  if (openLeft) {
    gc.SetBrush(wxBrush(rgba(0x2b3a52)));
    gc.DrawRectangle(x, y, 2, T);
  }
  if (openRight) {
    gc.SetBrush(wxBrush(rgba(0x121a27)));
    gc.DrawRectangle(x + T - 2, y, 2, T);
  }

  if (openDown) {
    // Dripping rock
    gc.SetBrush(wxBrush(rgba(base)));
    for (i32 i = 0; i < 2; ++i) {
      if (hash01(col, row, 40 + i) < 0.45) {
        continue;
      }
      const f64 sx = x + 6 + hash01(col, row, 50 + i) * (T - 12);
      const f64 len = 5 + hash01(col, row, 60 + i) * 10;
      wxGraphicsPath path = gc.CreatePath();
      path.MoveToPoint(sx - 4, y + T);
      path.AddLineToPoint(sx + 4, y + T);
      path.AddLineToPoint(sx, y + T + len);
      path.CloseSubpath();
      gc.FillPath(path);
    }
  }

  if (openUp) {
    // Glowing moss and grass
    gc.SetBrush(gc.CreateLinearGradientBrush(0, y, 0, y - 14, rgba(0x6ff0e0, 0.22), rgba(0x6ff0e0, 0)));
    gc.DrawRectangle(x, y - 14, T, 14);
    gc.SetBrush(wxBrush(rgba(0x2a7f78)));
    gc.DrawRectangle(x, y, T, 4);
    gc.SetBrush(wxBrush(rgba(0x8ff7e6)));
    gc.DrawRectangle(x, y, T, 1.5);

    setPen(gc, rgba(0x5fe0cc, 0.9), 1.4);
    for (i32 i = 0; i < 4; ++i) {
      const f64 bx = x + 3 + i * 8 + hash01(col, row, 70 + i) * 4;
      const f64 bh = 3 + hash01(col, row, 80 + i) * 7;
      const f64 sway = sin(s.game.time * 2 + col * 0.7 + i) * 1.5;
      gc.StrokeLine(bx, y + 1, bx + sway, y - bh);
    }
    if (hash01(col, row, 90) < 0.12) {
      const f64 fx = x + 8 + hash01(col, row, 91) * 16;
      const f64 pulse = 0.6 + 0.4 * sin(s.game.time * 1.5 + col);
      glow(gc, fx, y - 7, 10, 0x9ff6ff, 0.45 * pulse);
      fillCircle(gc, fx, y - 7, 2, rgba(0xe6ffff));
    }
  }
}

void
drawTiles(const Scene& s) {
  wxGraphicsContext& gc = s.gc;
  const Game& game = s.game;
  const Level& level = game.level;
  const auto col0 = static_cast<i32>(floor(s.left / T)) - 1;
  const auto col1 = static_cast<i32>(floor((s.left + s.w) / T)) + 1;
  const auto row0 = static_cast<i32>(floor(s.top / T)) - 1;
  const auto row1 = static_cast<i32>(floor((s.top + s.h) / T)) + 1;

  for (i32 row = row0; row <= row1; ++row) {
    for (i32 col = col0; col <= col1; ++col) {
      const f64 x = col * T;
      const f64 y = row * T;
      switch (level.at(col, row)) {
      case Tile::Empty: break;
      case Tile::Solid: drawSolid(s, col, row); break;
      case Tile::Platform:
        noPen(gc);
        gc.SetBrush(wxBrush(rgba(0x4f3d30)));
        gc.DrawRectangle(x, y, T, 8);
        gc.SetBrush(wxBrush(rgba(0x8d7356)));
        gc.DrawRectangle(x, y, T, 2);
        gc.SetBrush(wxBrush(rgba(0x3fb3a3, 0.8)));
        gc.DrawRectangle(x, y, T, 1);
        gc.SetBrush(wxBrush(rgba(0x2b2119)));
        gc.DrawRectangle(x + T - 1, y + 2, 1, 6);
        break;
      case Tile::Ladder:
        noPen(gc);
        gc.SetBrush(wxBrush(rgba(0x6b4a2e)));
        gc.DrawRectangle(x + 6, y, 3, T);
        gc.DrawRectangle(x + T - 9, y, 3, T);
        gc.SetBrush(wxBrush(rgba(0x9b7449)));
        for (i32 i = 0; i < 4; ++i) {
          gc.DrawRectangle(x + 6, y + 3 + i * 8, T - 12, 3);
        }
        break;
      case Tile::Spikes: {
        noPen(gc);
        gc.SetBrush(wxBrush(rgba(0x241a33)));
        gc.DrawRectangle(x, y + T - 5, T, 5);
        for (i32 i = 0; i < 4; ++i) {
          const f64 bx = x + i * 8;
          const f64 tip = y + T - 12 - hash01(col, row, i) * 7;
          wxGraphicsPath path = gc.CreatePath();
          path.MoveToPoint(bx, y + T);
          path.AddLineToPoint(bx + 4, tip);
          path.AddLineToPoint(bx + 8, y + T);
          path.CloseSubpath();
          gc.SetBrush(gc.CreateLinearGradientBrush(0, tip, 0, y + T, rgba(0xc8b2ef), rgba(0x30224a)));
          gc.FillPath(path);
        }
        break;
      }
      case Tile::Seal:
        if (game.sealed) {
          const f64 pulse = 0.5 + 0.5 * sin(game.time * 3 + row * 0.6);
          glow(gc, x + T / 2, y + T / 2, T, 0xb57cff, 0.25 + 0.15 * pulse);
          noPen(gc);
          gc.SetBrush(wxBrush(rgba(0x7a46c8, 0.45 + 0.2 * pulse)));
          gc.DrawRectangle(x + 6, y, T - 12, T);
          gc.SetBrush(wxBrush(rgba(0xe2ccff, 0.6 + 0.4 * pulse)));
          gc.DrawRectangle(x + T / 2 - 1, y, 2, T);
          wxGraphicsPath rune = gc.CreatePath();
          rune.MoveToPoint(x + T / 2, y + 8);
          rune.AddLineToPoint(x + T / 2 + 6, y + T / 2);
          rune.AddLineToPoint(x + T / 2, y + T - 8);
          rune.AddLineToPoint(x + T / 2 - 6, y + T / 2);
          rune.CloseSubpath();
          gc.FillPath(rune);
        }
        break;
      }
    }
  }
}

// Actors ...................................................................................................

void
drawDoor(const Scene& s) {
  wxGraphicsContext& gc = s.gc;
  const Game& game = s.game;
  const Box& d = game.door;
  if (d.w <= 0) {
    return;
  }
  const f64 cx = d.centerX();
  const f64 archY = d.y + d.w / 2;
  const f64 pulse = 0.5 + 0.5 * sin(game.time * 2);

  const auto arch = [&](f64 inset) {
    wxGraphicsPath path = gc.CreatePath();
    path.MoveToPoint(d.x + inset, d.bottom());
    path.AddLineToPoint(d.x + inset, archY);
    path.AddArc(cx, archY, d.w / 2 - inset, PI, 2 * PI, true);
    path.AddLineToPoint(d.right() - inset, d.bottom());
    path.CloseSubpath();
    return path;
  };

  if (game.hero.hasKey) {
    glow(gc, cx, d.centerY(), d.h, 0xffd479, 0.25 + 0.15 * pulse);
  }
  gc.SetBrush(wxBrush(rgba(0x2a3346)));
  setPen(gc, rgba(0x4a5874), 2);
  gc.DrawPath(arch(-6));

  noPen(gc);
  if (game.hero.hasKey) {
    gc.SetBrush(gc.CreateRadialGradientBrush(
      cx, d.bottom() - 20, cx, d.bottom() - 20, d.h, rgba(0xfff0c0, 0.9), rgba(0x7ff3ff, 0.3)));
  } else {
    gc.SetBrush(wxBrush(rgba(0x04070d)));
  }
  gc.FillPath(arch(4));

  // Runes along the arch
  for (i32 i = 0; i < 7; ++i) {
    const f64 a = PI + PI * (i + 0.5) / 7;
    const f64 rx = cx + cos(a) * (d.w / 2 + 1);
    const f64 ry = archY + sin(a) * (d.w / 2 + 1);
    const f64 alpha = game.hero.hasKey ? 0.9 : 0.25 + 0.2 * sin(game.time * 2 + i);
    fillCircle(gc, rx, ry, 1.8, rgba(0x7ff3ff, alpha));
  }

  if (not game.hero.hasKey) {
    // A padlock
    const f64 ly = d.bottom() - d.h * 0.45;
    setPen(gc, rgba(0xc9a24a), 2.5);
    gc.SetBrush(*wxTRANSPARENT_BRUSH);
    wxGraphicsPath shackle = gc.CreatePath();
    shackle.AddArc(cx, ly, 5, PI, 2 * PI, true);
    gc.StrokePath(shackle);
    noPen(gc);
    gc.SetBrush(wxBrush(rgba(0xc9a24a)));
    gc.DrawRoundedRectangle(cx - 8, ly, 16, 13, 2);
    fillCircle(gc, cx, ly + 6, 2, rgba(0x2a1d0a));
  }
}

void
drawKeyShape(wxGraphicsContext& gc, f64 cx, f64 cy, f64 scale) {
  gc.PushState();
  gc.Translate(cx, cy);
  gc.Scale(scale, scale);
  setPen(gc, rgba(0xffd479), 3);
  gc.SetBrush(*wxTRANSPARENT_BRUSH);
  gc.DrawEllipse(-11, -5, 10, 10);
  noPen(gc);
  gc.SetBrush(wxBrush(rgba(0xffd479)));
  gc.DrawRectangle(-1, -1.5, 13, 3);
  gc.DrawRectangle(7, 1, 2.5, 4);
  gc.DrawRectangle(10, 1, 2.5, 3);
  fillCircle(gc, -6, 0, 1.5, rgba(0x7ff3ff));
  gc.PopState();
}

void
drawPickups(const Scene& s) {
  wxGraphicsContext& gc = s.gc;
  const Game& game = s.game;
  for (const Pickup& orb : game.orbs) {
    if (orb.taken) {
      continue;
    }
    const f64 x = orb.box.centerX();
    const f64 y = orb.box.centerY() + sin(orb.phase * 3) * 3;
    glow(gc, x, y, 16, 0x7ff3ff, 0.45);
    fillCircle(gc, x, y, 4, rgba(0xe8ffff));
  }

  if (not game.key.taken) {
    const f64 x = game.key.box.centerX();
    const f64 y = game.key.box.centerY() + sin(game.key.phase * 2) * 4;
    glow(gc, x, y, 40, 0xffd479, 0.4 + 0.15 * sin(game.key.phase * 3));
    drawKeyShape(gc, x, y, 1.2);
  }
}

void
drawCrawler(wxGraphicsContext& gc, const Enemy& e) {
  const bool flash = e.flashTime > 0;
  gc.PushState();
  gc.Translate(e.box.centerX(), e.box.bottom());
  gc.Scale(e.facing, 1);

  setPen(gc, rgba(flash ? 0xffffff : 0x161220), 2);
  for (i32 i = -1; i <= 1; ++i) {
    const f64 lx = i * 8 + sin(e.animTime * 12 + i * 2) * 2;
    gc.StrokeLine(lx, -5, lx + 2, 0);
  }

  noPen(gc);
  wxGraphicsPath shell = gc.CreatePath();
  shell.MoveToPoint(-15, -4);
  shell.AddCurveToPoint(-15, -24, 13, -24, 13, -4);
  shell.CloseSubpath();
  if (flash) {
    gc.SetBrush(wxBrush(rgba(0xffffff)));
  } else {
    gc.SetBrush(gc.CreateLinearGradientBrush(0, -20, 0, -4, rgba(0x6a7ba0), rgba(0x262f45)));
  }
  gc.FillPath(shell);
  setPen(gc, rgba(0x8b9cc0, flash ? 0 : 0.6), 1.2);
  gc.StrokeLine(-6, -18, -9, -5);
  gc.StrokeLine(1, -19, 0, -5);

  // The pale face
  noPen(gc);
  gc.SetBrush(wxBrush(rgba(0xe8e2d0)));
  gc.DrawEllipse(5, -15, 11, 10);
  gc.SetBrush(wxBrush(rgba(0x111111)));
  gc.DrawEllipse(9, -13, 2.5, 4);
  gc.DrawEllipse(12.5, -13, 2.5, 4);
  gc.PopState();
}

void
drawFlyer(wxGraphicsContext& gc, const Enemy& e) {
  const bool flash = e.flashTime > 0;
  const f64 cx = e.box.centerX();
  const f64 cy = e.box.centerY();
  glow(gc, cx, cy, 30, 0xb57cff, 0.3);

  gc.PushState();
  gc.Translate(cx, cy);
  gc.Scale(e.facing, 1);
  const f64 flap = sin(e.animTime * 24);

  noPen(gc);
  gc.SetBrush(wxBrush(rgba(0xd8c8ff, 0.45)));
  for (const f64 offset : { 4.0, -2.0 }) {
    gc.PushState();
    gc.Translate(offset, -6);
    gc.Rotate(-PI / 2 - 0.5 + flap * 0.6);
    gc.DrawEllipse(0, -5, 18, 10);
    gc.PopState();
  }

  // Tail
  gc.SetBrush(wxBrush(rgba(flash ? 0xffffff : 0x2a1a3c)));
  wxGraphicsPath tail = gc.CreatePath();
  tail.MoveToPoint(-6, -4);
  tail.AddLineToPoint(-18, 2);
  tail.AddLineToPoint(-6, 4);
  tail.CloseSubpath();
  gc.FillPath(tail);

  if (flash) {
    gc.SetBrush(wxBrush(rgba(0xffffff)));
  } else {
    gc.SetBrush(gc.CreateLinearGradientBrush(0, -8, 0, 8, rgba(0x5a3a80), rgba(0x24163a)));
  }
  gc.DrawEllipse(-10, -8, 20, 16);

  glow(gc, 5, -2, 8, 0xffb347, 0.7);
  fillCircle(gc, 5, -2, 2.5, rgba(0xffe0a0));
  gc.PopState();
}

void
drawAxe(wxGraphicsContext& gc, f64 angle) {
  gc.PushState();
  gc.Translate(2, -14);
  gc.Rotate(angle);
  noPen(gc);
  gc.SetBrush(wxBrush(rgba(0x7a5232)));
  gc.DrawRoundedRectangle(-2, -1.5, 22, 3, 1.5);

  wxGraphicsPath blade = gc.CreatePath();
  blade.MoveToPoint(14, -2);
  blade.AddLineToPoint(20, -9);
  blade.AddQuadCurveToPoint(26, 0, 20, 9);
  blade.AddLineToPoint(14, 2);
  blade.CloseSubpath();
  gc.SetBrush(gc.CreateLinearGradientBrush(14, 0, 26, 0, rgba(0x8d99a8), rgba(0xe6eef7)));
  gc.FillPath(blade);
  setPen(gc, rgba(0xffffff, 0.7), 1);
  wxGraphicsPath edge = gc.CreatePath();
  edge.MoveToPoint(20, -9);
  edge.AddQuadCurveToPoint(26, 0, 20, 9);
  gc.StrokePath(edge);
  gc.PopState();
}

/// Returns the angle of the axe, measured from straight ahead, clockwise.
f64
axeAngle(const Hero& hero) {
  if (hero.attackTime <= 0) {
    return -2.2; // Resting on the shoulder
  }
  const f64 p = 1 - hero.attackTime / ATTACK_TIME;
  const f64 e = 1 - (1 - p) * (1 - p);
  switch (hero.slashDir) {
  case SlashDir::Up: return 0.4 + (-2.8 - 0.4) * e;
  case SlashDir::Down: return -1.0 + (2.2 + 1.0) * e;
  case SlashDir::Forward: break;
  }
  return -2.0 + (1.0 + 2.0) * e;
}

void
drawHero(const Scene& s) {
  wxGraphicsContext& gc = s.gc;
  const Game& game = s.game;
  const Hero& hero = game.hero;
  if (game.state == GameState::Dying) {
    return;
  }

  // A warm light around the dwarf, as from a lantern
  glow(gc, hero.box.centerX(), hero.box.centerY(), 130, 0xffd9a0, 0.13);

  if (hero.invulnerableTime > 0 && fmod(hero.invulnerableTime, 0.16) < 0.08) {
    return;
  }

  gc.PushState();
  gc.Translate(hero.box.centerX(), hero.box.bottom());
  const f64 squash = hero.landSquash / 0.12;
  gc.Scale(hero.facing * (1 + 0.18 * squash), 1 - 0.18 * squash);

  f64 step = 0;
  if (hero.climbing) {
    step = sin(hero.box.y * 0.25) * 2.5;
  } else if (hero.onGround && abs(hero.vel.x) > 20) {
    step = sin(hero.animTime * 16) * 3;
  } else if (not hero.onGround) {
    step = 2;
  }

  // Boots
  noPen(gc);
  gc.SetBrush(wxBrush(rgba(0x3b2a1e)));
  gc.DrawRoundedRectangle(-9 + step, -5, 8, 5, 1.5);
  gc.DrawRoundedRectangle(1 - step, -5, 8, 5, 1.5);

  // Axe behind the body when resting
  const f64 angle = axeAngle(hero);
  if (hero.attackTime <= 0) {
    drawAxe(gc, angle);
  }

  // Tunic and belt
  gc.SetBrush(gc.CreateLinearGradientBrush(0, -17, 0, -4, rgba(0xb5483a), rgba(0x7a2c23)));
  gc.DrawRoundedRectangle(-10, -17, 20, 13, 3);
  gc.SetBrush(wxBrush(rgba(0x3b2a1e)));
  gc.DrawRectangle(-10, -9, 20, 3);
  gc.SetBrush(wxBrush(rgba(0xe0b84a)));
  gc.DrawRectangle(-1.5, -9.5, 4, 4);

  // Head
  fillCircle(gc, 1, -20, 6, rgba(0xe8b48f));

  // Beard
  wxGraphicsPath beard = gc.CreatePath();
  beard.MoveToPoint(-5, -19.5);
  beard.AddLineToPoint(7, -19.5);
  beard.AddQuadCurveToPoint(9, -14, 5, -9);
  beard.AddQuadCurveToPoint(2, -4, 0, -5);
  beard.AddQuadCurveToPoint(-4, -7, -5, -12);
  beard.CloseSubpath();
  noPen(gc);
  gc.SetBrush(gc.CreateLinearGradientBrush(0, -21, 0, -5, rgba(0xe98a3a), rgba(0xb85a1c)));
  gc.FillPath(beard);
  setPen(gc, rgba(0xffb870, 0.8), 1);
  gc.StrokeLine(2, -17, 3, -10);
  gc.StrokeLine(-1, -16, -1, -10);

  // Nose and eye
  fillCircle(gc, 6.5, -19.5, 2.2, rgba(0xd18f6a));
  fillCircle(gc, 4, -21.3, 1.2, rgba(0x1a1010));

  // Horned helmet
  noPen(gc);
  gc.SetBrush(wxBrush(rgba(0xeee3c8)));
  wxGraphicsPath horns = gc.CreatePath();
  horns.MoveToPoint(-5, -27);
  horns.AddQuadCurveToPoint(-12, -28, -11, -36);
  horns.AddQuadCurveToPoint(-9, -30, -3, -30);
  horns.CloseSubpath();
  horns.MoveToPoint(7, -27);
  horns.AddQuadCurveToPoint(14, -28, 13, -36);
  horns.AddQuadCurveToPoint(11, -30, 5, -30);
  horns.CloseSubpath();
  gc.FillPath(horns);
  wxGraphicsPath helmet = gc.CreatePath();
  helmet.AddArc(1, -24, 8, PI, 2 * PI, true);
  helmet.CloseSubpath();
  gc.SetBrush(gc.CreateLinearGradientBrush(0, -32, 0, -24, rgba(0xc3ccd8), rgba(0x6b7585)));
  gc.FillPath(helmet);
  gc.SetBrush(wxBrush(rgba(0x8a94a4)));
  gc.DrawRoundedRectangle(-8, -25.5, 18, 3, 1.5);

  // Axe in front while swinging, with the hand on its haft
  if (hero.attackTime > 0) {
    drawAxe(gc, angle);
    fillCircle(gc, 2, -14, 2.5, rgba(0xe8b48f));
  }
  gc.PopState();
}

void
drawSlash(const Scene& s) {
  wxGraphicsContext& gc = s.gc;
  const Hero& hero = s.game.hero;
  if (hero.attackTime <= 0 || s.game.state != GameState::Playing) {
    return;
  }
  const f64 p = 1 - hero.attackTime / ATTACK_TIME;
  const f64 sweep = min(1.0, p * 1.8);
  const f64 a0 = -1.25;
  const f64 a1 = a0 + 2.5 * sweep;

  gc.PushState();
  gc.Translate(hero.box.centerX(), hero.box.centerY() - 2);
  gc.Scale(hero.facing, 1);
  switch (hero.slashDir) {
  case SlashDir::Forward: gc.Translate(6, 0); break;
  case SlashDir::Up: gc.Rotate(-PI / 2); break;
  case SlashDir::Down: gc.Rotate(PI / 2); break;
  }

  wxGraphicsPath arc = gc.CreatePath();
  arc.AddArc(0, 0, 38, a0, a1, true);
  arc.AddArc(0, 0, 24, a1, a0, false);
  arc.CloseSubpath();
  noPen(gc);
  gc.SetBrush(
    gc.CreateRadialGradientBrush(0, 0, 0, 0, 40, rgba(0xffffff, 0), rgba(0xffffff, 0.9 * (1 - p))));
  gc.FillPath(arc);
  gc.PopState();
}

void
drawParticles(const Scene& s) {
  wxGraphicsContext& gc = s.gc;
  for (const Particle& p : s.game.particles) {
    const bool outside = p.pos.x < s.left - 20 || p.pos.x > s.left + s.w + 20 || p.pos.y < s.top - 20
                         || p.pos.y > s.top + s.h + 20;
    if (outside) {
      continue;
    }
    const f64 a = p.life / p.maxLife;
    if (p.glow) {
      glow(gc, p.pos.x, p.pos.y, p.size * 4, p.color, 0.5 * a);
    }
    fillCircle(gc, p.pos.x, p.pos.y, p.size * (0.5 + 0.5 * a), rgba(p.color, a));
  }

  for (const Mote& m : s.game.motes) {
    if (m.pos.x < s.left || m.pos.x > s.left + s.w || m.pos.y < s.top || m.pos.y > s.top + s.h) {
      continue;
    }
    const f64 twinkle = 0.5 + 0.5 * sin(s.game.time * 2 + m.phase);
    fillCircle(gc, m.pos.x, m.pos.y, m.size * 3, rgba(0x9ff6ff, 0.08 * twinkle));
    fillCircle(gc, m.pos.x, m.pos.y, m.size, rgba(0xd8fbff, 0.7 * twinkle));
  }
}

// Overlays .................................................................................................

void
drawVignette(const Scene& s) {
  wxGraphicsContext& gc = s.gc;
  wxGraphicsGradientStops stops(rgba(0x000000, 0), rgba(0x000000, 0.7));
  stops.Add(rgba(0x000000, 0), 0.55);
  const f64 r = hypot(s.w, s.h) / 2;
  noPen(gc);
  gc.SetBrush(gc.CreateRadialGradientBrush(s.w / 2, s.h / 2, s.w / 2, s.h / 2, r, stops));
  gc.DrawRectangle(0, 0, s.w, s.h);
}

void
drawMask(wxGraphicsContext& gc, f64 x, f64 y, bool full) {
  wxGraphicsPath path = gc.CreatePath();
  path.AddArc(x + 9, y + 9, 9, PI, 2 * PI, true);
  path.AddLineToPoint(x + 18, y + 14);
  path.AddQuadCurveToPoint(x + 18, y + 22, x + 9, y + 24);
  path.AddQuadCurveToPoint(x, y + 22, x, y + 14);
  path.CloseSubpath();
  if (full) {
    noPen(gc);
    gc.SetBrush(gc.CreateLinearGradientBrush(0, y, 0, y + 24, rgba(0xffffff), rgba(0xc9ced6)));
    gc.FillPath(path);
    gc.SetBrush(wxBrush(rgba(0x0a0a0f)));
    gc.DrawEllipse(x + 3.5, y + 8, 4, 7);
    gc.DrawEllipse(x + 10.5, y + 8, 4, 7);
  } else {
    setPen(gc, rgba(0xffffff, 0.3), 1.5);
    gc.SetBrush(wxBrush(rgba(0x000000, 0.35)));
    gc.DrawPath(path);
  }
}

void
drawHud(const Scene& s) {
  wxGraphicsContext& gc = s.gc;
  const Game& game = s.game;
  const Hero& hero = game.hero;

  for (i32 i = 0; i < hero.maxHealth; ++i) {
    drawMask(gc, 18 + i * 25, 14, i < hero.health);
  }

  const f64 y = 48;
  glow(gc, 28, y + 9, 12, 0x7ff3ff, 0.5);
  fillCircle(gc, 28, y + 9, 4, rgba(0xe8ffff));
  gc.SetFont(uiFont(13), rgba(0xd8fbff));
  gc.DrawText(wxString::Format("%d", hero.orbs), 42, y);
  if (hero.hasKey) {
    glow(gc, 100, y + 9, 16, 0xffd479, 0.4);
    drawKeyShape(gc, 100, y + 9, 1);
  }

  const string foes = game.sealed
    ? fmt::format("Foes {} / {}", game.enemyCount() - game.enemiesLeft(), game.enemyCount())
    : string("The seal is broken");
  const wxString foesStr = wxString::FromUTF8(foes);
  gc.SetFont(uiFont(13), rgba(game.sealed ? 0xe2ccff : 0xb57cff));
  wxDouble width = 0;
  wxDouble height = 0;
  gc.GetTextExtent(foesStr, &width, &height);
  gc.DrawText(foesStr, s.w - width - 18, 16);

  if (game.time < 25) {
    const f64 alpha = min(1.0, (25 - game.time) / 3);
    const string_view hint = s.gamepad
      ? "Left stick move and climb   A jump   X strike   Esc pause"
      : "← → move   ↑ ↓ climb   Space jump   Ctrl strike   Esc pause";
    drawText(gc, hint, uiFont(11), rgba(0xd8e6f0, 0.75 * alpha), s.w / 2, s.h - 28);
  }

  // Banner
  const Banner& banner = game.banner;
  if (banner.time > 0 && game.state == GameState::Playing) {
    const f64 alpha = min({ 1.0, banner.time / 0.6, (3.5 - banner.time) / 0.4 });
    const f64 by = s.h * 0.22;
    drawText(gc, banner.title, titleFont(24), rgba(0xffffff, alpha), s.w / 2, by);
    setPen(gc, rgba(0xffffff, 0.5 * alpha), 1);
    gc.StrokeLine(s.w / 2 - 150, by + 42, s.w / 2 - 20, by + 42);
    gc.StrokeLine(s.w / 2 + 20, by + 42, s.w / 2 + 150, by + 42);
    fillCircle(gc, s.w / 2, by + 42, 3, rgba(0xffffff, 0.7 * alpha));
    if (not banner.subtitle.empty()) {
      drawText(gc, banner.subtitle, uiFont(12), rgba(0xd8e6f0, 0.85 * alpha), s.w / 2, by + 52);
    }
  }
}

void
drawScreen(const Scene& s, f64 dim, string_view title, string_view subtitle, string_view hint) {
  wxGraphicsContext& gc = s.gc;
  noPen(gc);
  gc.SetBrush(wxBrush(rgba(0x02040a, dim)));
  gc.DrawRectangle(0, 0, s.w, s.h);
  const f64 y = s.h * 0.36;
  drawText(gc, title, titleFont(28), rgba(0xffffff), s.w / 2, y);
  setPen(gc, rgba(0xffffff, 0.5), 1);
  gc.StrokeLine(s.w / 2 - 170, y + 48, s.w / 2 + 170, y + 48);
  drawText(gc, subtitle, uiFont(13), rgba(0xd8e6f0), s.w / 2, y + 60);
  drawText(gc, hint, uiFont(12), rgba(0x9ff6ff, 0.6 + 0.4 * sin(s.game.time * 3)), s.w / 2, y + 96);
}

void
drawOverlays(const Scene& s, bool paused) {
  const Game& game = s.game;
  switch (game.state) {
  case GameState::Playing: break;
  case GameState::Dying: {
    const f64 dim = min(1.0, game.stateTime / 1.2) * 0.85;
    drawScreen(s, dim, "Your light fades", "The roots remember you", "");
    break;
  }
  case GameState::LevelComplete: {
    const string subtitle = fmt::format(
      "Level 2 is not implemented yet. You gathered {} spirit light.", game.hero.orbs);
    const f64 dim = min(1.0, game.stateTime) * 0.8;
    const string_view hint = s.gamepad ? "Press A or Enter to play again" : "Press Enter to play again";
    drawScreen(s, dim, "Level 1 complete", subtitle, hint);
    break;
  }
  }
  if (paused && game.state == GameState::Playing) {
    drawScreen(s, 0.6, "Paused", "Click into the game or press Esc to continue", "");
  }
}

} // namespace

// Functions ------------------------------------------------------------------------------------------------

void
render(wxGraphicsContext& gc, const Game& game, bool paused, bool gamepad) {
  const f64 w = game.viewSize.x;
  const f64 h = game.viewSize.y;
  f64 shakeX = 0;
  f64 shakeY = 0;
  if (game.shakeTime > 0) {
    const f64 amp = 6 * min(1.0, game.shakeTime / 0.3);
    shakeX = sin(game.time * 90) * amp;
    shakeY = cos(game.time * 77) * amp;
  }
  // Whole pixels keep the tiles free of seams
  const Scene scene {
    .gc=gc,
    .game=game,
    .left=round(game.camera.x - w / 2 + shakeX),
    .top=round(game.camera.y - h / 2 + shakeY),
    .w=w,
    .h=h,
    .gamepad=gamepad
  };

  gc.SetAntialiasMode(wxANTIALIAS_DEFAULT);
  drawBackground(scene);

  gc.PushState();
  gc.Translate(-scene.left, -scene.top);
  drawTiles(scene);
  drawDoor(scene);
  drawPickups(scene);
  for (const Enemy& enemy : game.enemies) {
    if (not enemy.alive) {
      continue;
    }
    if (enemy.kind == EnemyKind::Crawler) {
      drawCrawler(gc, enemy);
    } else {
      drawFlyer(gc, enemy);
    }
  }
  drawHero(scene);
  drawSlash(scene);
  drawParticles(scene);
  gc.PopState();

  drawVignette(scene);
  drawHud(scene);
  drawOverlays(scene, paused);
}

} // namespace guy::platformer

// EOF
