/*
 * ui.h - GDI double-buffered rendering and the high-score table.
 * Implemented by member D (feature/ui-audio) in ui.c.
 *
 * Responsibilities (see AGENTS.md):
 *   - classic arcade look: blue-neon maze, dots, flashing power pellets
 *   - Pac-Man mouth direction + death animation, ghost sprites (frightened /
 *     flashing / eyes-returning), fruit, HUD, floating score popups
 *   - title / READY! / pause / game-over / name-entry screens
 *   - highscore.txt load / save / insert (top 5)
 *
 * All draw functions take const pointers (read-only) and render into the
 * back buffer; UI_Render presents the finished frame (no flicker).
 */
#ifndef UI_H
#define UI_H

#include <windows.h>
#include "game_types.h"
#include "game.h"

/* ---- Lifecycle ------------------------------------------------------ */
void UI_Init(HWND hwnd);       /* create back-buffer DC + bitmap sized to window */
void UI_Shutdown(void);        /* release GDI resources */

/* ---- Frame ---------------------------------------------------------- */
/* Draw the entire current frame (maze, entities, HUD, overlays) into the
 * back buffer and blit it to the window. Call once per tick. */
void UI_Render(const Game *g);

/* Blit the finished back buffer onto an arbitrary destination DC. Used by
 * the WM_PAINT handler in main.c so exposed window areas are repainted from
 * the back buffer instead of flashing the black class brush. */
void UI_Present(HWND hwnd, HDC dstDC);

/* ---- Individual pieces (also usable to compose a frame) ------------- */
void UI_DrawMaze(const Game *g);
void UI_DrawPacman(const Pacman *p);
void UI_DrawGhost(const Ghost *g);
void UI_DrawFruit(const Maze *m);
void UI_DrawHud(const Game *g);
void UI_DrawPopups(const Game *g);

/* ---- Overlay screens ------------------------------------------------ */
void UI_DrawTitle(const Game *g);      /* character intro + controls */
void UI_DrawReady(void);               /* "READY!" */
void UI_DrawPause(void);               /* pause overlay */
void UI_DrawGameOver(const Game *g);
void UI_DrawNameEntry(const Game *g);  /* 3-letter name entry */

/* ---- High-score persistence (highscore.txt) ------------------------- */
void Highscore_Load(Highscore *hs);
void Highscore_Save(const Highscore *hs);
bool Highscore_IsTop5(const Highscore *hs, int score);
void Highscore_Insert(Highscore *hs, const char name[NAME_LEN + 1], int score);

#endif /* UI_H */
