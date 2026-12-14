/*
 * main.c - Win32 window, fixed 60 FPS main loop, keyboard input and the game
 *          state machine. Owner: team lead (main branch).
 *
 * Integrates the member modules:
 *   map.c    (B) - maze, dots, fruit
 *   entity.c (C) - Pac-Man + ghosts
 *   ui.c     (D) - GDI rendering + high scores
 *   audio.c  (D) - 8-bit sound
 *
 * Build: see Makefile (gcc ... -lgdi32 -lwinmm).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include "game.h"
#include "ui.h"
#include "audio.h"

static Game g_game;
static HWND g_hwnd;
static bool g_running = true;

/* ---- Input ---------------------------------------------------------- */

/* Currently held direction (arrows + WASD); DIR_NONE when nothing held. */
static Dir PollDirection(void)
{
    if (GetAsyncKeyState(VK_UP)    & 0x8000) return DIR_UP;
    if (GetAsyncKeyState(VK_DOWN)  & 0x8000) return DIR_DOWN;
    if (GetAsyncKeyState(VK_LEFT)  & 0x8000) return DIR_LEFT;
    if (GetAsyncKeyState(VK_RIGHT) & 0x8000) return DIR_RIGHT;
    if (GetAsyncKeyState('W') & 0x8000) return DIR_UP;
    if (GetAsyncKeyState('S') & 0x8000) return DIR_DOWN;
    if (GetAsyncKeyState('A') & 0x8000) return DIR_LEFT;
    if (GetAsyncKeyState('D') & 0x8000) return DIR_RIGHT;
    return DIR_NONE;
}

/* Add a floating score popup (e.g. "+200" when a ghost is eaten). */
static void AddPopup(Game *g, int points, int col, int row)
{
    for (int i = 0; i < MAX_POPUPS; i++) {
        if (g->popups[i].framesLeft <= 0) {
            g->popups[i].col = col;
            g->popups[i].row = row;
            g->popups[i].points = points;
            g->popups[i].framesLeft = FPS; /* ~1 second */
            return;
        }
    }
}

/* ---- Window procedure ---------------------------------------------- */
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_KEYDOWN:
        switch (wp) {
        case 'P': /* toggle pause */
            if (g_game.state == STATE_PLAYING) g_game.state = STATE_PAUSED;
            else if (g_game.state == STATE_PAUSED) g_game.state = STATE_PLAYING;
            return 0;
        case VK_RETURN: /* start from title */
            if (g_game.state == STATE_TITLE) {
                g_game.state = STATE_READY;
                g_game.stateTimer = FPS + FPS / 2; /* 1.5 s READY! */
                Audio_Melody(MELODY_OPENING);
            }
            return 0;
        }
        return 0;

    case WM_CHAR: /* 3-letter name entry */
        if (g_game.state == STATE_NAME_ENTRY) {
            char c = (char)wp;
            if (c >= 'A' && c <= 'Z') {
                g_game.nameInput[g_game.nameCursor] = c;
                if (g_game.nameCursor < NAME_LEN - 1) g_game.nameCursor++;
            } else if (c == '\b' && g_game.nameCursor > 0) {
                g_game.nameInput[--g_game.nameCursor] = '\0';
            } else if (c == '\r' || c == '\n') {
                g_game.nameInput[g_game.nameCursor] = '\0';
                Highscore_Insert(&g_game.highscores, g_game.nameInput, g_game.score);
                Highscore_Save(&g_game.highscores);
                g_game.state = STATE_GAME_OVER; /* show final board */
            }
            return 0;
        }
        return 0;

    case WM_ERASEBKGND:
        /* Never let the class brush (black) flash over the frame: the
         * back buffer is blitted in WM_PAINT instead. */
        return 1;

    case WM_PAINT: {
        /* Repaint exposed areas straight from the finished back buffer. */
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        UI_Present(hwnd, dc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_DESTROY:
        g_running = false;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

/* ---- Game state ------------------------------------------------------ */
void Game_Init(Game *g)
{
    ZeroMemory(g, sizeof(*g));
    g->lives = START_LIVES;
    g->level = 1;
    g->score = 0;
    g->nextExtraLife = EXTRA_LIFE_SCORE;
    g->state = STATE_TITLE;
    Highscore_Load(&g->highscores);
    Map_Init(&g->maze, g->level);
    Entities_Init(&g->ents, &g->maze);
}

/* Advance the whole game one frame. `input` is the currently held direction. */
void Game_Update(Game *g, Dir input)
{
    /* Tick floating score popups. */
    for (int i = 0; i < MAX_POPUPS; i++)
        if (g->popups[i].framesLeft > 0) g->popups[i].framesLeft--;

    switch (g->state) {
    case STATE_TITLE:
        break; /* waits for Enter (handled in WndProc) */

    case STATE_READY:
        if (--g->stateTimer <= 0) g->state = STATE_PLAYING;
        break;

    case STATE_PLAYING: {
        Entities_Update(&g->ents, &g->maze, input, g->level);

        /* Dot / power-pellet scoring (map.c). */
        int col = g->ents.p.col, row = g->ents.p.row;
        TileType t = Map_Tile(&g->maze, col, row);
        if (t == TILE_DOT || t == TILE_POWER) {
            int gained = Map_EatDot(&g->maze, col, row);
            g->score += gained;
            if (t == TILE_POWER) {
                Entities_PowerPellet(&g->ents, g->level);
                Audio_Play(SFX_POWER);
            } else {
                Audio_Play(SFX_WAKA);
            }
        }

        /* Bonus fruit. */
        int fg = Map_TakeFruit(&g->maze, col, row);
        if (fg > 0) { g->score += fg; Audio_Play(SFX_FRUIT); }
        Map_UpdateFruit(&g->maze);

        /* Ghost collision / combo. */
        int points = 0;
        int ev = Entities_Collision(&g->ents, &points);
        if (ev == 0) {                 /* ghost eaten */
            g->score += points;
            AddPopup(g, points, col, row);
            Audio_Play(SFX_GHOST);
        } else if (ev == 1) {          /* Pac-Man died */
            Audio_Play(SFX_DEATH);
            g->state = STATE_DYING;
            g->stateTimer = 2 * FPS;
            break;
        }

        /* Extra life. */
        if (g->score >= g->nextExtraLife) {
            g->lives++;
            g->nextExtraLife += EXTRA_LIFE_SCORE;
            Audio_Play(SFX_EXTRA);
        }

        /* Level cleared. */
        if (Map_IsCleared(&g->maze)) {
            Audio_Play(SFX_CLEAR);
            g->state = STATE_LEVEL_CLEAR;
            g->stateTimer = 2 * FPS;
        }
        break;
    }

    case STATE_PAUSED:
        break;

    case STATE_DYING:
        if (--g->stateTimer <= 0) {
            if (--g->lives <= 0) {
                if (Highscore_IsTop5(&g->highscores, g->score)) {
                    g->nameCursor = 0;
                    g->nameInput[0] = '\0';
                    g->state = STATE_NAME_ENTRY;
                } else {
                    g->state = STATE_GAME_OVER;
                }
            } else {
                Entities_ResetPositions(&g->ents, &g->maze);
                g->state = STATE_READY;
                g->stateTimer = FPS + FPS / 2; /* 1.5 s READY! */
            }
        }
        break;

    case STATE_LEVEL_CLEAR:
        if (--g->stateTimer <= 0) {
            if (g->level >= MAX_LEVEL) {
                g->state = STATE_GAME_OVER; /* finished all 3 levels */
            } else {
                g->level++;
                Map_Init(&g->maze, g->level);
                Entities_Init(&g->ents, &g->maze);
                g->state = STATE_READY;
                g->stateTimer = FPS + FPS / 2; /* 1.5 s READY! */
            }
        }
        break;

    case STATE_GAME_OVER:
    case STATE_NAME_ENTRY:
        break;
    }
}

/* ---- WinMain: window + fixed 60 FPS loop ---------------------------- */
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow)
{
    (void)hPrev; (void)lpCmd;

    WNDCLASSEX wc = {0};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = "PacManClass";
    RegisterClassEx(&wc);

    RECT rc = {0, 0, WINDOW_W, WINDOW_H};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);

    g_hwnd = CreateWindowEx(0, "PacManClass", "Pac-Man",
                            WS_OVERLAPPEDWINDOW,
                            CW_USEDEFAULT, CW_USEDEFAULT,
                            rc.right - rc.left, rc.bottom - rc.top,
                            NULL, NULL, hInst, NULL);
    if (!g_hwnd) return 1;

    Game_Init(&g_game);
    UI_Init(g_hwnd);
    Audio_Init();

    ShowWindow(g_hwnd, nShow);
    /* Force the first paint now that the back buffer exists (UI_Init done). */
    InvalidateRect(g_hwnd, NULL, TRUE);
    UpdateWindow(g_hwnd);

    /* Fixed-timestep loop locked to 60 FPS with QueryPerformanceCounter.
     * GetTickCount has ~15 ms granularity, which makes the frame cadence
     * uneven (visible stutter); QPC gives sub-millisecond deadlines.
     * One logic+render tick per 16.67 ms frame. */
    LARGE_INTEGER qpcFreq, qpcNow, qpcNext;
    QueryPerformanceFrequency(&qpcFreq);
    QueryPerformanceCounter(&qpcNow);
    const LONGLONG FRAME_TICKS = qpcFreq.QuadPart / FPS;  /* ~16.67 ms */
    qpcNext = qpcNow;
    qpcNext.QuadPart += FRAME_TICKS;

    MSG msg;
    while (g_running) {
        /* Pump all pending messages every frame so the window stays
         * responsive (repaint, close, keyboard). Without this the OS marks
         * the app "not responding" after ~5 s. Non-blocking: PeekMessage. */
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { g_running = false; break; }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        if (!g_running) break;

        /* Wait for the frame deadline: Sleep most of the way, then spin for
         * the final ~2 ms so the 16.67 ms cadence stays exact. */
        for (;;) {
            QueryPerformanceCounter(&qpcNow);
            LONGLONG remain = qpcNext.QuadPart - qpcNow.QuadPart;
            if (remain <= 0) break;
            if (remain > qpcFreq.QuadPart / 500)   /* more than 2 ms left */
                Sleep((DWORD)((remain * 1000) / qpcFreq.QuadPart) - 1);
        }
        qpcNext.QuadPart += FRAME_TICKS;
        /* Resync if we fell more than 4 frames behind (debugger, stall). */
        if (qpcNow.QuadPart - qpcNext.QuadPart > FRAME_TICKS * 4)
            qpcNext.QuadPart = qpcNow.QuadPart + FRAME_TICKS;

        Game_Update(&g_game, PollDirection());
        UI_Render(&g_game);
    }

    Audio_Shutdown();
    UI_Shutdown();
    return 0;
}
