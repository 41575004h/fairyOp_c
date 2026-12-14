/*
 * entity.c - Pac-Man and ghost logic. Implemented by member C (feature/entity-ai).
 * Author: Justin_Chien <41575013h@gapps.ntnu.edu.tw>
 *
 * Movement model (shared by Pac-Man and ghosts):
 *   (col,row) is the tile the entity occupies; subX/subY in [-0.5, +0.5) is
 *   the SIGNED offset from the CENTRE of that tile (0.0f = dead centre).
 *   Pixel position for rendering (matches ui.c exactly):
 *       x = (col + subX) * TILE_PX + TILE_PX/2
 *       y = (row + subY) * TILE_PX + TILE_PX/2
 *   Movement is signed: sub += DX[dir]*speed. When |sub| crosses 0.5 the tile
 *   advances (col++ / col-- etc.) and sub wraps by -1.0 / +1.0, which is
 *   pixel-continuous: (col + 0.5) == (col + 1 - 0.5). The side tunnel wrap is
 *   applied after every carry (Map_TunnelWrap).
 *   Direction is only re-decided near a tile centre (within CENTER_EPS).
 *
 * Note on houseTimer: while a ghost is inside the ghost house it counts down
 * to its release; once outside, the same field is reused as the scatter/chase
 * mode countdown (see UpdateGhost). This keeps the Ghost struct unchanged.
 */
#include "entity.h"
#include <stdlib.h>
#include <math.h>

/* ---- Tuning constants -------------------------------------------------- */
#define PAC_SPEED        0.075f         /* tiles per frame (~4.5 tiles/s)    */
#define GHOST_SPEED      0.06f          /* base tiles per frame (~3.6 tiles/s)*/
#define GHOST_LEVEL_STEP 0.10f          /* +10% ghost speed per level above 1*/
#define EYES_MULT        2.0f           /* eyes return at double speed       */
#define FRIGHT_MULT      0.5f           /* frightened ghosts move at half    */
#define CENTER_EPS       0.075f         /* tile-centre capture window (>= step)*/
#define SCATTER_FRAMES   (7  * FPS)     /* patrol phase length               */
#define CHASE_FRAMES     (20 * FPS)     /* chase phase length                */
#define PINKY_AHEAD      4              /* tiles Pinky aims ahead of Pac-Man */
#define INKY_AHEAD       2              /* tiles Inky uses for the pincer    */
#define CLYDE_FLEE_DIST  8              /* Clyde bails out within this range */
#define REVIVE_RELEASE   30             /* frames an eaten ghost bobs before */
                                        /* re-entering play                  */
#define FLASH_FRAMES     (2 * FPS)      /* last-2-seconds frightened flash   */

/* Direction vectors indexed by Dir (DIR_NONE, UP, DOWN, LEFT, RIGHT). */
static const int DX[5] = { 0,  0, 0, -1,  1 };
static const int DY[5] = { 0, -1, 1,  0,  0 };

/* ---- Small helpers ------------------------------------------------------ */

static bool IsOpposite(Dir a, Dir b)
{
    return (a == DIR_UP && b == DIR_DOWN) || (a == DIR_DOWN && b == DIR_UP) ||
           (a == DIR_LEFT && b == DIR_RIGHT) || (a == DIR_RIGHT && b == DIR_LEFT);
}

static int Manhattan(int c1, int r1, int c2, int r2)
{
    int dc = c1 - c2, dr = r1 - r2;
    return (dc < 0 ? -dc : dc) + (dr < 0 ? -dr : dr);
}

/* Ghost speed for the current level (ghosts get 10% faster per level). */
static float GhostBaseSpeed(int level)
{
    return GHOST_SPEED * (1.0f + GHOST_LEVEL_STEP * (level - 1));
}

/* Locate the ghost-house door and interior centre by scanning the maze.
 * Falls back to classic-ish defaults when those tiles are not found. */
static void FindHouse(const Maze *m, int *doorCol, int *doorRow,
                      int *houseCol, int *houseRow)
{
    int dc = -1, dr = -1, sumC = 0, sumR = 0, n = 0;
    for (int r = 0; r < MAZE_ROWS; r++) {
        for (int c = 0; c < MAZE_COLS; c++) {
            TileType t = m->grid[r][c];
            if (t == TILE_DOOR && dc < 0) { dc = c; dr = r; }
            if (t == TILE_HOUSE) { sumC += c; sumR += r; n++; }
        }
    }
    *doorCol = (dc >= 0) ? dc : 13;
    *doorRow = (dr >= 0) ? dr : 14;
    if (n > 0) { *houseCol = sumC / n; *houseRow = sumR / n; }
    else       { *houseCol = 13; *houseRow = 16; }
}

/* Find a walkable start tile near (wantCol,wantRow): try the wanted tile and
 * its immediate neighbours first, then fall back to a full-maze scan. */
static void FindStart(const Maze *m, int wantCol, int wantRow, bool isGhost,
                      int *outCol, int *outRow)
{
    static const int OFF[][2] = {
        {0,0},{1,0},{-1,0},{0,1},{0,-1},{1,1},{-1,1},{1,-1},{-1,-1},
        {2,0},{-2,0},{0,2},{0,-2}
    };
    for (unsigned i = 0; i < sizeof OFF / sizeof OFF[0]; i++) {
        int c = wantCol + OFF[i][0], r = wantRow + OFF[i][1];
        if (c >= 0 && c < MAZE_COLS && r >= 0 && r < MAZE_ROWS &&
            Map_Walkable(m, c, r, isGhost)) {
            *outCol = c; *outRow = r;
            return;
        }
    }
    for (int r = 0; r < MAZE_ROWS; r++)
        for (int c = 0; c < MAZE_COLS; c++)
            if (Map_Walkable(m, c, r, isGhost)) { *outCol = c; *outRow = r; return; }
    *outCol = wantCol; *outRow = wantRow; /* give up: keep the wanted tile */
}

/* ---- Pac-Man ------------------------------------------------------------- */

static void UpdatePacman(Entities *e, Maze *m, Dir input)
{
    Pacman *p = &e->p;

    /* Death spin: animate only, no movement. */
    if (p->deathFrame > 0) {
        p->deathFrame = (p->deathFrame + 1) % 8;
        return;
    }
    if (!p->alive) return;

    /* Pre-input turn buffering: remember the pressed direction so an early
     * press is not lost. nextDir is NEVER cleared when the key is released,
     * so a queued turn survives until it can legally be applied at the next
     * intersection where it is walkable. */
    if (input != DIR_NONE) p->nextDir = input;

    /* 180-degree instant reversal anywhere in the corridor: simply flip dir.
     * sub is untouched, so the sprite's pixel position does not change and
     * the movement reverses smoothly. No walkability check is needed: the
     * tile behind is the one we just came from. */
    if (p->nextDir != DIR_NONE && p->dir != DIR_NONE &&
        IsOpposite(p->nextDir, p->dir)) {
        p->dir = p->nextDir;
    }

    /* Tile-centre window: within CENTER_EPS of the tile centre. Because the
     * per-frame step (PAC_SPEED) is <= CENTER_EPS, the centre crossing is
     * always captured within one frame, so turns are never missed. */
    if (fabs(p->subX) <= CENTER_EPS && fabs(p->subY) <= CENTER_EPS) {
        /* Queued turn: apply it only when the queued direction is a legal
         * perpendicular move from this tile. Snap to the corridor centre,
         * set dir, and ONLY THEN consume nextDir. If it is not walkable
         * here, nextDir is kept for the next intersection. */
        if (p->nextDir != DIR_NONE && p->nextDir != p->dir &&
            Map_Walkable(m, p->col + DX[p->nextDir],
                             p->row + DY[p->nextDir], false)) {
            p->subX = p->subY = 0.0f;   /* align to corridor centre */
            p->dir = p->nextDir;
            p->nextDir = DIR_NONE;      /* consume only after applying */
        }
        /* Facing a wall: stop here but keep facing it (mouth stays visible). */
        if (p->dir != DIR_NONE &&
            !Map_Walkable(m, p->col + DX[p->dir], p->row + DY[p->dir], false)) {
            p->subX = p->subY = 0.0f;   /* sit exactly at the tile centre */
            p->mouthPhase = 1;          /* slightly open at wall */
            return;
        }
    }

    if (p->dir != DIR_NONE) {
        /* Signed movement: sub advances toward the direction of travel. */
        p->subX += DX[p->dir] * PAC_SPEED;
        p->subY += DY[p->dir] * PAC_SPEED;
        /* Carry into the next tile when the tile border (+/-0.5) is crossed.
         * The wrap is pixel-continuous, so the sprite never teleports. */
        if (p->subX >= 0.5f)  { p->col++; p->subX -= 1.0f; }
        if (p->subX <= -0.5f) { p->col--; p->subX += 1.0f; }
        if (p->subY >= 0.5f)  { p->row++; p->subY -= 1.0f; }
        if (p->subY <= -0.5f) { p->row--; p->subY += 1.0f; }
        Map_TunnelWrap(m, &p->col, &p->row);
        p->mouthPhase = (p->mouthPhase + 1) % 4;   /* chomp while moving */
    } else {
        p->mouthPhase = 1;                          /* slightly open at wall */
    }
}

/* ---- Ghost house --------------------------------------------------------- */

/* Bob up and down inside the house while waiting for release. Smooth
 * ping-pong within the [-0.5, +0.5) sub range (0 = house-tile centre). */
static void BobInHouse(Ghost *g)
{
    g->subY += (g->dir == DIR_UP) ? -0.02f : 0.02f;
    if (g->subY <= -0.4f) { g->subY = -0.4f; g->dir = DIR_DOWN; }
    else if (g->subY >= 0.4f) { g->subY = 0.4f; g->dir = DIR_UP; }
}

/* Place a released ghost on the house door tile, facing out (UP). */
static void ReleaseFromHouse(const Maze *m, Ghost *g)
{
    int doorCol, doorRow, houseCol, houseRow;
    FindHouse(m, &doorCol, &doorRow, &houseCol, &houseRow);
    g->inHouse = false;
    g->col = doorCol;
    g->row = doorRow;
    g->subX = g->subY = 0.0f;
    g->dir = DIR_UP;
    /* Keep the frightened state if a power pellet was eaten while this ghost
     * was still waiting inside the house; otherwise start in scatter. */
    g->state = (g->frightFrames > 0) ? GHOST_FRIGHTENED : GHOST_SCATTER;
    g->houseTimer = SCATTER_FRAMES;   /* houseTimer now counts the mode phase */
}

/* ---- Ghost AI ------------------------------------------------------------ */

/* Scatter corners (classic): Blinky top-right, Pinky top-left,
 * Inky bottom-right, Clyde bottom-left. */
static void ScatterCorner(const Ghost *g, int *tc, int *tr)
{
    switch (g->type) {
    case GHOST_BLINKY: *tc = MAZE_COLS - 3; *tr = 0;              break;
    case GHOST_PINKY:  *tc = 2;            *tr = 0;              break;
    case GHOST_INKY:   *tc = MAZE_COLS - 1; *tr = MAZE_ROWS - 1; break;
    default:           *tc = 0;            *tr = MAZE_ROWS - 1;  break; /* CLYDE */
    }
}

/* Chase target for the current ghost, honouring its personality. */
static void ChaseTarget(const Entities *e, const Ghost *g, int *tc, int *tr)
{
    const Pacman *p = &e->p;
    switch (g->type) {
    case GHOST_BLINKY:                       /* direct chase */
        *tc = p->col; *tr = p->row;
        break;
    case GHOST_PINKY:                        /* aim ahead of Pac-Man */
        *tc = p->col + DX[p->dir] * PINKY_AHEAD;
        *tr = p->row + DY[p->dir] * PINKY_AHEAD;
        break;
    case GHOST_INKY: {                       /* pincer via Blinky */
        const Ghost *b = &e->g[GHOST_BLINKY];
        int ax = p->col + DX[p->dir] * INKY_AHEAD;
        int ay = p->row + DY[p->dir] * INKY_AHEAD;
        *tc = ax + (ax - b->col);
        *tr = ay + (ay - b->row);
        break;
    }
    default:                                 /* CLYDE: chase far, flee near */
        if (Manhattan(g->col, g->row, p->col, p->row) > CLYDE_FLEE_DIST) {
            *tc = p->col; *tr = p->row;
        } else {
            ScatterCorner(g, tc, tr);
        }
        break;
    }
}

/* Eyes always head for the house: the door while outside, the centre once
 * they are on a door/house tile. */
static void EyesTarget(const Maze *m, const Ghost *g, int *tc, int *tr)
{
    int doorCol, doorRow, houseCol, houseRow;
    FindHouse(m, &doorCol, &doorRow, &houseCol, &houseRow);
    TileType t = Map_Tile(m, g->col, g->row);
    if (t == TILE_DOOR || t == TILE_HOUSE) { *tc = houseCol; *tr = houseRow; }
    else                                  { *tc = doorCol;  *tr = doorRow;  }
}

/* Pick the next direction at a tile centre: never reverse (except eyes, and
 * the instant a ghost turns frightened), avoid walls, and greedily take the
 * option that minimises Manhattan distance to the target. Ties break in the
 * fixed order UP, DOWN, LEFT, RIGHT. Frightened ghosts pick at random. */
static Dir ChooseDir(const Maze *m, const Ghost *g,
                     int tc, int tr, bool randomFlee)
{
    static const Dir ORDER[4] = { DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT };
    Dir best = DIR_NONE;
    int bestDist = 0;

    if (randomFlee) {
        Dir opts[4]; int n = 0;
        for (int i = 0; i < 4; i++) {
            Dir d = ORDER[i];
            if (g->dir != DIR_NONE && IsOpposite(d, g->dir)) continue;
            if (Map_Walkable(m, g->col + DX[d], g->row + DY[d], true))
                opts[n++] = d;
        }
        if (n == 0) return DIR_NONE;
        return opts[rand() % n];
    }

    for (int i = 0; i < 4; i++) {
        Dir d = ORDER[i];
        if (g->state != GHOST_EYES && g->dir != DIR_NONE &&
            IsOpposite(d, g->dir)) continue;               /* no 180 turns */
        if (!Map_Walkable(m, g->col + DX[d], g->row + DY[d], true)) continue;
        int dist = Manhattan(g->col + DX[d], g->row + DY[d], tc, tr);
        if (best == DIR_NONE || dist < bestDist) { best = d; bestDist = dist; }
    }
    return best;
}

static void UpdateGhost(Entities *e, Maze *m, Ghost *g, int level)
{
    /* Waiting inside the house: bob until the release timer expires. */
    if (g->inHouse) {
        if (--g->houseTimer <= 0) ReleaseFromHouse(m, g);
        else BobInHouse(g);
        return;
    }

    /* Frightened countdown (also drives the UI flash in its last 2 s). */
    if (g->frightFrames > 0) {
        g->frightFrames--;
        if (g->frightFrames == 0) {
            g->state = GHOST_SCATTER;
            g->houseTimer = SCATTER_FRAMES;
        }
    }

    /* Scatter/chase alternation (houseTimer reused as the mode countdown). */
    if (g->state != GHOST_EYES && g->state != GHOST_FRIGHTENED) {
        if (--g->houseTimer <= 0) {
            g->state = (g->state == GHOST_SCATTER) ? GHOST_CHASE : GHOST_SCATTER;
            g->houseTimer = (g->state == GHOST_SCATTER) ? SCATTER_FRAMES
                                                        : CHASE_FRAMES;
        }
    }

    /* Speed: level scaling, then state modifiers. */
    float speed = GhostBaseSpeed(level);
    if (g->state == GHOST_FRIGHTENED) speed *= FRIGHT_MULT;
    else if (g->state == GHOST_EYES)  speed *= EYES_MULT;

    /* Target selection. */
    int tc, tr;
    if (g->state == GHOST_EYES)       EyesTarget(m, g, &tc, &tr);
    else if (g->state == GHOST_SCATTER) ScatterCorner(g, &tc, &tr);
    else                              ChaseTarget(e, g, &tc, &tr);

    /* Move; re-decide direction only near tile centres. The tolerance window
     * (CENTER_EPS >= per-frame step) guarantees the centre crossing is always
     * caught within one frame, so ghosts never twitch or skip decision
     * points, in every state (house exit, chase, frightened, eyes-return). */
    if (fabs(g->subX) <= CENTER_EPS && fabs(g->subY) <= CENTER_EPS) {
        g->subX = g->subY = 0.0f;   /* snap to the tile centre */
        Dir d = ChooseDir(m, g, tc, tr, g->state == GHOST_FRIGHTENED);
        if (d != DIR_NONE) g->dir = d;
        else if (g->state == GHOST_EYES) {
            /* Revived at the house centre: go back to the house and bob. */
            int doorCol, doorRow, houseCol, houseRow;
            FindHouse(m, &doorCol, &doorRow, &houseCol, &houseRow);
            if (g->col == houseCol && g->row == houseRow) {
                g->inHouse = true;
                g->houseTimer = REVIVE_RELEASE;
                g->state = GHOST_SCATTER;
                g->subX = g->subY = 0.0f;
                g->dir = DIR_UP;
                return;
            }
        }
    }

    if (g->dir != DIR_NONE) {
        /* Signed movement on the same basis as Pac-Man (0 = tile centre). */
        g->subX += DX[g->dir] * speed;
        g->subY += DY[g->dir] * speed;
        /* Pixel-continuous carry at the tile border (+/-0.5). */
        if (g->subX >= 0.5f)  { g->col++; g->subX -= 1.0f; }
        if (g->subX <= -0.5f) { g->col--; g->subX += 1.0f; }
        if (g->subY >= 0.5f)  { g->row++; g->subY -= 1.0f; }
        if (g->subY <= -0.5f) { g->row--; g->subY += 1.0f; }
        Map_TunnelWrap(m, &g->col, &g->row);
    }
}

/* ---- Public API ---------------------------------------------------------- */

void Entities_Init(Entities *e, const Maze *m)
{
    int doorCol, doorRow, houseCol, houseRow;
    FindHouse(m, &doorCol, &doorRow, &houseCol, &houseRow);

    /* Pac-Man: classic start tile below the ghost house. */
    FindStart(m, 13, 23, false, &e->p.col, &e->p.row);
    e->p.subX = e->p.subY = 0.0f;
    e->p.dir = DIR_LEFT;
    e->p.nextDir = DIR_NONE;
    e->p.mouthPhase = 0;
    e->p.deathFrame = 0;
    e->p.alive = true;

    /* Blinky starts outside the house, just above the door. */
    Ghost *b = &e->g[GHOST_BLINKY];
    b->type = GHOST_BLINKY;
    FindStart(m, doorCol, doorRow - 1, true, &b->col, &b->row);
    b->subX = b->subY = 0.0f;
    b->dir = DIR_LEFT;
    b->state = GHOST_SCATTER;
    b->frightFrames = 0;
    b->houseTimer = SCATTER_FRAMES;
    b->inHouse = false;

    /* Pinky / Inky / Clyde wait inside the house with staggered release:
     * 2 s / 4 s / 6 s after the round starts, so all four ghosts appear. */
    static const int REL[3]       = { 120, 240, 360 };
    static const int HOUSE_OFF[3] = { 0, -2, 2 };
    for (int i = 1; i < GHOST_COUNT; i++) {
        Ghost *g = &e->g[i];
        g->type = (GhostType)i;
        FindStart(m, houseCol + HOUSE_OFF[i - 1], houseRow, true,
                  &g->col, &g->row);
        g->subX = g->subY = 0.0f;
        g->dir = DIR_UP;
        g->state = GHOST_SCATTER;
        g->frightFrames = 0;
        g->houseTimer = REL[i - 1];
        g->inHouse = true;
    }

    e->powerFrames = 0;
    e->combo = 0;
}

void Entities_ResetPositions(Entities *e)
{
    /* This signature has no maze access (fixed by entity.h), so use the same
     * classic defaults FindHouse() falls back to. Entities_Init() re-validates
     * positions against the real maze at game / level start. */
    e->p.col = 13; e->p.row = 23;
    e->p.subX = e->p.subY = 0.0f;
    e->p.dir = DIR_LEFT;
    e->p.nextDir = DIR_NONE;
    e->p.mouthPhase = 0;
    e->p.deathFrame = 0;
    e->p.alive = true;

    static const int GCOL[GHOST_COUNT] = { 13, 13, 11, 15 };
    static const int GROW[GHOST_COUNT] = { 13, 16, 16, 16 };
    static const int REL[GHOST_COUNT]  = { 0, 120, 240, 360 };
    for (int i = 0; i < GHOST_COUNT; i++) {
        Ghost *g = &e->g[i];
        g->col = GCOL[i];
        g->row = GROW[i];
        g->subX = g->subY = 0.0f;
        g->dir = (i == GHOST_BLINKY) ? DIR_LEFT : DIR_UP;
        g->state = GHOST_SCATTER;
        g->frightFrames = 0;
        g->houseTimer = (i == GHOST_BLINKY) ? SCATTER_FRAMES : REL[i];
        g->inHouse = (i != GHOST_BLINKY);
    }

    e->powerFrames = 0;
    e->combo = 0;
}

void Entities_Update(Entities *e, const Maze *m, Dir input, int level)
{
    /* Map_TunnelWrap() is declared with a non-const Maze* even though it only
     * rewrites coordinates. The maze is owned by the caller (Game) and is not
     * truly const here, so we cast once at this boundary and keep the rest of
     * the file working on a plain Maze*. */
    Maze *mz = (Maze *)m;

    if (e->powerFrames > 0) e->powerFrames--;
    UpdatePacman(e, mz, input);
    for (int i = 0; i < GHOST_COUNT; i++)
        UpdateGhost(e, mz, &e->g[i], level);
}

void Entities_PowerPellet(Entities *e, int level)
{
    /* Level-scaled duration: 10 s / 8 s / 6 s for levels 1~3. */
    int frames = (10 - 2 * (level - 1)) * FPS;
    e->powerFrames = frames;
    e->combo = 0;

    for (int i = 0; i < GHOST_COUNT; i++) {
        Ghost *g = &e->g[i];
        if (g->state == GHOST_EYES) continue;   /* eyes are unaffected */
        /* Ghosts still waiting in the house also turn frightened; they keep
         * the state when released (see ReleaseFromHouse). */

        /* Classic instant reversal: in the signed-sub basis this is just a
         * dir flip. sub is untouched, so the sprite's pixel position does not
         * change and the ghost smoothly walks back the way it came. */
        if (g->dir == DIR_UP) g->dir = DIR_DOWN;
        else if (g->dir == DIR_DOWN) g->dir = DIR_UP;
        else if (g->dir == DIR_LEFT) g->dir = DIR_RIGHT;
        else if (g->dir == DIR_RIGHT) g->dir = DIR_LEFT;

        g->state = GHOST_FRIGHTENED;
        g->frightFrames = frames;
    }
}

int Entities_Collision(Entities *e, int *points)
{
    *points = 0;
    if (!e->p.alive || e->p.deathFrame > 0) return -1;

    for (int i = 0; i < GHOST_COUNT; i++) {
        Ghost *g = &e->g[i];
        if (g->inHouse || g->col != e->p.col || g->row != e->p.row)
            continue;

        if (g->state == GHOST_FRIGHTENED) {
            /* Combo scoring 200 -> 400 -> 800 -> 1600. */
            *points = 200 << (e->combo > 3 ? 3 : e->combo);
            e->combo++;
            g->state = GHOST_EYES;
            g->frightFrames = 0;
            g->subX = g->subY = 0.0f;
            return 0;
        }
        if (g->state != GHOST_EYES) {
            e->p.alive = false;
            e->p.deathFrame = 1;   /* start the death spin */
            return 1;
        }
    }
    return -1;
}
