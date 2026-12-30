/* SPDX-License-Identifier: MPL-2.0 – PALMISTRY */
/* The eight voices. Included by dsp.h. Hurdy-gurdy, bagpipes, choir and organ share one 56 KB wavetable set; plucked,
 * harp and bowed share two banks of six short string lines (48 KB), one bank for slot A and one for slot B, so any two
 * voices can sound together in the memory Orbweaver's four engines used. */
enum { W_GLOT, W_STRING, W_CHANT, W_CHANT2, W_REED, W_GUT, W_PRINC, W_FLUTE };
static uint32_t v_rng = 0x1234567u;
INL float rnd(void) { v_rng = v_rng * 1664525u + 1013904223u; return (float)(int32_t)v_rng * (1.0f / 2147483648.0f); }
INL float fsqrt(float x)
{
    union { float f; int32_t i; } u;
    u.f = x; u.i = (u.i >> 1) + 0x1FBD1DF5;
    u.f = 0.5f * (u.f + x / u.f); return 0.5f * (u.f + x / u.f);
}
INL float small_atan(float x) { return x < 1.0f ? x / (1.0f + 0.28f * x * x) : 1.57079633f - 1.0f / (x + 0.28f / x); }
INL uint32_t inc(float hz) { return (uint32_t)(int32_t)(clampf(hz, 0.0f, 15000.0f) * (Q32F / SR_HZ)); }
/* a slow, smooth random walk, -1 to 1 */
typedef struct { float v, t; int32_t n; } walk_t;
INL float walk(walk_t *w, float rate) { if (--w->n <= 0) { w->t = rnd(); w->n = 60 + (int32_t)((rnd() + 1.0f) * 220.0f); } w->v += (w->t - w->v) * rate; return w->v; }
/* a wavetable at a pitch */
typedef struct { const int16_t *q; uint32_t sh; } wt_t;
INL wt_t wt_at(uint32_t frame, float hz)
{
    wt_t w; uint32_t lv;
    for (lv = 0; lv < WT_LEVELS - 1u && hz * (float)(int32_t)(256u >> lv) > 19000.0f; lv++) ;
    w.q = wt_lev[lv].base + (int32_t)frame * (wt_lev[lv].n + 1); w.sh = wt_lev[lv].shift; return w;
}
INL float wt_rd(const wt_t *w, uint32_t p)
{
    const int16_t *q = w->q + (p >> w->sh);
    float f = (float)(int32_t)((p << (32u - w->sh)) >> 16) * (1.0f / 65536.0f), a = (float)q[0];
    return (a + f * ((float)q[1] - a)) * (1.0f / 32768.0f);
}
/* a two-pole resonance, peak gain 1: throats and wooden bodies */
typedef struct { float y1, y2, x1, x2; } res_t;
typedef struct { float g, b1, b2; } resk_t;
INL resk_t res_k(float hz, float bw)
{
    resk_t k; float r = 1.0f - 3.14159265f * bw / SR_HZ;
    k.b2 = r * r; k.b1 = 2.0f * r * osc_sin(inc(hz) + 0x40000000u); k.g = 0.5f * (1.0f - r * r); return k;
}
INL float res_run(res_t *z, const resk_t *k, float x)
{
    float y = k->g * (x - z->x2) + k->b1 * z->y1 - k->b2 * z->y2;
    z->x2 = z->x1; z->x1 = x; z->y2 = z->y1; z->y1 = y; return y;
}
/* where the drones sit: following the note, or fixed as on the instrument. Returns the drone's tonic in Hz */
enum { DR_FIFTH, DR_OCT, DR_DA, DR_GD };
INL float drone_hz(float hz, uint32_t tune) { return tune == DR_DA ? 146.832f : tune == DR_GD ? 97.9989f : hz; }

/* ============================ hurdy-gurdy: WHEEL BUZZ DRONES ============================ */
typedef struct { uint32_t ph[6], wheel, trig; float dog, lpn, hpz, rate; res_t bl[3], br[3]; walk_t w; } gurdy_t;
static gurdy_t GU;
static float BODY_G[3][3] = {{285.0f, 90.0f, 1.0f}, {760.0f, 190.0f, 1.1f}, {2350.0f, 620.0f, 0.9f}};
MASS_FN gurdy_block(mass_t *s, float *l, float *r, float drift, const ctl_t *t)
{
    gurdy_t *k = &GU; float un = s->p[P_A], bz = s->p[P_B], dr = s->p[P_C], hz = s->hz, d = drone_hz(hz, t->chord), f[6], am, wob, bow, dogt; uint32_t i, o, st[6]; wt_t w[6]; resk_t bk[3];
    float fifth = t->chord == DR_OCT ? 1.0f : 1.4983f;
    if (k->trig != t->trig) { k->trig = t->trig; k->dog = 1.0f; }                         /* a new note is a jerk of the crank */
    {   uint32_t p0 = k->wheel; k->rate += (0.9f + 1.5f * un - k->rate) * 0.01f; k->wheel += (uint32_t)(int32_t)(k->rate * (1.0f + 0.12f * walk(&k->w, 0.01f)) * (float)CHUNK * (Q32F / SR_HZ));
        if (bz > 0.35f && ((p0 ^ k->wheel) >> 30)) { float c = (k->wheel >> 30) == 0u ? 1.0f : 0.62f; c *= clampf((bz - 0.35f) * 2.2f, 0.0f, 1.0f); if (c > k->dog) k->dog = c; } }   /* four strokes a turn */
    k->dog *= 0.9915f;
    wob = (osc_sin(k->wheel) * 0.6f + 0.4f * osc_sin(k->wheel * 2u + 0x31000000u) + 0.5f * k->w.v);
    am = 1.0f + 0.30f * un * wob; bow = 1.0f + (0.0012f + 0.0030f * un) * wob + 0.004f * drift;
    f[0] = hz * bow; f[1] = hz * bow * 1.0031f; f[2] = d * 0.5f * (1.0f + (bow - 1.0f) * 0.5f); f[3] = d * fifth * (2.0f - bow); f[4] = d * fifth * 0.25f * 0.9985f; f[5] = hz * 2.0f * bow * 0.9982f;
    if (f[4] < 36.0f) f[4] *= 2.0f;
    for (o = 0; o < 6u; o++) { st[o] = inc(f[o]); w[o] = wt_at(o == 2u || o == 4u ? W_GUT : W_STRING, f[o]); }
    for (i = 0; i < 3u; i++) bk[i] = res_k(BODY_G[i][0], BODY_G[i][1]);
    dogt = 0.62f - 0.50f * bz * (0.35f + 0.65f * k->dog);
    for (i = 0; i < CHUNK; i++) {
        float a, b, c, e, n, x, y, v[6];
        for (o = 0; o < 6u; o++) { k->ph[o] += st[o]; v[o] = wt_rd(&w[o], k->ph[o]); }
        k->lpn += 0.35f * (rnd() - k->lpn);
        n = k->lpn * (0.10f + 0.22f * un);                                                 /* rosin: noise only where the string moves */
        a = (v[0] * (1.0f + n) + v[1] * (1.0f - n)) * 0.62f + 0.20f * v[5];
        b = (v[2] * 1.05f + v[4] * 0.8f) * dr;
        /* the dog: a loose bridge that leaves the soundboard and slaps back once a cycle */
        e = v[3] - dogt; e = e > 0.0f ? e : 0.0f; e = sat(e * 9.0f); c = e - k->hpz; k->hpz += 0.30f * c;
        c = c * (1.3f + 1.2f * k->lpn) * bz * (0.30f + 1.25f * k->dog) + 0.42f * v[3] * dr;
        x = (a + b + c) * am;
        y = 0.55f * x + bk[0].g * 0.0f;
        l[i] = y + 0.75f * res_run(&k->bl[0], &bk[0], x) + 0.9f * res_run(&k->bl[1], &bk[1], x + 0.25f * a) + 0.8f * res_run(&k->bl[2], &bk[2], x + c);
        x = (a * 0.92f + b * 1.05f + c) * am;
        r[i] = 0.55f * x + 0.75f * res_run(&k->br[0], &bk[0], x) + 0.9f * res_run(&k->br[1], &bk[1], x - 0.25f * a) + 0.8f * res_run(&k->br[2], &bk[2], x + 0.6f * c);
    }
}

/* ============================ bagpipes: REED SAG DRONES ============================ */
typedef struct { uint32_t ph[5], trig; float press, grace, hz; walk_t w, w2; res_t nl, nr; } pipes_t;
static pipes_t BP;
MASS_FN pipes_block(mass_t *s, float *l, float *r, float drift, const ctl_t *t)
{
    pipes_t *k = &BP; float rd = s->p[P_A], sg = s->p[P_B], dr = s->p[P_C], d, pr, f[5], fx, tgt; uint32_t i, o, st[5]; wt_t w[5], w1[2], wd; resk_t nk;
    if (k->trig != t->trig) { k->trig = t->trig; if (s->level < 0.03f) k->press = 0.45f; else k->grace = 1.0f; }     /* from silence the bag fills; between notes a finger flicks */
    tgt = t->gate > 0.0f ? 1.0f : 0.80f;
    k->press += (tgt - k->press) * 0.004f;
    pr = k->press - sg * 0.12f * (0.5f + 0.5f * walk(&k->w, 0.004f)) - sg * 0.06f * walk(&k->w2, 0.02f) + 0.03f * drift;
    k->grace = k->grace > 0.03f ? k->grace - 0.024f : 0.0f;                                /* about 30 ms */
    d = drone_hz(s->hz, t->chord); while (d > 180.0f) d *= 0.5f;
    f[0] = s->hz * (k->grace > 0.0f ? 1.33484f : 1.0f) * (1.0f + (pr - 1.0f) * 0.16f); f[1] = f[0] * 1.0042f;
    f[2] = d * (1.0f + (pr - 1.0f) * 0.07f); f[3] = d * 1.0036f * (1.0f + (pr - 1.0f) * 0.10f); f[4] = d * (t->chord == DR_FIFTH ? 0.749154f : 0.5f) * (1.0f + (pr - 1.0f) * 0.05f);
    fx = clampf(rd * 0.85f + (pr - 0.9f) * 0.8f, 0.0f, 1.0f);
    for (o = 0; o < 5u; o++) { st[o] = inc(f[o]); w[o] = wt_at(o < 2u ? W_CHANT : W_REED, f[o]); }
    w1[0] = wt_at(W_CHANT2, f[0]); w1[1] = wt_at(W_CHANT2, f[1]); wd = wt_at(W_GUT, f[4]);
    nk = res_k(1180.0f + 500.0f * rd, 420.0f);
    dr *= clampf((k->press - 0.5f) * 3.0f, 0.15f, 1.0f);
    for (i = 0; i < CHUNK; i++) {
        float v[5], a, b, x, y;
        for (o = 0; o < 5u; o++) { k->ph[o] += st[o]; v[o] = wt_rd(&w[o], k->ph[o]); }
        a = wt_rd(&w1[0], k->ph[0]); b = wt_rd(&w1[1], k->ph[1]);
        v[0] += fx * (a - v[0]); v[1] += fx * (b - v[1]);
        a = v[0] * 0.95f + v[1] * 0.45f; b = v[0] * 0.45f + v[1] * 0.95f;
        x = a + dr * (0.85f * v[2] + 0.35f * v[3] + 0.9f * (0.6f * v[4] + 0.6f * wt_rd(&wd, k->ph[4]))); y = b + dr * (0.35f * v[2] + 0.85f * v[3] + 0.9f * (0.6f * v[4] + 0.6f * wt_rd(&wd, k->ph[4])));
        l[i] = 0.62f * x + 0.7f * res_run(&k->nl, &nk, x); r[i] = 0.62f * y + 0.7f * res_run(&k->nr, &nk, y);
    }
}

/* ============================ amateur choir: VOWEL TUNE BREATH ============================ */
#define SING 8u
typedef struct { uint32_t ph, vib; float hz, amp, sc; int32_t wait, late; walk_t w; } singer_t;
typedef struct { singer_t v[SING]; uint32_t trig; float want, n1; res_t z[2][4]; walk_t vw; } choir_t;
static choir_t CH;
static float VOW[5][4] = {{300.0f, 700.0f, 2250.0f, 3100.0f}, {420.0f, 820.0f, 2450.0f, 3200.0f}, {720.0f, 1150.0f, 2550.0f, 3350.0f}, {520.0f, 1650.0f, 2550.0f, 3400.0f}, {300.0f, 2050.0f, 2800.0f, 3500.0f}};   /* oo oh ah eh ee */
static float VOA[5][4] = {{1.0f, 0.42f, 0.05f, 0.03f}, {1.0f, 0.62f, 0.09f, 0.06f}, {1.0f, 0.80f, 0.20f, 0.12f}, {1.0f, 0.55f, 0.32f, 0.16f}, {1.0f, 0.38f, 0.30f, 0.20f}};
static float PART[4][8] = {{1.0f, 0.5f, 1.0f, 0.5f, 1.0f, 0.5f, 1.0f, 2.0f}, {1.0f, 0.5f, 0.749154f, 1.0f, 0.5f, 1.4983f, 1.0f, 0.749154f}, {1.0f, 0.5f, 1.189207f, 1.4983f, 0.5f, 1.0f, 0.749154f, 1.189207f}, {1.0f, 0.5f, 1.059463f, 0.749154f, 0.5f, 1.0f, 1.414214f, 0.7937f}};
static float SVIB[8] = {5.1f, 4.4f, 5.6f, 4.8f, 6.1f, 4.1f, 5.3f, 4.6f}, SOFF[8] = {0.1f, -0.3f, -0.8f, 0.25f, -0.55f, 0.6f, -1.0f, 0.35f};
MASS_FN choir_block(mass_t *s, float *l, float *r, float drift, const ctl_t *t)
{
    choir_t *k = &CH; float bad = s->p[P_B], br = s->p[P_C], u, fx, gf[4], pl[8], pr[8], amp[8], da[8]; uint32_t i, o, n, st[8]; wt_t w[8]; resk_t fk[2][4];
    int fresh = 0;
    if (k->trig != t->trig) { k->trig = t->trig; fresh = s->level < 0.03f; for (o = 0; o < SING; o++) { singer_t *q = &k->v[o]; q->late = (int32_t)((8.0f + 330.0f * bad) * (0.5f + 0.5f * rnd()) * (o == 0u ? 0.15f : 1.0f)); if (fresh) { q->amp = 0.0f; q->sc = -1.0f; q->hz = s->hz * PART[t->chord & 3u][o]; } } }   /* they do not come in together */
    u = clampf(s->p[P_A] + 0.10f * s->p[P_MOTION] * walk(&k->vw, 0.003f), 0.0f, 1.0f) * 3.999f; n = (uint32_t)(int32_t)u; fx = u - (float)(int32_t)n;
    for (i = 0; i < 4u; i++) {
        float f = VOW[n][i] + fx * (VOW[n + 1u][i] - VOW[n][i]);
        gf[i] = (VOA[n][i] + fx * (VOA[n + 1u][i] - VOA[n][i])) * (i < 2u ? 4.4f : 6.0f);
        if (i == 0u && f < s->hz * 0.9f) f = s->hz * 0.9f;                                    /* a high note opens the mouth */
        fk[0][i] = res_k(f * 0.96f, 60.0f + f * 0.07f); fk[1][i] = res_k(f * 1.05f, 65.0f + f * 0.07f);
    }
    for (o = 0; o < SING; o++) {
        singer_t *q = &k->v[o]; float to = s->hz * PART[t->chord & 3u][o], cents, a1;
        while (to > 900.0f) to *= 0.5f;
        if (to < 60.0f) to *= 2.0f;
        if (q->late > 0) q->late--; else { q->hz += (to - q->hz) * (0.05f - 0.035f * bad); q->sc *= 0.985f; }
        a1 = (t->gate > 0.0f && q->late > 0 && q->amp < 0.02f) ? 0.0f : 1.0f; amp[o] = q->amp; q->amp += (a1 * (0.82f + 0.18f * q->w.v) - q->amp) * 0.02f; da[o] = (q->amp - amp[o]) * (1.0f / (float)CHUNK);
        q->vib += inc(SVIB[o] * (1.0f + 0.15f * q->w.v)) * CHUNK;
        cents = (6.0f + 16.0f * bad) * osc_sin(q->vib) * (0.4f + 0.6f * q->amp) + (5.0f + 38.0f * bad) * SOFF[o] * 0.7f + (7.0f + 34.0f * bad) * walk(&q->w, 0.005f) + 120.0f * bad * q->sc + 6.0f * drift;
        u = q->hz * exp2_fast(cents * (1.0f / 1200.0f)); st[o] = inc(u); w[o] = wt_at(W_GLOT, u);
        pl[o] = o & 1u ? 0.28f : 0.62f; pr[o] = o & 1u ? 0.62f : 0.28f; if (o < 2u) pl[o] = pr[o] = 0.5f;
        if (PART[t->chord & 3u][o] > 1.6f) { pl[o] *= 0.4f; pr[o] *= 0.4f; }
    }
    br = br * br * 0.9f + 0.015f;
    for (i = 0; i < CHUNK; i++) {
        float a = 0.0f, b = 0.0f, v, nz;
        for (o = 0; o < SING; o++) { k->v[o].ph += st[o]; amp[o] += da[o]; v = wt_rd(&w[o], k->v[o].ph) * amp[o]; a += pl[o] * v; b += pr[o] * v; }
        nz = rnd(); k->n1 += 0.6f * (nz - k->n1); nz = (nz - 0.6f * k->n1) * br * 0.5f;
        a += nz; b += nz * 0.8f + rnd() * br * 0.12f;
        l[i] = 0.05f * a + gf[0] * res_run(&k->z[0][0], &fk[0][0], a) + gf[1] * res_run(&k->z[0][1], &fk[0][1], a) + gf[2] * res_run(&k->z[0][2], &fk[0][2], a) + gf[3] * res_run(&k->z[0][3], &fk[0][3], a);
        r[i] = 0.05f * b + gf[0] * res_run(&k->z[1][0], &fk[1][0], b) + gf[1] * res_run(&k->z[1][1], &fk[1][1], b) + gf[2] * res_run(&k->z[1][2], &fk[1][2], b) + gf[3] * res_run(&k->z[1][3], &fk[1][3], b);
    }
}

/* ============================ church organ: RANKS WIND CHIFF ============================ */
#define PIPE 8u
typedef struct { uint32_t ph[PIPE], trig, trem; float sp[PIPE], chf, n1; res_t z, z2; walk_t w; } organ_t;
static organ_t OG;
static float RANK[4][8] = {{1.0f, 0.5f, 2.0f, 1.0f, 3.0f, 4.0f, 0.25f, 8.0f}, {1.0f, 0.5f, 1.4983f, 2.0f, 2.9966f, 0.749154f, 0.25f, 4.0f}, {1.0f, 2.0f, 0.5f, 3.0f, 4.0f, 6.0f, 8.0f, 12.0f}, {1.0f, 0.5f, 2.0f, 5.0f, 3.0f, 4.0f, 0.25f, 10.0f}};
static float RCEN[8] = {0.0f, -0.0009f, 0.0014f, 0.0031f, -0.0017f, 0.0022f, 0.0006f, -0.0026f};
static float RAMP[8] = {0.95f, 0.85f, 0.62f, 0.60f, 0.42f, 0.40f, 0.80f, 0.24f};
MASS_FN organ_block(mass_t *s, float *l, float *r, float drift, const ctl_t *t)
{
    organ_t *k = &OG; float rk = s->p[P_A] * 7.0f + 1.0f, wd = s->p[P_B], cf = s->p[P_C], wind, a[8], da[8]; uint32_t i, o, st[8]; wt_t w[8]; resk_t nk, nk2;
    if (k->trig != t->trig) { k->trig = t->trig; k->chf = 1.0f; for (o = 0; o < PIPE; o++) k->sp[o] *= s->level < 0.03f ? 0.0f : 0.35f; }
    k->trem += inc(3.1f) * CHUNK;
    wind = 1.0f + wd * (0.05f * walk(&k->w, 0.02f) + 0.045f * osc_sin(k->trem) * wd) - wd * 0.05f * k->chf;             /* every new note robs the bellows */
    for (o = 0; o < PIPE; o++) {
        float f = s->hz * RANK[t->chord & 3u][o] * (1.0f + RCEN[o] + 0.0010f * drift) * (1.0f + (wind - 1.0f) * 0.10f), g = clampf(rk - (float)(int32_t)o, 0.0f, 1.0f) * RAMP[o], sp0 = k->sp[o];
        while (f < 30.0f) f *= 2.0f;
        while (f > 7500.0f) f *= 0.5f;                                                     /* mixtures break back */
        k->sp[o] += (1.0f - k->sp[o]) * clampf(f * 0.00011f, 0.007f, 0.11f);                 /* a long pipe is slow to speak */
        a[o] = sp0 * g; da[o] = (k->sp[o] - sp0) * g * (1.0f / (float)CHUNK);
        st[o] = inc(f * (1.0f - 0.012f * (1.0f - k->sp[o]))); w[o] = wt_at(o == 1u || o == 6u ? W_FLUTE : W_PRINC, f);
    }
    nk = res_k(clampf(s->hz * 3.0f, 300.0f, 5000.0f), 160.0f + s->hz * 0.35f); nk2 = res_k(clampf(s->hz * 5.02f, 900.0f, 8000.0f), 700.0f);
    for (i = 0; i < CHUNK; i++) {
        float x = 0.0f, y = 0.0f, v, n;
        for (o = 0; o < PIPE; o++) { k->ph[o] += st[o]; a[o] += da[o]; v = wt_rd(&w[o], k->ph[o]) * a[o]; if (o & 1u) { x += 0.78f * v; y += 0.36f * v; } else { x += 0.42f * v; y += 0.72f * v; } }
        n = rnd(); k->chf = k->chf > 1e-5f ? k->chf * 0.99965f : 0.0f; n *= 0.05f * wd + 1.5f * cf * k->chf * k->chf;
        n = res_run(&k->z, &nk, n) * 1.6f + 0.55f * res_run(&k->z2, &nk2, n);
        l[i] = x * wind + n; r[i] = y * wind + n * 0.85f;
    }
}

/* ============================ bells: STRIKE RING TOLL ============================ */
#define BN 8u
typedef struct { uint32_t ph[BN], bt[BN]; float a[BN], d[BN], st[BN], hz, thud; } bell_t;
typedef struct { bell_t b[2]; uint32_t cur, trig; float next, n1, n2; res_t z; } bells_t;
static bells_t BE;
static float BRAT[4][8] = {{0.5f, 1.0f, 1.189f, 1.506f, 2.0f, 2.662f, 3.011f, 4.166f}, {0.5f, 1.0f, 1.259f, 1.498f, 2.0f, 2.52f, 3.0f, 4.24f}, {1.0f, 1.003f, 3.0f, 3.02f, 5.93f, 2.0f, 9.1f, 4.4f}, {0.5f, 0.713f, 1.0f, 1.414f, 1.87f, 2.33f, 3.17f, 4.61f}};
static float BAMP[8] = {0.62f, 0.60f, 0.72f, 0.30f, 0.85f, 0.42f, 0.36f, 0.26f}, BDEC[8] = {1.0f, 0.62f, 0.50f, 0.34f, 0.30f, 0.17f, 0.13f, 0.08f}, BBEAT[8] = {0.31f, 0.83f, 1.27f, 0.0f, 1.9f, 2.7f, 0.0f, 3.9f};
INL void bell_hit(bells_t *k, float hz, float hard, float vel, uint32_t tune)
{
    bell_t *b; uint32_t o; k->cur ^= 1u; b = &k->b[k->cur];
    while (hz > 1600.0f) hz *= 0.5f;
    while (hz < 98.0f) hz *= 2.0f;
    b->hz = hz; b->thud = vel;
    for (o = 0; o < BN; o++) { float f = hz * BRAT[tune & 3u][o], g = o < 2u ? 1.0f : o < 5u ? 0.45f + 0.75f * hard : 0.10f + 1.5f * hard; b->st[o] = f; b->a[o] = f > 11000.0f ? 0.0f : vel * BAMP[o] * g; b->ph[o] = o * 0x2A000000u; b->bt[o] = 0; }
}
MASS_FN bells_block(mass_t *s, float *l, float *r, float drift, const ctl_t *t)
{
    bells_t *k = &BE; uint32_t i, o, j; float hard = s->p[P_A], ring = s->p[P_B], tl = s->p[P_C], amp[2][8], da[2][8], tau; uint32_t st[2][8]; resk_t nk;
    if (k->trig != t->trig) { k->trig = t->trig; if (t->gate > 0.0f) { bell_hit(k, s->hz = t->hz, hard, 0.55f + 0.45f * t->gate, t->chord); k->next = 1.0f; } }
    if (tl > 0.02f && t->gate > 0.0f) {                                                     /* TOLL: it goes on ringing itself, never quite in time */
        k->next -= (float)CHUNK / SR_HZ / (9.0f * exp2_fast(-tl * 4.6f));
        if (k->next <= 0.0f) { k->next = 1.0f + 0.10f * rnd(); bell_hit(k, s->hz * (v_rng & 0x700u ? 1.0f : 0.749154f), hard * (0.75f + 0.25f * rnd()), 0.62f + 0.2f * rnd(), t->chord); }
    }
    tau = 0.5f * exp2_fast(ring * 4.6f);                                                   /* the hum: half a second to 12 */
    for (j = 0; j < 2u; j++) { bell_t *b = &k->b[j]; float reg = clampf(330.0f / (b->hz + 60.0f), 0.35f, 2.2f);
        for (o = 0; o < BN; o++) {
            float a0 = b->a[o], m0 = 1.0f - 0.36f * (BBEAT[o] > 0.0f ? 0.5f - 0.5f * osc_sin(b->bt[o] + 0x40000000u) : 0.0f), m1; 
            b->a[o] *= 1.0f - clampf((float)CHUNK / SR_HZ / (tau * BDEC[o] * reg), 0.0f, 0.5f); if (b->a[o] < 1e-6f) b->a[o] = 0.0f;
            b->bt[o] += inc(BBEAT[o] * (1.0f + 0.4f * drift)) * CHUNK; m1 = 1.0f - 0.36f * (BBEAT[o] > 0.0f ? 0.5f - 0.5f * osc_sin(b->bt[o] + 0x40000000u) : 0.0f);
            amp[j][o] = a0 * m0; da[j][o] = (b->a[o] * m1 - a0 * m0) * (1.0f / (float)CHUNK); st[j][o] = inc(b->st[o]);
        } }
    nk = res_k(clampf(k->b[k->cur].hz * 5.3f, 500.0f, 6000.0f), 900.0f);
    for (i = 0; i < CHUNK; i++) {
        float x = 0.0f, y = 0.0f, v, n;
        for (j = 0; j < 2u; j++) { bell_t *b = &k->b[j];
            for (o = 0; o < BN; o++) { b->ph[o] += st[j][o]; amp[j][o] += da[j][o]; v = osc_sin(b->ph[o]) * amp[j][o]; if ((o ^ j) & 1u) { x += v; y += 0.55f * v; } else { x += 0.55f * v; y += v; } } }
        { bell_t *b = &k->b[k->cur]; n = rnd() * b->thud * (0.3f + 1.6f * hard); b->thud = b->thud > 1e-5f ? b->thud * 0.9965f : 0.0f; n = res_run(&k->z, &nk, n); }
        l[i] = 0.95f * x + n; r[i] = 0.95f * y + n;
    }
}

/* ============================ strings: six short lines a bank ============================ */
#define SN 6u
#define SL 2048u
static int16_t sline[2][SN][SL] WT_MEM;
typedef struct { float len, want, lp, dc, g, hz, env, ex1, ex2; uint32_t w, burst, pick; float bpos, bamp; int32_t wait; float whz, wvel; } str_t;
typedef struct { str_t s[SN]; uint32_t trig, next, eng; float rep; res_t bl[3], br[3]; int32_t bowc[3]; float bowd[3], bv[3], sl[3], bl1[3], n1; walk_t w[3]; } bank_t;
static bank_t SB[2];
static float PSET[4][6] = {{1.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.4983f, 2.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.4983f, 2.0f, 2.378414f, 2.9966f, 4.0f}, {0.5f, 1.0f, 1.4983f, 2.0f, 2.244924f, 2.9966f}};   /* course, fifth, minor, open */
static float HSET[4][6] = {{1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 2.0f, 4.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.4983f, 2.0f, 2.9966f, 0.0f, 0.0f}, {1.0f, 1.189207f, 1.4983f, 2.0f, 2.378414f, 2.9966f}};    /* one, octaves, fifths, minor */
static float BODY_P[3][3] = {{118.0f, 45.0f, 0.9f}, {240.0f, 70.0f, 1.0f}, {980.0f, 420.0f, 0.55f}}, BODY_H[3][3] = {{92.0f, 60.0f, 0.7f}, {205.0f, 95.0f, 0.8f}, {520.0f, 260.0f, 0.45f}}, BODY_B[3][3] = {{275.0f, 60.0f, 1.0f}, {465.0f, 90.0f, 1.0f}, {2300.0f, 900.0f, 0.65f}};
static uint32_t str_bank;                                 /* which bank this engine has: slot A or B */
static void bank_reset(bank_t *k, uint32_t b, uint32_t e) { uint32_t i, o; for (o = 0; o < SN; o++) { str_t *q = &k->s[o]; q->lp = q->dc = q->env = q->ex1 = q->ex2 = 0.0f; q->burst = 0; q->wait = -1; q->hz = 0.0f; for (i = 0; i < SL; i++) sline[b][o][i] = 0; } for (o = 0; o < 3u; o++) { k->bowd[o] = 1.0f; k->bowc[o] = 900 + (int32_t)o * 700; k->sl[o] = k->bl1[o] = k->bv[o] = 0.0f; } k->rep = 1.0f; k->next = 0; k->eng = e; }
/* PLUCKED: PICK RING STRUM. HARP: TOUCH RING ROLL. Notes go round the strings, so the last ones ring on */
MASS_FN pluck_block(mass_t *s, float *l, float *r, float drift, const ctl_t *t, uint32_t harp)
{
    uint32_t bk = str_bank, i, o, n, hit = 0; bank_t *k = &SB[bk]; float A = s->p[P_A], ring = s->p[P_B], st = s->p[P_C], damp, t60, (*set)[6] = harp ? HSET : PSET, (*bd)[3] = harp ? BODY_H : BODY_P; resk_t rk[3];
    float g[SN], dl[SN], bri;
    if (k->eng != (harp ? ENG_HARP : ENG_PLUCK)) bank_reset(k, bk, harp ? ENG_HARP : ENG_PLUCK);
    if (k->trig != t->trig) { k->trig = t->trig; if (t->gate > 0.0f) { hit = 1; s->hz = t->hz; k->rep = 1.0f; } }
    if (st > 0.5f && t->gate > 0.0f) { k->rep -= (float)CHUNK / SR_HZ / (5.0f * exp2_fast(-(st - 0.5f) * 7.0f)); if (k->rep <= 0.0f) { k->rep = 1.0f + 0.06f * rnd(); hit = 1; } }
    if (hit) {
        float gap = (harp ? 14.0f : 4.0f) + (st < 0.5f ? st * 2.0f : 1.0f) * (harp ? 230.0f : 110.0f);        /* chunks between strings */
        for (n = 0, o = 0; o < 6u; o++) { float ra = set[t->chord & 3u][o]; if (ra <= 0.0f) continue;
            { str_t *q = &k->s[k->next]; float f = s->hz * ra; while (f > 2600.0f) f *= 0.5f; q->whz = f * (1.0f + 0.0012f * rnd()); q->wvel = (0.6f + 0.4f * t->gate) * (0.88f + 0.12f * rnd()) * (n ? 0.8f : 1.0f) * clampf(fsqrt(f * (1.0f / 150.0f)), 0.8f, 2.2f); q->wait = (int32_t)((float)(int32_t)n * gap * (1.0f + 0.1f * rnd())); }
            k->next = (k->next + 1u) % SN; n++; }
    }
    t60 = (harp ? 1.4f : 0.7f) * exp2_fast(ring * 3.6f); damp = harp ? 0.30f : 0.12f + 0.15f * (1.0f - ring); bri = harp ? 0.10f + 0.55f * A : 0.55f;
    for (o = 0; o < SN; o++) { str_t *q = &k->s[o]; float w, al;
        if (q->wait == 0) { q->hz = q->whz; q->bamp = q->wvel; q->burst = (uint32_t)(int32_t)(SR_HZ / q->hz) + 1u; q->pick = (uint32_t)(int32_t)((harp ? 0.42f : 0.06f + 0.40f * (1.0f - A)) * SR_HZ / q->hz) + 1u; q->bpos = 0.0f; q->ex1 = q->ex2 = 0.0f; }
        if (q->wait >= 0) q->wait--;
        if (q->hz <= 0.0f) { g[o] = dl[o] = 0.0f; q->len = 100.0f; continue; }
        w = q->hz * (6.2831853f / SR_HZ); al = 1.0f - damp;                                        /* one-pole low-pass in the loop */
        q->want = clampf(6.2831853f / w - small_atan(damp * w * (1.0f - w * w * 0.1666f) / (al + damp * w * w * 0.5f)) / w, 6.0f, (float)SL - 4.0f);
        q->len = q->want; dl[o] = al;
        g[o] = exp2_fast(-9.966f / (t60 * clampf(fsqrt(220.0f / q->hz), 0.4f, 1.5f) * q->hz)); 
        g[o] *= clampf(fsqrt(al * al + damp * w * w) / al, 1.0f, 1.05f); if (g[o] > 0.9998f) g[o] = 0.9998f;
    }
    for (i = 0; i < 3u; i++) rk[i] = res_k(bd[i][0], bd[i][1]);
    (void)drift;
    for (i = 0; i < CHUNK; i++) {
        float x = 0.0f, y = 0.0f, m;
        for (o = 0; o < SN; o++) { str_t *q = &k->s[o]; int16_t *b = sline[bk][o]; uint32_t c; float f, u, v, e = 0.0f;
            if (g[o] == 0.0f) continue;
            c = (uint32_t)(int32_t)q->len; f = q->len - (float)(int32_t)c;
            u = (float)b[(q->w - c) & (SL - 1u)]; v = (float)b[(q->w - c - 1u) & (SL - 1u)]; u = (u + f * (v - u)) * (1.0f / 16384.0f);
            if (q->burst) { q->burst--; e = rnd() * q->bamp * (harp ? 1.5f : 0.95f); q->ex1 += bri * (e - q->ex1); q->ex2 += bri * (q->ex1 - q->ex2); e = harp ? q->ex2 : q->ex1; }
            q->lp += dl[o] * (u - q->lp);
            v = q->lp * g[o]; q->dc += 0.0012f * (v - q->dc); v -= q->dc;
            v = clampf(v + e, -1.95f, 1.95f) * 16384.0f; b[q->w & (SL - 1u)] = (int16_t)(int32_t)(v + (v < 0.0f ? -0.5f : 0.5f));
            v = (harp ? 2.3f : 1.9f) * (u - 0.85f * (float)b[(q->w - q->pick) & (SL - 1u)] * (1.0f / 16384.0f));                 /* where the finger is: a notch */
            q->w++;
            if (o & 1u) { x += v; y += 0.5f * v; } else { x += 0.5f * v; y += v; } }
        m = 0.5f * (x + y);
        l[i] = 0.62f * x + bd[0][2] * res_run(&k->bl[0], &rk[0], m) + bd[1][2] * res_run(&k->bl[1], &rk[1], x) + bd[2][2] * res_run(&k->bl[2], &rk[2], x);
        r[i] = 0.62f * y + bd[0][2] * res_run(&k->br[0], &rk[0], m) + bd[1][2] * res_run(&k->br[1], &rk[1], y) + bd[2][2] * res_run(&k->br[2], &rk[2], y);
    }
}
/* BOWED: three strings, each a waveguide in two parts with a bow that grips and slips between them. BOW GRIT SPREAD */
static float QSET[4][3] = {{1.0f, 1.0f, 0.5f}, {1.0f, 1.4983f, 0.5f}, {1.0f, 1.189207f, 0.749154f}, {1.0f, 2.0f, 0.5f}};      /* unison, fifth, minor, octaves */
MASS_FN bowed_block(mass_t *s, float *l, float *r, float drift, const ctl_t *t)
{
    uint32_t bk = str_bank, i, o; bank_t *k = &SB[bk]; float pr = s->p[P_A], gr = s->p[P_B], sp = s->p[P_C], slope, bl[3], nl[3], tv[3], fl = 0.42f + 0.28f * pr; resk_t rk[3];
    if (k->eng != ENG_BOWED) bank_reset(k, bk, ENG_BOWED);
    k->trig = t->trig;
    slope = 5.0f - 3.6f * pr;
    for (o = 0; o < 3u; o++) { str_t *q = &k->s[o]; float f = s->hz * QSET[t->chord & 3u][o], n, be;
        while (f < 27.5f) f *= 2.0f; 
        while (f > 1400.0f) f *= 0.5f;
        f *= 1.0f + (o == 0u ? 0.0f : o == 1u ? 0.011f : -0.009f) * sp * sp + (0.0012f + 0.006f * sp) * walk(&k->w[o], 0.006f) + 0.0014f * drift;
        n = SR_HZ / f - (1.0f - fl) / fl - 0.1f; if (q->want < 8.0f) q->want = n; q->want += (n - q->want) * 0.12f;
        be = 0.125f + 0.03f * (float)(int32_t)o; bl[o] = clampf(q->want * be, 3.0f, (float)SL - 4.0f); nl[o] = clampf(q->want - bl[o], 4.0f, (float)SL - 4.0f);
        if (--k->bowc[o] <= 0) { k->bowd[o] = -k->bowd[o]; k->bowc[o] = 2600 + (int32_t)(rnd() * 1300.0f); }      /* the bow turns every few seconds */
        tv[o] = (0.055f + 0.16f * (0.4f + 0.6f * pr)) * k->bowd[o] * (t->gate > 0.0f || s->level > 0.002f ? 1.0f : 0.0f) * (1.0f + 0.12f * k->w[o].v);
    }
    for (i = 0; i < 3u; i++) rk[i] = res_k(BODY_B[i][0], BODY_B[i][1]);
    for (i = 0; i < CHUNK; i++) {
        float x[3], a, b, nz = rnd(); k->n1 += 0.25f * (nz - k->n1); nz = k->n1 * gr * gr * 1.3f;
        for (o = 0; o < 3u; o++) { str_t *q = &k->s[o]; int16_t *B = sline[bk][o], *N = sline[bk][o + 3u]; uint32_t c; float f, u, v, br, nr, dv, z, vs;
            k->bv[o] += (tv[o] - k->bv[o]) * 0.0016f;
            c = (uint32_t)(int32_t)bl[o]; f = bl[o] - (float)(int32_t)c; u = (float)B[(q->w - c) & (SL - 1u)]; v = (float)B[(q->w - c - 1u) & (SL - 1u)]; u = (u + f * (v - u)) * (1.0f / 32768.0f);
            k->sl[o] += fl * (u - k->sl[o]); br = -0.985f * k->sl[o];
            c = (uint32_t)(int32_t)nl[o]; f = nl[o] - (float)(int32_t)c; u = (float)N[(q->w - c) & (SL - 1u)]; v = (float)N[(q->w - c - 1u) & (SL - 1u)]; nr = -(u + f * (v - u)) * (1.0f / 32768.0f);
            dv = k->bv[o] * (1.0f + nz) - (br + nr);
            z = dv * slope; if (z < 0.0f) z = -z; z += 0.75f; z *= z; z = 1.0f / (z * z); if (z > 0.98f) z = 0.98f;
            vs = dv * z;
            N[q->w & (SL - 1u)] = (int16_t)(int32_t)(clampf(br + vs, -0.99f, 0.99f) * 32767.0f); B[q->w & (SL - 1u)] = (int16_t)(int32_t)(clampf(nr + vs, -0.99f, 0.99f) * 32767.0f);
            q->w++; x[o] = br * 2.2f; }
        a = 0.75f * x[0] + 0.85f * x[1] + 0.55f * x[2]; b = 0.75f * x[0] + 0.30f * x[1] + 0.95f * x[2];
        l[i] = 0.5f * a + BODY_B[0][2] * res_run(&k->bl[0], &rk[0], a) + BODY_B[1][2] * res_run(&k->bl[1], &rk[1], a) + BODY_B[2][2] * res_run(&k->bl[2], &rk[2], a);
        r[i] = 0.5f * b + BODY_B[0][2] * res_run(&k->br[0], &rk[0], b) + BODY_B[1][2] * res_run(&k->br[1], &rk[1], b) + BODY_B[2][2] * res_run(&k->br[2], &rk[2], b);
    }
}
static void more_init(void) { bank_reset(&SB[0], 0, ENG_PLUCK); bank_reset(&SB[1], 1, ENG_PLUCK); }
