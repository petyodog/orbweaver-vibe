/* SPDX-License-Identifier: MPL-2.0. Foundation, fold pair, wavetable cluster, crossover. Single precision, no libm. */
#pragma once
#include <stdint.h>
#include "waves.h"
#define INL static inline __attribute__((always_inline))
#define SR_HZ 44100.0f
#define Q32F 4294967296.0f
#define CHUNK 32u
#ifndef CCPM
#define CCPM 1.0f
#endif
#ifndef PLAT_RAM_CODE
#define PLAT_RAM_CODE
#endif
#ifndef WT_MEM
#define WT_MEM __attribute__((section(".pool"), aligned(4)))
#endif
#define MASS_FN PLAT_RAM_CODE static void __attribute__((noinline))
static float sine_tab[1025];
static int16_t wt_ram[WT_WORDS] WT_MEM;
static struct { uint32_t shift; int32_t n; const int16_t *base; } wt_lev[WT_LEVELS];      /* in RAM: the audio path reads no flash */
INL float osc_sin(uint32_t p)
{
    uint32_t i = p >> 22;
    float a = sine_tab[i], f = (float)(int32_t)((p >> 6) & 0xFFFFu) * (1.0f / 65536.0f);
    return a + f * (sine_tab[i + 1u] - a);
}
INL uint32_t cyc(float c) { return (uint32_t)(int32_t)(c * 65536.0f) << 16; }
INL float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
INL float sat(float x) { float q; x = clampf(x, -3.0f, 3.0f); q = x * x; return x * (27.0f + q) / (27.0f + 9.0f * q); }
INL float exp2_fast(float x)                              /* within 0.02 %, |x| < 30 */
{
    union { float f; int32_t i; } u;
    int32_t k = (int32_t)(x + 64.0f) - 64;                /* floor */
    float f = x - (float)k;
    u.i = (k + 127) << 23;
    return u.f * (1.0f + f * (0.6951786f + f * (0.2261698f + f * 0.0786497f)));
}
typedef struct { float a, b; } z2_t;
#define HP_B0 0.98599461f
#define HP_A1 (-1.97179305f)
#define HP_A2 0.97218537f
INL float hp(z2_t *z, float x)
{
    float y = HP_B0 * x + z->a;
    z->a = -2.0f * HP_B0 * x - HP_A1 * y + z->b;
    z->b = HP_B0 * x - HP_A2 * y;
    return y;
}
enum { MODE_BOTH, MODE_SUB, MODE_TOP, NMODES };
enum { ENG_FOLD, ENG_CLUSTER, ENG_RING, ENG_COMB, NENG };
enum { X_MUL, X_CLASH, NXM };                            /* how the two engines collide */
enum { G_MORPH, G_DRIFT, G_SWELL, G_BLEND, NG };
/* the multimode filter, after the Oberheim SEM: 12 dB state-variable, LP to notch to HP (band-pass switch: LP to BP to HP) */
enum { F_CUT, F_RESO, F_MODE, F_BP, F_ENV, F_ATT, F_DEC, F_SUS, F_TRACK, F_BOOST, NF };   /* F_BOOST: a gain after it */
enum { P_A, P_B, P_C, P_WEIGHT, P_MOTION, P_TONE, P_DRIVE, NP };   /* fold: FOLD INDEX BIAS; cluster: WARP WAVE SPREAD */
typedef struct {
    float glide, hz, ratio, gate, gain, p[NENG][NP], duck, v[6], g[NG];       /* targets; v: the vault's knobs */
    float k[4], f[NF]; uint32_t sync, beat;
    const float *inl, *inr; float ing, thru;                 /* VIBE: audio in at 44.1 kHz, CHUNK long; level; part past the filter */
    uint32_t mode, a, b, xmode, chord, trig, chords[NENG];
} ctl_t;
static float CHORD[6][4] = {                              /* octaves above the note; not const: RAM */
    {0.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f, 1.0f}, {0.0f, 0.584963f, 0.0f, 1.0f}, {0.0f, 0.584963f, 0.830075f, 1.0f},
    {0.0f, 0.263034f, 0.584963f, 1.169925f}, {0.0f, 0.0874628f, 0.5f, 1.0874628f}};
static float SPR[4] = {0.0f, 1.0f, -0.83f, 0.47f};
static float TRIM[NENG] = {0.60f, 1.0f, 0.82f, 1.58f};       /* top layers matched to the cluster */
typedef struct { uint32_t ph[4]; float y[4], avg[4], oct[4]; } cluster_t;
typedef struct {
    uint32_t phase, count, mod, lfo;
    float hz, level, last, gain, duck, p[NP], wet, pe[NENG][NP], g[NG], swell, m, xg, e0, e1, q0, q1;
    uint32_t trig;
    z2_t l1, l2, r1, r2, fl, fr;
    float fs[NF], fe, fen, fa1, fa2, fa3, fk, fcut; uint32_t ftrig, fatk;
    cluster_t k;
} mass_t;

#include "vault.h"
MASS_FN fold_block(mass_t *s, float *l, float *r, uint32_t step, float drift, const ctl_t *t)
{
    float last = s->last, idx = s->p[P_B] * (0.3f + 0.1f * drift), g = 1.0f + s->p[P_A] * 11.0f * (1.0f + 0.5f * drift), lim, bias, m, c;
    uint32_t i, p = s->phase, mstep = (uint32_t)(int32_t)(s->hz * t->ratio * (Q32F / SR_HZ));
    lim = (20000.0f / s->hz - 3.0f) / (1.0f + 6.2831853f * idx * t->ratio);
    if (lim < 0.5f) lim = 0.5f;
    if (g > lim) g = lim;
    bias = s->p[P_C] * 0.5f + 0.35f * osc_sin(s->lfo * 3u) * s->p[P_MOTION];
    for (i = 0; i < CHUNK; i++) {
        p += step; s->mod += mstep;
        m = osc_sin(s->mod + cyc(0.12f * idx * last));
        c = osc_sin(p + cyc(idx * m));
        l[i] = osc_sin(cyc((g * c + bias) * 0.15915494f));
        r[i] = osc_sin(cyc((0.93f * g * c - bias + 0.4f * m * idx) * 0.15915494f));
        last = 0.5f * (last + l[i]);
    }
    s->last = last;
}
/* four oscillators in a ring. warp below centre: phase modulation; above: exponential cross-FM with its sharpening
 * measured and divided out, so the pitch centre holds while the tone breaks up */
MASS_FN cluster_block(mass_t *s, float *l, float *r, float drift, const ctl_t *t)
{
    cluster_t *k = &s->k;
    float w = (s->p[P_A] - 0.5f) * 2.0f, pm = 0.0f, xf = 0.0f, fr, fx, hz[4], inv[4], pkw = 1.0f, cc[4], spread = s->p[P_C] * s->p[P_C] * 0.06f * (1.0f + 0.3f * drift);
    const int16_t *t0[4]; uint32_t fn, i, o, lv[4], sh[4];
    if (w < -0.04f) { pm = (-w - 0.04f) * 0.42f * (1.0f + 0.35f * drift); pkw = 1.0f + 6.2831853f * pm; }
    if (w > 0.04f) { xf = (w - 0.04f) * 2.4f * (1.0f + 0.35f * drift); pkw = exp2_fast(xf * 0.8f); }
    fr = clampf(s->p[P_B] + 0.16f * osc_sin(s->lfo * 2u + 0x30000000u) * s->p[P_MOTION], 0.0f, 1.0f) * 6.999f;
    fn = (uint32_t)(int32_t)fr; fx = fr - (float)(int32_t)fn;
    for (o = 0; o < 4u; o++) {
        float top;
        k->oct[o] += (CHORD[t->chord][o] + SPR[o] * spread - k->oct[o]) * 0.1f;
        hz[o] = s->hz * exp2_fast(k->oct[o]);
        top = hz[o] * pkw;                                /* highest instantaneous pitch picks the table */
        for (lv[o] = 0; lv[o] < WT_LEVELS - 1u && top * (float)(int32_t)(256u >> lv[o]) > 19000.0f; lv[o]++) ;
        t0[o] = wt_lev[lv[o]].base + (int32_t)fn * (wt_lev[lv[o]].n + 1);
        sh[o] = wt_lev[lv[o]].shift;
        inv[o] = 1.0f / k->avg[o];
        /* the ring hears each oscillator through a low-pass that follows its pitch: warm for PM, brighter for cross-FM */
        cc[o] = clampf(hz[o] * (xf > 0.0f ? 4.0f : CCPM) * (6.2831853f / SR_HZ), 0.002f, 0.5f);
    }
    for (i = 0; i < CHUNK; i++) {
        float v[4];
        for (o = 0; o < 4u; o++) {
            float md = k->y[(o + 1u) & 3u], h = hz[o], a, b, f;
            const int16_t *q; uint32_t p;
            if (xf > 0.0f) { float e = exp2_fast(xf * md); k->avg[o] += (e - k->avg[o]) * 0.0004f; h *= e * inv[o]; if (h > 12000.0f) h = 12000.0f; }
            k->ph[o] += (uint32_t)(int32_t)(h * (Q32F / SR_HZ));
            p = k->ph[o] + cyc(pm * md);
            q = t0[o] + (p >> sh[o]);
            f = (float)(int32_t)((p << (32u - sh[o])) >> 16) * (1.0f / 65536.0f);
            a = (float)q[0] + f * (float)(q[1] - q[0]);
            q += wt_lev[lv[o]].n + 1;
            b = (float)q[0] + f * (float)(q[1] - q[0]);
            v[o] = (a + fx * (b - a)) * (1.0f / 32768.0f);
        }
        for (o = 0; o < 4u; o++) k->y[o] += cc[o] * (v[o] - k->y[o]);
        l[i] = 0.62f * (v[0] + 0.95f * v[1] + 0.25f * v[2] + 0.55f * v[3]);
        r[i] = 0.62f * (v[0] + 0.25f * v[1] + 0.95f * v[2] + 0.55f * v[3]);
    }
    if (xf <= 0.0f) for (o = 0; o < 4u; o++) k->avg[o] += (1.0f - k->avg[o]) * 0.05f;
}
#include "more.h"
#include "loop.h"
/* one engine with its own knobs, into l and r */
MASS_FN engine_block(mass_t *s, uint32_t e, float *l, float *r, uint32_t step, float lfo, ctl_t *t)
{
    uint32_t i; float d;
    for (i = 0; i < NP; i++) { s->pe[e][i] += (t->p[e][i] - s->pe[e][i]) * 0.05f; s->p[i] = s->pe[e][i]; }
    d = lfo * s->p[P_MOTION]; t->chord = t->chords[e];
    if (e == ENG_FOLD) fold_block(s, l, r, step, d, t);
    else if (e == ENG_CLUSTER) cluster_block(s, l, r, d, t);
    else if (e == ENG_RING) ring_block(s, l, r, d, t);
    else comb_block(s, l, r, d, t);
}
/* one voice: engines, morph, drive, filter, envelope, foundation (VIBE: the voices are summed, then mass_mix) */
MASS_FN mass_voice(mass_t *s, ctl_t *t, float *L, float *R, float *S)
{
    float L2[CHUNK], R2[CHUNK], E[CHUNK];
    uint32_t i, step, n;
    float fmix[3], fd[4], fen = 0.0f, lev = s->level, dl, dd, drift, half, quarter, one, gn = s->gain, dg, dk = s->duck, fc, g, a1, a2, a3, drv, mk, lfo, m, ga, gb;
    s->hz += (t->hz - s->hz) * t->glide;
    s->lfo += (uint32_t)(0.07f * (float)CHUNK / SR_HZ * Q32F);
    lfo = osc_sin(s->lfo);
    step = (uint32_t)(int32_t)(s->hz * (Q32F / SR_HZ));
    for (i = 0; i < NG; i++) s->g[i] += (t->g[i] - s->g[i]) * 0.05f;
    /* where between A and B: the knob, a slow drift, and a swell that travels toward B over two seconds of each note */
    if (s->trig != t->trig) { s->trig = t->trig; s->swell = 0.0f; }
    s->swell += ((t->gate > 0.0f ? 1.0f : 0.0f) - s->swell) * 0.0012f;
    m = clampf(s->g[G_MORPH] + 0.5f * s->g[G_DRIFT] * osc_sin(s->lfo * 3u + 0x50000000u) + s->g[G_SWELL] * s->swell, 0.0f, 1.0f);
    s->m += (m - s->m) * 0.08f; m = s->m;
    if (t->a == t->b || m < 0.003f) m = 0.0f;
    if (m > 0.997f) m = 1.0f;
    if (t->mode == MODE_SUB) { for (i = 0; i < CHUNK; i++) L[i] = R[i] = 0.0f; for (i = 0; i < NP; i++) s->pe[t->a][i] += (t->p[t->a][i] - s->pe[t->a][i]) * 0.05f; }
    else if (m <= 0.0f || m >= 1.0f) {                    /* at either end only one engine runs, and costs */
        uint32_t e = m <= 0.0f ? t->a : t->b;
        engine_block(s, e, L, R, step, lfo, t);
    } else {
        float bl = s->g[G_BLEND] * clampf(4.0f * m * (1.0f - m) * 1.2f, 0.0f, 1.0f), k1, k2, e0 = 1e-6f, e1 = 1e-6f, xg = s->xg, dx, tm = 1.0f / (TRIM[t->a] + m * (TRIM[t->b] - TRIM[t->a])), q0 = s->q0, q1 = s->q1, u;
        engine_block(s, t->a, L, R, step, lfo, t);
        engine_block(s, t->b, L2, R2, step, lfo, t);
        ga = osc_sin(0x40000000u - (uint32_t)(int32_t)(m * 1073741823.0f))  * TRIM[t->a] * tm;      /* equal power, at each engine's own level */
        gb = osc_sin((uint32_t)(int32_t)(m * 1073741823.0f)) * TRIM[t->b] * tm;
        if (t->xmode == X_MUL) {                          /* each engine shakes the other: sums and differences of every partial */
            k1 = 1.0f - 0.55f * bl; k2 = 2.4f * bl;
            for (i = 0; i < CHUNK; i++) {
                float a = L[i] * ga, b = L2[i] * gb, c = R[i] * ga, d = R2[i] * gb;
                u = a + b - q0; q0 += 0.05f * u; e0 += u * u;
                a = (a + b) * k1 + a * b * k2; c = (c + d) * k1 + c * d * k2; u = a - q1; q1 += 0.05f * u; e1 += u * u; L[i] = a; R[i] = c;
            }
        } else {                                          /* both forced through one folder; its depth falls as pitch climbs */
            float dep = 1.0f + 5.0f * bl * clampf(900.0f / s->hz, 0.1f, 1.0f);
            k1 = 1.0f - bl; k2 = 0.62f * bl;
            for (i = 0; i < CHUNK; i++) {
                float a = L[i] * ga + L2[i] * gb, b = R[i] * ga + R2[i] * gb;
                u = a - q0; q0 += 0.05f * u; e0 += u * u;
                a = a * k1 + k2 * osc_sin(cyc(a * dep * 0.2f)); b = b * k1 + k2 * osc_sin(cyc(b * dep * 0.2f)); u = a - q1; q1 += 0.05f * u; e1 += u * u; L[i] = a; R[i] = b;
            }
        }
        /* loudness holds still while the colour changes: the collision is levelled to the plain fade, judged above
         * 350 Hz, where it will be heard */
        s->q0 = q0; s->q1 = q1;
        s->e0 += (e0 - s->e0) * 0.01f; s->e1 += (e1 - s->e1) * 0.01f;
        dx = (clampf(fsqrt(s->e0 / s->e1), 0.25f, 3.0f) - xg) * (0.05f / (float)CHUNK);
        for (i = 0; i < CHUNK; i++) { xg += dx; L[i] *= xg; R[i] *= xg; }
        s->xg = xg;
    }
    for (i = P_WEIGHT; i < NP; i++) s->p[i] = s->pe[t->a][i] + m * (s->pe[t->b][i] - s->pe[t->a][i]);   /* the shared stage morphs too */
    drift = lfo * s->p[P_MOTION];
    one = 0.6f * s->p[P_WEIGHT];
    half = clampf((s->hz - 41.0f) * 0.05f, 0.0f, 1.0f) * 0.75f * s->p[P_WEIGHT];
    quarter = clampf((s->hz - 82.0f) * 0.025f, 0.0f, 1.0f) * 0.3f * s->p[P_WEIGHT];
    if (t->mode == MODE_TOP) one = half = quarter = 0.0f;
    /* the filter: the engines' TONE, CUTOFF around it, its own envelope and the key; 20 Hz to 16 kHz */
    for (i = 0; i < NF; i++) s->fs[i] += (t->f[i] - s->fs[i]) * 0.05f;
    if (s->ftrig != t->trig) { s->ftrig = t->trig; s->fatk = 1u; }
    if (t->gate <= 0.0f) s->fatk = 0u;
    if (s->fatk) { s->fe += (1.25f - s->fe) * (1.0f - exp2_fast(-0.0010446f / (0.001f * exp2_fast(s->fs[F_ATT] * 11.5f)))); if (s->fe >= 1.0f) { s->fe = 1.0f; s->fatk = 0u; } }
    else s->fe += ((t->gate > 0.0f ? s->fs[F_SUS] : 0.0f) - s->fe) * (1.0f - exp2_fast(-0.0010446f / (0.01f * exp2_fast(s->fs[F_DEC] * 9.3f))));
    {   union { float f; int32_t i; } u; float oct, k0, kk, n0, cl, cb, ch, mm = s->fs[F_MODE];
        u.f = s->hz * (1.0f / 261.63f);
        oct = 7.0f * clampf(s->p[P_TONE] * (0.75f + 0.25f * lev) + 0.07f * drift, 0.0f, 1.0f) + (s->fs[F_CUT] - 0.5f) * 8.0f + (s->fs[F_ENV] - 0.5f) * 12.0f * s->fe
            + s->fs[F_TRACK] * ((float)((u.i >> 23) - 127) + (float)(u.i & 0x7FFFFF) * (1.0f / 8388608.0f));
        fc = 120.0f * exp2_fast(clampf(oct, -2.585f, 7.0f)); s->fcut = fc;
        g = fc * (3.14159265f / SR_HZ); g = g * (1.0f + g * g * (0.33333f + g * g * 0.1333f + g * g * g * g * 0.08f));
        k0 = 1.0f - s->fs[F_RESO]; k0 = 0.06f + 0.84f * k0 * k0;          /* resonance: damping 0.9 down to 0.06, never self-oscillating */
        kk = k0 + s->fs[F_RESO] * 0.5f * s->fen;                            /* and loud resonance damps itself, softly, as a circuit does */
        a1 = 1.0f / (1.0f + g * (g + kk)); a2 = g * a1; a3 = g * a2;
        if (s->fk == 0.0f) { s->fa1 = a1; s->fa2 = a2; s->fa3 = a3; s->fk = kk; }
        if (s->fs[F_BP] < 0.5f) { cl = 1.0f - mm; cb = 0.0f; ch = mm; }
        else if (mm < 0.5f) { cl = 1.0f - 2.0f * mm; cb = 2.0f * mm; ch = 0.0f; }
        else { cl = 0.0f; cb = 2.0f - 2.0f * mm; ch = 2.0f * mm - 1.0f; }
        n0 = 1.0f / fsqrt(cl * cl + cb * cb + ch * ch); n0 *= s->fs[F_BOOST]; fmix[0] = cl * n0; fmix[1] = cb * n0 * 0.9f; fmix[2] = ch * n0;
        fd[0] = (a1 - s->fa1) * (1.0f / (float)CHUNK); fd[1] = (a2 - s->fa2) * (1.0f / (float)CHUNK); fd[2] = (a3 - s->fa3) * (1.0f / (float)CHUNK); fd[3] = (kk - s->fk) * (1.0f / (float)CHUNK);
    }
    drv = 0.6f + 2.6f * s->p[P_DRIVE]; mk = 0.46f / (0.45f + 0.55f * sat(drv)) * (TRIM[t->a] + m * (TRIM[t->b] - TRIM[t->a]));
    dl = (t->gate - lev) * (t->gate > lev ? 0.10f : 0.012f) * (1.0f / (float)CHUNK);
    dg = (t->gain - gn) * (0.2f / (float)CHUNK); dd = (t->duck - dk) * (0.12f / (float)CHUNK);
    /* top layer: drive, filter, envelope */
    if (t->ing > 0.0f && t->inl) {                        /* with the input: the envelope before the filter, so the input is not gated */
        float gi = t->ing * (1.0f - t->thru), gt = t->ing * t->thru;
        for (i = 0; i < CHUNK; i++) {
            float l, r, v1, v2, v3, il = t->inl[i], ir = t->inr[i];
            dk += dd; lev += dl;
            l = sat(drv * L[i]) * mk * dk * lev + il * gi; r = sat(drv * R[i]) * mk * dk * lev + ir * gi;
            s->fa1 += fd[0]; s->fa2 += fd[1]; s->fa3 += fd[2]; s->fk += fd[3]; a1 = s->fa1; a2 = s->fa2; a3 = s->fa3;
            v3 = l - s->fl.b; v1 = a1 * s->fl.a + a2 * v3; v2 = s->fl.b + a2 * s->fl.a + a3 * v3; s->fl.a = 2.0f * v1 - s->fl.a; s->fl.b = 2.0f * v2 - s->fl.b;
            L[i] = fmix[0] * v2 + fmix[1] * v1 + fmix[2] * (l - s->fk * v1 - v2) + il * gt; E[i] = lev; fen += v1 * v1;
            v3 = r - s->fr.b; v1 = a1 * s->fr.a + a2 * v3; v2 = s->fr.b + a2 * s->fr.a + a3 * v3; s->fr.a = 2.0f * v1 - s->fr.a; s->fr.b = 2.0f * v2 - s->fr.b;
            R[i] = fmix[0] * v2 + fmix[1] * v1 + fmix[2] * (r - s->fk * v1 - v2) + ir * gt;
        }
    } else
    for (i = 0; i < CHUNK; i++) {
        float l, r, v1, v2, v3;
        dk += dd; lev += dl;
        l = sat(drv * L[i]) * mk * dk; r = sat(drv * R[i]) * mk * dk;
        s->fa1 += fd[0]; s->fa2 += fd[1]; s->fa3 += fd[2]; s->fk += fd[3]; a1 = s->fa1; a2 = s->fa2; a3 = s->fa3;
        v3 = l - s->fl.b; v1 = a1 * s->fl.a + a2 * v3; v2 = s->fl.b + a2 * s->fl.a + a3 * v3; s->fl.a = 2.0f * v1 - s->fl.a; s->fl.b = 2.0f * v2 - s->fl.b;
        L[i] = (fmix[0] * v2 + fmix[1] * v1 + fmix[2] * (l - s->fk * v1 - v2)) * lev; E[i] = lev; fen += v1 * v1;
        v3 = r - s->fr.b; v1 = a1 * s->fr.a + a2 * v3; v2 = s->fr.b + a2 * s->fr.a + a3 * v3; s->fr.a = 2.0f * v1 - s->fr.a; s->fr.b = 2.0f * v2 - s->fr.b;
        R[i] = (fmix[0] * v2 + fmix[1] * v1 + fmix[2] * (r - s->fk * v1 - v2)) * lev;
    }
    s->fen += (fen * (2.0f / (float)CHUNK) - s->fen) * 0.3f;
    one *= 1.4f; half *= 1.4f; quarter *= 1.4f;
    for (i = 0; i < CHUNK; i++) {                         /* foundation */
        uint32_t p = s->phase + step;
        if (p < s->phase && ++s->count == 12u) s->count = 0;
        s->phase = p; n = s->count;
        S[i] = 0.5f * E[i] * sat(one * osc_sin(p) + half * osc_sin((p >> 1) + ((n & 1u) << 31)) + quarter * osc_sin((p >> 2) + ((n & 3u) << 30)));
    }
    s->level = lev; s->duck = dk; (void)dg;
}
/* what the voices share: the looper, the vault, the crossover and the output */
MASS_FN mass_mix(mass_t *s, int32_t *out, ctl_t *t, float *L, float *R, float *S, float lev)
{
    float WL[CHUNK], WR[CHUNK], LO[CHUNK], wet, sub, gn = s->gain, dg = (t->gain - gn) * (0.2f / (float)CHUNK);
    uint32_t i;
    loop_block(L, R, S, LO, t->k, t->sync, t->beat, lev);
    s->wet += (t->v[V_MIX] - s->wet) * 0.05f;
    if (s->wet > 0.004f) { wet = s->wet * 1.25f; vault_block(L, R, WL, WR, t->v); }
    else { wet = 0.0f; for (i = 0; i < CHUNK; i++) WL[i] = WR[i] = 0.0f; }
    /* crossover, foundation, output. The tail rings on after the envelope closes */
    for (i = 0; i < CHUNK; i++) {
        float l, r, dry = 1.0f - 0.35f * s->wet;
        sub = S[i] + LO[i];
        l = hp(&s->l2, hp(&s->l1, L[i] * dry + wet * WL[i])); r = hp(&s->r2, hp(&s->r1, R[i] * dry + wet * WR[i]));
        gn += dg;
        *out++ = (int32_t)(sat((l + sub) * 1.1f) * gn);
        *out++ = (int32_t)(sat((r + sub) * 1.1f) * gn);
    }
    s->gain = gn;
}
MASS_FN mass_chunk(mass_t *s, int32_t *out, ctl_t *t)
{
    float L[CHUNK], R[CHUNK], S[CHUNK];
    mass_voice(s, t, L, R, S);
    mass_mix(s, out, t, L, R, S, s->level);
}
static void wave_set(uint32_t set)                        /* main loop, with the engine ducked */
{
    uint32_t i; const int16_t *q = WT_ROM + set * WT_WORDS;
    for (i = 0; i < WT_WORDS; i++) wt_ram[i] = q[i];
}
static void mass_init(mass_t *s)
{
    uint32_t i;
    for (i = 0; i <= 256u; i++) {
        float x = (float)(int32_t)i * (1.57079633f / 256.0f), q = x * x;
        float y = x * (1.0f + q * (-1.6666667e-1f + q * (8.3333333e-3f + q * (-1.9841270e-4f + q * (2.7557319e-6f - q * 2.5052108e-8f)))));
        sine_tab[i] = y; sine_tab[512u - i] = y; sine_tab[512u + i] = -y; sine_tab[1024u - i] = -y;
    }
    for (i = 0; i < WT_LEVELS; i++) { uint32_t b = 0; while ((1u << b) < WT_N[i]) b++; wt_lev[i].shift = 32u - b; wt_lev[i].n = WT_N[i]; wt_lev[i].base = wt_ram + WT_OFF[i]; }
    for (i = 0; i < 4u; i++) { s->k.avg[i] = 1.0f; s->k.ph[i] = i * 0x37A1C5E3u; }
    more_init(); vault_clear(); V.t = 6000.0f;
    s->fs[F_CUT] = 0.5f; s->fs[F_BOOST] = 1.0f; s->fs[F_ENV] = 0.5f; s->fs[F_DEC] = 0.5f; s->fs[F_SUS] = 1.0f;
    wave_set(0); s->hz = 110.0f; s->duck = 1.0f; s->xg = s->e0 = s->e1 = 1.0f;
}
