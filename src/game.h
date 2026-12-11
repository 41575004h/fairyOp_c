/*
 * game.h - Master game state and the per-frame update entry point.
 * Implemented by the team lead (main branch) in main.c.
 *
 * main.c owns the Win32 window, the fixed 60 FPS loop, keyboard input and the
 * state machine. Game_Update orchestrates the map / entity / audio / ui modules.
 */
#ifndef GAME_H
#define GAME_H

#include "game_types.h"
#include "map.h"
#include "entity.h"

typedef struct {
    Maze        maze;
    Entities    ents;

    int         score;
    int         lives;
    int         level;            /* 1~3 */
    int         nextExtraLife;    /* award a life when score reaches this */

    GameState   state;
    int         stateTimer;       /* frames left for READY!, death pause, etc. */

    char        nameInput[NAME_LEN + 1]; /* 3-letter high-score entry */
    int         nameCursor;       /* 0~2 which letter is being edited */

    Highscore   highscores;       /* loaded from / saved to highscore.txt */
    FloatingScore popups[MAX_POPUPS];   /* floating "+200" score popups */
} Game;

/* Initialise a fresh game: load high scores, set level 1, state = TITLE. */
void Game_Init(Game *g);

/* Advance the whole game by one frame using the currently held direction.
 * Called once per tick from the main loop in main.c. */
void Game_Update(Game *g, Dir input);

#endif /* GAME_H */
