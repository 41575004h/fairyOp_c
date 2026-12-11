/*
 * map.h - Maze data and queries. Implemented by member B (feature/map) in map.c.
 *
 * Responsibilities (see AGENTS.md):
 *   - 3 level layouts (symmetric blue-neon maze, side tunnels, ghost house)
 *   - walkability / one-way ghost-door rules, tunnel teleport
 *   - dot & power-pellet eating / scoring, level-clear detection
 *   - bonus-fruit spawning and pickup
 */
#ifndef MAP_H
#define MAP_H

#include "game_types.h"

typedef struct {
    TileType  grid[MAZE_ROWS][MAZE_COLS];
    int       level;          /* 1~3, layout tweaks + speed scaling */
    int       dotsLeft;       /* dots + pellets remaining (0 => cleared) */
    int       dotsEaten;      /* dots eaten this level (drives fruit)   */
    FruitType fruit;          /* fruit currently on the field (FRUIT_NONE = none) */
    int       fruitCol, fruitRow;
    int       fruitFrames;    /* remaining frames the fruit is shown    */
    int       fruitSpawnAt;   /* dots-eaten count that triggers the next fruit */
} Maze;

/* Reset the maze for the given level (1~3): fills grid, dotsLeft, fruit state. */
void     Map_Init(Maze *m, int level);

/* Tile at (col,row); out-of-bounds returns TILE_WALL. */
TileType Map_Tile(const Maze *m, int col, int row);

/* Can an entity enter (col,row)? isGhost=true also respects the one-way door
 * (only GHOST_EYES may pass a TILE_DOOR; frightened ghosts may not). */
bool     Map_Walkable(const Maze *m, int col, int row, bool isGhost);

/* Side-tunnel teleport: if (col,row) is on the wrap-around tunnel, wrap it. */
void     Map_TunnelWrap(Maze *m, int *col, int *row);

/* Eat the dot/pellet at (col,row) if present. Returns points gained (10/50/0)
 * and updates dotsLeft / dotsEaten. */
int      Map_EatDot(Maze *m, int col, int row);

/* True when every dot and pellet has been eaten (level cleared). */
bool     Map_IsCleared(const Maze *m);

/* Spawn / expire the bonus fruit based on dotsEaten and the level. */
void     Map_UpdateFruit(Maze *m);

/* If a fruit is at (col,row), collect it: returns its points (100/300/500) or 0. */
int      Map_TakeFruit(Maze *m, int col, int row);

#endif /* MAP_H */
