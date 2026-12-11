# AGENTS.md — 4-Person Classic Pac-Man (C / Win32)

A collaborative classic arcade **Pac-Man** written in C with the Win32 API and
GDI. Four people build it together. This file is the single source of truth for
the game rules, the module boundaries, and who owns what. **Read it fully before
writing any code.**

---

## 1. Build & run

- **Language:** C11 (`-std=c11`)
- **Compiler:** MinGW-w64 `gcc`
- **Build:** `mingw32-make`  (or `make`)
- **Run:** `pacman.exe`
- **Compile line (reference):**
  `gcc -std=c11 -Wall -O2 src/*.c -o pacman.exe -lgdi32 -lwinmm`
- **Libraries:** `-lgdi32` (rendering), `-lwinmm` (sound). No external assets.
- **Target:** Windows desktop, fixed **60 FPS**, window **448 × 528 px**.

---

## 2. Team & ownership (STRICT)

The project is split so that **no two people edit the same file**. The team
lead owns every header and the integration points; each member owns exactly one
implementation file on their own feature branch.

| Role | Branch | Owns (may edit) |
|------|--------|-----------------|
| **Lead** | `main` | all `src/*.h`, `src/main.c`, `AGENTS.md`, `Makefile`, `.gitignore` |
| **Member B** | `feature/map` | `src/map.c` |
| **Member C** | `feature/entity-ai` | `src/entity.c` |
| **Member D** | `feature/ui-audio` | `src/ui.c`, `src/audio.c` |

### Rules of engagement
1. **Only the lead changes headers.** If a member needs a new field or a changed
   signature, they must ask the lead — do NOT edit a `.h` yourself.
2. **Members only touch their own `.c` file(s)** on their own branch.
3. **No merge conflicts by design:** each member's file is disjoint.
4. State is always passed **by pointer**; functions never return large structs.
5. Every header has an `#ifndef` guard (already done — keep it that way).
6. Keep the include graph acyclic (see §4).

---

## 3. Module dependency graph (no cycles allowed)

```
game_types.h        (constants, enums, small structs)   <- lead
   ^
   |
map.h               (Maze + queries)                     <- lead, impl B
   ^
   |
entity.h            (Pacman, Ghost, Entities)            <- lead, impl C
   ^
   |
game.h              (Game master state)                  <- lead, impl lead
   ^
   |
main.c              (window, loop, state machine)        <- lead

ui.h    -> game.h   (rendering)                          <- lead, impl D
audio.h (standalone)                                     <- lead, impl D
```

- `game_types.h` depends on nothing (only `<stdbool.h>`).
- `entity.c` MAY call `map.h` functions (it needs walkability / tunnel).
- `main.c` is the only place that ties map + entity + ui + audio together.
- `ui.c` and `audio.c` are leaves: they read state, they do not drive logic.

---

## 4. Game rules (the spec every module must honour)

### 4.1 Maze
- **Grid:** 28 columns × 31 rows, 16 px per tile.
- **Symmetric blue-neon maze** (classic look). Walls drawn as blue neon lines.
- **Side tunnels:** the middle row wraps around — leaving the left edge appears
  on the right (and vice versa). `Map_TunnelWrap` handles this.
- **Central ghost house:** a pen in the middle with a **one-way door**. Only
  ghosts in the `GHOST_EYES` state may pass through the door tile; frightened
  ghosts and Pac-Man may not.
- **Tiles** (`TileType`): `EMPTY, WALL, DOT, POWER, DOOR, HOUSE, TUNNEL`.

### 4.2 Scoring & dots
- Small **dot** = **+10**.
- **Power pellet** = **+50** (drawn larger and **flashing**).
- Eating **all** dots + pellets clears the level.
- **Extra life** awarded every **10,000** points (`nextExtraLife`).

### 4.3 Pac-Man
- Controlled with **arrow keys** and **WASD**.
- **Pre-input turn buffering:** the queued direction (`nextDir`) is remembered
  and applied at the next legal tile, so early presses are not lost.
- **Mouth animation** faces the direction of movement (`mouthPhase`).
- **Death animation:** spin (`deathFrame`) when a ghost catches him.

### 4.4 Ghosts (4, each with distinct AI)
| Ghost | Behaviour |
|-------|-----------|
| **Blinky** (red) | Direct chase — targets Pac-Man's current tile. |
| **Pinky** (pink) | Intercept — targets a few tiles *ahead* of Pac-Man. |
| **Inky** (cyan) | Pincer — uses Blinky's position to offset its target. |
| **Clyde** (orange) | Chases when far, but **switches to patrol/scatter when close** to Pac-Man. |

- Ghosts alternate between **scatter** and **chase** modes over time.
- **Eyes look toward the movement direction** (`dir`).
- When eaten, a ghost becomes **eyes** (`GHOST_EYES`) and flies back to the
  house, then revives.

### 4.5 Power pellet / frightened
- Eating a power pellet turns all non-eyes ghosts **frightened**
  (`GHOST_FRIGHTENED`): drawn **dark blue**, **slowed**, and fleeing.
- In the **last 2 seconds** they flash **blue/white** as a warning.
- **Combo scoring** for eating ghosts in one power-up:
  **200 → 400 → 800 → 1600**, shown as **floating score numbers** (`popups`).

### 4.6 Levels & fruit
- **3 levels.** Each level tweaks the maze slightly, makes ghosts **faster**,
  and **shortens** the power-pellet duration.
- **Bonus fruit** appears after a dot threshold (`fruitSpawnAt`):
  - Level 1: **cherry** = **+100**
  - Level 2: **strawberry** = **+300**
  - Level 3: **orange** = **+500**

### 4.7 Game flow (state machine, `GameState`)
```
TITLE  ->  READY!  ->  PLAYING  ->  (DYING -> READY! | LEVEL_CLEAR -> READY!)
  |                     |  \-> PAUSED (toggle with P)
  |                     \-> GAME_OVER  ->  NAME_ENTRY (top-5)
```
- **Title menu:** character intro + controls; **Enter** starts.
- **READY!** countdown with the classic opening melody.
- **3 lives** to start.
- **P** toggles pause.
- **Game over / clear:** if the score is a top-5 high score, go to **3-letter
  name entry**, then save to `highscore.txt`.

### 4.8 Sound (8-bit, non-blocking)
All sound is **procedurally synthesised** (square/triangle waves) via **winmm**
— **no external audio files**. Playback must **never block** the 60 FPS loop.
Cues: opening melody, **Waka-Waka** (dot), power pellet, ghost eaten, fruit,
death, level clear, extra life.

---

## 5. Per-member task sheet

Each member implements **only** the functions declared in their header, in their
own `.c` file. Do not stub other members' code.

### Member B — `src/map.c` (implements `map.h`)
- `Map_Init(Maze*, int level)` — fill the 28×31 grid for levels 1–3, set
  `dotsLeft`, `dotsEaten`, fruit state.
- `Map_Tile` — return tile, `TILE_WALL` if out of bounds.
- `Map_Walkable(m, col, row, isGhost)` — wall/door rules; one-way door.
- `Map_TunnelWrap(Maze*, int *col, int *row)` — side-tunnel teleport.
- `Map_EatDot(Maze*, col, row)` — eat dot/pellet, return 10/50/0, update counters.
- `Map_IsCleared` — `dotsLeft == 0`.
- `Map_UpdateFruit(Maze*)` — spawn/expire fruit by `dotsEaten` vs `fruitSpawnAt`.
- `Map_TakeFruit(Maze*, col, row)` — collect fruit, return 100/300/500/0.

### Member C — `src/entity.c` (implements `entity.h`)
- `Entities_Init` / `Entities_ResetPositions` — start positions for Pac-Man +
  4 ghosts (Blinky outside house, others in house with release timers).
- `Entities_Update(e, m, input, level)` — movement, pre-input buffering,
  mouth/death animation, ghost AI (scatter/chase/frightened/eyes), tunnel wrap,
  level-scaled ghost speed. May call `map.h`.
- `Entities_PowerPellet(e, level)` — set all non-eyes ghosts frightened for a
  level-scaled duration; reset combo.
- `Entities_Collision(e, *points)` — return -1 none / 0 ate ghost (combo
  200/400/800/1600, ghost→eyes) / 1 died.

### Member D — `src/ui.c` + `src/audio.c`
- **ui.c** implements `ui.h`: GDI double-buffered rendering (back buffer →
  blit), all `UI_Draw*` functions, and `Highscore_Load/Save/IsTop5/Insert`
  against `highscore.txt`.
- **audio.c** implements `audio.h`: procedural 8-bit SFX + melodies via winmm,
  fully non-blocking.

### Lead — `src/main.c` (already scaffolded)
- Window, fixed 60 FPS loop, keyboard input, and the `Game_Update` state
  machine that calls into map/entity/ui/audio. Adjust only if the members'
  needs require it (coordinate via the lead).

---

## 6. Conventions
- 4-space indent, `snake_case` for functions/variables, `PascalCase_` prefix for
  public API (`Map_`, `Entities_`, `UI_`, `Audio_`, `Highscore_`).
- Public API functions are declared in headers and defined in the matching `.c`.
- Keep functions small; comment non-obvious logic.
- No global mutable state except in `main.c` (the single `Game g_game`).