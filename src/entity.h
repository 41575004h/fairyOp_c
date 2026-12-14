/*
 * entity.h - Pac-Man and ghost logic. Implemented by member C (feature/entity-ai)
 * in entity.c.
 *
 * Responsibilities (see AGENTS.md):
 *   - Pac-Man movement, pre-input turn buffering, mouth / death animation
 *   - 4 differentiated ghost AIs (Blinky/Pinky/Inky/Clyde) + eye-return state
 *   - power-pellet frightened state, combo scoring, collisions
 *
 * All state changes are passed by pointer. entity.c may call map.h helpers.
 */
#ifndef ENTITY_H
#define ENTITY_H

#include "game_types.h"
#include "map.h"

typedef struct {
    int   col, row;          /* current tile */
    float subX, subY;        /* sub-tile offset for smooth movement (0..1) */
    Dir   dir;               /* current movement direction */
    Dir   nextDir;           /* pre-input turn buffer (queued direction) */
    int   mouthPhase;        /* 0~3 mouth open/close animation frame */
    int   deathFrame;        /* death spin animation frame (0 = not dying) */
    bool  alive;
} Pacman;

typedef struct {
    GhostType   type;
    GhostState  state;
    int         col, row;
    float       subX, subY;
    Dir         dir;         /* eyes look toward the movement direction */
    int         frightFrames; /* remaining frightened frames (last 2s flash) */
    int         houseTimer;   /* release countdown while inside the ghost house */
    bool        inHouse;
    bool        decided;      /* direction already chosen at this tile centre */
    int         prevCol, prevRow; /* tile last frame (anti-stuck watchdog)   */
    int         stuckFrames;  /* frames the tile has not changed             */
} Ghost;

typedef struct {
    Pacman p;
    Ghost  g[GHOST_COUNT];
    int    powerFrames;      /* remaining power-pellet frames (whole field) */
    int    combo;            /* ghosts eaten during this power pellet (0~4) */
} Entities;

/* Place Pac-Man and all 4 ghosts at their start positions for a new round. */
void Entities_Init(Entities *e, const Maze *m);

/* Reset positions only (after a death or a new level), keep score/combo reset.
 * The maze is needed to place the ghosts on legal tiles around the house. */
void Entities_ResetPositions(Entities *e, const Maze *m);

/* Advance one frame. `input` is the currently held direction (DIR_NONE = none).
 * `level` scales ghost speed. Handles movement, AI, tunnel wrap, animations. */
void Entities_Update(Entities *e, const Maze *m, Dir input, int level);

/* A power pellet was just eaten: put every non-eyes ghost into GHOST_FRIGHTENED
 * for a level-scaled duration and reset the combo counter. */
void Entities_PowerPellet(Entities *e, int level);

/* Check Pac-Man vs ghosts (and dot/fruit pickup). Returns:
 *   -1 = nothing happened
 *    0 = a ghost was eaten; *points = 200/400/800/1600 (combo)
 *    1 = Pac-Man died
 * On 0, *points holds the combo score and the eaten ghost becomes GHOST_EYES. */
int  Entities_Collision(Entities *e, int *points);

#endif /* ENTITY_H */
