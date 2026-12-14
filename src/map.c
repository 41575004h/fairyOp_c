/*
 * map.c - Maze data and queries.
 * Owner: Member B (feature/map)
 * Author: 林秉濬 <41575014H@ntnu.edu.tw>
 *
 * Implements map.h:
 *   - 3 level layouts (symmetric blue-neon maze, side tunnels, ghost house)
 *   - walkability / one-way ghost-door rules, tunnel teleport
 *   - dot & power-pellet eating / scoring, level-clear detection
 *   - bonus-fruit spawning and pickup
 *
 * Build: see Makefile (gcc -std=c11 -Wall -O2 ... -lgdi32 -lwinmm).
 */
#include <stdlib.h>
#include <string.h>
#include "map.h"

/* ======================================================================
 * Maze templates (28 cols x 31 rows).
 *
 * Legend:
 *   '#' = TILE_WALL      '.' = TILE_DOT       'o' = TILE_POWER
 *   ' ' = TILE_EMPTY     '+' = TILE_DOOR      'H' = TILE_HOUSE
 *   'T' = TILE_TUNNEL
 *
 * Every row MUST be exactly MAZE_COLS (28) characters.
 * ====================================================================== */

/* ---- Level 1: standard classic maze ---------------------------------- */
static const char *L1[MAZE_ROWS] = {
    "############################", /* r0  */
    "#............##............#", /* r1  */
    "#.####.#####.##.#####.####.#", /* r2  */
    "#o####.#####.##.#####.####o#", /* r3  */
    "#..........................#", /* r4  */
    "#.####.##.########.##.####.#", /* r5  */
    "#.####.##.########.##.####.#", /* r6  */
    "#......##....##....##......#", /* r7  */
    "######.#####.##.#####.######", /* r8  */
    "######.#####.##.#####.######", /* r9  */
    "######.##          ##.######", /* r10 */
    "######.## ###++### ##.######", /* r11 */
    "######.## #HHHHHH# ##.######", /* r12 */
    "######.## #HHHHHH# ##.######", /* r13 */
    "T.......  #HHHHHH#  .......T", /* r14 tunnel */
    "######.## ######## ##.######", /* r15 */
    "######.##          ##.######", /* r16 */
    "######.## ######## ##.######", /* r17 */
    "######.## ######## ##.######", /* r18 */
    "######.## ######## ##.######", /* r19 */
    "#............##............#", /* r20 */
    "#.####.#####.##.#####.####.#", /* r21 */
    "#.####.#####.##.#####.####.#", /* r22 */
    "#o..##.......##.......##..o#", /* r23 */
    "###.##.##.########.##.##.###", /* r24 */
    "###.##.##.########.##.##.###", /* r25 */
    "#......##....##....##......#", /* r26 */
    "#.##########.##.##########.#", /* r27 */
    "#..........................#", /* r28 */
    "############################", /* r29 */
    "############################"  /* r30 */
};

/* ---- Level 2: more open central corridor ----------------------------- */
static const char *L2[MAZE_ROWS] = {
    "############################", /* r0  */
    "#............##............#", /* r1  */
    "#.####.#####.##.#####.####.#", /* r2  */
    "#o####.#####.##.#####.####o#", /* r3  */
    "#..........................#", /* r4  */
    "#.####.##.########.##.####.#", /* r5  */
    "#.####.##.########.##.####.#", /* r6  */
    "#......##..........##......#", /* r7  open center */
    "######.#####.##.#####.######", /* r8  */
    "######.#####.##.#####.######", /* r9  */
    "######.##          ##.######", /* r10 */
    "######.## ###++### ##.######", /* r11 */
    "######.## #HHHHHH# ##.######", /* r12 */
    "######.## #HHHHHH# ##.######", /* r13 */
    "T.......  #HHHHHH#  .......T", /* r14 tunnel */
    "######.## ######## ##.######", /* r15 */
    "######.##          ##.######", /* r16 */
    "######.## ######## ##.######", /* r17 */
    "######.## ######## ##.######", /* r18 */
    "######.## ######## ##.######", /* r19 */
    "#............##............#", /* r20 */
    "#.####.#####.##.#####.####.#", /* r21 */
    "#.####.#####.##.#####.####.#", /* r22 */
    "#o..##.......##.......##..o#", /* r23 */
    "###.##.##.########.##.##.###", /* r24 */
    "###.##.##.########.##.##.###", /* r25 */
    "#......##....##....##......#", /* r26 */
    "#.##########.##.##########.#", /* r27 */
    "#..........................#", /* r28 */
    "############################", /* r29 */
    "############################"  /* r30 */
};

/* ---- Level 3: denser corners / more branches ------------------------- */
static const char *L3[MAZE_ROWS] = {
    "############################", /* r0  */
    "#............##............#", /* r1  */
    "#.####.#####.##.#####.####.#", /* r2  */
    "#o####.#####.##.#####.####o#", /* r3  */
    "#..........................#", /* r4  */
    "#.####.##.########.##.####.#", /* r5  */
    "#.####.##.########.##.####.#", /* r6  */
    "#......##....##....##......#", /* r7  */
    "######.#####.##.#####.######", /* r8  */
    "######.#####.##.#####.######", /* r9  */
    "######.##          ##.######", /* r10 */
    "######.## ###++### ##.######", /* r11 */
    "######.## #HHHHHH# ##.######", /* r12 */
    "######.## #HHHHHH# ##.######", /* r13 */
    "T.......  #HHHHHH#  .......T", /* r14 tunnel */
    "######.## ######## ##.######", /* r15 */
    "######.##          ##.######", /* r16 */
    "######.## ######## ##.######", /* r17 */
    "######.## ######## ##.######", /* r18 */
    "######.## ######## ##.######", /* r19 */
    "#............##............#", /* r20 */
    "#.####.#####.##.#####.####.#", /* r21 */
    "#o.####.####.##.####.####.o#", /* r22 extra pellets */
    "#o..##.......##.......##..o#", /* r23 */
    "###.##.##.########.##.##.###", /* r24 */
    "###.##.##.########.##.##.###", /* r25 */
    "#......##....##....##......#", /* r26 */
    "#.##########.##.##########.#", /* r27 */
    "#..........................#", /* r28 */
    "############################", /* r29 */
    "############################"  /* r30 */
};

/* ======================================================================
 * File-scope state (not in Maze struct, but needed for fruit logic).
 * ====================================================================== */
static int s_totalDots;    /* total dots+pellets at level start */
static int s_fruitStage;   /* 0 = first spawn, 1 = second, 2 = done */

/* Preferred fruit spot: corridor tile just below the ghost house. */
#define FRUIT_PREF_COL 13
#define FRUIT_PREF_ROW 20

/* True if (col,row) is an ordinary walkable path tile (dot / pellet / empty /
 * tunnel) — never wall, house interior or door. */
static bool FruitSpotLegal(const Maze *m, int col, int row)
{
    TileType t;

    if (col < 0 || col >= MAZE_COLS || row < 0 || row >= MAZE_ROWS)
        return false;

    t = m->grid[row][col];
    return t == TILE_EMPTY || t == TILE_DOT ||
           t == TILE_POWER || t == TILE_TUNNEL;
}

/* Find the nearest legal fruit tile to the preferred spot (diamond scan,
 * ring by ring). Returns false only if the grid has no legal tile at all. */
static bool FindFruitSpot(Maze *m, int prefCol, int prefRow)
{
    int ring, dc, dr;

    if (FruitSpotLegal(m, prefCol, prefRow)) {
        m->fruitCol = prefCol;
        m->fruitRow = prefRow;
        return true;
    }

    for (ring = 1; ring < MAZE_COLS + MAZE_ROWS; ring++) {
        for (dr = -ring; dr <= ring; dr++) {
            for (dc = -ring; dc <= ring; dc++) {
                /* diamond ring only: |dc| + |dr| == ring */
                if (abs(dc) + abs(dr) != ring)
                    continue;
                if (FruitSpotLegal(m, prefCol + dc, prefRow + dr)) {
                    m->fruitCol = prefCol + dc;
                    m->fruitRow = prefRow + dr;
                    return true;
                }
            }
        }
    }
    return false;
}

/* ======================================================================
 * Map_Init - fill grid, reset counters, set up fruit spawn schedule.
 * ====================================================================== */
void Map_Init(Maze *m, int level)
{
    const char **tpl;
    int row, col;

    if (level < 1) level = 1;
    if (level > MAX_LEVEL) level = MAX_LEVEL;

    m->level = level;
    m->dotsEaten = 0;
    m->fruit = FRUIT_NONE;
    m->fruitCol = -1;
    m->fruitRow = -1;
    m->fruitFrames = 0;

    /* Pick template */
    if (level == 1) tpl = (const char **)L1;
    else if (level == 2) tpl = (const char **)L2;
    else tpl = (const char **)L3;

    /* Parse template into grid */
    s_totalDots = 0;
    for (row = 0; row < MAZE_ROWS; row++) {
        for (col = 0; col < MAZE_COLS; col++) {
            char c = tpl[row][col];
            switch (c) {
                case '#': m->grid[row][col] = TILE_WALL; break;
                case '.': m->grid[row][col] = TILE_DOT; s_totalDots++; break;
                case 'o': m->grid[row][col] = TILE_POWER; s_totalDots++; break;
                case '+': m->grid[row][col] = TILE_DOOR; break;
                case 'H': m->grid[row][col] = TILE_HOUSE; break;
                case 'T': m->grid[row][col] = TILE_TUNNEL; break;
                default:  m->grid[row][col] = TILE_EMPTY; break;
            }
        }
    }

    m->dotsLeft = s_totalDots;

    /* Fruit spawn schedule: ~30% and ~70% of dots eaten */
    s_fruitStage = 0;
    m->fruitSpawnAt = (int)(s_totalDots * 0.3);
}

/* ======================================================================
 * Map_Tile - return tile at (col,row); out-of-bounds returns TILE_WALL.
 * ====================================================================== */
TileType Map_Tile(const Maze *m, int col, int row)
{
    if (col < 0 || col >= MAZE_COLS || row < 0 || row >= MAZE_ROWS)
        return TILE_WALL;
    return m->grid[row][col];
}

/* ======================================================================
 * Map_Walkable - can an entity enter (col,row)?
 *   - TILE_WALL and out-of-bounds: never walkable.
 *   - TILE_DOOR and TILE_HOUSE: only ghosts (isGhost=true).
 *   - Everything else: walkable.
 * ====================================================================== */
bool Map_Walkable(const Maze *m, int col, int row, bool isGhost)
{
    TileType t;

    if (col < 0 || col >= MAZE_COLS || row < 0 || row >= MAZE_ROWS)
        return false;

    t = m->grid[row][col];

    if (t == TILE_WALL)
        return false;

    if (t == TILE_DOOR || t == TILE_HOUSE)
        return isGhost;

    return true;
}

/* ======================================================================
 * Map_TunnelWrap - side-tunnel teleport.
 *   If col < 0, wrap to MAZE_COLS-1.
 *   If col >= MAZE_COLS, wrap to 0.
 *   Row is unchanged.
 * ====================================================================== */
void Map_TunnelWrap(Maze *m, int *col, int *row)
{
    (void)m;
    (void)row;

    if (*col < 0)
        *col = MAZE_COLS - 1;
    else if (*col >= MAZE_COLS)
        *col = 0;
}

/* ======================================================================
 * Map_EatDot - eat the dot/pellet at (col,row) if present.
 *   Returns points gained (10/50/0) and updates dotsLeft / dotsEaten.
 * ====================================================================== */
int Map_EatDot(Maze *m, int col, int row)
{
    TileType t;

    if (col < 0 || col >= MAZE_COLS || row < 0 || row >= MAZE_ROWS)
        return 0;

    t = m->grid[row][col];

    if (t == TILE_DOT) {
        m->grid[row][col] = TILE_EMPTY;
        m->dotsLeft--;
        m->dotsEaten++;
        return 10;
    }

    if (t == TILE_POWER) {
        m->grid[row][col] = TILE_EMPTY;
        m->dotsLeft--;
        m->dotsEaten++;
        return 50;
    }

    return 0;
}

/* ======================================================================
 * Map_IsCleared - true when every dot and pellet has been eaten.
 * ====================================================================== */
bool Map_IsCleared(const Maze *m)
{
    return m->dotsLeft == 0;
}

/* ======================================================================
 * Map_UpdateFruit - spawn / expire the bonus fruit.
 *   - If dotsEaten >= fruitSpawnAt and fruitStage < 2, spawn fruit.
 *   - Fruit lifetime: 9 * FPS frames (~9 seconds).
 *   - Fruit position: row 20, col 13 (directly below ghost house).
 * ====================================================================== */
void Map_UpdateFruit(Maze *m)
{
    /* Expire fruit if timer runs out */
    if (m->fruit != FRUIT_NONE) {
        m->fruitFrames--;
        if (m->fruitFrames <= 0) {
            m->fruit = FRUIT_NONE;
            m->fruitCol = -1;
            m->fruitRow = -1;
            m->fruitFrames = 0;
        }
        return;
    }

    /* Check if we should spawn a new fruit */
    if (s_fruitStage < 2 && m->dotsEaten >= m->fruitSpawnAt) {
        /* Determine fruit type by level */
        if (m->level == 1)
            m->fruit = FRUIT_CHERRY;
        else if (m->level == 2)
            m->fruit = FRUIT_STRAWBERRY;
        else
            m->fruit = FRUIT_ORANGE;

        /* Position: nearest legal walkable tile to the preferred spot
         * below the ghost house (the preferred tile may be a wall after
         * level tweaks, so fall back to a diamond-ring search). */
        if (!FindFruitSpot(m, FRUIT_PREF_COL, FRUIT_PREF_ROW)) {
            /* No legal tile found — do not spawn this fruit. */
            m->fruit = FRUIT_NONE;
            return;
        }
        m->fruitFrames = 9 * FPS;

        /* Advance stage and set next spawn threshold */
        s_fruitStage++;
        if (s_fruitStage == 1)
            m->fruitSpawnAt = (int)(s_totalDots * 0.7);
        else
            m->fruitSpawnAt = -1; /* no more spawns */
    }
}

/* ======================================================================
 * Map_TakeFruit - if a fruit is at (col,row), collect it.
 *   Returns its points (100/300/500) or 0.
 * ====================================================================== */
int Map_TakeFruit(Maze *m, int col, int row)
{
    int points;

    if (m->fruit == FRUIT_NONE)
        return 0;

    if (col != m->fruitCol || row != m->fruitRow)
        return 0;

    /* Determine points by fruit type */
    if (m->fruit == FRUIT_CHERRY)
        points = 100;
    else if (m->fruit == FRUIT_STRAWBERRY)
        points = 300;
    else if (m->fruit == FRUIT_ORANGE)
        points = 500;
    else
        points = 0;

    /* Clear fruit */
    m->fruit = FRUIT_NONE;
    m->fruitCol = -1;
    m->fruitRow = -1;
    m->fruitFrames = 0;

    return points;
}