/* SPDX-License-Identifier: MPL-2.0 – ORBWEAVER */
/* Looper. One mono loop, taken before the vault and played back into it, so the space is live and never cut at the seam.
 * 22.05 kHz (or 11.025 at half speed), 4 bits a sample. Every 256 samples carry the decoder's state: an overdub can
 * start and stop at any of them without disturbing what follows. Included by dsp.h. */
#define LB_S 256u                                         /* samples a block */
#define LB_B 132u                                         /* its bytes: predictor, index, 128 of data */
#ifdef LOOP_PCM                                           /* VIBE: 16 bits, 44.1 kHz (22.05 at half speed), 60 s */
#define LB_N 10336u
#define LOOP_MAX (LB_N * LB_S)
static int16_t lp_pcm[LOOP_MAX];
#else
#ifndef LOOP_RAM
#define LOOP_RAM 379u
#endif
#define LOOP_POOL 173u
#define LB_N (LOOP_RAM + LOOP_POOL)
#define LOOP_MAX (LB_N * LB_S)
static uint8_t lp_a[LOOP_RAM * LB_B] __attribute__((aligned(4)));
static uint8_t lp_b[LOOP_POOL * LB_B] WT_MEM;
#endif
enum { LS_EMPTY, LS_ARMED, LS_REC, LS_PLAY, LS_DUB, LS_STOP, LS_ENDING };      /* ENDING: recording on to the next step */
enum { LC_NONE, LC_PRESS, LC_STOP, LC_CLEAR };
enum { L_LEVEL, L_KEEP, L_LOWS, L_SPEED, NL };
typedef struct { int32_t pred, idx; } adp_t;
typedef struct {
    uint32_t state, pos, len, mark, half, beat, seam, dip, odd, dubbing, seg;
    adp_t dec, enc;
    float y0, y1, g, lows, in_g, ap1, ap2, ax1, ax2, fr;
    z2_t i1, i2, o1, o2, b1, b2;
} loop_t;
static loop_t LP;
#ifdef LOOP_PCM
#define LP_SEG 224u
#else
#define LP_SEG 96u
#endif
static uint8_t lp_pk[LP_SEG];                             /* the loop's outline, for the screen */
INL void lp_peak(uint32_t pos, float v, uint32_t *seg)
{
    uint32_t s = pos / (LOOP_MAX / LP_SEG); int32_t a = (int32_t)(v * 255.0f);
    if (s >= LP_SEG) return;
    if (a < 0) a = -a;
    if (a > 255) a = 255;
    if (s != *seg) { *seg = s; lp_pk[s] = 0; }
    if (a > lp_pk[s]) lp_pk[s] = (uint8_t)a;
}
#ifdef LPSTAT
static double lps, lpn;
#endif
static volatile uint32_t lp_cmd;
static int16_t lp_step[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
static int8_t lp_adj[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
#ifndef LOOP_PCM
INL uint8_t *lp_blk(uint32_t b) { return b < LOOP_RAM ? lp_a + b * LB_B : lp_b + (b - LOOP_RAM) * LB_B; }
#endif
INL int32_t adp_dec(adp_t *a, uint32_t c)
{
    int32_t st = lp_step[a->idx], d = st >> 3;
    if (c & 4u) d += st;
    if (c & 2u) d += st >> 1;
    if (c & 1u) d += st >> 2;
    a->pred += (c & 8u) ? -d : d;
    if (a->pred > 32767) a->pred = 32767;
    if (a->pred < -32768) a->pred = -32768;
    a->idx += lp_adj[c & 7u];
    if (a->idx < 0) a->idx = 0;
    if (a->idx > 88) a->idx = 88;
    return a->pred;
}
INL uint32_t adp_enc(adp_t *a, int32_t x)
{
    int32_t st = lp_step[a->idx], d = x - a->pred; uint32_t c = 0;
    if (d < 0) { c = 8u; d = -d; }
    if (d >= st) { c |= 4u; d -= st; }
    if (d >= st >> 1) { c |= 2u; d -= st >> 1; }
    if (d >= st >> 2) c |= 1u;
    adp_dec(a, c);
    return c;
}
INL float lpf(z2_t *z, float x, float b0, float a1, float a2)
{
    float y = b0 * x + z->a;
    z->a = 2.0f * b0 * x - a1 * y + z->b; z->b = b0 * x - a2 * y;
    return y;
}
INL float knee(float x)                                   /* straight to 0.6, then rounds off: layers add up without grit */
{
    if (x > 0.6f) return 0.6f + 0.35f * sat((x - 0.6f) * 2.857f);
    if (x < -0.6f) return -0.6f + 0.35f * sat((x + 0.6f) * 2.857f);
    return x;
}
/* one loop sample: in, out */
INL float lp_tick(loop_t *k, float in, float keep)
{
#ifdef LOOP_PCM
    uint32_t o = k->pos % LB_S, w; float y = 0.0f, f;
#else
    uint32_t b = k->pos / LB_S, o = k->pos % LB_S, c, w; uint8_t *q = lp_blk(b), *d; int32_t old = 0; float y = 0.0f, f;
#endif
    w = k->state == LS_REC || k->state == LS_ENDING;
    if (!w) {
#ifdef LOOP_PCM
        if (o == 0) k->dubbing = k->state == LS_DUB || k->seam || k->in_g > 0.001f;
        y = (float)lp_pcm[k->pos] * (1.0f / 24000.0f);
#else
        if (o == 0) {
            k->dec.pred = (int16_t)(q[0] | q[1] << 8); k->dec.idx = q[2] > 88 ? 88 : q[2];
            k->dubbing = k->state == LS_DUB || k->seam || k->in_g > 0.001f;
        }
        c = q[4 + (o >> 1)]; old = adp_dec(&k->dec, (o & 1u) ? c >> 4 : c & 15u);
        y = (float)old * (1.0f / 24000.0f);
#endif
        w = k->dubbing;
    }
    if (w) {
#ifndef LOOP_PCM
        if (o == 0) { if (k->state != LS_REC && k->state != LS_ENDING) { k->enc = k->dec; } q[0] = (uint8_t)k->enc.pred; q[1] = (uint8_t)(k->enc.pred >> 8); q[2] = (uint8_t)k->enc.idx; }
#endif
        if (k->state == LS_REC || k->state == LS_ENDING) f = knee(in);
        else if (k->seam) {                               /* the first 23 ms after recording: what is still sounding fades into the loop's start */
            float u = (float)(int32_t)k->seam * (1.0f / 512.0f); f = knee(in * u + y * (1.0f - u)); k->seam--; y = f;
        } else {
            float t = k->state == LS_DUB ? 1.0f : 0.0f;   /* the new layer comes and goes over a few ms */
            k->in_g += (t - k->in_g) * 0.02f; f = knee(y * (1.0f - k->in_g * (1.0f - keep)) + in * k->in_g);
        }
#ifdef LOOP_PCM
        { float v = f * 24000.0f; lp_pcm[k->pos] = (int16_t)(int32_t)(v > 32767.0f ? 32767.0f : v < -32768.0f ? -32768.0f : v); }
#else
        c = adp_enc(&k->enc, (int32_t)(f * 24000.0f));
#ifdef LPSTAT
        { double w_ = f * 24000.0, e_ = w_ - k->enc.pred; lps += w_ * w_; lpn += e_ * e_; }
#endif
        d = &q[4 + (o >> 1)];
        *d = (uint8_t)((o & 1u) ? (*d & 15u) | c << 4 : (*d & 0xF0u) | c);
#endif
    }
    if (k->dip) { uint32_t e = k->pos < k->len - k->pos ? k->pos : k->len - k->pos; if (e < 64u) y *= (float)(int32_t)e * (1.0f / 64.0f); }
    k->pos++;
    return y;
}
static float lp_k[4] = {1.0f, 1.0f, 1.0f, 0.0f};
INL void lp_finish(loop_t *k, uint32_t len, uint32_t dip)
{
    if (len < 2048u) { k->state = LS_EMPTY; k->pos = k->len = 0; return; }       /* under a tenth of a second: a slip */
    k->len = len; k->dip = dip; k->seam = dip ? 0u : 512u; k->pos = dip ? k->pos - len : 0u; k->in_g = 0.0f;
    if (k->pos) { k->pos -= k->pos % LB_S; }
    k->state = LS_PLAY;
}
/* l, r: the top layer, pre-vault. sub: the foundation. Adds the loop's top to l, r and its lows to lo */
MASS_FN loop_block(float *l, float *r, const float *sub, float *lo, const float *kn, uint32_t sync, uint32_t beat, float lev)
{
    loop_t *k = &LP; uint32_t fil, i, cmd = lp_cmd, step = beat != k->beat, div; float tg, tl, b0, a1, a2;
    k->beat = beat;
    for (i = 0; i < NL; i++) lp_k[i] += (kn[i] - lp_k[i]) * 0.05f;
    if (cmd) {
        lp_cmd = LC_NONE;
        if (cmd == LC_CLEAR) { k->state = LS_EMPTY; k->pos = k->len = 0; }
        else if (cmd == LC_STOP) { if (k->state == LS_PLAY || k->state == LS_DUB) k->state = LS_STOP; else if (k->state == LS_STOP) { k->state = LS_PLAY; k->pos = 0; } }
        else if (k->state == LS_EMPTY) { k->half = kn[L_SPEED] < 0.5f ? 1u : 0u; k->state = LS_ARMED; }
        else if (k->state == LS_ARMED) k->state = LS_EMPTY;
        else if (k->state == LS_REC) { if (sync) k->state = LS_ENDING; else lp_finish(k, k->pos, 0); }
        else if (k->state == LS_PLAY) k->state = LS_DUB;
        else if (k->state == LS_DUB) k->state = LS_PLAY;
        else if (k->state == LS_STOP) { k->state = LS_PLAY; k->pos = 0; }
    }
    if (k->state == LS_ARMED && (sync ? step : lev > 0.01f)) { k->state = LS_REC; k->pos = k->mark = 0; k->enc.pred = k->enc.idx = 0; k->odd = 0; k->seg = 999u; }
    else if (step && (k->state == LS_REC || k->state == LS_ENDING)) { if (k->state == LS_ENDING) lp_finish(k, k->pos, 0); else k->mark = k->pos; }
    if (k->state == LS_EMPTY || k->state == LS_ARMED) { for (i = 0; i < CHUNK; i++) lo[i] = 0.0f; k->g = 0.0f; k->y0 = k->y1 = 0.0f; return; }
    if (k->state != LS_REC && k->state != LS_ENDING) k->half = kn[L_SPEED] < 0.5f ? 1u : 0u;
#ifdef LOOP_PCM
    div = k->half ? 2u : 1u; fil = k->half;                 /* full speed: the loop's own rate, nothing to filter */
    if (k->half) { b0 = 0.1985591f; a1 = -0.4067337f; a2 = 0.2009702f; } else { b0 = 1.0f; a1 = a2 = 0.0f; }
#else
    div = k->half ? 4u : 2u; fil = 1u;
    if (k->half) { b0 = 0.0621318f; a1 = -1.1817529f; a2 = 0.4302802f; } else { b0 = 0.1985591f; a1 = -0.4067337f; a2 = 0.2009702f; }
#endif
    tg = k->state == LS_PLAY || k->state == LS_DUB ? lp_k[L_LEVEL] * 1.2f : 0.0f;
    tl = lp_k[L_LOWS] * (1.0f - 0.7f * clampf(lev * 1.5f, 0.0f, 1.0f));          /* one bass at a time: the loop's lows step back under a live note */
    for (i = 0; i < CHUNK; i++) {
        float in = 0.5f * (l[i] + r[i]) + sub[i], y, z;
        if (fil) in = lpf(&k->i2, lpf(&k->i1, in, b0, a1, a2), b0, a1, a2);
        if (k->odd == 0) {
            k->y0 = k->y1; k->y1 = 0.0f;
            if (k->state == LS_REC || k->state == LS_ENDING) {
                lp_peak(k->pos, in, &k->seg); lp_tick(k, in, 1.0f);
                if (k->pos >= LOOP_MAX) { if (sync && k->mark) lp_finish(k, k->mark, 1); else lp_finish(k, k->pos, 0); }
            } else if (k->state != LS_STOP || k->g > 0.001f) {
                { uint32_t at = k->pos; k->y1 = lp_tick(k, in, lp_k[L_KEEP]); if (k->dubbing) lp_peak(at, k->y1 + in * k->in_g, &k->seg); }
                if (k->pos >= k->len) k->pos = 0;
            }
        }
#ifdef LOOP_PCM
        y = k->y0 + (k->y1 - k->y0) * (float)(int32_t)k->odd * 0.5f;
#else
        y = k->y0 + (k->y1 - k->y0) * (float)(int32_t)k->odd * (k->half ? 0.25f : 0.5f);
#endif
        if (++k->odd >= div) k->odd = 0;
        k->g += (tg - k->g) * 0.004f; k->lows += (tl - k->lows) * 0.0008f;
        if (fil) y = lpf(&k->o2, lpf(&k->o1, y, b0, a1, a2), b0, a1, a2);
        y *= k->g;
        lo[i] = lpf(&k->b2, lpf(&k->b1, y, 9.808e-5f, -1.97179305f, 0.97218537f), 9.808e-5f, -1.97179305f, 0.97218537f) * k->lows;
        /* width for a mono loop: two allpasses on one side */
        z = -0.82f * y + k->ax1 + 0.82f * k->ap1; k->ax1 = y; k->ap1 = z;
        { float z2 = -0.45f * z + k->ax2 + 0.45f * k->ap2; k->ax2 = z; k->ap2 = z2; z = z2; }
        l[i] += y; r[i] += z;
    }
}
