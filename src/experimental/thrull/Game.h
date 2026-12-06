// Game.h
//
// The state and the simulation of the platformer, independent of wxWidgets.

#pragma once

#include "Level.h"

#include <random>
#include <string>
#include <vector>

namespace thrull {

// Constants ------------------------------------------------------------------------------------------------

/// The time an axe swing hits, in seconds.
inline constexpr rocket::f64 ATTACK_TIME = 0.15;

// `Vec2` ---------------------------------------------------------------------------------------------------

struct Vec2 {
  rocket::f64 x = 0;
  rocket::f64 y = 0;
};

// `Box` ----------------------------------------------------------------------------------------------------

/// An axis-aligned box in world pixels. `x` and `y` are the top-left corner.
struct Box {
  rocket::f64 bottom() const { return y + h; }

  rocket::f64 centerX() const { return x + w / 2; }

  rocket::f64 centerY() const { return y + h / 2; }

  bool intersects(const Box& other) const {
    return x < other.x + other.w && other.x < x + w && y < other.y + other.h && other.y < y + h;
  }

  rocket::f64 right() const { return x + w; }

  rocket::f64 x = 0;
  rocket::f64 y = 0;
  rocket::f64 w = 0;
  rocket::f64 h = 0;
};

// `Input` --------------------------------------------------------------------------------------------------

/// The player's input. The `...Pressed` flags are set once per key press and consumed by `Game::update`.
struct Input {
  bool attackPressed = false;
  bool confirmPressed = false;
  bool down = false;
  bool jumpHeld = false;
  bool jumpPressed = false;
  bool left = false;
  bool right = false;
  bool up = false;
};

// `SlashDir` -----------------------------------------------------------------------------------------------

enum class SlashDir : rocket::u8 {
  Forward,
  Up,
  Down
};

// `Hero` ---------------------------------------------------------------------------------------------------

struct Hero {
  /// The hitbox of the current axe swing.
  Box slashBox() const;

  rocket::f64 animTime = 0;
  rocket::f64 attackCooldown = 0;
  /// Remaining time of the current swing; positive while the swing is active.
  rocket::f64 attackTime = 0;
  Box box;
  /// Whether releasing the jump key shortens the current rise. Not so after a bounce.
  bool canCutJump = false;
  bool climbing = false;
  rocket::f64 coyoteTime = 0;
  rocket::f64 dropThroughTime = 0;
  rocket::i32 facing = 1;
  bool hasKey = false;
  rocket::i32 health = 5;
  rocket::f64 hurtTime = 0;
  rocket::f64 invulnerableTime = 0;
  rocket::f64 jumpBufferTime = 0;
  rocket::f64 landSquash = 0;
  /// Whether the hero is in the air after a running jump, which carries him farther.
  bool longJump = false;
  rocket::i32 maxHealth = 5;
  bool onGround = false;
  rocket::i32 orbs = 0;
  Vec2 safePos;
  SlashDir slashDir = SlashDir::Forward;
  rocket::i32 slashId = 0;
  Vec2 vel;
};

// `Enemy` --------------------------------------------------------------------------------------------------

enum class EnemyKind : rocket::u8 {
  Crawler,
  Flyer
};

struct Enemy {
  bool alive = true;
  rocket::f64 animTime = 0;
  Box box;
  rocket::i32 facing = -1;
  rocket::f64 flashTime = 0;
  rocket::i32 health = 2;
  Vec2 home;
  EnemyKind kind = EnemyKind::Crawler;
  rocket::i32 lastSlashId = -1;
  bool onGround = false;
  rocket::f64 stunTime = 0;
  Vec2 vel;
};

// `Pickup` -------------------------------------------------------------------------------------------------

struct Pickup {
  Box box;
  rocket::f64 phase = 0;
  bool taken = false;
};

// `Particle` -----------------------------------------------------------------------------------------------

struct Particle {
  /// RGB, as `0xRRGGBB`.
  rocket::u32 color = 0xffffff;
  rocket::f64 gravity = 0;
  bool glow = false;
  rocket::f64 life = 0;
  rocket::f64 maxLife = 1;
  Vec2 pos;
  rocket::f64 size = 2;
  Vec2 vel;
};

// `Mote` ---------------------------------------------------------------------------------------------------

/// A floating speck of light in the air, for ambience.
struct Mote {
  rocket::f64 phase = 0;
  Vec2 pos;
  rocket::f64 size = 1;
  rocket::f64 speed = 10;
};

// `Banner` -------------------------------------------------------------------------------------------------

/// A message shown in the middle of the screen for a while.
struct Banner {
  std::string subtitle;
  std::string title;
  rocket::f64 time = 0;
};

// `Sound` --------------------------------------------------------------------------------------------------

enum class Sound : rocket::u8 {
  Jump,
  Swing,
  Hit
};

// `GameState` ----------------------------------------------------------------------------------------------

enum class GameState : rocket::u8 {
  Playing,
  Dying,
  LevelComplete
};

// `Game` ---------------------------------------------------------------------------------------------------

struct Game {
  explicit Game(Level level);

  /// The number of enemies at the start of the level.
  rocket::i32 enemyCount() const { return static_cast<rocket::i32>(enemies.size()); }

  /// The number of enemies still alive.
  rocket::i32 enemiesLeft() const;

  /// Restarts the level.
  void reset();

  /// Sets the size of the visible area, in world pixels. The camera keeps the view inside the level.
  void setViewSize(rocket::f64 width, rocket::f64 height);

  /// Whether the tile is solid for movement, taking the seal into account.
  bool solidAt(rocket::i32 col, rocket::i32 row) const;

  /// Advances the game by `dt` seconds.
  void update(rocket::f64 dt, Input& input);

  Banner banner;
  /// The center of the view, in world pixels.
  Vec2 camera;
  Box door;
  std::vector<Enemy> enemies;
  Hero hero;
  Pickup key;
  Level level;
  std::vector<Mote> motes;
  std::vector<Pickup> orbs;
  std::vector<Particle> particles;
  bool sealed = true;
  rocket::f64 shakeTime = 0;
  /// The sounds to play, appended by `update`. The caller plays and clears them.
  std::vector<Sound> sounds;
  GameState state = GameState::Playing;
  rocket::f64 stateTime = 0;
  rocket::f64 time = 0;
  Vec2 viewSize { 640, 480 };

private:

  void burst(
    Vec2 pos, rocket::i32 count, rocket::u32 color, rocket::f64 speed, bool glow, rocket::f64 gravity);

  void hitEnemy(Enemy& enemy);

  void hurtHero(rocket::f64 fromX);

  /// Whether the tile can be stood upon from above but passed from below.
  bool oneWayAt(rocket::i32 col, rocket::i32 row) const;

  /// Moves a box horizontally, stopping at solid tiles. Returns whether it was blocked.
  bool moveX(Box& box, rocket::f64 dx) const;

  /// Moves a box vertically, stopping at solid tiles and, unless `ignoreOneWay`, landing on one-way tiles.
  /// Returns whether it was blocked.
  bool moveY(Box& box, rocket::f64 dy, bool ignoreOneWay) const;

  void showBanner(std::string title, std::string subtitle = {});

  bool touchesSpikes(const Box& box) const;

  Tile tileAt(rocket::f64 x, rocket::f64 y) const;

  void updateCamera(rocket::f64 dt, bool snap);

  void updateEnemies(rocket::f64 dt);

  void updateHero(rocket::f64 dt, Input& input);

  void updateParticles(rocket::f64 dt);

  void updatePickups(rocket::f64 dt, const Input& input);

  rocket::f64 doorHintCooldown_ = 0;
  std::mt19937 rng_ { 4711 };
};

} // namespace thrull

// EOF
