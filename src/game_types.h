/*
 * game_types.h - Shared constants, enums and small data structures.
 * Owner: team lead (main branch). Included by every other header.
 *
 * This header has NO dependencies on other project headers so that the
 * whole include graph stays acyclic:
 *   game_types.h <- map.h <- entity.h <- game.h <- main.c
 *   ui.h -> game.h ; audio.h is standalone.
 */
#ifndef GAME_TYPES_H
#define GAME_TYPES_H

#include <stdbool.h>

/* ---- Screen / grid geometry ---------------------------------------- */
#define TILE_PX        16                              /* pixels per tile      */
#define MAZE_COLS      28                              /* classic maze width   */
#define MAZE_ROWS      31                              /* classic maze height  */
#define HUD_ROWS       2                               /* top status-bar rows  */
#define WINDOW_W       (MAZE_COLS * TILE_PX)           /* 448                  */
#define WINDOW_H       ((MAZE_ROWS + HUD_ROWS) * TILE_PX) /* 528               */
#define FPS            60
#define FRAME_MS       (1000 / FPS)

/* ---- Game rule constants -------------------------------------------- */
#define START_LIVES        3
#define EXTRA_LIFE_SCORE   10000   /* extra life at 10k, 20k, ...        */
#define MAX_LEVEL          3
#define MAX_HIGHSCORES     5
#define NAME_LEN           3       /* 3 letters + '\0'                   */
#define MAX_POPUPS         4       /* simultaneous floating score popups */

/* ---- Directions ------------------------------------------------------ */
typedef enum { DIR_NONE = 0, DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT } Dir;

/* ---- Tile types ------------------------------------------------------ */
typedef enum {
    TILE_EMPTY = 0,
    TILE_WALL,
    TILE_DOT,        /* small dot  (+10) */
    TILE_POWER,      /* power pellet (+50) */
    TILE_DOOR,       /* one-way ghost-house door (only eyes may pass) */
    TILE_HOUSE,      /* inside the ghost house */
    TILE_TUNNEL      /* side tunnel (teleport) */
} TileType;

/* ---- Ghosts ---------------------------------------------------------- */
typedef enum { GHOST_BLINKY = 0, GHOST_PINKY, GHOST_INKY, GHOST_CLYDE, GHOST_COUNT } GhostType;

typedef enum {
    GHOST_SCATTER = 0,   /* patrol / scatter mode   */
    GHOST_CHASE,         /* chase mode             */
    GHOST_FRIGHTENED,    /* frightened (dark blue, slowed, fleeing) */
    GHOST_EYES           /* eaten: eyes flying back to the house */
} GhostState;

/* ---- Game flow states ------------------------------------------------ */
typedef enum {
    STATE_TITLE = 0,     /* title menu (character intro + controls) */
    STATE_READY,         /* "READY!" countdown + opening melody     */
    STATE_PLAYING,       /* in play                                 */
    STATE_PAUSED,        /* paused with P                           */
    STATE_DYING,         /* death animation                         */
    STATE_LEVEL_CLEAR,   /* level cleared                           */
    STATE_GAME_OVER,     /* game over                               */
    STATE_NAME_ENTRY     /* 3-letter high-score name entry          */
} GameState;

/* ---- Bonus fruit ----------------------------------------------------- */
typedef enum { FRUIT_NONE = 0, FRUIT_CHERRY, FRUIT_STRAWBERRY, FRUIT_ORANGE } FruitType;

/* ---- Shared data structures ------------------------------------------ */
typedef struct {
    char name[NAME_LEN + 1];   /* 3 letters + '\0' */
    int  score;
} HighscoreEntry;

typedef struct {
    HighscoreEntry list[MAX_HIGHSCORES];
    int count;                 /* number of valid entries (<= MAX_HIGHSCORES) */
} Highscore;

/* A floating "+200" style score popup shown when a ghost is eaten. */
typedef struct {
    int col, row;      /* tile position where it appears */
    int points;        /* points to display */
    int framesLeft;    /* remaining lifetime in frames */
} FloatingScore;

#endif /* GAME_TYPES_H */
