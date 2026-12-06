// Game.cc

#include "Game.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

using namespace rocket;
using namespace std;

namespace thrull {

namespace {

// Constants ------------------------------------------------------------------------------------------------

constexpr f64 AIR_ACCEL = 1600;
constexpr f64 ATTACK_COOLDOWN = 0.3;
constexpr f64 CLIMB_SPEED = 140;
constexpr f64 COYOTE_TIME = 0.1;
constexpr f64 DYING_TIME = 2.0;
constexpr f64 EPS = 1e-3;
constexpr f64 GRAVITY = 1900;
constexpr f64 GROUND_ACCEL = 2400;
constexpr f64 HERO_H = 26;
constexpr f64 HERO_W = 22;
constexpr f64 HURT_TIME = 0.25;
constexpr f64 INVULNERABLE_TIME = 1.2;
constexpr f64 JUMP_BUFFER_TIME = 0.12;
constexpr f64 JUMP_CUT_SPEED = 220;
constexpr f64 JUMP_SPEED = 640;
/// How much faster than running the hero moves sideways after a running jump.
constexpr f64 LONG_JUMP_FACTOR = 1.35;
constexpr f64 MAX_FALL_SPEED = 820;
constexpr f64 RUN_SPEED = 210;

constexpr u32 COLOR_DUST = 0x8fa3b8;
constexpr u32 COLOR_GOLD = 0xffd479;
constexpr u32 COLOR_SEAL = 0xb57cff;
constexpr u32 COLOR_SPIRIT = 0x7ff3ff;

// Local functions ------------------------------------------------------------------------------------------

/// Moves `val` towards `target` by at most `step`.
f64
approach(f64 val, f64 target, f64 step) {
  return val < target ? min(val + step, target) : max(val - step, target);
}

/// Returns the tile index of a world coordinate.
i32
cell(f64 val) {
  return static_cast<i32>(floor(val / TILE_SIZE));
}

i32
sign(bool positive, bool negative) {
  return (positive ? 1 : 0) - (negative ? 1 : 0);
}

} // namespace

// `Hero` ---------------------------------------------------------------------------------------------------

Box
Hero::slashBox() const {
  switch (slashDir) {
  case SlashDir::Up: return { box.centerX() - 24, box.y - 40, 48, 44 };
  case SlashDir::Down: return { box.centerX() - 22, box.bottom() - 4, 44, 44 };
  case SlashDir::Forward: break;
  }
  return { facing > 0 ? box.right() - 4 : box.x - 44, box.centerY() - 20, 48, 36 };
}

// `Game` ---------------------------------------------------------------------------------------------------

Game::Game(Level level) : level(std::move(level)) {
  reset();
}

i32
Game::enemiesLeft() const {
  return static_cast<i32>(ranges::count(enemies, true, &Enemy::alive));
}

void
Game::reset() {
  banner = {};
  door = {};
  enemies.clear();
  hero = {};
  key = {};
  orbs.clear();
  particles.clear();
  sealed = true;
  sounds.clear();
  shakeTime = 0;
  state = GameState::Playing;
  stateTime = 0;
  doorHintCooldown_ = 0;

  uniform_real_distribution<f64> unit(0, 1);
  for (const ActorSpawn& spawn : level.spawns) {
    const f64 x0 = spawn.col * TILE_SIZE;
    const f64 y0 = spawn.row * TILE_SIZE;
    switch (spawn.kind) {
    case ActorKind::Hero:
      hero.box = { x0 + (TILE_SIZE - HERO_W) / 2, y0 + TILE_SIZE - HERO_H, HERO_W, HERO_H };
      hero.safePos = { hero.box.x, hero.box.y };
      break;
    case ActorKind::Crawler: {
      Enemy enemy;
      enemy.kind = EnemyKind::Crawler;
      enemy.box = { x0 + 2, y0 + TILE_SIZE - 20, 28, 20 };
      enemy.home = { enemy.box.x, enemy.box.y };
      enemy.animTime = unit(rng_) * 10;
      enemies.push_back(enemy);
      break;
    }
    case ActorKind::Flyer: {
      Enemy enemy;
      enemy.kind = EnemyKind::Flyer;
      enemy.box = { x0 + 3, y0 + 5, 26, 22 };
      enemy.home = { enemy.box.x, enemy.box.y };
      enemy.animTime = unit(rng_) * 10;
      enemies.push_back(enemy);
      break;
    }
    case ActorKind::Orb:
      orbs.push_back({ .box={ x0 + 8, y0 + 8, 16, 16 }, .phase=unit(rng_) * 10 });
      break;
    case ActorKind::Key:
      key.box = { x0 + 6, y0 + 8, 20, 20 };
      break;
    case ActorKind::Door:
      door = { x0 - TILE_SIZE / 2, y0 - 2 * TILE_SIZE, 2 * TILE_SIZE, 3 * TILE_SIZE };
      break;
    }
  }

  if (motes.empty()) {
    while (motes.size() < 160) {
      const Vec2 pos { unit(rng_) * level.widthPx(), unit(rng_) * level.heightPx() };
      if (tileAt(pos.x, pos.y) == Tile::Solid) {
        continue;
      }
      motes.push_back({ .phase=unit(rng_) * 10, .pos=pos, .size=0.8 + unit(rng_) * 1.8,
                        .speed=6 + unit(rng_) * 14 });
    }
  }

  showBanner(level.name, "Defeat the creatures, break the seal and find the key");
  updateCamera(0, true);
}

void
Game::setViewSize(f64 width, f64 height) {
  const bool changed = width != viewSize.x || height != viewSize.y;
  viewSize = { width, height };
  if (changed) {
    updateCamera(0, true);
  }
}

bool
Game::solidAt(i32 col, i32 row) const {
  const Tile tile = level.at(col, row);
  return tile == Tile::Solid || (tile == Tile::Seal && sealed);
}

void
Game::update(f64 dt, Input& input) {
  time += dt;
  stateTime += dt;
  banner.time = max(0.0, banner.time - dt);
  shakeTime = max(0.0, shakeTime - dt);
  doorHintCooldown_ = max(0.0, doorHintCooldown_ - dt);

  switch (state) {
  case GameState::Playing:
    updateHero(dt, input);
    updateEnemies(dt);
    updatePickups(dt, input);
    break;
  case GameState::Dying:
    if (stateTime > DYING_TIME) {
      reset();
    }
    break;
  case GameState::LevelComplete:
    if (input.confirmPressed) {
      reset();
    }
    break;
  }

  updateParticles(dt);
  updateCamera(dt, false);

  input.attackPressed = false;
  input.confirmPressed = false;
  input.jumpPressed = false;
}

// Private ..................................................................................................

void
Game::burst(Vec2 pos, i32 count, u32 color, f64 speed, bool glow, f64 gravity) {
  uniform_real_distribution<f64> unit(0, 1);
  for (i32 i = 0; i < count; ++i) {
    const f64 angle = unit(rng_) * 2 * numbers::pi;
    const f64 v = speed * (0.3 + 0.7 * unit(rng_));
    const f64 life = 0.3 + 0.6 * unit(rng_);
    particles.push_back({
      .color=color,
      .gravity=gravity,
      .glow=glow,
      .life=life,
      .maxLife=life,
      .pos=pos,
      .size=1.5 + 2.5 * unit(rng_),
      .vel={ cos(angle) * v, sin(angle) * v }
    });
  }
}

void
Game::hitEnemy(Enemy& enemy) {
  enemy.health -= 1;
  enemy.flashTime = 0.12;
  sounds.push_back(Sound::Hit);
  enemy.lastSlashId = hero.slashId;
  enemy.stunTime = 0.25;

  const f64 dir = enemy.box.centerX() < hero.box.centerX() ? -1 : 1;
  switch (hero.slashDir) {
  case SlashDir::Forward:
    enemy.vel.x = dir * 260;
    if (enemy.kind == EnemyKind::Crawler) {
      enemy.vel.y = -160;
    }
    break;
  case SlashDir::Up: enemy.vel.y = -280; break;
  case SlashDir::Down: enemy.vel.y = 280; break;
  }

  const Vec2 center { enemy.box.centerX(), enemy.box.centerY() };
  burst(center, 10, 0xffffff, 240, false, 500);
  shakeTime = max(shakeTime, 0.08);

  if (enemy.health > 0) {
    return;
  }
  enemy.alive = false;
  burst(center, 26, enemy.kind == EnemyKind::Crawler ? 0xff9a4a : COLOR_SEAL, 320, true, 250);
  burst(center, 12, COLOR_SPIRIT, 160, true, -60);
  hero.orbs += 3;
  shakeTime = max(shakeTime, 0.18);

  if (sealed && enemiesLeft() == 0) {
    sealed = false;
    for (i32 row = 0; row < level.rows; ++row) {
      for (i32 col = 0; col < level.cols; ++col) {
        if (level.at(col, row) == Tile::Seal) {
          burst({ (col + 0.5) * TILE_SIZE, (row + 0.5) * TILE_SIZE }, 10, COLOR_SEAL, 140, true, -40);
        }
      }
    }
    showBanner("The seal is broken", "The way to the key lies open");
  }
}

void
Game::hurtHero(f64 fromX) {
  if (hero.invulnerableTime > 0 || state != GameState::Playing) {
    return;
  }
  hero.health -= 1;
  hero.climbing = false;
  hero.longJump = false;
  hero.attackTime = 0;
  shakeTime = max(shakeTime, 0.3);
  const Vec2 center { hero.box.centerX(), hero.box.centerY() };
  burst(center, 14, 0xffffff, 260, false, 400);

  if (hero.health <= 0) {
    state = GameState::Dying;
    stateTime = 0;
    hero.vel = {};
    burst(center, 40, 0xd9792b, 300, true, 200);
    burst(center, 20, COLOR_SPIRIT, 200, true, -80);
    return;
  }

  const f64 dir = hero.box.centerX() < fromX ? -1 : 1;
  hero.vel = { dir * 280, -380 };
  hero.canCutJump = false;
  hero.hurtTime = HURT_TIME;
  hero.invulnerableTime = INVULNERABLE_TIME;
}

bool
Game::moveX(Box& box, f64 dx) const {
  box.x += dx;
  const i32 row0 = cell(box.y + EPS);
  const i32 row1 = cell(box.bottom() - EPS);
  if (dx > 0) {
    const i32 col = cell(box.right() - EPS);
    for (i32 row = row0; row <= row1; ++row) {
      if (solidAt(col, row)) {
        box.x = col * TILE_SIZE - box.w;
        return true;
      }
    }
  } else if (dx < 0) {
    const i32 col = cell(box.x + EPS);
    for (i32 row = row0; row <= row1; ++row) {
      if (solidAt(col, row)) {
        box.x = (col + 1) * TILE_SIZE;
        return true;
      }
    }
  }
  return false;
}

bool
Game::moveY(Box& box, f64 dy, bool ignoreOneWay) const {
  const f64 oldBottom = box.bottom();
  box.y += dy;
  const i32 col0 = cell(box.x + EPS);
  const i32 col1 = cell(box.right() - EPS);
  if (dy > 0) {
    const i32 row = cell(box.bottom() - EPS);
    for (i32 col = col0; col <= col1; ++col) {
      const bool oneWay = not ignoreOneWay && oneWayAt(col, row) && oldBottom <= row * TILE_SIZE + EPS;
      if (solidAt(col, row) || oneWay) {
        box.y = row * TILE_SIZE - box.h;
        return true;
      }
    }
  } else if (dy < 0) {
    const i32 row = cell(box.y + EPS);
    for (i32 col = col0; col <= col1; ++col) {
      if (solidAt(col, row)) {
        box.y = (row + 1) * TILE_SIZE;
        return true;
      }
    }
  }
  return false;
}

bool
Game::oneWayAt(i32 col, i32 row) const {
  const Tile tile = level.at(col, row);
  return tile == Tile::Platform || (tile == Tile::Ladder && level.at(col, row - 1) != Tile::Ladder);
}

void
Game::showBanner(string title, string subtitle) {
  banner = { .subtitle=std::move(subtitle), .title=std::move(title), .time=3.5 };
}

bool
Game::touchesSpikes(const Box& box) const {
  for (i32 row = cell(box.y); row <= cell(box.bottom() - EPS); ++row) {
    for (i32 col = cell(box.x); col <= cell(box.right() - EPS); ++col) {
      if (level.at(col, row) != Tile::Spikes) {
        continue;
      }
      // The thorns fill the lower part of the tile only
      const Box spikes {
        col * TILE_SIZE + 4, row * TILE_SIZE + TILE_SIZE * 0.45, TILE_SIZE - 8, TILE_SIZE * 0.55 };
      if (box.intersects(spikes)) {
        return true;
      }
    }
  }
  return false;
}

Tile
Game::tileAt(f64 x, f64 y) const {
  return level.at(cell(x), cell(y));
}

void
Game::updateCamera(f64 dt, bool snap) {
  const Vec2 target { hero.box.centerX() + hero.facing * 50, hero.box.centerY() - 30 };
  if (snap) {
    camera = target;
  } else {
    const f64 t = min(1.0, dt * 4);
    camera.x += (target.x - camera.x) * t;
    camera.y += (target.y - camera.y) * t;
  }

  const auto clampAxis = [](f64 val, f64 view, f64 extent) {
    return extent <= view ? extent / 2 : clamp(val, view / 2, extent - view / 2);
  };
  camera.x = clampAxis(camera.x, viewSize.x, level.widthPx());
  camera.y = clampAxis(camera.y, viewSize.y, level.heightPx());
}

void
Game::updateEnemies(f64 dt) {
  const Vec2 heroCenter { hero.box.centerX(), hero.box.centerY() };
  for (Enemy& enemy : enemies) {
    if (not enemy.alive) {
      continue;
    }
    enemy.animTime += dt;
    enemy.flashTime = max(0.0, enemy.flashTime - dt);
    enemy.stunTime = max(0.0, enemy.stunTime - dt);

    switch (enemy.kind) {
    case EnemyKind::Crawler: {
      if (enemy.stunTime > 0) {
        enemy.vel.x = approach(enemy.vel.x, 0, 900 * dt);
      } else {
        enemy.vel.x = enemy.facing * 55;
      }
      enemy.vel.y = min(enemy.vel.y + GRAVITY * dt, MAX_FALL_SPEED);
      if (moveX(enemy.box, enemy.vel.x * dt) && enemy.stunTime <= 0) {
        enemy.facing = -enemy.facing;
      }
      const bool blocked = moveY(enemy.box, enemy.vel.y * dt, false);
      enemy.onGround = blocked && enemy.vel.y > 0;
      if (blocked) {
        enemy.vel.y = 0;
      }
      // Turn at ledges and in front of thorns
      if (enemy.onGround && enemy.stunTime <= 0) {
        const f64 frontX = enemy.facing > 0 ? enemy.box.right() + 2 : enemy.box.x - 2;
        const i32 col = cell(frontX);
        const i32 belowRow = cell(enemy.box.bottom() + 2);
        const bool ground = solidAt(col, belowRow) || oneWayAt(col, belowRow);
        if (not ground || tileAt(frontX, enemy.box.centerY()) == Tile::Spikes) {
          enemy.facing = -enemy.facing;
        }
      }
      break;
    }
    case EnemyKind::Flyer: {
      const f64 dx = heroCenter.x - enemy.box.centerX();
      const f64 dy = heroCenter.y - enemy.box.centerY();
      const bool chase = hypot(dx, dy) < 280;
      Vec2 desired;
      if (chase) {
        const f64 dist = max(1.0, hypot(dx, dy));
        desired = { dx / dist * 95, dy / dist * 95 };
        enemy.facing = dx > 0 ? 1 : -1;
      } else {
        const f64 hx = enemy.home.x - enemy.box.x;
        const f64 hy = enemy.home.y - enemy.box.y;
        const f64 dist = hypot(hx, hy);
        if (dist > 4) {
          desired = { hx / dist * 60, hy / dist * 60 };
          enemy.facing = hx > 0 ? 1 : -1;
        }
      }
      desired.y += sin(enemy.animTime * 3) * 30;

      const f64 accel = (enemy.stunTime > 0 ? 500 : 300) * dt;
      if (enemy.stunTime <= 0) {
        enemy.vel.x = approach(enemy.vel.x, desired.x, accel);
        enemy.vel.y = approach(enemy.vel.y, desired.y, accel);
      } else {
        enemy.vel.x = approach(enemy.vel.x, 0, accel);
        enemy.vel.y = approach(enemy.vel.y, 0, accel);
      }
      if (moveX(enemy.box, enemy.vel.x * dt)) {
        enemy.vel.x = 0;
      }
      if (moveY(enemy.box, enemy.vel.y * dt, true)) {
        enemy.vel.y = 0;
      }
      break;
    }
    }

    const Box hitBox { enemy.box.x + 3, enemy.box.y + 3, enemy.box.w - 6, enemy.box.h - 6 };
    if (hitBox.intersects(hero.box)) {
      hurtHero(enemy.box.centerX());
    }
  }
}

void
Game::updateHero(f64 dt, Input& input) {
  Hero& h = hero;
  h.animTime += dt;
  h.attackCooldown = max(0.0, h.attackCooldown - dt);
  h.attackTime = max(0.0, h.attackTime - dt);
  h.coyoteTime = max(0.0, h.coyoteTime - dt);
  h.dropThroughTime = max(0.0, h.dropThroughTime - dt);
  h.hurtTime = max(0.0, h.hurtTime - dt);
  h.invulnerableTime = max(0.0, h.invulnerableTime - dt);
  h.jumpBufferTime = max(0.0, h.jumpBufferTime - dt);
  h.landSquash = max(0.0, h.landSquash - dt);
  if (input.jumpPressed) {
    h.jumpBufferTime = JUMP_BUFFER_TIME;
  }

  const bool control = h.hurtTime <= 0;
  const i32 dir = control ? sign(input.right, input.left) : 0;

  // Axe swings
  if (control && input.attackPressed && h.attackCooldown <= 0 && not h.climbing) {
    if (input.up) {
      h.slashDir = SlashDir::Up;
    } else if (input.down && not h.onGround) {
      h.slashDir = SlashDir::Down;
    } else {
      h.slashDir = SlashDir::Forward;
    }
    h.attackTime = ATTACK_TIME;
    h.attackCooldown = ATTACK_COOLDOWN;
    h.slashId += 1;
    sounds.push_back(Sound::Swing);
  }

  // Grabbing a ladder
  if (control && not h.climbing) {
    const f64 cx = h.box.centerX();
    const bool ladderHere = tileAt(cx, h.box.centerY()) == Tile::Ladder;
    const bool ladderBelow = h.onGround && tileAt(cx, h.box.bottom() + 1) == Tile::Ladder;
    if ((input.up && ladderHere) || (input.down && (ladderHere || ladderBelow))) {
      h.climbing = true;
      h.longJump = false;
      h.vel = {};
      h.attackTime = 0;
      h.box.x = cell(cx) * TILE_SIZE + (TILE_SIZE - h.box.w) / 2;
      if (not ladderHere) {
        // Step below the top of the ladder, which is one-way ground otherwise
        h.box.y += 4;
      }
    }
  }

  if (h.climbing) {
    if (h.jumpBufferTime > 0) {
      h.climbing = false;
      h.jumpBufferTime = 0;
      h.vel = { dir * RUN_SPEED, dir != 0 ? -JUMP_SPEED * 0.8 : 0.0 };
      h.canCutJump = true;
      h.longJump = false;
      if (dir != 0) {
        sounds.push_back(Sound::Jump);
      }
    } else if (dir != 0) {
      h.climbing = false;
    } else {
      h.vel = { 0, sign(input.down, input.up) * CLIMB_SPEED };
      const bool blocked = moveY(h.box, h.vel.y * dt, true);
      if (blocked && h.vel.y > 0) {
        h.climbing = false;
        h.onGround = true;
      }
      const f64 cx = h.box.centerX();
      if (tileAt(cx, h.box.centerY()) != Tile::Ladder && tileAt(cx, h.box.bottom() - 1) != Tile::Ladder) {
        h.climbing = false;
        if (h.vel.y < 0) {
          // Climbed past the top: stand on it
          const i32 topRow = cell(h.box.bottom() - 1) + 1;
          if (level.at(cell(cx), topRow) == Tile::Ladder) {
            h.box.y = topRow * TILE_SIZE - h.box.h;
            h.onGround = true;
          }
        }
        h.vel.y = 0;
      }
      return;
    }
  }

  // Running
  if (control) {
    const f64 speed = h.longJump ? RUN_SPEED * LONG_JUMP_FACTOR : RUN_SPEED;
    h.vel.x = approach(h.vel.x, dir * speed, (h.onGround ? GROUND_ACCEL : AIR_ACCEL) * dt);
  } else {
    h.vel.x = approach(h.vel.x, 0, 600 * dt);
  }
  if (dir != 0 && h.attackTime <= 0) {
    h.facing = dir;
  }

  // Jumping
  if (h.onGround) {
    h.coyoteTime = COYOTE_TIME;
  }
  if (control && h.jumpBufferTime > 0) {
    const bool onPlatform = h.onGround && tileAt(h.box.centerX(), h.box.bottom() + 1) == Tile::Platform;
    if (input.down && onPlatform) {
      h.dropThroughTime = 0.25;
      h.jumpBufferTime = 0;
      h.onGround = false;
    } else if (h.coyoteTime > 0) {
      h.vel.y = -JUMP_SPEED;
      h.canCutJump = true;
      // Jumping while running carries the hero farther, over three thorns in a row, say
      h.longJump = dir != 0;
      if (h.longJump) {
        h.vel.x = dir * RUN_SPEED * LONG_JUMP_FACTOR;
      }
      h.coyoteTime = 0;
      h.jumpBufferTime = 0;
      h.onGround = false;
      sounds.push_back(Sound::Jump);
      burst({ h.box.centerX(), h.box.bottom() }, 6, COLOR_DUST, 90, false, 200);
    }
  }
  if (h.canCutJump && not input.jumpHeld && h.vel.y < -JUMP_CUT_SPEED) {
    h.vel.y = -JUMP_CUT_SPEED;
  }
  if (h.vel.y >= 0) {
    h.canCutJump = false;
  }

  // Moving and colliding
  h.vel.y = min(h.vel.y + GRAVITY * dt, MAX_FALL_SPEED);
  if (moveX(h.box, h.vel.x * dt)) {
    h.vel.x = 0;
  }
  const bool wasOnGround = h.onGround;
  const f64 fallSpeed = h.vel.y;
  const bool blocked = moveY(h.box, h.vel.y * dt, h.dropThroughTime > 0);
  h.onGround = blocked && fallSpeed > 0;
  if (h.onGround) {
    h.longJump = false;
  }
  if (blocked) {
    if (h.onGround && not wasOnGround && fallSpeed > 350) {
      h.landSquash = 0.12;
      burst({ h.box.centerX(), h.box.bottom() }, 8, COLOR_DUST, 110, false, 200);
    }
    h.vel.y = 0;
  }

  // Remembering where to return after touching thorns
  if (h.onGround) {
    const i32 row = cell(h.box.bottom() - 1);
    const i32 col0 = cell(h.box.x) - 1;
    const i32 col1 = cell(h.box.right() - EPS) + 1;
    bool safe = true;
    for (i32 col = col0; col <= col1; ++col) {
      safe = safe && level.at(col, row) != Tile::Spikes;
    }
    const i32 below = cell(h.box.bottom() + 1);
    for (const i32 col : { cell(h.box.x), cell(h.box.right() - EPS) }) {
      safe = safe && (solidAt(col, below) || oneWayAt(col, below));
    }
    if (safe) {
      h.safePos = { h.box.x, h.box.y };
    }
  }

  if (touchesSpikes(h.box)) {
    h.invulnerableTime = 0;
    hurtHero(h.box.centerX() - h.facing);
    if (state == GameState::Playing) {
      h.box.x = h.safePos.x;
      h.box.y = h.safePos.y;
      h.vel = {};
      h.hurtTime = 0.4;
    }
    return;
  }

  // Hitting enemies
  if (h.attackTime > 0) {
    const Box slash = h.slashBox();
    bool hit = false;
    for (Enemy& enemy : enemies) {
      if (enemy.alive && enemy.lastSlashId != h.slashId && slash.intersects(enemy.box)) {
        hitEnemy(enemy);
        hit = true;
      }
    }
    if (hit) {
      switch (h.slashDir) {
      case SlashDir::Forward: h.vel.x -= h.facing * 160; break;
      case SlashDir::Up: break;
      case SlashDir::Down:
        // Bounce off the enemy
        h.vel.y = -JUMP_SPEED * 0.8;
        h.canCutJump = false;
        break;
      }
    }
  }
}

void
Game::updateParticles(f64 dt) {
  const f64 drag = max(0.0, 1 - 2 * dt);
  for (Particle& p : particles) {
    p.life -= dt;
    p.vel.y += p.gravity * dt;
    p.vel.x *= drag;
    p.vel.y *= drag;
    p.pos.x += p.vel.x * dt;
    p.pos.y += p.vel.y * dt;
  }
  erase_if(particles, [](const Particle& p) { return p.life <= 0; });

  for (Mote& mote : motes) {
    mote.pos.y -= mote.speed * dt;
    mote.pos.x += sin(time * 0.7 + mote.phase) * 8 * dt;
    if (mote.pos.y < 0) {
      mote.pos.y += level.heightPx();
    }
  }
}

void
Game::updatePickups(f64 dt, const Input& input) {
  const Vec2 heroCenter { hero.box.centerX(), hero.box.centerY() };

  for (Pickup& orb : orbs) {
    if (orb.taken) {
      continue;
    }
    orb.phase += dt;
    const f64 dx = heroCenter.x - orb.box.centerX();
    const f64 dy = heroCenter.y - orb.box.centerY();
    if (hypot(dx, dy) < 80) {
      // Spirit light is drawn to the hero
      const f64 t = min(1.0, dt * 8);
      orb.box.x += dx * t;
      orb.box.y += dy * t;
    }
    if (orb.box.intersects(hero.box)) {
      orb.taken = true;
      hero.orbs += 1;
      burst({ orb.box.centerX(), orb.box.centerY() }, 8, COLOR_SPIRIT, 120, true, -40);
    }
  }

  if (not key.taken) {
    key.phase += dt;
    if (key.box.intersects(hero.box)) {
      key.taken = true;
      hero.hasKey = true;
      burst({ key.box.centerX(), key.box.centerY() }, 36, COLOR_GOLD, 260, true, -30);
      showBanner("The Rune Key", "Bring it to the door in the far hall");
    }
  }

  if (door.intersects(hero.box)) {
    if (hero.hasKey && input.up) {
      state = GameState::LevelComplete;
      stateTime = 0;
      banner = {};
      burst({ door.centerX(), door.centerY() }, 50, COLOR_GOLD, 300, true, -50);
    } else if (doorHintCooldown_ <= 0) {
      if (hero.hasKey) {
        showBanner("The door awaits", "Press Up to enter");
      } else {
        showBanner("The door is locked", "A rune key is needed");
      }
      doorHintCooldown_ = 5;
    }
  }
}

} // namespace thrull

// EOF
