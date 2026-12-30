/* SPDX-License-Identifier: MPL-2.0 – ORBWEAVER */
/* Vault: stereo delay > diffusion > frequency shift > damping, crossing channels on every pass. Included by dsp.h. */
#define VN 32768u
#define VAP 4u
static int16_t v_dl[VN] WT_MEM, v_dr[VN] WT_MEM;
static float v_ap[389 + 547 + 823 + 1171] WT_MEM;
enum { V_MIX, V_TIME, V_FEED, V_FORM, V_SHIFT, V_DAMP, NV };
typedef struct {
    uint32_t w, ph, ai[VAP], lfo;
    float t, lpl, lpr, hpl, hpr, hl[2][10], hr[2][10], dl, dr, fl, fr, p[NV];
} vault_t;
static vault_t V;
static uint32_t v_an[VAP] = {389u, 547u, 823u, 1171u}, v_ao[VAP] = {0u, 389u, 936u, 1759u};
/* Hilbert pair: two chains of four 2-sample allpasses. e holds the chain's nodes from two samples ago */
INL float ap4(float *e, float x, float a, float b, float c, float d)
{
    float y, v = x;
    y = a * (v + e[1]) - e[0]; e[0] = v; v = y;
    y = b * (v + e[2]) - e[1]; e[1] = v; v = y;
    y = c * (v + e[3]) - e[2]; e[2] = v; v = y;
    y = d * (v + e[4]) - e[3]; e[3] = v; e[4] = y;
    return y;
}
INL float v_rd(const int16_t *d, uint32_t w, float t)
{
    uint32_t k = (uint32_t)(int32_t)t;
    float f = t - (float)(int32_t)k, a = (float)d[(w - k) & (VN - 1u)], b = (float)d[(w - k - 1u) & (VN - 1u)];
    return (a + f * (b - a)) * (1.0f / 16384.0f);
}
INL float v_diff(vault_t *v, uint32_t i, float x, float g)
{
    float *q = v_ap + v_ao[i] + v->ai[i], z = *q, y = x - g * z;
    *q = y;
    if (++v->ai[i] >= v_an[i]) v->ai[i] = 0;
    return z + g * y;
}
/* in: the dry top layer; out: wet, stereo */
MASS_FN vault_block(const float *il, const float *ir, float *ol, float *or, const float *tp)
{
    vault_t *v = &V;
    float tt, dt, fb, g, sh, damp, c, s, cr, sr, x;
    uint32_t i;
    for (i = 0; i < NV; i++) v->p[i] += (tp[i] - v->p[i]) * 0.05f;
    v->lfo += (uint32_t)(0.19f * (float)CHUNK / SR_HZ * Q32F);
    tt = 220.0f + v->p[V_TIME] * v->p[V_TIME] * 30600.0f;                 /* 5 to 700 ms */
    tt += osc_sin(v->lfo) * 22.0f * v->p[V_FORM];                         /* slow drift keeps the diffusion alive */
    dt = clampf((tt - v->t) * 0.0002f, -0.4f, 0.4f);                      /* a time change bends like tape */
    fb = v->p[V_FEED] * 1.1f; g = v->p[V_FORM] * 0.72f;
    x = (v->p[V_SHIFT] - 0.5f) * 2.0f; if (x > -0.03f && x < 0.03f) x = 0.0f;
    sh = x * x * x * 200.0f + x * 2.0f;                                   /* fine near the centre, +-200 Hz at the ends */
    damp = 0.06f + 0.94f * (1.0f - v->p[V_DAMP]) * (1.0f - v->p[V_DAMP]);
    c = osc_sin(v->ph + 0x40000000u); s = osc_sin(v->ph);
    {   uint32_t st = (uint32_t)(int32_t)(sh * (Q32F / SR_HZ));
        cr = osc_sin(st + 0x40000000u); sr = osc_sin(st); v->ph += st * CHUNK; }
    for (i = 0; i < CHUNK; i++) {
        float a, b, re, im, q, *hl = v->hl[i & 1u], *hr = v->hr[i & 1u];
        v->t += dt;
        a = v_rd(v_dl, v->w, v->t); b = v_rd(v_dr, v->w, v->t * 0.787f);
        a = v_diff(v, 1, v_diff(v, 0, a, g), g); b = v_diff(v, 3, v_diff(v, 2, b, g), g);
        /* single-sideband shift: left up, right down */
        q = ap4(hl, a, 0.47940086f, 0.87621849f, 0.97659759f, 0.99749926f); re = v->dl; v->dl = q; im = ap4(hl + 5, a, 0.16175850f, 0.73302895f, 0.94534970f, 0.99059916f);
        a = re * c + im * s;
        q = ap4(hr, b, 0.47940086f, 0.87621849f, 0.97659759f, 0.99749926f); re = v->dr; v->dr = q; im = ap4(hr + 5, b, 0.16175850f, 0.73302895f, 0.94534970f, 0.99059916f);
        b = re * c - im * s;
        q = c * cr - s * sr; s = s * cr + c * sr; c = q;
        /* damping, and a 110 Hz high-pass in the loop: lows belong to the foundation, and DC can never build */
        v->lpl += damp * (a - v->lpl); v->lpr += damp * (b - v->lpr);
        v->hpl += 0.0155f * (v->lpl - v->hpl); v->hpr += 0.0155f * (v->lpr - v->hpr);
        a = v->lpl - v->hpl; b = v->lpr - v->hpr;
        v_dl[v->w] = (int16_t)(int32_t)(sat(il[i] + fb * b) * 16000.0f);
        v_dr[v->w] = (int16_t)(int32_t)(sat(ir[i] + fb * a) * 16000.0f);
        v->w = (v->w + 1u) & (VN - 1u);
        ol[i] = a; or[i] = b;
    }
}
static void vault_clear(void)
{
    uint32_t i;
    for (i = 0; i < VN; i++) v_dl[i] = v_dr[i] = 0;
    for (i = 0; i < sizeof v_ap / sizeof v_ap[0]; i++) v_ap[i] = 0.0f;
}
