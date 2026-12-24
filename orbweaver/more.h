/* SPDX-License-Identifier: MPL-2.0 – ORBWEAVER */
/* Coupled ring and comb swarm. Included by dsp.h. */
#define RN 8u
static float RSET[4][8] = {                               /* ratios; RAM, the audio path reads no flash */
    {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f}, {1.0f, 1.0f, 3.0f, 3.0f, 5.0f, 7.0f, 9.0f, 11.0f},
    {1.0f, 2.0f, 2.756f, 4.07f, 5.404f, 6.71f, 8.933f, 11.2f}, {1.0f, 1.4983f, 2.0f, 2.2449f, 2.9966f, 3.3674f, 4.0f, 5.9932f}};
static float RDET[8] = {0.0f, 0.31f, -0.27f, 0.53f, -0.61f, 0.47f, -0.83f, 1.0f};
static float RWL[8] = {0.50f, 0.12f, 0.34f, 0.08f, 0.24f, 0.05f, 0.18f, 0.04f}, RWR[8] = {0.50f, 0.34f, 0.12f, 0.24f, 0.08f, 0.18f, 0.05f, 0.14f};
typedef struct { uint32_t ph[8]; float y[10], rat[8], avg[8]; } ring_t;      /* y: [0] and [9] wrap the circle */
#ifndef NVOICE
#define NVOICE 1
#endif
static uint32_t cur_v;                                    /* the voice being computed */
static ring_t RGV[NVOICE];
#define RG RGV[cur_v]
/* eight sines, each bent by both neighbours. COUPLE fuses them; CHAOS adds exponential cross-FM with its sharpening divided out */
MASS_FN ring_block(mass_t *s, float *l, float *r, float drift, const ctl_t *t)
{
    ring_t *k = &RG;
    float cp = s->p[P_A], K = cp * cp * 0.30f * (1.0f + 0.3f * drift), X = (s->p[P_B] - 0.03f) * 1.5f * (1.0f + 0.35f * drift), hz[8], st[8], wl[8], wr[8], cc, bright, sp = s->p[P_C] * s->p[P_C] * 0.035f;
    uint32_t i, o;
    if (X < 0.0f) X = 0.0f;
    bright = 0.35f + 0.65f * cp;
    cc = clampf(s->hz * 5.0f * (6.2831853f / SR_HZ), 0.004f, 0.5f);
    for (o = 0; o < RN; o++) {
        float w = 1.0f;
        k->rat[o] += (RSET[t->chord & 3u][o] * (1.0f + RDET[o] * sp) - k->rat[o]) * 0.08f;
        hz[o] = s->hz * k->rat[o];
        if (hz[o] > 9000.0f) { hz[o] = 9000.0f; w = 0.0f; }
        st[o] = hz[o] * (Q32F / SR_HZ) / k->avg[o];
        if (o > 2u) w *= bright;
        wl[o] = RWL[o] * w; wr[o] = RWR[o] * w;
    }
    for (i = 0; i < CHUNK; i++) {
        float v[8], a = 0.0f, b = 0.0f;
        for (o = 0; o < RN; o++) {
            float p = k->y[o], n = k->y[o + 2u], q = st[o];
            if (X > 0.0f) {
                float x = X * (p - 0.6f * n), e;
                x = clampf(x, -1.6f, 1.6f);
                e = 1.0f + x * (0.6931f + x * (0.2402f + x * 0.0650f));       /* 2^x */
                k->avg[o] += (e - k->avg[o]) * 0.0004f; q *= e;
            }
            k->ph[o] += (uint32_t)(int32_t)q;
            v[o] = osc_sin(k->ph[o] + cyc(K * (p + n)));
            a += wl[o] * v[o]; b += wr[o] * v[o];
        }
        for (o = 0; o < RN; o++) k->y[o + 1u] += cc * (v[o] - k->y[o + 1u]);
        k->y[0] = k->y[8]; k->y[9] = k->y[1];
        l[i] = a; r[i] = b;
    }
    if (X <= 0.0f) for (o = 0; o < RN; o++) k->avg[o] += (1.0f - k->avg[o]) * 0.05f;
}
#define CN 6u
#define CL 4096u
static int16_t c_dv[NVOICE][CN][CL] WT_MEM;
#define c_d c_dv[cur_v]
static float CSET[4][6] = {
    {1.0f, 1.0f, 2.0f, 2.0f, 3.0f, 4.0f}, {1.0f, 1.4983f, 2.0f, 2.9966f, 4.0f, 4.4949f},
    {1.0f, 1.1892f, 1.4983f, 2.0f, 2.3784f, 2.9966f}, {1.0f, 1.4142f, 2.2449f, 2.756f, 3.5636f, 5.404f}};
static float CDET[6] = {0.0f, 1.0f, -0.7f, 0.6f, -1.0f, 0.8f};
typedef struct { uint32_t w, rng, trig; float len[6], lp[6], hx[6], ex, n1, n2; } comb_t;
static comb_t CBV[NVOICE];
#define CB CBV[cur_v]
INL float fsqrt(float x)
{
    union { float f; int32_t i; } u;
    u.f = x; u.i = (u.i >> 1) + 0x1FBD1DF5;
    u.f = 0.5f * (u.f + x / u.f); return 0.5f * (u.f + x / u.f);
}
INL float small_atan(float x) { return x < 1.0f ? x / (1.0f + 0.28f * x * x) : 1.57079633f - 1.0f / (x + 0.28f / x); }
/* six tuned, saturated delay loops, struck by each note and bowed by steady noise */
MASS_FN comb_block(mass_t *s, float *l, float *r, float drift, const ctl_t *t)
{
    comb_t *k = &CB;
    float fb = 0.945f + 0.06f * s->p[P_A] * (2.0f - s->p[P_A]), dm = s->p[P_B], d, bow = s->p[P_C] * s->p[P_C] * 0.16f * (1.0f + 0.6f * drift), dec, sp = 0.0035f * s->p[P_MOTION], nc, top, xg, gn[6], ch[6], dc[6];
    uint32_t i, o;
    if (k->trig != t->trig) { k->trig = t->trig; k->ex = 0.8f; }
    d = 1.0f - 0.93f * dm; d = d * d; if (d < 0.02f) d = 0.02f;
    top = s->hz * (2.0f + 10.0f * (1.0f - dm)) * (6.2831853f / SR_HZ); nc = clampf(top, 0.03f, 0.6f);
    xg = 0.85f / fsqrt(nc);
    dec = 1.0f - clampf(s->hz * 0.000012f, 0.0006f, 0.01f);
    for (o = 0; o < CN; o++) {
        float f = s->hz * CSET[t->chord & 3u][o] * (1.0f + CDET[o] * sp * (1.0f + 0.5f * drift)), n;
        while (f > 5000.0f) f *= 0.5f;
        /* the loop's filters shift its pitch: take the low-pass's delay off, put the high-pass's lead back */
        /* both loop filters follow the comb's own pitch. The high-pass must beat the loop gain at the slow mode near
         * 0.1 f, or the loop rings there, unheard, and starves the note. Their phase is taken out of the length, and
         * their loss at the fundamental is given back */
        {   float w = f * (6.2831853f / SR_HZ), al, dd = d;
            if (dd < 2.5f * w) dd = 2.5f * w;
            if (dd > 0.95f) dd = 0.95f;
            ch[o] = 0.03f * w; dc[o] = dd;
            al = small_atan((1.0f - dd) * w * (1.0f - w * w * 0.1666f) / (dd + (1.0f - dd) * w * w * 0.5f));
            n = (6.2831853f - al + 0.028f) / w;
            {   float q = n - (float)(int32_t)n;          /* and what the interpolation takes */
                gn[o] = fb * (1.0f + 0.5f * q * (1.0f - q) * w * w) / (1.0f - ch[o]); }
            gn[o] *= clampf(1.002f * fsqrt(dd * dd + (1.0f - dd) * w * w) / dd, 1.0f, 1.07f); }
        k->len[o] += (clampf(n, 4.0f, (float)CL - 4.0f) - k->len[o]) * 0.25f;
    }
    for (i = 0; i < CHUNK; i++) {
        float x, a = 0.0f, b = 0.0f;
        k->rng = k->rng * 1664525u + 1013904223u;
        x = (float)(int32_t)k->rng * (1.0f / 2147483648.0f) * (k->ex + bow) * xg;
        k->ex *= dec;
        k->n1 += nc * (x - k->n1); k->n2 += nc * (k->n1 - k->n2); x = k->n2;
        for (o = 0; o < CN; o++) {
            int16_t *q = c_d[o];
            uint32_t n = (uint32_t)(int32_t)k->len[o];
            float f = k->len[o] - (float)(int32_t)n, u = (float)q[(k->w - n) & (CL - 1u)], v = (float)q[(k->w - n - 1u) & (CL - 1u)], y;
            u = (u + f * (v - u)) * (1.0f / 16384.0f);
            k->lp[o] += dc[o] * (u - k->lp[o]);
            k->hx[o] += ch[o] * (k->lp[o] - k->hx[o]);
            y = sat(x + gn[o] * (k->lp[o] - k->hx[o]));
            y *= 16000.0f; q[k->w] = (int16_t)(int32_t)(y + (y < 0.0f ? -0.5f : 0.5f));
            if (o & 1u) { a += u; b += 0.35f * u; } else { a += 0.35f * u; b += u; }
        }
        k->w = (k->w + 1u) & (CL - 1u);
        l[i] = 0.62f * a; r[i] = 0.62f * b;
    }
}
static void more_init(void)
{
    uint32_t i, o, v = cur_v;
    for (cur_v = 0; cur_v < NVOICE; cur_v++) {
        for (i = 0; i < RN; i++) { RG.avg[i] = 1.0f; RG.rat[i] = RSET[0][i]; RG.ph[i] = i * 0x1F123BB5u; }
        for (o = 0; o < CN; o++) { CB.len[o] = 400.0f; for (i = 0; i < CL; i++) c_d[o][i] = 0; }
        CB.rng = 1u;
    }
    cur_v = v;
}
