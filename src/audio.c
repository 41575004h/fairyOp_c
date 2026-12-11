/*
 * audio.c - Non-blocking 8-bit sound effects and melodies via winmm.
 * Owner: member D (feature/ui-audio). Implements audio.h only.
 *
 * Design:
 *   - Every sound is synthesised once at init into an 8-bit unsigned PCM
 *     buffer (22050 Hz, mono): square waves with a short attack/release
 *     envelope so nothing clicks. No external files, no blocking calls.
 *   - Playback uses waveOutWrite(), which is asynchronous; a small pool of
 *     waveOut channels lets short SFX overlap. The opening melody gets its
 *     own channel so SFX never cut it off.
 *   - If the wave device cannot be opened, every function degrades to a
 *     silent no-op (the game still runs).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdlib.h>
#include <string.h>
#include "audio.h"

/* ---- Synthesis settings ---------------------------------------------- */
#define SAMPLE_RATE   22050u
#define NUM_CHANNELS  4            /* 3 for SFX pool + 1 dedicated melody */
#define MELODY_CH     (NUM_CHANNELS - 1)

/* ---- Channel ---------------------------------------------------------- */
typedef struct {
    HWAVEOUT hwo;
    WAVEHDR  hdr;
    bool     prepared;             /* header currently prepared */
    DWORD    lastPlay;             /* tick of last waveOutWrite */
    DWORD    durMs;                /* estimated length of that sound */
} Channel;

static Channel g_ch[NUM_CHANNELS];
static bool    g_inited = false;
static bool    g_muted  = false;

/* ---- Pre-synthesised sound data --------------------------------------- */
typedef struct { unsigned char *data; unsigned int len; } Sound;

static Sound g_sfx[7];        /* indexed by Sfx enum (WAKA..EXTRA) */
static Sound g_melodies[2];   /* index 1 = MELODY_OPENING */

/* Growable byte buffer used while synthesising. */
typedef struct { unsigned char *buf; unsigned int len, cap; } SBuf;

static void sb_init(SBuf *b)
{
    b->cap = 4096;
    b->buf = (unsigned char *)malloc(b->cap);
    b->len = 0;
}

static void sb_push(SBuf *b, unsigned char v)
{
    if (!b->buf) return;
    if (b->len + 1 > b->cap) {
        b->cap *= 2;
        b->buf = (unsigned char *)realloc(b->buf, b->cap);
        if (!b->buf) { b->cap = 0; return; }
    }
    b->buf[b->len++] = v;
}

/* Append `ms` milliseconds of silence (value 128 = 8-bit midpoint). */
static void sb_silence(SBuf *b, int ms)
{
    unsigned int n = (unsigned int)(SAMPLE_RATE * ms / 1000);
    for (unsigned int i = 0; i < n; i++) sb_push(b, 128);
}

/* One square-wave note with a short attack/release envelope (no clicks). */
static void sb_tone(SBuf *b, float freq, int ms, int amp)
{
    unsigned int n   = (unsigned int)(SAMPLE_RATE * ms / 1000);
    unsigned int atk = n / 8; if (atk < 8) atk = 8;   /* attack samples  */
    unsigned int rel = n / 6; if (rel < 6) rel = 6;   /* release samples */
    float phase = 0.0f, step = freq / (float)SAMPLE_RATE;

    for (unsigned int i = 0; i < n; i++) {
        float env = 1.0f;
        if (i < atk)           env = (float)i / (float)atk;
        else if (i >= n - rel) env = (float)(n - i) / (float)rel;
        int v = ((phase - (float)(int)phase) < 0.5f) ? amp : -amp;
        int s = 128 + (int)(v * env);
        if (s < 0) s = 0;
        if (s > 255) s = 255;
        sb_push(b, (unsigned char)s);
        phase += step;
    }
}

/* Frequency glide from f0 to f1 (used for death / ghost-eaten sweeps). */
static void sb_glide(SBuf *b, float f0, float f1, int ms, int amp)
{
    unsigned int n   = (unsigned int)(SAMPLE_RATE * ms / 1000);
    unsigned int rel = n / 6; if (rel < 6) rel = 6;
    float phase = 0.0f;

    for (unsigned int i = 0; i < n; i++) {
        float t   = (float)i / (float)n;
        float env = 1.0f;
        if (i >= n - rel) env = (float)(n - i) / (float)rel;
        float freq = f0 + (f1 - f0) * t;
        int v = ((phase - (float)(int)phase) < 0.5f) ? amp : -amp;
        int s = 128 + (int)(v * env);
        if (s < 0) s = 0;
        if (s > 255) s = 255;
        sb_push(b, (unsigned char)s);
        phase += freq / (float)SAMPLE_RATE;
    }
}

/* ---- Sound definitions ------------------------------------------------- */

/* Note table for the classic opening melody (freq Hz, duration ms). */
static const struct { float f; int ms; } kOpening[] = {
    { 988, 100 }, {1976, 100 }, {1480, 100 }, { 740, 100 },
    { 988, 100 }, { 932, 100 }, {1976, 100 }, {1480, 100 },
    { 740, 100 },
    { 988, 100 }, { 932, 100 }, {1976, 100 }, {1480, 100 },
    { 740, 100 },
    { 988, 100 }, { 932, 100 }, { 880, 200 }, { 831, 200 },
    { 988, 100 }, { 932, 100 }, {1976, 100 }, {1480, 100 },
    { 740, 100 },
    { 988, 100 }, { 932, 100 }, {1976, 100 }, {1480, 100 },
    { 740, 100 },
    {1047, 100 }, { 988, 100 }, { 932, 100 }, { 880, 100 },
    { 831, 300 }, { 740, 300 },
};

static void synth_all(void)
{
    SBuf b;

    /* WAKA: alternating two-tone "waka-waka" (3 quick blips). */
    sb_init(&b);
    for (int i = 0; i < 3; i++) {
        sb_tone(&b, 494.0f, 35, 90);
        sb_tone(&b, 370.0f, 35, 90);
    }
    g_sfx[SFX_WAKA].data = b.buf; g_sfx[SFX_WAKA].len = b.len;

    /* POWER: quick rising arpeggio. */
    sb_init(&b);
    sb_tone(&b, 523, 55, 95); sb_tone(&b, 659, 55, 95);
    sb_tone(&b, 784, 55, 95); sb_tone(&b, 1047, 90, 95);
    g_sfx[SFX_POWER].data = b.buf; g_sfx[SFX_POWER].len = b.len;

    /* GHOST: rising glissando sweep. */
    sb_init(&b);
    sb_glide(&b, 300.0f, 1400.0f, 220, 95);
    g_sfx[SFX_GHOST].data = b.buf; g_sfx[SFX_GHOST].len = b.len;

    /* FRUIT: two bright blips. */
    sb_init(&b);
    sb_tone(&b, 880, 60, 95); sb_tone(&b, 1319, 90, 95);
    g_sfx[SFX_FRUIT].data = b.buf; g_sfx[SFX_FRUIT].len = b.len;

    /* DEATH: long descending warble. */
    sb_init(&b);
    sb_glide(&b, 900.0f, 120.0f, 800, 100);
    g_sfx[SFX_DEATH].data = b.buf; g_sfx[SFX_DEATH].len = b.len;

    /* CLEAR: short victory jingle. */
    sb_init(&b);
    sb_tone(&b, 523, 80, 95); sb_tone(&b, 659, 80, 95);
    sb_tone(&b, 784, 80, 95); sb_tone(&b, 1047, 80, 95);
    sb_tone(&b, 1319, 160, 95);
    g_sfx[SFX_CLEAR].data = b.buf; g_sfx[SFX_CLEAR].len = b.len;

    /* EXTRA: high chime. */
    sb_init(&b);
    sb_tone(&b, 1047, 70, 90); sb_tone(&b, 1568, 140, 90);
    g_sfx[SFX_EXTRA].data = b.buf; g_sfx[SFX_EXTRA].len = b.len;

    /* MELODY_OPENING: classic tune. */
    sb_init(&b);
    for (size_t i = 0; i < sizeof(kOpening) / sizeof(kOpening[0]); i++)
        sb_tone(&b, kOpening[i].f, kOpening[i].ms, 85);
    sb_silence(&b, 200);
    g_melodies[MELODY_OPENING].data = b.buf;
    g_melodies[MELODY_OPENING].len  = b.len;
}

static void free_all(void)
{
    for (int i = 0; i < 7; i++) { free(g_sfx[i].data);      g_sfx[i].data = NULL; }
    for (int i = 0; i < 2; i++) { free(g_melodies[i].data); g_melodies[i].data = NULL; }
}

/* ---- Channel helpers ---------------------------------------------------- */

static bool ch_open(int idx)
{
    WAVEFORMATEX wf;
    memset(&wf, 0, sizeof(wf));
    wf.wFormatTag      = WAVE_FORMAT_PCM;
    wf.nChannels       = 1;
    wf.nSamplesPerSec  = SAMPLE_RATE;
    wf.wBitsPerSample  = 8;
    wf.nBlockAlign     = 1;
    wf.nAvgBytesPerSec = SAMPLE_RATE;

    memset(&g_ch[idx], 0, sizeof(Channel));
    if (waveOutOpen(&g_ch[idx].hwo, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL)
            != MMSYSERR_NOERROR)
        return false;
    return true;
}

/* Play `snd` on channel `idx`, stealing it if busy. Non-blocking. */
static void ch_play(int idx, const Sound *snd)
{
    if (!g_inited || g_muted || !snd || !snd->data || !snd->len) return;
    Channel *c = &g_ch[idx];
    if (!c->hwo) return;

    waveOutReset(c->hwo);                 /* stop anything on this channel */
    if (c->prepared) {
        waveOutUnprepareHeader(c->hwo, &c->hdr, sizeof(WAVEHDR));
        c->prepared = false;
    }
    memset(&c->hdr, 0, sizeof(WAVEHDR));
    c->hdr.lpData         = (LPSTR)snd->data;
    c->hdr.dwBufferLength = snd->len;
    if (waveOutPrepareHeader(c->hwo, &c->hdr, sizeof(WAVEHDR))
            != MMSYSERR_NOERROR)
        return;
    c->prepared = true;
    waveOutWrite(c->hwo, &c->hdr, sizeof(WAVEHDR));   /* async */
    c->lastPlay = GetTickCount();
    c->durMs    = snd->len * 1000u / SAMPLE_RATE;
}

/* True if the channel is idle (its last sound has finished by estimate). */
static bool ch_idle(const Channel *c)
{
    return GetTickCount() - c->lastPlay >= c->durMs;
}

/* ---- Public API ---------------------------------------------------------- */

void Audio_Init(void)
{
    if (g_inited) return;
    synth_all();
    bool any = false;
    for (int i = 0; i < NUM_CHANNELS; i++) any |= ch_open(i);
    g_inited = true;
    if (!any) {
        /* No wave device: stay initialised but silent. */
        for (int i = 0; i < NUM_CHANNELS; i++) g_ch[i].hwo = NULL;
    }
}

void Audio_Shutdown(void)
{
    if (!g_inited) return;
    for (int i = 0; i < NUM_CHANNELS; i++) {
        if (!g_ch[i].hwo) continue;
        waveOutReset(g_ch[i].hwo);
        if (g_ch[i].prepared)
            waveOutUnprepareHeader(g_ch[i].hwo, &g_ch[i].hdr, sizeof(WAVEHDR));
        waveOutClose(g_ch[i].hwo);
        memset(&g_ch[i], 0, sizeof(Channel));
    }
    free_all();
    g_inited = false;
}

void Audio_Play(Sfx s)
{
    if (s < SFX_WAKA || s > SFX_EXTRA) return;
    /* Prefer an idle SFX channel (melody channel is reserved). */
    for (int i = 0; i < MELODY_CH; i++)
        if (g_ch[i].hwo && ch_idle(&g_ch[i])) { ch_play(i, &g_sfx[s]); return; }
    /* All busy: steal channel 0. */
    ch_play(0, &g_sfx[s]);
}

void Audio_Melody(int id)
{
    if (id != MELODY_OPENING) return;
    ch_play(MELODY_CH, &g_melodies[id]);
}

void Audio_StopAll(void)
{
    if (!g_inited) return;
    for (int i = 0; i < NUM_CHANNELS; i++)
        if (g_ch[i].hwo) waveOutReset(g_ch[i].hwo);
}

void Audio_Mute(bool m)
{
    g_muted = m;
    if (m) Audio_StopAll();
}
