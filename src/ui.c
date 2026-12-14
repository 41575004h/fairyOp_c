/*
 * ui.c - GDI double-buffered rendering + high-score persistence.
 * Owner: member D (feature/ui-audio). Implements ui.h only.
 *
 * All drawing happens into an off-screen back buffer created in UI_Init;
 * UI_Render blits it to the window in one BitBlt, so there is no flicker.
 * Text uses a built-in 5x7 pixel font (arcade look, no font dependency).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "ui.h"

/* ---- Back buffer ------------------------------------------------------- */
static HWND    g_hwnd   = NULL;   /* window to present to */
static HDC     g_backDC = NULL;
static HBITMAP g_bmp    = NULL;
static int     g_bw = 0, g_bh = 0;
static unsigned g_frame = 0;      /* frame counter (flashing / animation) */

/* ---- Shared GDI resources (created in UI_Init) ------------------------- */
static HBRUSH g_brBlack = NULL, g_brYellow = NULL, g_brDot = NULL;
static HBRUSH g_brRed = NULL, g_brGreen = NULL, g_brOrange = NULL, g_brWhite = NULL;
static HBRUSH g_brGhost[GHOST_COUNT];   /* ghost body colours */
static HBRUSH g_brFright = NULL;        /* frightened dark blue */
static HPEN   g_penWall = NULL, g_penDoor = NULL, g_penWhite = NULL, g_penStem = NULL;
static HPEN   g_penFright = NULL;       /* dark-blue face on flashing ghosts */
static HPEN   g_penHalo = NULL;         /* soft gold positioning halo ring   */
static HPEN   g_penDir  = NULL;         /* bright yellow heading indicator   */
static HFONT  g_hudFont = NULL;         /* bold ~30px HUD font (GDI)         */
static HFONT  g_hudFontSm = NULL;       /* bold ~20px HUD font (high score)  */

/* ---- Palette (font atlas is cached per colour) -------------------------- */
enum {
    C_WHITE = 0, C_YELLOW, C_CYAN, C_RED, C_BLUE,
    C_PINK, C_ORANGE, C_GREEN, C_FRIGHT, C_GRAY, C_COUNT
};

static const COLORREF kPalette[C_COUNT] = {
    RGB(255, 255, 255),  /* white    */
    RGB(255, 255,   0),  /* yellow   */
    RGB(  0, 255, 255),  /* cyan     */
    RGB(255,   0,   0),  /* red (Blinky)   */
    RGB( 60,  60, 255),  /* maze blue*/
    RGB(255, 184, 255),  /* pink (Pinky)   */
    RGB(255, 184,  82),  /* orange (Clyde) */
    RGB( 40, 255,  40),  /* green    */
    RGB( 33,  33, 255),  /* frightened dark blue */
    RGB(130, 130, 130),  /* gray     */
};

/* ---- Pixel font: 5x7 glyphs, ASCII 32..95, stored as 7 bytes/char ------- */
/* Each byte: bits 7..3 hold the 5-pixel row (MSB = leftmost). */
static const unsigned char kFont[64][7] = {
    {0,0,0,0,0,0,0},                          /* ' ' */
    {0x04,0x04,0x04,0x04,0x04,0x00,0x04},     /* '!' */
    {0x0A,0x0A,0x00,0x00,0x00,0x00,0x00},     /* '"' */
    {0x0A,0x0A,0x1F,0x0A,0x1F,0x0A,0x0A},     /* '#' */
    {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04},     /* '$' */
    {0x11,0x12,0x04,0x08,0x11,0x21,0x11},     /* '%' */
    {0x08,0x14,0x14,0x08,0x15,0x12,0x0D},     /* '&' */
    {0x04,0x04,0x00,0x00,0x00,0x00,0x00},     /* ''' */
    {0x02,0x04,0x08,0x08,0x08,0x04,0x02},     /* '(' */
    {0x08,0x04,0x02,0x02,0x02,0x04,0x08},     /* ')' */
    {0x04,0x15,0x0E,0x1F,0x0E,0x15,0x04},     /* '*' */
    {0x00,0x04,0x04,0x1F,0x04,0x04,0x00},     /* '+' */
    {0x00,0x00,0x00,0x00,0x00,0x04,0x08},     /* ',' */
    {0x00,0x00,0x00,0x1F,0x00,0x00,0x00},     /* '-' */
    {0x00,0x00,0x00,0x00,0x00,0x04,0x04},     /* '.' */
    {0x01,0x02,0x04,0x08,0x10,0x20,0x00},     /* '/' */
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},     /* '0' */
    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},     /* '1' */
    {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F},     /* '2' */
    {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},     /* '3' */
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},     /* '4' */
    {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},     /* '5' */
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},     /* '6' */
    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},     /* '7' */
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},     /* '8' */
    {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},     /* '9' */
    {0x00,0x04,0x00,0x00,0x00,0x04,0x00},     /* ':' */
    {0x00,0x04,0x00,0x00,0x00,0x04,0x08},     /* ';' */
    {0x02,0x04,0x08,0x10,0x08,0x04,0x02},     /* '<' */
    {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00},     /* '=' */
    {0x08,0x04,0x02,0x01,0x02,0x04,0x08},     /* '>' */
    {0x0E,0x11,0x01,0x06,0x04,0x00,0x04},     /* '?' */
    {0x0E,0x11,0x17,0x15,0x16,0x10,0x0E},     /* '@' */
    {0x04,0x0A,0x11,0x11,0x1F,0x11,0x11},     /* 'A' */
    {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},     /* 'B' */
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},     /* 'C' */
    {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E},     /* 'D' */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},     /* 'E' */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},     /* 'F' */
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F},     /* 'G' */
    {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},     /* 'H' */
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},     /* 'I' */
    {0x07,0x02,0x02,0x02,0x02,0x12,0x0C},     /* 'J' */
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11},     /* 'K' */
    {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},     /* 'L' */
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11},     /* 'M' */
    {0x11,0x19,0x15,0x13,0x11,0x11,0x11},     /* 'N' */
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},     /* 'O' */
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},     /* 'P' */
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D},     /* 'Q' */
    {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},     /* 'R' */
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E},     /* 'S' */
    {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},     /* 'T' */
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E},     /* 'U' */
    {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},     /* 'V' */
    {0x11,0x11,0x11,0x15,0x15,0x1B,0x11},     /* 'W' */
    {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},     /* 'X' */
    {0x11,0x11,0x0A,0x04,0x04,0x04,0x04},     /* 'Y' */
    {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},     /* 'Z' */
    {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E},     /* '[' */
    {0x10,0x08,0x04,0x02,0x01,0x00,0x00},     /* '\' */
    {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E},     /* ']' */
    {0x04,0x0A,0x11,0x00,0x00,0x00,0x00},     /* '^' */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x1F},     /* '_' */
};

/* Font atlas: one 32bpp DIB per palette colour, 64 chars * 8px wide. */
#define ATLAS_W (64 * 8)
static HDC     g_atlasDC[C_COUNT];
static HBITMAP g_atlasBmp[C_COUNT];
static bool    g_atlasOK[C_COUNT];

static void font_build_atlases(void)
{
    for (int ci = 0; ci < C_COUNT; ci++) {
        g_atlasDC[ci]  = NULL;
        g_atlasBmp[ci] = NULL;
        g_atlasOK[ci]  = false;

        BITMAPINFO bi;
        memset(&bi, 0, sizeof(bi));
        bi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth       = ATLAS_W;
        bi.bmiHeader.biHeight      = -8;          /* top-down */
        bi.bmiHeader.biPlanes      = 1;
        bi.bmiHeader.biBitCount    = 32;
        bi.bmiHeader.biCompression = BI_RGB;

        void *bits = NULL;
        HBITMAP bmp = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
        if (!bmp || !bits) continue;

        HDC dc = CreateCompatibleDC(NULL);
        if (!dc) { DeleteObject(bmp); continue; }
        SelectObject(dc, bmp);

        COLORREF col = kPalette[ci];
        unsigned char r = GetRValue(col), g = GetGValue(col), b = GetBValue(col);
        unsigned char *px = (unsigned char *)bits;
        for (int c = 0; c < 64; c++) {
            for (int row = 0; row < 7; row++) {
                unsigned char pat = kFont[c][row];
                for (int bit = 0; bit < 5; bit++) {
                    if (pat & (0x10 >> bit)) {    /* bit 7..3 = cols 0..4 */
                        unsigned char *p = px + ((size_t)(c * 8 + bit) * 4)
                                              + (size_t)row * ATLAS_W * 4;
                        p[0] = b; p[1] = g; p[2] = r; p[3] = 0xFF;
                    }
                }
            }
        }
        g_atlasDC[ci]  = dc;
        g_atlasBmp[ci] = bmp;
        g_atlasOK[ci]  = true;
    }
}

/* ---- Text drawing -------------------------------------------------------- */

static int text_w(const char *s, int scale)
{
    return (int)strlen(s) * 8 * scale;
}

/* Draw one glyph at (x,y) with integer scale, from the colour's atlas. */
static void glyph(HDC dst, int x, int y, char c, int scale, int ci)
{
    if (c < 32 || c > 95 || !g_atlasOK[ci]) return;
    int sx = (c - 32) * 8;
    if (scale <= 1) {
        BitBlt(dst, x, y, 8, 8, g_atlasDC[ci], sx, 0, SRCCOPY);
    } else {
        StretchBlt(dst, x, y, 8 * scale, 8 * scale,
                   g_atlasDC[ci], sx, 0, 8, 8, SRCCOPY);
    }
}

static void draw_text(HDC dst, int x, int y, const char *s, int scale, int ci)
{
    for (; *s; s++, x += 8 * scale) glyph(dst, x, y, *s, scale, ci);
}

static void draw_text_c(HDC dst, int cx, int y, const char *s, int scale, int ci)
{
    draw_text(dst, cx - text_w(s, scale) / 2, y, s, scale, ci);
}

/* ---- Lifecycle ----------------------------------------------------------- */

void UI_Init(HWND hwnd)
{
    RECT rc;
    GetClientRect(hwnd, &rc);
    g_bw = (int)(rc.right - rc.left);
    g_bh = (int)(rc.bottom - rc.top);
    if (g_bw <= 0) g_bw = WINDOW_W;
    if (g_bh <= 0) g_bh = WINDOW_H;

    g_hwnd   = hwnd;
    /* Create the back-buffer bitmap compatible with the WINDOW's DC (never
     * with a memDC / plain screen DC): this guarantees the bitmap's pixel
     * format matches the window surface, so the final BitBlt cannot come
     * out black on 16-bit colour, RDP or mixed-DPI displays. */
    HDC wndDC = GetDC(hwnd);
    g_bmp    = CreateCompatibleBitmap(wndDC ? wndDC : NULL, g_bw, g_bh);
    if (wndDC) ReleaseDC(hwnd, wndDC);
    g_backDC = CreateCompatibleDC(NULL);
    SelectObject(g_backDC, g_bmp);

    /* Nearest-neighbour scaling for the pixel font. */
    SetStretchBltMode(g_backDC, COLORONCOLOR);

    font_build_atlases();

    g_brBlack  = CreateSolidBrush(RGB(  0,   0,   0));
    g_brYellow = CreateSolidBrush(RGB(255, 235,   0));   /* bright pure yellow */
    g_brDot    = CreateSolidBrush(RGB(255, 195, 165));   /* soft pale beige    */
    g_brRed    = CreateSolidBrush(RGB(255,  40,  40));
    g_brGreen  = CreateSolidBrush(RGB( 40, 200,  40));
    g_brOrange = CreateSolidBrush(RGB(255, 160,  60));
    g_brWhite  = CreateSolidBrush(RGB(255, 255, 255));
    g_penWall  = CreatePen(PS_SOLID, 1, RGB( 66,  66, 255));
    g_penDoor  = CreatePen(PS_SOLID, 2, RGB(255, 184, 255));
    g_penWhite = CreatePen(PS_SOLID, 1, RGB(255, 255, 255));
    g_penStem  = CreatePen(PS_SOLID, 1, RGB( 40, 200,  40));
    g_penFright = CreatePen(PS_SOLID, 1, RGB( 33,  33, 255));
    g_penHalo = CreatePen(PS_SOLID, 1, RGB(180, 160,   0));   /* gold ring    */
    g_penDir  = CreatePen(PS_SOLID, 1, RGB(255, 235,   0));   /* heading line  */
    g_brGhost[0] = CreateSolidBrush(RGB(255,   0,   0));   /* Blinky */
    g_brGhost[1] = CreateSolidBrush(RGB(255, 184, 255));   /* Pinky  */
    g_brGhost[2] = CreateSolidBrush(RGB(  0, 255, 255));   /* Inky   */
    g_brGhost[3] = CreateSolidBrush(RGB(255, 184,  82));   /* Clyde  */
    g_brFright   = CreateSolidBrush(RGB( 33,  33, 255));

    /* Large bold GDI font for the HUD score/level text. */
    g_hudFont = CreateFontA(-30, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                            DEFAULT_PITCH | FF_SWISS, "Arial");
    g_hudFontSm = CreateFontA(-20, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                              DEFAULT_PITCH | FF_SWISS, "Arial");
}

void UI_Shutdown(void)
{
    for (int i = 0; i < C_COUNT; i++) {
        if (g_atlasDC[i])  DeleteDC(g_atlasDC[i]);
        if (g_atlasBmp[i]) DeleteObject(g_atlasBmp[i]);
    }
    if (g_backDC) DeleteDC(g_backDC);
    if (g_bmp)    DeleteObject(g_bmp);
    g_backDC = NULL; g_bmp = NULL; g_hwnd = NULL;

    DeleteObject(g_brBlack);  DeleteObject(g_brYellow); DeleteObject(g_brDot);
    DeleteObject(g_brRed);    DeleteObject(g_brGreen);  DeleteObject(g_brOrange);
    DeleteObject(g_brWhite);  DeleteObject(g_brFright);
    for (int i = 0; i < GHOST_COUNT; i++) DeleteObject(g_brGhost[i]);
    DeleteObject(g_penWall);  DeleteObject(g_penDoor);
    DeleteObject(g_penWhite); DeleteObject(g_penStem); DeleteObject(g_penFright);
    DeleteObject(g_penHalo); DeleteObject(g_penDir);
    DeleteObject(g_hudFont); DeleteObject(g_hudFontSm);
    g_brBlack = NULL; g_brYellow = NULL; g_brDot = NULL;
    g_brRed = NULL; g_brGreen = NULL; g_brOrange = NULL; g_brWhite = NULL;
    g_brFright = NULL;
    for (int i = 0; i < GHOST_COUNT; i++) g_brGhost[i] = NULL;
    g_penWall = NULL; g_penDoor = NULL; g_penWhite = NULL; g_penStem = NULL;
    g_penFright = NULL;
    g_penHalo = NULL; g_penDir = NULL;
    g_hudFont = NULL; g_hudFontSm = NULL;
}

/* == PART 2: pieces ======================================================= */

/* The maze sits below the 2-row HUD. */
#define MAZE_Y (HUD_ROWS * TILE_PX)

/* Bounds-checked tile access (out of bounds = wall, same rule as Map_Tile). */
static TileType tile_at(const Maze *m, int col, int row)
{
    if (col < 0 || col >= MAZE_COLS || row < 0 || row >= MAZE_ROWS)
        return TILE_WALL;
    return m->grid[row][col];
}

/* ---- Maze: blue-neon double-line walls, dots, flashing pellets ---------- */

void UI_DrawMaze(const Game *g)
{
    const Maze *m = &g->maze;
    HDC dc = g_backDC;

    /* Walls: for every wall tile, draw an outer line on each side that faces
     * a non-wall tile, plus an inner line 3 px inside => classic double line. */
    HPEN oldPen = SelectObject(dc, g_penWall);
    for (int r = 0; r < MAZE_ROWS; r++) {
        for (int c = 0; c < MAZE_COLS; c++) {
            if (tile_at(m, c, r) != TILE_WALL) continue;
            int x = c * TILE_PX, y = MAZE_Y + r * TILE_PX;
            if (tile_at(m, c, r - 1) != TILE_WALL) {          /* north */
                MoveToEx(dc, x, y, NULL);         LineTo(dc, x + TILE_PX, y);
                MoveToEx(dc, x, y + 3, NULL);     LineTo(dc, x + TILE_PX, y + 3);
            }
            if (tile_at(m, c, r + 1) != TILE_WALL) {          /* south */
                MoveToEx(dc, x, y + TILE_PX - 1, NULL); LineTo(dc, x + TILE_PX, y + TILE_PX - 1);
                MoveToEx(dc, x, y + TILE_PX - 4, NULL); LineTo(dc, x + TILE_PX, y + TILE_PX - 4);
            }
            if (tile_at(m, c - 1, r) != TILE_WALL) {          /* west */
                MoveToEx(dc, x, y, NULL);             LineTo(dc, x, y + TILE_PX);
                MoveToEx(dc, x + 3, y, NULL);         LineTo(dc, x + 3, y + TILE_PX);
            }
            if (tile_at(m, c + 1, r) != TILE_WALL) {          /* east */
                MoveToEx(dc, x + TILE_PX - 1, y, NULL); LineTo(dc, x + TILE_PX - 1, y + TILE_PX);
                MoveToEx(dc, x + TILE_PX - 4, y, NULL); LineTo(dc, x + TILE_PX - 4, y + TILE_PX);
            }
        }
    }
    SelectObject(dc, oldPen);

    /* Ghost-house door: pink horizontal bar. */
    SelectObject(dc, g_penDoor);
    for (int r = 0; r < MAZE_ROWS; r++)
        for (int c = 0; c < MAZE_COLS; c++)
            if (m->grid[r][c] == TILE_DOOR) {
                int x = c * TILE_PX, y = MAZE_Y + r * TILE_PX;
                MoveToEx(dc, x, y + 8, NULL); LineTo(dc, x + TILE_PX, y + 8);
            }

    /* Dots and power pellets. */
    for (int r = 0; r < MAZE_ROWS; r++) {
        for (int c = 0; c < MAZE_COLS; c++) {
            TileType t = m->grid[r][c];
            if (t != TILE_DOT && t != TILE_POWER) continue;
            int x = c * TILE_PX, y = MAZE_Y + r * TILE_PX;
            if (t == TILE_DOT) {
                SelectObject(dc, g_brDot);
                Rectangle(dc, x + 7, y + 7, x + 9, y + 9);   /* 2x2 dot */
            } else if ((g_frame / 15) & 1) {                 /* flashing pellet */
                SelectObject(dc, g_brDot);
                Ellipse(dc, x + 3, y + 3, x + 13, y + 13);   /* 10x10 pellet */
            }
        }
    }
}

/* ---- Pac-Man: directional mouth + death spin-shrink --------------------- */

/* Draw a pie wedge (Pac-Man body) whose mouth gap is centred on dirAng
 * (degrees, screen coords: 0 = right, 90 = down) and opens ma degrees.
 * GDI's Pie sweeps counter-clockwise on screen from the first radial to the
 * second (verified empirically), so the radials are placed at dirAng - ma/2
 * and dirAng + ma/2, leaving the mouth gap centred on dirAng. */
static void pie_mouth(HDC dc, int cx, int cy, int r, int dirAng, int ma)
{
    const double kDeg = 3.14159265358979323846 / 180.0;
    double a1 = (dirAng - ma / 2.0) * kDeg;
    double a2 = (dirAng + ma / 2.0) * kDeg;
    Pie(dc, cx - r, cy - r, cx + r, cy + r,
        cx + (int)lround(r * cos(a1)), cy + (int)lround(r * sin(a1)),
        cx + (int)lround(r * cos(a2)), cy + (int)lround(r * sin(a2)));
}

void UI_DrawPacman(const Pacman *p)
{
    HDC dc = g_backDC;
    int px = (int)((p->col + p->subX) * TILE_PX);
    int py = MAZE_Y + (int)((p->row + p->subY) * TILE_PX);
    int cx = px + TILE_PX / 2, cy = py + TILE_PX / 2;

    if (p->deathFrame > 0) {
        /* Death: mouth opens to a full circle while spinning and shrinking. */
        HBRUSH old = SelectObject(dc, g_brYellow);
        int t = p->deathFrame > 60 ? 60 : p->deathFrame;
        float prog = t / 60.0f;
        int ma  = (int)(prog * 360);              /* mouth opens 0 -> 360 deg */
        int r   = (int)(7.0f * (1.0f - 0.75f * prog));  /* shrink */
        int spin = (int)(prog * 360);             /* one full spin */
        if (ma < 360 && r > 0)
            pie_mouth(dc, cx, cy, r, spin, ma);
        SelectObject(dc, old);
        return;
    }

    if (!p->alive) {
        HBRUSH old = SelectObject(dc, GetStockObject(WHITE_BRUSH));
        pie_mouth(dc, cx, cy, 7, 0, 360);
        SelectObject(dc, old);
        return;
    }

    /* Mouth angle per animation phase (0 = nearly closed ... 2 = wide). */
    static const int mouthAng[4] = { 12, 45, 80, 45 };
    int ma = mouthAng[p->mouthPhase & 3];
    /* Mouth direction in device coords (y grows downward):
     * 0 = 3 o'clock, 90 = 6 o'clock, 180 = 9 o'clock, 270 = 12 o'clock. */
    int dirAng = 0;
    switch (p->dir) {
        case DIR_UP:   dirAng = 270; break;
        case DIR_DOWN: dirAng =  90; break;
        case DIR_LEFT: dirAng = 180; break;
        default:       dirAng =   0; break;   /* RIGHT / NONE */
    }

    /* Positioning halo: a soft gold ring around Pac-Man so he is easy to
     * locate at a glance (most useful during the READY! countdown). */
    {
        HGDIOBJ op = SelectObject(dc, g_penHalo);
        HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Ellipse(dc, cx - 9, cy - 9, cx + 9, cy + 9);
        SelectObject(dc, ob);
        SelectObject(dc, op);
    }

    /* White outline: a slightly larger pie drawn behind the yellow body gives
     * a crisp 1px border so the bright yellow reads clearly against the maze. */
    HBRUSH old = SelectObject(dc, g_brWhite);
    pie_mouth(dc, cx, cy, 8, dirAng, ma);
    SelectObject(dc, g_brYellow);
    pie_mouth(dc, cx, cy, 7, dirAng, ma);
    SelectObject(dc, old);

    /* Short heading indicator: a bright line just ahead of Pac-Man showing
     * the direction he is facing / moving. */
    if (p->dir != DIR_NONE) {
        const double kDeg = 3.14159265358979323846 / 180.0;
        double a = dirAng * kDeg;
        int x1 = cx + (int)lround( 8.0 * cos(a));
        int y1 = cy + (int)lround( 8.0 * sin(a));
        int x2 = cx + (int)lround(11.0 * cos(a));
        int y2 = cy + (int)lround(11.0 * sin(a));
        HGDIOBJ op = SelectObject(dc, g_penDir);
        MoveToEx(dc, x1, y1, NULL);
        LineTo(dc, x2, y2);
        SelectObject(dc, op);
    }
}

/* ---- Ghost sprite core (also reused by the title screen) ---------------- */

/* Draws a 14x14 ghost at (x,y). brBody = normal body brush; when frightened
 * the brush is overridden (dark blue, or white while flashing). */
static void ghost_sprite(HDC dc, int x, int y, HBRUSH brBody, Dir dir,
                         bool fright, bool flash, bool eyesOnly)
{
    if (!eyesOnly) {
        HBRUSH br = brBody;
        if (fright) br = flash ? g_brWhite : g_brFright;
        HBRUSH old = SelectObject(dc, br);
        Ellipse(dc, x, y, x + 14, y + 12);        /* rounded head   */
        Rectangle(dc, x, y + 6, x + 14, y + 11);  /* body           */
        /* Wavy skirt: 4 downward spikes, 3 valleys. */
        POINT skirt[9] = {
            {x + 1, y + 9},  {x + 1, y + 14}, {x + 3, y + 11},
            {x + 5, y + 14}, {x + 7, y + 11}, {x + 9, y + 14},
            {x + 11, y + 11},{x + 13, y + 14}, {x + 14, y + 9},
        };
        Polygon(dc, skirt, 9);
        SelectObject(dc, old);
    }

    /* Face colour: white normally, dark blue when the body flashes white. */
    HBRUSH brFace = (fright && flash) ? g_brFright : g_brWhite;
    HPEN penFace  = (fright && flash) ? g_penFright : g_penWhite;
    HGDIOBJ oldBrush = SelectObject(dc, brFace);
    HGDIOBJ oldPen   = SelectObject(dc, penFace);

    if (fright && !eyesOnly) {
        /* Frightened face: two small pale dot eyes + wavy zigzag mouth
         * (no normal big eyes). Dots are pale white on the dark-blue body,
         * dark blue while the body flashes white. */
        Ellipse(dc, x + 3, y + 4, x + 6, y + 7);
        Ellipse(dc, x + 8, y + 4, x + 11, y + 7);
        POINT zig[7] = {
            {x + 2, y + 10}, {x + 3, y +  8}, {x + 5, y + 10},
            {x + 7, y +  8}, {x + 9, y + 10}, {x + 11, y + 8},
            {x + 12, y + 10},
        };
        Polyline(dc, zig, 7);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        return;
    }

    /* Normal / eyes-only: round eyes with pupils tracking the direction. */
    SelectObject(dc, g_brWhite);
    Ellipse(dc, x + 2, y + 3, x + 7, y + 8);
    Ellipse(dc, x + 8, y + 3, x + 13, y + 8);
    int dx = 0, dy = 0;
    switch (dir) {
        case DIR_UP:    dy = -1; break;
        case DIR_DOWN:  dy =  1; break;
        case DIR_LEFT:  dx = -1; break;
        case DIR_RIGHT: dx =  1; break;
        default: break;
    }
    SelectObject(dc, g_brFright);
    Rectangle(dc, x + 3 + dx, y + 4 + dy, x + 5 + dx, y + 6 + dy);
    Rectangle(dc, x + 9 + dx, y + 4 + dy, x + 11 + dx, y + 6 + dy);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
}

void UI_DrawGhost(const Ghost *gh)
{
    int px = (int)((gh->col + gh->subX) * TILE_PX);
    int py = MAZE_Y + (int)((gh->row + gh->subY) * TILE_PX);

    bool fright = (gh->state == GHOST_FRIGHTENED);
    /* Last 2 s of fright (120 frames at 60 FPS): flash blue/white. */
    bool flash  = fright && gh->frightFrames < 120 && ((g_frame / 8) & 1);

    int ti = gh->type;
    if (ti < 0 || ti >= GHOST_COUNT) ti = 0;

    ghost_sprite(g_backDC, px + 1, py + 1, g_brGhost[ti], gh->dir,
                 fright, flash, gh->state == GHOST_EYES);
}

/* ---- Bonus fruit (cherry / strawberry / orange by level) --------------- */

/* Draws the fruit sprite for `ft` centred at pixel (cx,cy) on `dc`. */
static void fruit_sprite(HDC dc, int cx, int cy, FruitType ft)
{
    switch (ft) {
        case FRUIT_CHERRY: {
            /* Two red cherries + green stems. */
            SelectObject(dc, g_penStem);
            MoveToEx(dc, cx - 3, cy - 1, NULL); LineTo(dc, cx + 2, cy - 7);
            MoveToEx(dc, cx + 3, cy - 1, NULL); LineTo(dc, cx + 2, cy - 7);
            SelectObject(dc, g_brRed);
            Ellipse(dc, cx - 7, cy - 1, cx - 1, cy + 5);
            Ellipse(dc, cx + 1, cy - 1, cx + 7, cy + 5);
            break;
        }
        case FRUIT_STRAWBERRY: {
            /* Red body + green leaves. */
            SelectObject(dc, g_brRed);
            POINT body[6] = {
                {cx - 5, cy - 3}, {cx + 5, cy - 3}, {cx + 4, cy + 2},
                {cx, cy + 7}, {cx - 4, cy + 2}, {cx - 5, cy - 3},
            };
            Polygon(dc, body, 6);
            SelectObject(dc, g_brGreen);
            Rectangle(dc, cx - 5, cy - 6, cx + 5, cy - 3);
            break;
        }
        case FRUIT_ORANGE: {
            /* Orange circle + small green leaf. */
            SelectObject(dc, g_brOrange);
            Ellipse(dc, cx - 6, cy - 4, cx + 6, cy + 6);
            SelectObject(dc, g_brGreen);
            Ellipse(dc, cx - 1, cy - 7, cx + 4, cy - 3);
            break;
        }
        default:
            break;
    }
}

void UI_DrawFruit(const Maze *m)
{
    if (m->fruit == FRUIT_NONE) return;
    int cx = m->fruitCol * TILE_PX + TILE_PX / 2;
    int cy = MAZE_Y + m->fruitRow * TILE_PX + TILE_PX / 2;
    fruit_sprite(g_backDC, cx, cy, m->fruit);
}

/* ---- HUD: score / high score / level / lives / fruit ------------------- */

void UI_DrawHud(const Game *g)
{
    HDC dc = g_backDC;
    char buf[32];

    SetBkMode(dc, TRANSPARENT);

    /* Row 1: SCORE (left, bright white, bold ~30px) + lives icons (right). */
    HGDIOBJ oldFont = SelectObject(dc, g_hudFont);
    SetTextColor(dc, RGB(255, 255, 255));
    snprintf(buf, sizeof buf, "SCORE %06d", g->score);
    TextOutA(dc, 8, 2, buf, (int)strlen(buf));

    /* Lives: enlarged yellow pac-man icons, one per remaining life. */
    int lives = g->lives;
    if (lives > 5) lives = 5;
    for (int i = 0; i < lives; i++) {
        int lx = WINDOW_W - 20 - i * 26, ly = 17;
        HBRUSH old = SelectObject(dc, g_brYellow);
        pie_mouth(dc, lx, ly, 10, 0, 60);  /* mouth faces right */
        SelectObject(dc, old);
    }

    /* Row 2: LEVEL (left, bright yellow, bold ~30px). */
    SetTextColor(dc, RGB(255, 255, 0));
    snprintf(buf, sizeof buf, "LEVEL %d", g->level);
    TextOutA(dc, 8, 34, buf, (int)strlen(buf));
    SelectObject(dc, oldFont);

    /* HIGH SCORE (right of row 2, smaller bold font so it fits). */
    SelectObject(dc, g_hudFontSm);
    SetTextColor(dc, RGB(255, 255, 255));
    int hi = g->highscores.count > 0 ? g->highscores.list[0].score : 0;
    if (g->score > hi) hi = g->score;
    snprintf(buf, sizeof buf, "HIGH SCORE %06d", hi);
    SIZE tb;
    GetTextExtentPoint32A(dc, buf, (int)strlen(buf), &tb);
    TextOutA(dc, WINDOW_W - 34 - tb.cx, 40, buf, (int)strlen(buf));
    SelectObject(dc, oldFont);

    /* Fruit indicator for the current level (far right of row 2). */
    FruitType show = FRUIT_NONE;
    switch (g->level) {
        case 1: show = FRUIT_CHERRY;     break;
        case 2: show = FRUIT_STRAWBERRY; break;
        default: show = FRUIT_ORANGE;    break;
    }
    if (show != FRUIT_NONE)
        fruit_sprite(dc, WINDOW_W - 14, 49, show);
}

/* ---- Floating score popups (+200 / +400 / +800 / +1600) ---------------- */

void UI_DrawPopups(const Game *g)
{
    HDC dc = g_backDC;
    char buf[16];

    for (int i = 0; i < MAX_POPUPS; i++) {
        const FloatingScore *ps = &g->popups[i];
        if (ps->framesLeft <= 0) continue;

        /* Rise slowly while alive; blink in the last 15 frames. */
        int rise = (FPS - ps->framesLeft) / 15;      /* 0..3 px upward */
        if (ps->framesLeft < 15 && ((g_frame / 4) & 1)) continue;

        snprintf(buf, sizeof buf, "%d", ps->points);
        int x = ps->col * TILE_PX + TILE_PX / 2 - text_w(buf, 1) / 2;
        int y = MAZE_Y + ps->row * TILE_PX - 4 - rise;
        draw_text(dc, x, y, buf, 1, C_CYAN);
    }
}

/* == PART 3: overlay screens, high scores, frame presentation ============ */

/* ---- Title screen: logo + ghost intro + controls + high scores --------- */

void UI_DrawTitle(const Game *g)
{
    HDC dc = g_backDC;
    char buf[48];

    /* Logo: big pac-man + PAC-MAN word. */
    int cx = WINDOW_W / 2;
    HBRUSH old = SelectObject(dc, g_brYellow);
    pie_mouth(dc, cx, 52, 24, 0, 60); /* large pac-man, mouth right */
    SelectObject(dc, old);
    draw_text_c(dc, cx, 88, "PAC-MAN", 3, C_YELLOW);

    /* Ghost intro row: 4 sprites with names. */
    static const char *kNames[GHOST_COUNT] = { "BLINKY", "PINKY", "INKY", "CLYDE" };
    for (int i = 0; i < GHOST_COUNT; i++) {
        int gx = 40 + i * 100, gy = 140;
        ghost_sprite(dc, gx, gy, g_brGhost[i], DIR_DOWN, false, false, false);
        draw_text_c(dc, gx + 7, gy + 20, kNames[i], 1,
                    i == 0 ? C_RED : i == 1 ? C_PINK : i == 2 ? C_CYAN : C_ORANGE);
    }

    /* Controls. */
    draw_text_c(dc, cx, 200, "ARROWS / WASD  MOVE", 1, C_WHITE);
    draw_text_c(dc, cx, 216, "P  PAUSE    ENTER  START", 1, C_WHITE);

    /* High-score table (top 5). */
    draw_text_c(dc, cx, 252, "HIGH SCORES", 2, C_CYAN);
    int y = 280;
    if (g->highscores.count == 0) {
        draw_text_c(dc, cx, y, "NO SCORES YET", 1, C_GRAY);
    } else {
        for (int i = 0; i < g->highscores.count; i++) {
            snprintf(buf, sizeof buf, "%d. %s %06d",
                     i + 1, g->highscores.list[i].name, g->highscores.list[i].score);
            draw_text_c(dc, cx, y, buf, 1, C_WHITE);
            y += 16;
        }
    }

    /* Blinking prompt. */
    if ((g_frame / 30) & 1)
        draw_text_c(dc, cx, WINDOW_H - 40, "PRESS ENTER TO START", 1, C_YELLOW);
}

/* ---- READY! / pause / level-clear overlays ------------------------------ */

void UI_DrawReady(void)
{
    draw_text_c(g_backDC, WINDOW_W / 2, MAZE_Y + 20 * TILE_PX, "READY!", 2, C_YELLOW);
}

void UI_DrawPause(void)
{
    HDC dc = g_backDC;
    /* Dim the play field slightly, then show PAUSED. */
    HBRUSH dim = CreateSolidBrush(RGB(0, 0, 0));
    HBRUSH oldB = SelectObject(dc, dim);
    RECT r = { 0, MAZE_Y, WINDOW_W, WINDOW_H };
    FillRect(dc, &r, dim);
    SelectObject(dc, oldB);
    DeleteObject(dim);
    draw_text_c(dc, WINDOW_W / 2, WINDOW_H / 2 - 8, "PAUSED", 2, C_CYAN);
    draw_text_c(dc, WINDOW_W / 2, WINDOW_H / 2 + 16, "PRESS P TO RESUME", 1, C_WHITE);
}

static void draw_level_clear(void)
{
    draw_text_c(g_backDC, WINDOW_W / 2, MAZE_Y + 20 * TILE_PX, "LEVEL CLEAR!", 2, C_GREEN);
}

/* ---- Game over + high-score board --------------------------------------- */

void UI_DrawGameOver(const Game *g)
{
    HDC dc = g_backDC;
    char buf[48];
    int cx = WINDOW_W / 2;

    draw_text_c(dc, cx, 60, "GAME OVER", 3, C_RED);

    snprintf(buf, sizeof buf, "FINAL SCORE %06d", g->score);
    draw_text_c(dc, cx, 110, buf, 1, C_WHITE);

    draw_text_c(dc, cx, 150, "HIGH SCORES", 2, C_CYAN);
    int y = 180;
    if (g->highscores.count == 0) {
        draw_text_c(dc, cx, y, "NO SCORES YET", 1, C_GRAY);
    } else {
        for (int i = 0; i < g->highscores.count; i++) {
            snprintf(buf, sizeof buf, "%d. %s %06d",
                     i + 1, g->highscores.list[i].name, g->highscores.list[i].score);
            draw_text_c(dc, cx, y, buf, 1, C_WHITE);
            y += 16;
        }
    }

    if ((g_frame / 30) & 1)
        draw_text_c(dc, cx, WINDOW_H - 40, "CLOSE THE WINDOW TO EXIT", 1, C_GRAY);
}

/* ---- 3-letter name entry ------------------------------------------------ */

void UI_DrawNameEntry(const Game *g)
{
    HDC dc = g_backDC;
    char buf[48];
    int cx = WINDOW_W / 2;

    draw_text_c(dc, cx, 80, "NEW HIGH SCORE!", 2, C_YELLOW);

    snprintf(buf, sizeof buf, "SCORE %06d", g->score);
    draw_text_c(dc, cx, 120, buf, 1, C_WHITE);

    draw_text_c(dc, cx, 170, "ENTER YOUR NAME", 1, C_CYAN);

    /* Three letter slots; the active one gets a blinking underscore. */
    int slotW = 32;
    int x0 = cx - (NAME_LEN * slotW) / 2;
    for (int i = 0; i < NAME_LEN; i++) {
        int sx = x0 + i * slotW;
        char letter[2] = { g->nameInput[i] ? g->nameInput[i] : ' ', '\0' };
        draw_text_c(dc, sx + slotW / 2, 210, letter, 2, C_WHITE);
        if (i == g->nameCursor && ((g_frame / 15) & 1))
            draw_text_c(dc, sx + slotW / 2, 234, "_", 2, C_YELLOW);
    }

    draw_text_c(dc, cx, 290, "TYPE LETTERS  BACKSPACE  ENTER", 1, C_GRAY);
    draw_text_c(dc, cx, 306, "TO SAVE", 1, C_GRAY);
}

/* ---- High-score persistence (highscore.txt: "NAME SCORE" per line) ------ */

void Highscore_Load(Highscore *hs)
{
    hs->count = 0;
    FILE *f = fopen("highscore.txt", "r");
    if (!f) return;

    char line[64];
    while (hs->count < MAX_HIGHSCORES && fgets(line, sizeof line, f)) {
        char name[16];
        int score = 0;
        if (sscanf(line, "%15s %d", name, &score) == 2 && score > 0) {
            /* Keep the table sorted descending; insert at the right spot. */
            int pos = hs->count;
            while (pos > 0 && hs->list[pos - 1].score < score) pos--;
            for (int i = hs->count; i > pos; i--) hs->list[i] = hs->list[i - 1];
            snprintf(hs->list[pos].name, NAME_LEN + 1, "%.*s", NAME_LEN, name);
            hs->list[pos].score = score;
            hs->count++;
        }
    }
    fclose(f);
}

void Highscore_Save(const Highscore *hs)
{
    FILE *f = fopen("highscore.txt", "w");
    if (!f) return;
    for (int i = 0; i < hs->count; i++)
        fprintf(f, "%s %d\n", hs->list[i].name, hs->list[i].score);
    fclose(f);
}

bool Highscore_IsTop5(const Highscore *hs, int score)
{
    if (score <= 0) return false;
    if (hs->count < MAX_HIGHSCORES) return true;
    return score > hs->list[MAX_HIGHSCORES - 1].score;
}

void Highscore_Insert(Highscore *hs, const char name[NAME_LEN + 1], int score)
{
    if (score <= 0) return;

    /* Find the insertion point (descending order). */
    int pos = 0;
    while (pos < hs->count && hs->list[pos].score >= score) pos++;
    if (pos >= MAX_HIGHSCORES) return;   /* does not make the top 5 */

    /* Shift lower entries down, dropping the last if the table is full. */
    int last = hs->count < MAX_HIGHSCORES ? hs->count : MAX_HIGHSCORES - 1;
    for (int i = last; i > pos; i--) hs->list[i] = hs->list[i - 1];

    snprintf(hs->list[pos].name, NAME_LEN + 1, "%.*s", NAME_LEN, name);
    hs->list[pos].score = score;
    if (hs->count < MAX_HIGHSCORES) hs->count++;
}

/* ---- Frame presentation -------------------------------------------------- */

/* Recreate the back buffer if the window was resized. */
static void ensure_backbuffer(void)
{
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    int w = (int)(rc.right - rc.left), h = (int)(rc.bottom - rc.top);
    /* Never build a 0-sized buffer (e.g. while the window is minimised):
     * fall back to the fixed maze-derived size instead. */
    if (w <= 0) w = WINDOW_W;
    if (h <= 0) h = WINDOW_H;
    if (w == g_bw && h == g_bh) return;

    if (g_bmp)              DeleteObject(g_bmp);
    if (g_backDC)           DeleteDC(g_backDC);
    g_bw = w; g_bh = h;
    /* Window-DC compatible bitmap: same pixel format as the window surface. */
    HDC wndDC = GetDC(g_hwnd);
    g_bmp    = CreateCompatibleBitmap(wndDC ? wndDC : NULL, g_bw, g_bh);
    if (wndDC) ReleaseDC(g_hwnd, wndDC);
    g_backDC = CreateCompatibleDC(NULL);
    SelectObject(g_backDC, g_bmp);
    SetStretchBltMode(g_backDC, COLORONCOLOR);
}

/* Blit the finished back buffer onto an arbitrary DC (WM_PAINT support). */
void UI_Present(HWND hwnd, HDC dstDC)
{
    (void)hwnd;
    if (!g_backDC || !dstDC) return;
    BitBlt(dstDC, 0, 0, g_bw, g_bh, g_backDC, 0, 0, SRCCOPY);
}

void UI_Render(const Game *g)
{
    if (!g_hwnd) return;
    ensure_backbuffer();
    if (!g_backDC) return;

    g_frame++;
    HDC dc = g_backDC;

    /* Clear to black. */
    HBRUSH old = SelectObject(dc, g_brBlack);
    PatBlt(dc, 0, 0, g_bw, g_bh, BLACKNESS);
    SelectObject(dc, old);

    switch (g->state) {
    case STATE_TITLE:
        UI_DrawTitle(g);
        break;

    case STATE_READY:
    case STATE_PLAYING:
    case STATE_PAUSED:
    case STATE_DYING:
    case STATE_LEVEL_CLEAR:
        UI_DrawMaze(g);
        UI_DrawFruit(&g->maze);
        for (int i = 0; i < GHOST_COUNT; i++) UI_DrawGhost(&g->ents.g[i]);
        UI_DrawPacman(&g->ents.p);
        UI_DrawHud(g);
        UI_DrawPopups(g);
        if (g->state == STATE_READY)             UI_DrawReady();
        else if (g->state == STATE_PAUSED)       UI_DrawPause();
        else if (g->state == STATE_LEVEL_CLEAR)  draw_level_clear();
        break;

    case STATE_GAME_OVER:
        UI_DrawGameOver(g);
        break;

    case STATE_NAME_ENTRY:
        UI_DrawNameEntry(g);
        break;

    default:
        break;
    }

    /* Present the finished frame in one blit (no flicker). */
    HDC wnd = GetDC(g_hwnd);
    if (wnd) {
        BitBlt(wnd, 0, 0, g_bw, g_bh, dc, 0, 0, SRCCOPY);
        ReleaseDC(g_hwnd, wnd);
    }
}
