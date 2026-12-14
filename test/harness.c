/* Headless diagnostic harness: simulates ghost movement without Win32.
 * Build: gcc -std=c11 -O2 -Isrc test/harness.c src/entity.c src/map.c
 *        -o test\harness.exe -lm
 * (entity.c may call map.h only; no ui/audio/main dependencies.) */
#include <stdio.h>
#include <math.h>
#include "entity.h"

static int failures = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
    else         { printf("ok:   %s\n", msg); } \
} while (0)

#define RUN_FRAMES 3600          /* 60 s of normal play */
#define WINDOW     600           /* trap-detection window (10 s) */

int main(void)
{
    Maze m;
    Entities e;
    Map_Init(&m, 1);
    Entities_Init(&e, &m);

    /* Per-ghost ring buffer of visited tiles for trap detection. */
    static int hist[GHOST_COUNT][WINDOW];
    for (int i = 0; i < GHOST_COUNT; i++)
        for (int j = 0; j < WINDOW; j++)
            hist[i][j] = -1;

    printf("frame | ghost: col,row subX,subY state inHouse timer\n");
    int houseIntrusion = 0;   /* non-eyes ghost outside on door/house tile */
    for (int f = 1; f <= RUN_FRAMES; f++) {
        Entities_Update(&e, &m, DIR_NONE, 1);
        for (int i = 0; i < GHOST_COUNT; i++) {
            Ghost *g = &e.g[i];
            hist[i][f % WINDOW] = g->row * MAZE_COLS + g->col;
            if (g->state != GHOST_EYES && !g->inHouse) {
                TileType t = Map_Tile(&m, g->col, g->row);
                if (t == TILE_DOOR || t == TILE_HOUSE) houseIntrusion++;
            }
        }
        if (f % 300 == 0) {
            printf("f=%4d |", f);
            for (int i = 0; i < GHOST_COUNT; i++) {
                Ghost *g = &e.g[i];
                printf("  g%d:(%2d,%2d) s%d H%d T%d",
                       i, g->col, g->row, g->state,
                       g->inHouse ? 1 : 0, g->houseTimer);
            }
            printf("\n");
        }
    }

    printf("\n-- final positions --\n");
    for (int i = 0; i < GHOST_COUNT; i++) {
        Ghost *g = &e.g[i];
        printf("g%d: (%d,%d) dir=%d state=%d inHouse=%d timer=%d\n",
               i, g->col, g->row, g->dir, g->state, g->inHouse, g->houseTimer);
    }
    CHECK(houseIntrusion == 0, "no non-eyes ghost enters door/house (60 s)");

    /* Every ghost must have left the house (release 2/4/6 s). */
    int allOut = 1;
    for (int i = 0; i < GHOST_COUNT; i++)
        if (e.g[i].inHouse) allOut = 0;
    CHECK(allOut, "all 4 ghosts outside the house after 60 s");

    /* Trap detection: a healthy ghost visits many distinct tiles in the
     * last WINDOW frames; fewer than 4 means it is stuck/oscillating. */
    for (int i = 0; i < GHOST_COUNT; i++) {
        int distinct = 0;
        for (int j = 0; j < WINDOW; j++) {
            if (hist[i][j] < 0) continue;
            int dup = 0;
            for (int k = 0; k < j; k++)
                if (hist[i][k] == hist[i][j]) { dup = 1; break; }
            if (!dup) distinct++;
        }
        printf("g%d distinct tiles in last %d frames: %d\n", i, WINDOW, distinct);
        CHECK(distinct >= 4, "ghost is not trapped in a dead end");
    }

    /* ---- Eyes / revive phase ------------------------------------------ */
    /* Force each ghost into eyes state where it stands; it must fly back to
     * the house centre, revive, and walk out again. */
    for (int i = 0; i < GHOST_COUNT; i++) {
        Ghost *g = &e.g[i];
        g->state = GHOST_EYES;
        g->frightFrames = 0;
        g->inHouse = false;
        g->subX = g->subY = 0.0f;
        g->decided = false;
        g->stuckFrames = 0;
        g->prevCol = g->col;
        g->prevRow = g->row;

        int sawEyes = 0, sawRevive = 0, sawOutAgain = 0;
        for (int f = 0; f < 1800; f++) {
            Entities_Update(&e, &m, DIR_NONE, 1);
            if (g->state == GHOST_EYES) sawEyes = 1;
            if (sawEyes && g->inHouse) sawRevive = 1;
            if (sawRevive && !g->inHouse && g->state != GHOST_EYES) {
                sawOutAgain = 1;
                break;
            }
        }
        printf("g%d eyes test: (%d,%d) state=%d inHouse=%d frames used\n",
               i, g->col, g->row, g->state, g->inHouse);
        CHECK(sawEyes,     "eyes ghost travels after being eaten");
        CHECK(sawRevive,   "eyes ghost reaches house centre and revives");
        CHECK(sawOutAgain, "revived ghost walks back out of the house");
    }

    printf("\n%s (%d failure%s)\n", failures ? "FAILURES" : "ALL CHECKS PASSED",
           failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}