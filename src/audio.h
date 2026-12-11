/*
 * audio.h - Non-blocking 8-bit sound effects and music.
 * Implemented by member D (feature/ui-audio) in audio.c.
 *
 * Responsibilities (see AGENTS.md):
 *   - 8-bit style SFX generated procedurally (square/triangle waves) via
 *     the Windows winmm API, so NO external audio files are required.
 *   - All playback must be non-blocking (PlaySound / waveOut async) so the
 *     60 FPS loop is never stalled.
 *   - Opening melody, Waka-Waka (dot), power pellet, eat-ghost, fruit,
 *     death, level-clear, extra-life cues.
 */
#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>

typedef enum {
    SFX_WAKA = 0,    /* dot / pellet eaten (Waka-Waka) */
    SFX_POWER,       /* power pellet grabbed */
    SFX_GHOST,       /* ghost eaten */
    SFX_FRUIT,       /* bonus fruit eaten */
    SFX_DEATH,       /* Pac-Man died */
    SFX_CLEAR,       /* level cleared */
    SFX_EXTRA        /* extra life awarded */
} Sfx;

/* Melody ids for Audio_Melody. */
#define MELODY_OPENING 1   /* classic opening tune during READY! / title */

void Audio_Init(void);
void Audio_Shutdown(void);

/* Play a sound effect once. Must return immediately (non-blocking). */
void Audio_Play(Sfx s);

/* Play a melody by id (see MELODY_*). Non-blocking. id=MELODY_OPENING. */
void Audio_Melody(int id);

/* Stop all currently playing sounds / melodies. */
void Audio_StopAll(void);

/* Mute / unmute all output. */
void Audio_Mute(bool m);

#endif /* AUDIO_H */
