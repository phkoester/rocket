// Level.h
//
// The tile map of a platformer level and the actors placed in it.

#pragma once

#include <rocket/rocket.h>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace guy::platformer {

// Constants ------------------------------------------------------------------------------------------------

/// The edge length of a tile, in world pixels.
inline constexpr rocket::f64 TILE_SIZE = 32;

// `Tile` ---------------------------------------------------------------------------------------------------

enum class Tile : rocket::u8 {
  Empty,
  Solid,
  /// Can be jumped through from below and stood upon.
  Platform,
  Ladder,
  Spikes,
  /// Solid as long as enemies remain in the level.
  Seal
};

// `ActorKind` ----------------------------------------------------------------------------------------------

enum class ActorKind : rocket::u8 {
  Hero,
  Crawler,
  Flyer,
  Orb,
  Key,
  Door
};

// `ActorSpawn` ---------------------------------------------------------------------------------------------

struct ActorSpawn {
  ActorKind kind;
  rocket::i32 col;
  rocket::i32 row;
};

// `Level` --------------------------------------------------------------------------------------------------

struct Level {
  /// Parses a level from rows of characters.
  ///
  /// Tiles: `#` solid, `=` platform, `H` ladder, `^` spikes, `S` seal, `.` empty. Actors, which stand on
  /// empty tiles: `P` hero, `c` crawler, `f` flyer, `o` orb, `K` key, `D` door.
  static Level parse(std::string name, std::span<const std::string_view> lines);

  /// Returns the tile at the given position. Tiles outside the level are solid.
  Tile at(rocket::i32 col, rocket::i32 row) const;

  rocket::f64 heightPx() const { return rows * TILE_SIZE; }

  rocket::f64 widthPx() const { return cols * TILE_SIZE; }

  std::string name;
  rocket::i32 cols = 0;
  rocket::i32 rows = 0;
  std::vector<Tile> tiles;
  std::vector<ActorSpawn> spawns;
};

// Functions ------------------------------------------------------------------------------------------------

/// Makes the first level, *The Hollow Roots*.
Level makeLevel1();

} // namespace guy::platformer

// EOF
