/* SPDX-License-Identifier: GPL-3.0-only
 * TONITOR: the master delay. Mono, before the reverb: the tracks' delay sends (SHIFT + KNOB 4) summed, its echoes
 * to both sides of the master and half of them into the reverb. Its line: 2 s at FS / 2 (22.05 kHz), 8-bit mu-law
 * as the granulator's -- 44 100 bytes in the pool (the RAM beside the code is the engines' now: app.ld .fast_text). Each echo through a one-pole low-pass (DAMP) and the feedback (at most 0.95).
 * TIME 20 ms .. 2 s on a log scale; a change of it glides (~0.1 s), so the echoes bend in pitch, as a tape's would,
 * rather than click. Parameters 0 .. 100 from the main loop (DELAY page: SHIFT + SEQ) */

#define DL_N 44100u                     /* 2 s at FS / 2 */
static uint8_t dl_a[DL_N] POOL;
static struct {
    uint32_t w;                         /* where the next sample is written */
    int32_t t;                          /* the delay now, Q8 samples at FS / 2 (it glides to dl_t_want) */
    int32_t lp;                         /* the damping's state */
    int32_t prev;                       /* the last echo, for the line drawn to the next */
} dl;
static volatile int32_t dl_t_want = 400 * 22 * 256, dl_fb, dl_damp = Q15, dl_mix;

AINL int32_t dl_get(uint32_t i) { return gr_dec(dl_a[i]); }
AINL uint8_t dl_put(uint32_t i, int32_t x)
{
    uint8_t enc = absi(x) < 4 ? 0u : gr_enc(x);   /* (silence as silence: the code's first step is 6, not 0) */
    dl_a[i] = enc;
    return (uint8_t)(enc & 0x7Fu);
}

/* TIME as ms: 20 x 100^(v / 100) */
static int32_t dl_ms(int32_t v) { return (int32_t)((20u * exp2_q16(clampi(v, 0, 100) * 4354 + (clampi(v, 0, 100) * 12) / 100)) >> 16); }

static void dl_param(int32_t time, int32_t fb, int32_t damp, int32_t mix)   /* each 0..100 (main loop) */
{
    int32_t ms = dl_ms(time);
    dl_t_want = clampi(ms * 22 * 256 + ms * 13, 2 * 256, (int32_t)(DL_N - 4u) * 256);   /* x 22.05 */
    dl_fb = clampi(fb, 0, 100) * (LV(0.95) / 100);
    dl_damp = Q15 - clampi(damp, 0, 100) * (LV(0.88) / 100);   /* (the low-pass's coefficient: 1 none .. 0.12) */
    dl_mix = clampi(mix, 0, 100) * (Q15 / 100);
}

static void dl_init(void)
{
    memset(dl_a, 0x80, sizeof dl_a);    /* (mu-law's zero is not 0x00: 0x80 is -0, silence either way) */
    memset(&dl, 0, sizeof dl);
    dl.t = dl_t_want;
}

/* a block: in (mono, CTL) into the line; the echoes added to l and r, half of them to rvin.
 * Returns bit 0: non-zero encoded magnitude written to dl_a; bit 1: non-zero send to rvin;
 * bit 2: echo exceeds the silence threshold (8 before halving for the send). */
static FAST uint32_t dl_block(const int32_t *in, int32_t *l, int32_t *r, int32_t *rvin)
{
    uint32_t i, flags = 0, i0 = 0, f = 0;
    int32_t t = dl.t, tap = 0;
    uint32_t w = dl.w;
    int32_t fb = dl_fb, damp = dl_damp, mix = dl_mix, tw = dl_t_want;
    for (i = 0; i + 1u < CTL; i += 2u) {
        int32_t x, y, o0, wv;
        /* At a steady time, find the fraction once and reuse the second tap on the
         * next step (at least two samples of delay, so this write can't change it). */
        int32_t step = (tw - t) >> 11;
        if (!i || step) {
            uint32_t p;
            t += step;
            p = ((w + DL_N) << 8) - (uint32_t)t;
            i0 = p >> 8;
            f = p & 255u;
            if (i0 >= DL_N)
                i0 -= DL_N;
            tap = dl_get(i0);
        }
        y = tap;
        if (++i0 >= DL_N)
            i0 = 0;
        tap = dl_get(i0);
        y += ((tap - y) * (int32_t)f) >> 8;
        /* Decoded taps, interpolation and the one-pole stay within +/-32767.
         * Even the largest difference times damp fits in 32 bits (65534 * Q15). */
        dl.lp += ((y - dl.lp) * damp) >> 15;
        x = (in[i] + in[i + 1u]) >> 1;
        wv = x + ((dl.lp * fb) >> 15);                    /* gr_enc clamps the magnitude to 32767 */
        if (dl_put(w, wv))
            flags |= 1u;
        if (++w >= DL_N)
            w = 0;
        y = (dl.lp * mix) >> 15;
        o0 = (dl.prev + y) >> 1;                         /* drawn out to the full rate: half-way, then the echo */
        dl.prev = y;
        l[i] += o0;
        r[i] += o0;
        l[i + 1u] += y;
        r[i + 1u] += y;
        if ((o0 >> 1) | (y >> 1)) {
            flags |= 2u;
            if (absi(o0) > 8 || absi(y) > 8)
                flags |= 4u;
        }
        rvin[i] += o0 >> 1;
        rvin[i + 1u] += y >> 1;
    }
    dl.t = t;
    dl.w = w;
    return flags;
}
