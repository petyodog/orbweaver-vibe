/* SPDX-License-Identifier: MPL-2.0 – Copyright 2026 Odd Assembly
 * ORBWEAVER for VIBE FM – massive drone synthesis. A native port of the ORBWEAVER firmware for the M-VAVE FM-1.
 * The sound engine (dsp.h, more.h, vault.h, loop.h, seq.h, factory.h) is the FM-1's, unchanged at its own 44.1 kHz:
 * it is resampled to the host's rate here, so it sounds the same in every DAW. Everything the player sees and touches
 * is new: the 480 x 320 pages, the encoders, F1-F6, the pads, touch, audio in, MIDI out, CV/gate, the DAW.
 * Built with the VIBE FM SDK (Apache-2.0). */
#include "vibe.h"
#include "vibe_gfx.h"
#include "vibe_dsp.h"
VIBE_PARALLEL_AUDIO
/* the few C library functions the SDK supplies */
void *memset(void *d, int c, size_t n); void *memcpy(void *d, const void *s, size_t n); int memcmp(const void *a, const void *b, size_t n);
char *strcpy(char *d, const char *s); size_t strlen(const char *s);
#define PLAT_RAM_CODE
#define WT_MEM
#define LOOP_PCM
#include "ft_data.h"
#define NVOICE 4                                          /* up to four drone voices: the VIBE has the CPU */
#include "dsp.h"
#include "factory.h"
#include "wordmark.h"

static mass_t MV[NVOICE], MM;                              /* the voices, and the shared looper / vault / output */
static volatile int32_t ui_voice;                         /* the voice the screen follows: the last one struck */
#define M MV[ui_voice < voices ? ui_voice : 0]      /* a voice switched off is not followed */
/* ---------------------------------------------------------------- names and tables (as on the FM-1) */
#define NR 7
static const float RATIO[NR] = {0.5f, 1.0f, 1.4983f, 2.0f, 2.7581f, 3.0f, 5.4127f};
static const char *const RNAME[NR] = {"0.5", "1", "1.5", "2", "2.76", "3", "5.41"};
static const char *const CNAME[6] = {"UNISON", "OCTAVES", "FIFTH", "SEVENTH", "MINOR", "CLUSTER"};
static const char *const SNAME[2][4] = {{"HARMONIC", "ODD", "BELL", "STACK"}, {"OCTAVES", "FIFTHS", "MINOR", "METAL"}};
static const char *const WNAME[WT_SETS] = {"WARM", "VOICE", "METAL"};
static const char *const MNAME[NMODES] = {"BOTH", "SUB", "TOP"};
static const char *const ENAME[NENG] = {"FOLD PAIR", "CLUSTER", "RING", "COMBS"};
static const char *const PNAME[NENG][7] = {{"FOLD", "INDEX", "BIAS", "WEIGHT", "MOTION", "TONE", "DRIVE"},
                                           {"WARP", "WAVE", "SPREAD", "WEIGHT", "MOTION", "TONE", "DRIVE"},
                                           {"COUPLE", "CHAOS", "SPREAD", "WEIGHT", "MOTION", "TONE", "DRIVE"},
                                           {"RING", "DAMP", "BOW", "WEIGHT", "MOTION", "TONE", "DRIVE"}};
static const char *const VNAME[6] = {"MIX", "TIME", "FEED", "FORM", "SHIFT", "DAMP"};
static const char *const VOICE[5] = {"OFF", "NEAR", "CAVERN", "SPIRAL", "ABYSS"};
static const uint8_t VSET[5][NV] = {{0, 30, 50, 60, 50, 40}, {30, 12, 45, 70, 50, 34}, {50, 54, 72, 84, 54, 44}, {50, 42, 82, 24, 68, 24}, {64, 80, 92, 90, 44, 64}};
static const char *const GNAME[NG] = {"MORPH", "DRIFT", "SWELL", "BLEND"};
static const char *const XNAME[NXM] = {"MULTIPLY", "CLASH"};
static const char *const LNAME[NL] = {"LEVEL", "KEEP", "LOWS", "SPEED"};
static const float BOOST[13] = {1.0f, 1.122f, 1.259f, 1.413f, 1.585f, 1.778f, 1.995f, 2.239f, 2.512f, 2.818f, 3.162f, 3.548f, 3.981f};
static const float SEMI[12] = {1.0f, 1.05946309f, 1.12246205f, 1.18920712f, 1.25992105f, 1.33483985f, 1.41421356f, 1.49830708f, 1.58740105f, 1.68179283f, 1.78179744f, 1.88774863f};

/* ---------------------------------------------------------------- the sound's settings: the control flow writes, the audio reads
 * (each a 32-bit value with one writer: all the two flows need for these) */
static volatile int32_t par[NENG][8] = {{45, 40, 0, 80, 60, 90, 30, 0}, {40, 35, 40, 80, 50, 70, 30, 0}, {55, 16, 40, 80, 60, 80, 45, 0}, {80, 35, 50, 80, 50, 85, 60, 0}};
static volatile int32_t vpar[8] = {64, 80, 92, 90, 44, 64, 0, 0}, gpar[NG], fpar[NF] = {50, 0, 0, 0, 50, 0, 50, 100, 0, 0}, lpar[NL] = {80, 100, 100, 100};
static volatile int32_t voice = 4, rset[2] = {0, 1}, ratio = 2, chord = 2, mode = MODE_BOTH, level = 100;
static volatile int32_t want[2] = {ENG_CLUSTER, ENG_RING}, want_x = X_MUL, want_set;            /* asked for */
static volatile int32_t eng[2] = {ENG_CLUSTER, ENG_RING}, xmode = X_MUL, have_set, duck;        /* playing: the audio's */
enum { IO_IN, IO_THRU, IO_FOLLOW, IO_CV, NIO };
static volatile int32_t io[NIO] = {0, 0, 0, 0}, in_mode, in_link, midi_out = 1, cv_out = 1, clock_out;
/* notes: the keys, MIDI and the DAW (control flow) */
static volatile int32_t held = -1, hold, voices = 1;
static volatile float note_hz = 110.0f, vel = 0.8f;
static volatile uint32_t key_trig;
static volatile int32_t vn[NVOICE] = {-1, -1, -1, -1}, vage[NVOICE];   /* each voice's note (-1: released) */
static volatile float vhz[NVOICE] = {110, 110, 110, 110}, vvel[NVOICE];
static volatile uint32_t vtr[NVOICE];
static int32_t agec;
#include "seq.h"
#include "params.h"

static void note_on(int32_t n, float v)
{
    float hz = 8.17579892f * SEMI[n % 12]; int32_t o = n / 12, k, w = 0, lo = sq_on && sq_over && voices > 1 ? 1 : 0;   /* playing over the pattern: it keeps voice 1 */
    while (o-- > 0) hz *= 2.0f;
    if (voices > 1) {                                     /* the same note strikes its voice again; else a free one; else the oldest */
        w = -1;
        for (k = lo; k < voices; k++) if (vn[k] == n) w = k;
        for (k = lo; k < voices && w < 0; k++) if (vn[k] < 0) w = k;
        if (w < 0) { int32_t a = 0x7FFFFFFF; for (k = lo; k < voices; k++) if (vage[k] < a) { a = vage[k]; w = k; } }
    }
    vhz[w] = hz; vvel[w] = 0.35f + 0.65f * v; vage[w] = ++agec; vtr[w] = vtr[w] + 1u; vn[w] = n; ui_voice = w;
    note_hz = hz; vel = vvel[w]; held = n; key_trig++;
}
static void note_off(int32_t n)
{
    int32_t k, any = -1;
    if (hold) return;
    for (k = 0; k < NVOICE; k++) { if (vn[k] == n) vn[k] = -1; if (vn[k] >= 0) any = vn[k]; }
    held = any;
}
static void release_all(void) { int32_t k; for (k = 0; k < NVOICE; k++) vn[k] = -1; held = -1; }
static int32_t s_cur;                                     /* the step being edited */
static void rec_note(int32_t n, float v)
{
    pat_t *p = &SB.p[SB.pat]; step_t *q; int32_t at = s_cur;
    if (sq_on) { at = sq_pos < 0 ? 0 : sq_pos; if (sq.left < 0.5f * step_len(p, at)) at++; if (at >= p->len) at = 0; n -= sq_trans; }
    q = &p->s[at]; q->note = (uint8_t)(n < 0 ? 0 : n > 127 ? 127 : n); q->vel = (uint8_t)(v * 127.0f < 1.0f ? 1 : v * 127.0f); q->how &= 0x0C;
    if (!sq_on) s_cur = at + 1 < p->len ? at + 1 : 0;
}
static void key_on(int32_t n, float v, int32_t centre)
{
    if (sq_rec) { rec_note(n, v); if (!sq_on) note_on(n, v); }
    else if (sq_on && !sq_over) sq_trans = n - centre;
    else note_on(n, v);
}

/* ---------------------------------------------------------------- the looper's commands: a one-writer queue to the audio */
static uint8_t lq[16];
static volatile uint32_t lq_w, lq_r;
static void loop_cmd(uint32_t c) { if (lq_w - lq_r >= 16u) return; lq[lq_w & 15u] = (uint8_t)c; VIBE_RELEASE(); lq_w = lq_w + 1u; }

/* ---------------------------------------------------------------- the audio flow */
#define ESR 44100.0f                                      /* the engine's own rate */
#define RT 16                                             /* taps of the resampler */
#define RQ 256                                            /* its phases */
static float sr = 44100.0f;
static int direct;                                        /* the host runs at 44.1 kHz: nothing to resample */
static float ko[RQ + 1][RT], ki[RQ + 1][RT];              /* windowed sinc, out (engine -> host) and in (host -> engine) */
static float er[2][2048]; static uint32_t ew;             /* the engine's output */
static double epos;                                       /* where the host reads it, in engine samples */
static float ir[2][4096]; static uint32_t iw;             /* the host's input */
static double ipos;                                       /* where the engine reads it, in host samples */
static int16_t scope[2048];                               /* what is heard, for the screen (engine rate) */
static volatile uint32_t scope_w;
static ctl_t C;
static volatile float in_env, cv_now, loadp;              /* for the screen */
static volatile int32_t out_note = -1, follow_on, clk_n, ext_clk;   /* the note sent out, a host clock leads, CLK IN pulses */
static volatile float in_peak[2];
static uint32_t swap_left;

static void kernel(float k[RQ + 1][RT], float fc)
{
    int p, t;
    for (p = 0; p <= RQ; p++) {
        float fr = (float)p / RQ, sum = 0.0f;
        for (t = 0; t < RT; t++) {
            float x = (float)(t - RT / 2 + 1) - fr, w, s, a = x / (RT / 2);
            s = x == 0.0f ? fc : vd_sin(0.5f * fc * x) / (3.14159265f * x);
            w = a <= -1.0f || a >= 1.0f ? 0.0f : 0.42f + 0.5f * vd_sin(0.5f * a + 0.25f) + 0.08f * vd_sin(a + 0.25f);   /* Blackman */
            k[p][t] = s * w; sum += s * w;
        }
        for (t = 0; t < RT; t++) k[p][t] /= sum;          /* unity gain at every phase */
    }
}
static float interp(const float *ring, uint32_t mask, double pos, float k[RQ + 1][RT])
{
    int64_t i0 = (int64_t)pos; float fr = (float)(pos - (double)i0), q = fr * RQ, f = q - (float)(int)q, a = 0.0f; int p = (int)q, t;
    const float *k0 = k[p], *k1 = k[p + 1];
    for (t = 0; t < RT; t++) a += ring[(uint32_t)(i0 + t - RT / 2 + 1) & mask] * (k0[t] + f * (k1[t] - k0[t]));
    return a;
}

static void ctl_fill(void)                                /* the settings, once a block */
{
    uint32_t i, p;
    C.a = (uint32_t)eng[0]; C.b = (uint32_t)eng[1]; C.xmode = (uint32_t)xmode; C.mode = (uint32_t)mode; C.ratio = RATIO[ratio % NR];
    C.chords[ENG_FOLD] = 0; C.chords[ENG_CLUSTER] = (uint32_t)chord; C.chords[ENG_RING] = (uint32_t)rset[0]; C.chords[ENG_COMB] = (uint32_t)rset[1];
    for (p = 0; p < 2; p++) { uint32_t e = (uint32_t)eng[p]; for (i = 0; i < NP; i++) C.p[e][i] = (float)par[e][i] * 0.01f; }
    for (i = 0; i < NG; i++) C.g[i] = (float)gpar[i] * 0.01f;
    for (i = 0; i < NL; i++) C.k[i] = (float)lpar[i] * 0.01f;
    for (i = 0; i < NV; i++) C.v[i] = (float)vpar[i] * 0.01f;
    for (i = 0; i < F_BOOST; i++) C.f[i] = (float)fpar[i] * 0.01f;
    C.f[F_BP] = fpar[F_BP] ? 1.0f : 0.0f; C.f[F_BOOST] = BOOST[fpar[F_BOOST] > 12 ? 12 : fpar[F_BOOST]];
    C.gain = (float)level * 78000.0f; C.duck = duck ? 0.0f : 1.0f;
    C.ing = (float)io[IO_IN] * 0.02f; C.thru = (float)io[IO_THRU] * 0.01f;
}
static void swap_audio(int n)                             /* a new engine or wave set: the top layer ducks for 40 ms, the sub plays on */
{
    if (want[0] == eng[0] && want[1] == eng[1] && want_x == xmode && want_set == have_set) return;
    if (!duck) { duck = 1; swap_left = (uint32_t)(0.04f * sr); return; }
    if (swap_left > (uint32_t)n) { swap_left -= (uint32_t)n; return; }
    if (want_set != have_set) { wave_set((uint32_t)want_set); have_set = want_set; }
    eng[0] = want[0]; eng[1] = want[1]; xmode = want_x; duck = 0;
}
static uint32_t seq_idx = 0xFFFFFFFFu, gate_lo;

static uint64_t clk_last;
static int32_t ono[NVOICE] = {-1, -1, -1, -1}, cvv = 0;
static uint32_t otr[NVOICE];
static void midi_voice(int v, int32_t want_n, uint32_t tr, float gate, int frame)   /* what plays goes out: MIDI notes, CV and gate */
{
    int32_t old = ono[v];
    if (want_n > 127) want_n = 127;
    if (want_n == old && (want_n < 0 || tr == otr[v])) { if (v == cvv && gate_lo && cv_out) { gate_lo = 0; vibe_gate_out(old >= 0); } return; }
    if (midi_out && want_n >= 0 && want_n != old) vibe_midi_send_at(0x90, (uint8_t)want_n, (uint8_t)(gate * 127.0f > 127.0f ? 127 : gate * 127.0f + 0.5f), frame);
    if (midi_out && old >= 0 && old != want_n) vibe_midi_send_at(0x80, (uint8_t)old, 0, frame);
    if (midi_out && old >= 0 && old == want_n) { vibe_midi_send_at(0x80, (uint8_t)old, 0, frame); vibe_midi_send_at(0x90, (uint8_t)want_n, (uint8_t)(gate * 127.0f > 127.0f ? 127 : gate * 127.0f + 0.5f), frame); }
    if (want_n >= 0) { cvv = v; out_note = want_n; }
    else if (v == cvv) out_note = -1;
    if (cv_out && v == cvv) {
        if (want_n >= 0) { float c = (float)(want_n - 36) / 12.0f; vibe_cv_out(c < 0.0f ? 0.0f : c > 5.0f ? 5.0f : c); }
        if (want_n >= 0 && old >= 0 && tr != otr[v]) { vibe_gate_out(0); gate_lo = 1; }   /* a new strike: the gate dips for a moment */
        else vibe_gate_out(want_n >= 0);
    }
    ono[v] = want_n; otr[v] = tr;
}
static void seq_follow(double beat, float bpm)            /* the host's song position leads: steps fall on its beats */
{
    const pat_t *p = &SB.p[SB.pat % NPAT];
    double sl = (double)DTICK[p->div % NDIV] / 24.0, t = beat / sl, n2 = (double)(int64_t)(t * 0.5) * 2.0, fr; float sw = (float)p->swing * 0.005f;
    int32_t len = p->len < 1 ? 1 : p->len > NSTEP ? NSTEP : p->len; uint32_t idx;
    if (t < 0.0) return;
    fr = t - n2; idx = (uint32_t)(n2 + (fr < 1.0 + sw ? 0.0 : 1.0));
    if (idx != seq_idx) {
        seq_idx = idx; sq_pos = (int32_t)((idx + (uint32_t)len * 64u - 1u) % (uint32_t)len);
        seq_step(); sq.off *= (float)(p->bpm < 20 ? 20 : p->bpm) / (bpm < 20.0f ? 20.0f : bpm); sq.left = 1e9f;
    }
}
static void render_chunk(int frame, const vibe_transport_info *tp, int pulses)
{
    static int32_t ob[2 * CHUNK]; static float il[CHUNK], irr[CHUNK]; uint32_t i;
    /* the input for this chunk, at the engine's rate */
    if (io[IO_IN] > 0) {
        float pk0 = 0.0f, pk1 = 0.0f, e = 0.0f;
        for (i = 0; i < CHUNK; i++) {
            if (direct) { uint32_t q = (uint32_t)(int64_t)ipos; il[i] = ir[0][q & 4095u]; irr[i] = ir[1][q & 4095u]; ipos += 1.0; }
            else { il[i] = interp(ir[0], 4095u, ipos, ki); irr[i] = interp(ir[1], 4095u, ipos, ki); ipos += (double)(sr / ESR); }
            if (vd_absf(il[i]) > pk0) pk0 = vd_absf(il[i]);
            if (vd_absf(irr[i]) > pk1) pk1 = vd_absf(irr[i]);
            e += il[i] * il[i] + irr[i] * irr[i];
        }
        e = vd_sqrt(e * (1.0f / (2.0f * CHUNK))) * 3.0f; if (e > 1.0f) e = 1.0f;
        in_env += (e - in_env) * (e > in_env ? 0.3f : 0.02f);
        in_peak[0] = pk0 > in_peak[0] ? pk0 : in_peak[0] * 0.995f; in_peak[1] = pk1 > in_peak[1] ? pk1 : in_peak[1] * 0.995f;
        C.inl = il; C.inr = irr;
    } else { C.inl = C.inr = 0; in_env *= 0.98f; in_peak[0] *= 0.99f; in_peak[1] *= 0.99f; ipos += direct ? (double)CHUNK : (double)(CHUNK * sr / ESR); }
    /* the sequencer: the host's position, CLK IN pulses, or its own clock */
    if (follow_on && tp->has && tp->playing && tp->bpm > 0.0f) {
        seq_follow(tp->beat + (double)frame / (double)sr * (double)tp->bpm / 60.0, tp->bpm);
        if (sq.gate) { sq.off -= (float)CHUNK; if (sq.off <= 0.0f) sq.gate = 0; }
    } else if (sq_on && ext_clk) {
        if (pulses > 0) { sq.left = 1e9f; seq_step(); }
        if (sq.gate) { sq.off -= (float)CHUNK; if (sq.off <= 0.0f) sq.gate = 0; }
    } else seq_chunk();
    {   static float VL[CHUNK], VR[CHUNK], VS[CHUNK], AL[CHUNK], AR[CHUNK], AS[CHUNK];
        float m = sq_on && sq_lock >= 0 ? (float)sq_lock * 0.01f : (float)gpar[G_MORPH] * 0.01f, levmax = 0.0f, gv; int v, nv = voices;
        m += (float)io[IO_FOLLOW] * 0.02f * in_env + (float)io[IO_CV] * 0.002f * cv_now;   /* the input's loudness and CV IN push the morph */
        C.g[G_MORPH] = m < 0.0f ? 0.0f : m > 1.0f ? 1.0f : m;
        C.sync = sq_on; C.beat = sq_beat;
        if (lp_cmd == LC_NONE && lq_r != lq_w) { VIBE_ACQUIRE(); lp_cmd = lq[lq_r & 15u]; lq_r = lq_r + 1u; }
        gv = nv > 1 ? 0.7f : 1.0f;
        for (i = 0; i < CHUNK; i++) AL[i] = AR[i] = AS[i] = 0.0f;
        for (v = 0; v < NVOICE; v++) {                    /* each voice: its own note, the same sound */
            static ctl_t V; int seqv = v == 0 && sq_on && (nv > 1 || !(sq_over && held >= 0)); int32_t note;
            V = C;
            if (seqv) { V.hz = sq.hz > 8.0f ? sq.hz : vhz[0]; V.gate = sq.gate ? sq.vel : 0.0f; V.glide = sq.glide; V.trig = vtr[0] + sq_trig; note = sq_note; }
            else { V.hz = vhz[v]; V.gate = v < nv && vn[v] >= 0 ? vvel[v] : 0.0f; V.glide = 0.15f; V.trig = vtr[v]; note = vn[v]; }
            if (v > 0) { V.inl = V.inr = 0; V.ing = 0.0f; }
            if (v > 0 && V.gate <= 0.0f && MV[v].level < 1e-5f) { midi_voice(v, -1, V.trig, 0.0f, frame); continue; }   /* a silent voice costs nothing */
            cur_v = (uint32_t)v; mass_voice(&MV[v], &V, VL, VR, VS);
            for (i = 0; i < CHUNK; i++) { AL[i] += VL[i] * gv; AR[i] += VR[i] * gv; AS[i] += VS[i] * gv; }
            if (MV[v].level > levmax) levmax = MV[v].level;
            midi_voice(v, V.gate > 0.0f ? note : -1, V.trig, V.gate, frame);
        }
        cur_v = 0; mass_mix(&MM, ob, &C, AL, AR, AS, levmax); }
    for (i = 0; i < CHUNK; i++) {
        float l = (float)ob[2 * i] * (1.0f / 8388608.0f), r = (float)ob[2 * i + 1] * (1.0f / 8388608.0f);
        er[0][(ew + i) & 2047u] = l; er[1][(ew + i) & 2047u] = r;
        scope[(scope_w + i) & 2047u] = (int16_t)((l + r) * 16000.0f);
    }
    ew += CHUNK; scope_w = scope_w + CHUNK;
}
void vibe_on_audio(const float *in, float *l, float *r, int n)
{
    const vibe_transport_info *tp = vibe_transport(); const float *i2 = vibe_input(1); int f; uint32_t t0;
    static int was_follow, pulses_seen;
    int pulses = clk_n - pulses_seen; pulses_seen = clk_n;
    /* the input into its ring */
    for (f = 0; f < n; f++) {
        float a = in ? in[f] : 0.0f, b = in_link && i2 ? i2[f] : a;
        ir[0][(iw + (uint32_t)f) & 4095u] = a; ir[1][(iw + (uint32_t)f) & 4095u] = b;
    }
    iw += (uint32_t)n;
    if ((double)iw - ipos > 1500.0 || (double)iw - ipos < (double)(RT + 8)) ipos = (double)iw - (direct ? 64.0 : 300.0);   /* (re)aligned */
    cv_now = vibe_cv_in();
    /* a host clock: the sequencer follows its song position */
    {   int f2 = tp->has && tp->playing && tp->bpm > 0.0f;
        if (f2 && !was_follow) { follow_on = 1; seq_idx = 0xFFFFFFFFu; seq_start(); sq.left = 1e9f; }
        if (!f2 && was_follow) { follow_on = 0; seq_stop(); }
        was_follow = f2; }
    if (sq_go) { if (sq_go == 1u) { seq_start(); if (clock_out) vibe_transport_out(1); } else { seq_stop(); if (clock_out) vibe_transport_out(0); } sq_go = 0; }
    swap_audio(n); ctl_fill();
    t0 = (uint32_t)ew;
    for (f = 0; f < n; f++) {
        if (direct) {
            if ((double)ew < epos + 1.0) render_chunk(f, tp, f == 0 ? pulses : 0);
            l[f] = er[0][(uint32_t)(int64_t)epos & 2047u]; r[f] = er[1][(uint32_t)(int64_t)epos & 2047u]; epos += 1.0;
        } else {
            while ((double)ew < epos + RT / 2 + 1) render_chunk(f, tp, (f == 0 && ew == t0) ? pulses : 0);
            l[f] = interp(er[0], 2047u, epos, ko); r[f] = interp(er[1], 2047u, epos, ko); epos += (double)(ESR / sr);
        }
    }
    for (f = 0; f < n; f++) {                             /* the resampler can ring past full scale on a clipped wave: rounded off above 0.94 */
        float x = l[f], y = r[f];
        if (x > 0.94f) x = 0.94f + 0.06f * vd_tanh((x - 0.94f) * 16.7f); else if (x < -0.94f) x = -0.94f + 0.06f * vd_tanh((x + 0.94f) * 16.7f);
        if (y > 0.94f) y = 0.94f + 0.06f * vd_tanh((y - 0.94f) * 16.7f); else if (y < -0.94f) y = -0.94f + 0.06f * vd_tanh((y + 0.94f) * 16.7f);
        l[f] = x; r[f] = y;
    }
    (void)t0;
}

/* ---------------------------------------------------------------- presets and patterns (the FM-1's formats, in files) */
#define NUSER 16
#define BANK_MAGIC 0x3153414Du
typedef struct { uint32_t magic; uint8_t last, nfac, rsv[2]; patch_t p[NUSER]; filt_t f[NUSER]; } bank_t;
static bank_t bank;
static patch_t loaded; static filt_t loaded_f;
static int32_t pidx;
static const patch_t *preset(int32_t i) { return i < NFAC ? &FACTORY[i] : &bank.p[i - NFAC]; }
static const filt_t *pfilt(int32_t i) { return i < NFAC ? &FFILT[i] : &bank.f[i - NFAC]; }
static int32_t lim(uint32_t v, int32_t hi) { return (int32_t)v > hi ? hi : (int32_t)v; }
static void filt_put(const filt_t *f) { const uint8_t *b = &f->cut; int32_t k; for (k = 0; k < NF; k++) fpar[k] = lim(b[k], k == F_BOOST ? 12 : 100); fpar[F_BP] = f->bp ? 100 : 0; }
static void filt_get(filt_t *f) { uint8_t *b = &f->cut; int32_t k; memset(f, 0, sizeof *f); for (k = 0; k < NF; k++) b[k] = (uint8_t)fpar[k]; f->bp = fpar[F_BP] ? 1u : 0u; }
static void patch_put(const patch_t *p)
{
    int32_t i, k, a = lim(p->a, NENG - 1), b = lim(p->b, NENG - 1);
    for (i = 0; i < NENG; i++) for (k = 0; k < 7; k++) par[i][k] = lim(p->par[i][k], 100);
    for (k = 0; k < NG; k++) gpar[k] = lim(p->g[k], 100);
    for (k = 0; k < NV; k++) vpar[k] = lim(p->v[k], 100);
    if (b == a) b = (a + 1) % NENG;
    want[0] = a; want[1] = b; want_x = lim(p->xmode, NXM - 1); want_set = lim(p->waves, WT_SETS - 1);
    chord = lim(p->chord, 5); ratio = lim(p->ratio, NR - 1); rset[0] = lim(p->ring_t, 3); rset[1] = lim(p->comb_t, 3);
    mode = lim(p->mode, NMODES - 1); voice = lim(p->voice, 4); level = lim(p->level, 107);
}
static void patch_get(patch_t *p)
{
    int32_t i, k;
    memset(p, 0, sizeof *p);
    for (i = 0; i < NENG; i++) for (k = 0; k < 7; k++) p->par[i][k] = (uint8_t)par[i][k];
    for (k = 0; k < NG; k++) p->g[k] = (uint8_t)gpar[k];
    for (k = 0; k < NV; k++) p->v[k] = (uint8_t)vpar[k];
    p->used = 1; p->level = (uint8_t)level; p->a = (uint8_t)want[0]; p->b = (uint8_t)want[1]; p->xmode = (uint8_t)want_x; p->waves = (uint8_t)want_set;
    p->chord = (uint8_t)chord; p->ratio = (uint8_t)ratio; p->ring_t = (uint8_t)rset[0]; p->comb_t = (uint8_t)rset[1]; p->mode = (uint8_t)mode; p->voice = (uint8_t)voice;
}
static int edited(void)
{
    patch_t n; filt_t g; patch_get(&n); filt_get(&g);
    return memcmp(&n, &loaded, sizeof n) != 0 || memcmp(&g, &loaded_f, sizeof g) != 0;
}
static void params_all(void) { int i; for (i = 0; i < NPARAM; i++) vibe_param_set(i, PKIND[i] == 'b' ? (*PTR[i] ? 1.0f : 0.0f) : (float)*PTR[i]); }
static void preset_load(int32_t i)
{
    pidx = i;
    if (!preset(i)->used) return;                         /* an empty slot keeps the sound that is playing: SAVE puts it there */
    patch_put(preset(i)); filt_put(pfilt(i)); patch_get(&loaded); filt_get(&loaded_f); params_all();
}
static void bank_clear(void) { uint32_t i; memset(&bank, 0, sizeof bank); bank.magic = BANK_MAGIC; bank.nfac = NFAC; for (i = 0; i < NUSER; i++) bank.f[i] = FFILT[0]; }
typedef struct { uint32_t magic; int32_t pidx; patch_t p, lp; filt_t f, lf; int32_t io[NIO], in_mode, in_link, midi_out, cv_out, clock_out, lpar[NL], s_pat, voices; } state_t;
#define STATE_MAGIC 0x31425256u
static int dirty_state; static uint64_t dirty_at;
static void state_save(void)
{
    state_t s; int32_t k;
    memset(&s, 0, sizeof s); s.magic = STATE_MAGIC; s.pidx = pidx; patch_get(&s.p); filt_get(&s.f); s.lp = loaded; s.lf = loaded_f;
    for (k = 0; k < NIO; k++) s.io[k] = io[k];
    for (k = 0; k < NL; k++) s.lpar[k] = lpar[k];
    s.voices = voices; s.in_mode = in_mode; s.in_link = in_link; s.midi_out = midi_out; s.cv_out = cv_out; s.clock_out = clock_out;
    vibe_store_write("state.bin", &s, sizeof s); dirty_state = 0;
}
static void state_load(void)
{
    state_t s; int32_t k;
    if (vibe_store_read("state.bin", &s, sizeof s) != (int)sizeof s || s.magic != STATE_MAGIC) { preset_load(0); return; }
    if (bank.nfac && bank.nfac < NFAC && s.pidx >= bank.nfac) s.pidx += NFAC - bank.nfac;   /* the factory list grew: user slots move up */
    pidx = lim((uint32_t)s.pidx, NFAC + NUSER - 1); patch_put(&s.p); filt_put(&s.f); loaded = s.lp; loaded_f = s.lf;
    for (k = 0; k < NIO; k++) io[k] = lim((uint32_t)s.io[k], 100);
    for (k = 0; k < NL; k++) lpar[k] = lim((uint32_t)s.lpar[k], 100);
    voices = s.voices < 1 ? 1 : lim((uint32_t)s.voices, NVOICE); in_mode = lim((uint32_t)s.in_mode, 2); in_link = s.in_link != 0; midi_out = s.midi_out != 0; cv_out = s.cv_out != 0; clock_out = s.clock_out != 0;
}
static void touched(void) { dirty_state = 1; dirty_at = vibe_frames(); }

/* ---------------------------------------------------------------- the pages */
enum { PG_PLAY, PG_SOUND, PG_FILTER, PG_MOVE, PG_LOOP, PG_VAULT, PG_SEQ, NPG };
static const char *const PGN[NPG] = {"PLAY", "SOUND", "FILTER", "MOVE", "LOOP", "VAULT", "SEQ"};
static const uint32_t PGC[NPG] = {0xFF6A00, 0xFF8C1A, 0xFFB020, 0xFF4F2A, 0xFFD9A0, 0xE8743B, 0xFF9E5E};
static const char *const TABS[NPG][4] = {{"PLAY", "PERFORM", "INPUT + I/O", "PRESETS"}, {"ENGINE A", "ENGINE B", "TONE A", "TONE B"}, {"FILTER", "CONTOUR", 0, 0},
                                         {"MOVEMENT", 0, 0, 0}, {"LOOPER", 0, 0, 0}, {"VAULT", "SHIFT + DAMP", 0, 0}, {"STEP", "PATTERN", 0, 0}};
static int page, tab[NPG], help, shift, splash = 1;
static char msg[40]; static uint64_t msg_until;
static int confirm; static uint64_t confirm_until;         /* a second press of the same key: save, clear */
static uint64_t kt[4];                                    /* when each encoder was last turned (its value shows) */
static int32_t kv0[4] = {-9999, -9999, -9999, -9999};     /* its value when this turn began: the change shows */
static uint64_t klim[4];                                  /* it was pushed against MIN or MAX */
static int ghost_ok;                                       /* the trace holds the picture from before the turn */
#define T_HOT 0.9f                                         /* seconds: bright while turning, and this long after */
#define T_WARM 2.0f                                        /* the one just touched stays a little brighter */
static int ntabs(int p) { int n = 0; while (n < 4 && TABS[p][n]) n++; return n; }
static void say(const char *a, const char *b)
{
    int i = 0, j = 0;
    while (a && a[i] && i < 18) { msg[i] = a[i]; i++; }
    if (b) { msg[i++] = ' '; while (b[j] && i < 38) msg[i++] = b[j++]; }
    msg[i] = 0; msg_until = vibe_frames() + (uint64_t)(sr * 1.2f);
}
static void pcode(int32_t i, char *t) { t[0] = i < NFAC ? 'F' : 'U'; i = i % NFAC + 1; if (i > 99) i = 99; t[1] = (char)('0' + i / 10); t[2] = (char)('0' + i % 10); t[3] = 0; }
static void pname(int32_t i, char *t)
{
    t[0] = 0;
    if (i < NFAC) { strcpy(t, FNAME[i]); return; }
    strcpy(t, "USER "); vg_itoa(i - NFAC + 1, t + 5);
    if (!preset(i)->used) strcpy(t + strlen(t), " · EMPTY");
}
static int32_t slot(void) { return page == PG_SOUND && (tab[PG_SOUND] & 1); }

/* what each encoder is on this page: a value 0..100 (or a choice), its name */
typedef struct { volatile int32_t *v; const char *name; int bip, kind; } knob_t;   /* kind: 0 value, 1 switch (0/100) */
static knob_t knob(int k)
{
    knob_t r = {0, "", 0, 0}; int t = tab[page];
    switch (page) {
    case PG_PLAY:
        if (t == 1) { static const char *const N[4] = {"MORPH", "MOTION", "TONE", "DRIVE"}; static const uint8_t Q[4] = {0, P_MOTION, P_TONE, P_DRIVE};
            r.v = k ? &par[want[0]][Q[k]] : &gpar[G_MORPH]; r.name = N[k]; }
        else if (t == 2) { static const char *const N[4] = {"INPUT", "THRU", "FOLLOW", "CV IN"}; r.v = &io[k]; r.name = N[k]; }
        else { static const char *const N[4] = {"DENS", "HARM", "DRIFT", "SPACE"};
            r.v = k == 0 ? &par[want[0]][P_A] : k == 1 ? &par[want[0]][P_B] : k == 2 ? &gpar[G_DRIFT] : &vpar[V_MIX]; r.name = N[k];
            r.bip = k == 0 && want[0] == ENG_CLUSTER; }
        break;
    case PG_SOUND: {
        int e = want[t & 1];
        if (t < 2) { r.v = &par[e][k]; r.name = PNAME[e][k]; r.bip = k == 0 && e == ENG_CLUSTER; }
        else { static const uint8_t Q[4] = {P_MOTION, P_TONE, P_DRIVE, P_WEIGHT}; r.v = &par[e][Q[k]]; r.name = PNAME[e][Q[k]]; }
        break; }
    case PG_FILTER:
        if (t == 0) { static const uint8_t Q[4] = {F_CUT, F_RESO, F_MODE, F_ENV}; static const char *const N[4] = {"CUTOFF", "RESO", "MODE", "ENV"}; r.v = &fpar[Q[k]]; r.name = N[k]; r.bip = k == 0 || k == 3; }
        else { static const uint8_t Q[4] = {F_ATT, F_DEC, F_SUS, F_TRACK}; static const char *const N[4] = {"ATTACK", "DECAY", "SUSTAIN", "TRACK"}; r.v = &fpar[Q[k]]; r.name = N[k]; }
        break;
    case PG_MOVE: r.v = &gpar[k]; r.name = GNAME[k]; break;
    case PG_LOOP: r.v = &lpar[k]; r.name = LNAME[k]; r.kind = k == L_SPEED; break;
    case PG_VAULT:
        if (t == 0) { r.v = &vpar[k]; r.name = VNAME[k]; }
        else { static const uint8_t Q[4] = {V_SHIFT, V_DAMP, V_MIX, V_FEED}; r.v = &vpar[Q[k]]; r.name = VNAME[Q[k]]; r.bip = k == 0; }
        break;
    default: break;                                       /* the sequencer's knobs are its steps' (seq_knob) */
    }
    return r;
}
static int param_of(volatile int32_t *v) { int i; for (i = 0; i < NPARAM; i++) if (PTR[i] == v) return i; return -1; }
static void set_knob(volatile int32_t *v, int32_t x, int sw)
{
    int i = param_of(v);
    *v = x; touched();
    if (i >= 0) vibe_param_set(i, sw ? (x ? 1.0f : 0.0f) : (float)x);
}
static void seq_knob(int k, float e)                      /* the step's values (STEP) or the pattern's (PATTERN) */
{
    pat_t *p = &SB.p[SB.pat]; step_t *q = &p->s[s_cur]; int d = e > 0 ? 1 : -1, v;
    if (tab[PG_SEQ] == 0) {
        if (k == 0) { if (!q->vel) q->vel = 90; v = q->note + d; q->note = (uint8_t)(v < 12 ? 12 : v > 108 ? 108 : v); }
        if (k == 1) { v = q->vel + 4 * d; q->vel = (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v); }
        if (k == 2) { v = (q->how & 3) + d; q->how = (uint8_t)((q->how & ~3) | (v < 0 ? 0 : v > 2 ? 2 : v)); }
        if (k == 3) { v = q->morph + 4 * d; if (q->morph == 0 && d > 0) v = 1; q->morph = (uint8_t)(v < 1 ? 0 : v > 101 ? 101 : v); }
    } else {
        if (k == 0) { v = p->bpm + d; p->bpm = (uint8_t)(v < 20 ? 20 : v > 250 ? 250 : v); }
        if (k == 1) { v = p->swing + d; p->swing = (uint8_t)(v < 0 ? 0 : v > 60 ? 60 : v); }
        if (k == 2) { v = p->gate + 5 * d; p->gate = (uint8_t)(v < 5 ? 5 : v > 100 ? 100 : v); }
        if (k == 3) { v = ((q->how >> 2) & 3) - d; q->how = (uint8_t)((q->how & 3) | (v < 0 ? 0 : v > 3 ? 3 : v) << 2); }
    }
    if (clock_out) vibe_tempo_set((float)p->bpm);
}
static void turn(int k, float e)
{
    knob_t kn; int32_t v; uint64_t now = vibe_frames(); int fresh = !kt[k] || now - kt[k] > (uint64_t)(sr * T_HOT);
    kt[k] = now | 1u;
    if (page == PG_SEQ) { kv0[k] = -9999; seq_knob(k, e); return; }
    kn = knob(k);
    if (!kn.v) return;
    if (fresh) kv0[k] = *kn.v;
    if (kn.kind == 1) { set_knob(kn.v, e > 0 ? 100 : 0, 1); return; }
    v = *kn.v + (int32_t)(e * (shift ? 1.0f : 2.0f) + (e > 0 ? 0.5f : -0.5f));
    if ((v < 0 && *kn.v == 0) || (v > 100 && *kn.v == 100)) klim[k] = now | 1u;
    set_knob(kn.v, v < 0 ? 0 : v > 100 ? 100 : v, 0);
}
static void pick(int32_t sl, int d)                       /* A and B are never the same engine */
{
    int32_t n = want[sl] + d;
    if (n == want[!sl]) n += d;
    if (n < 0 || n >= NENG) return;
    set_knob(&want[sl], n, 0); say(sl ? "ENGINE B" : "ENGINE A", ENAME[n]);
}
static void tuning(int d)                                 /* ALGO on the FM-1: the engine's tuning */
{
    int e = want[slot()];
    if (e == ENG_FOLD) { int v = ratio + d; if (v >= 0 && v < NR) set_knob(&ratio, v, 0); say("RATIO", RNAME[ratio]); }
    else if (e == ENG_CLUSTER) { int v = chord + d; if (v >= 0 && v < 6) set_knob(&chord, v, 0); say("CHORD", CNAME[chord]); }
    else { int s = e - ENG_RING, v = rset[s] + d; if (v >= 0 && v < 4) set_knob(&rset[s], v, 0); say("TUNING", SNAME[s][rset[s]]); }
}
static void voicing(int v) { int k; voice = v; for (k = 0; k < NV; k++) set_knob(&vpar[k], VSET[v][k], 0); say("VAULT", VOICE[v]); }
static void preset_step(int d) { int32_t n = pidx + d; if (n < 0) n = 0; if (n >= NFAC + NUSER) n = NFAC + NUSER - 1; preset_load(n); touched(); }
static void preset_save(void)
{
    int32_t i = pidx; char t[32];
    if (i < NFAC) { for (i = NFAC; i < NFAC + NUSER && preset(i)->used; i++) ; }
    if (i >= NFAC + NUSER) { say("BANK FULL", "CLEAR A SLOT"); return; }
    patch_get(&bank.p[i - NFAC]); filt_get(&bank.f[i - NFAC]); bank.last = (uint8_t)i;
    if (vibe_store_write("bank.bin", &bank, sizeof bank) != 0) { say("SAVE", "FAILED"); return; }
    pidx = i; loaded = bank.p[i - NFAC]; loaded_f = bank.f[i - NFAC]; pcode(i, t); say("SAVED", t); touched();
}
static void preset_clear(void)
{
    if (pidx < NFAC || !preset(pidx)->used) { say("NOTHING", "TO CLEAR"); return; }
    bank.p[pidx - NFAC].used = 0; vibe_store_write("bank.bin", &bank, sizeof bank); say("SLOT", "CLEARED");
}
static void seq_save(void) { say("PATTERNS", vibe_store_write("seq.bin", &SB, sizeof SB) == 0 ? "SAVED" : "FAILED"); }
static int twice(int key)                                 /* 1 on the second press within 3 s */
{
    uint64_t now = vibe_frames();
    if (confirm == key && now < confirm_until) { confirm = 0; return 1; }
    confirm = key; confirm_until = now + (uint64_t)(sr * 3.0f); return 0;
}

/* F1-F6: what they are on each page */
static const char *fcap(int f)
{
    int t = tab[page];
    static char b[12];
    switch (page) {
    case PG_PLAY:
        if (t == 2) { static const char *const IM[3] = {"LINE", "MIC", "HI-Z"};
            switch (f) { case 0: return IM[in_mode]; case 1: return in_link ? "STEREO" : "MONO"; case 2: return midi_out ? "MIDI ON" : "MIDI OFF"; case 3: return cv_out ? "CV ON" : "CV OFF"; case 4: return clock_out ? "CLK ON" : "CLK OFF"; default: return "INPUT"; } }
        if (t == 3) { switch (f) { case 0: return "PREV"; case 1: return "NEXT"; case 2: return "-8"; case 3: return "+8"; case 4: return confirm == 5 ? "SURE?" : "CLEAR"; default: return confirm == 6 ? "SURE?" : "SAVE"; } }
        switch (f) { case 0: return hold ? "HOLD ON" : "HOLD"; case 1: return MNAME[mode]; case 2: return "PREV"; case 3: return "NEXT"; case 4: return voices > 1 ? (voices == 2 ? "2 VOICES" : voices == 3 ? "3 VOICES" : "4 VOICES") : "1 VOICE"; default: return confirm == 6 ? "SURE?" : "SAVE"; }
    case PG_SOUND:
        switch (f) { case 0: return "< ENGINE"; case 1: return "ENGINE >"; case 2: return "< TUNE"; case 3: return "TUNE >";
        case 4: return want[slot()] == ENG_CLUSTER ? WNAME[want_set] : "-"; default: return MNAME[mode]; }
    case PG_FILTER:
        switch (f) { case 0: return fpar[F_BP] ? "BP ON" : "BP OFF"; case 1: return "LP"; case 2: return fpar[F_BP] ? "BP" : "NOTCH"; case 3: return "HP"; case 4: return "ENV 0"; default: return "OPEN"; }
    case PG_MOVE:
        switch (f) { case 0: return "MULTIPLY"; case 1: return "CLASH"; case 2: return "MORPH A"; case 3: return "MORPH B"; case 4: return "NO DRIFT"; default: return "CENTRE"; }
    case PG_LOOP: {
        static const char *const G[7] = {"RECORD", "CANCEL", "CLOSE", "LAYER", "KEEP", "PLAY", "..."};
        switch (f) { case 0: return G[LP.state > 6 ? 0 : LP.state]; case 1: return LP.state == LS_STOP ? "RESUME" : "STOP"; case 2: return confirm == 3 ? "SURE?" : "CLEAR";
        case 3: return lpar[L_SPEED] < 50 ? "HALF" : "FULL"; case 4: return "KEEP ALL"; default: return "LOWS OFF"; } }
    case PG_VAULT: return f < 5 ? VOICE[f] : "NO SHIFT";
    case PG_SEQ:
        switch (f) { case 0: return "LEN -"; case 1: return "LEN +"; case 2: strcpy(b, DNAME[SB.p[SB.pat].div % NDIV]); return b; case 3: return sq_over ? "PLAY OVER" : "TRANSPOSE"; case 4: return sq_rec ? "REC ON" : "REC"; default: return "SAVE"; }
    }
    return "";
}
static int fon(int f)                                     /* a soft key that is on */
{
    switch (page) {
    case PG_PLAY: if (tab[0] == 2) return (f == 1 && in_link) || (f == 2 && midi_out) || (f == 3 && cv_out) || (f == 4 && clock_out); if (tab[0] != 3) return (f == 0 && hold) || (f == 4 && voices > 1); return 0;
    case PG_FILTER: return f == 0 && fpar[F_BP];
    case PG_MOVE: return f < 2 && want_x == f;
    case PG_LOOP: return f == 0 && (LP.state == LS_REC || LP.state == LS_DUB);
    case PG_VAULT: return f < 5 && voice == f;
    case PG_SEQ: return (f == 3 && sq_over) || (f == 4 && sq_rec);
    }
    return 0;
}
static void fkey(int f)
{
    pat_t *p = &SB.p[SB.pat]; int t = tab[page];
    switch (page) {
    case PG_PLAY:
        if (t == 2) {
            if (f == 0) { in_mode = (in_mode + 1) % 3; vibe_input_mode(0, in_mode); vibe_input_mode(1, in_mode); }
            if (f == 1) { in_link = !in_link; vibe_input_link(in_link); }
            if (f == 2) midi_out = !midi_out;
            if (f == 3) cv_out = !cv_out;
            if (f == 4) { clock_out = !clock_out; vibe_clock_out(clock_out); vibe_tempo_set((float)p->bpm); }
            if (f == 5) { vibe_request(VIBE_REQ_AUDIO_INPUT); if (!io[IO_IN]) set_knob(&io[IO_IN], 50, 0); say("INPUT", "ON"); }
            touched(); return;
        }
        if (t == 3) {
            if (f < 4) preset_step(f == 0 ? -1 : f == 1 ? 1 : f == 2 ? -8 : 8);
            if (f == 4 && twice(5)) preset_clear();
            if (f == 5 && twice(6)) preset_save();
            return;
        }
        if (f == 0) { hold = !hold; if (!hold) release_all(); say("HOLD", hold ? "ON" : "OFF"); }
        if (f == 1) { set_knob(&mode, (mode + 1) % NMODES, 0); say("LAYER", MNAME[mode]); }
        if (f == 2 || f == 3) preset_step(f == 2 ? -1 : 1);
        if (f == 4) { set_knob(&voices, voices % NVOICE + 1, 0); release_all(); say("VOICES", vg_itoa(voices, msg + 30)); }
        if (f == 5 && twice(6)) preset_save();
        return;
    case PG_SOUND:
        if (f < 2) pick(slot(), f ? 1 : -1);
        if (f == 2 || f == 3) tuning(f == 2 ? -1 : 1);
        if (f == 4 && want[slot()] == ENG_CLUSTER) { set_knob(&want_set, (want_set + 1) % WT_SETS, 0); say("WAVES", WNAME[want_set]); }
        if (f == 5) { set_knob(&mode, (mode + 1) % NMODES, 0); say("LAYER", MNAME[mode]); }
        return;
    case PG_FILTER:
        if (f == 0) { set_knob(&fpar[F_BP], fpar[F_BP] ? 0 : 100, 1); say("BAND-PASS", fpar[F_BP] ? "ON" : "OFF"); }
        if (f >= 1 && f <= 3) set_knob(&fpar[F_MODE], (f - 1) * 50, 0);
        if (f == 4) set_knob(&fpar[F_ENV], 50, 0);
        if (f == 5) { set_knob(&fpar[F_CUT], 50, 0); set_knob(&fpar[F_RESO], 0, 0); }
        return;
    case PG_MOVE:
        if (f < 2) { set_knob(&want_x, f, 0); say("BLEND", XNAME[f]); }
        if (f == 2 || f == 3) set_knob(&gpar[G_MORPH], f == 2 ? 0 : 100, 0);
        if (f == 4) set_knob(&gpar[G_DRIFT], 0, 0);
        if (f == 5) set_knob(&gpar[G_MORPH], 50, 0);
        return;
    case PG_LOOP:
        if (f == 0) loop_cmd(LC_PRESS);
        if (f == 1) loop_cmd(LC_STOP);
        if (f == 2 && twice(3)) { loop_cmd(LC_CLEAR); say("LOOP", "CLEARED"); }
        if (f == 3) set_knob(&lpar[L_SPEED], lpar[L_SPEED] < 50 ? 100 : 0, 1);
        if (f == 4) set_knob(&lpar[L_KEEP], 100, 0);
        if (f == 5) set_knob(&lpar[L_LOWS], 0, 0);
        return;
    case PG_VAULT:
        if (f < 5) voicing(f); else set_knob(&vpar[V_SHIFT], 50, 0);
        return;
    case PG_SEQ:
        if (f < 2) { int v = p->len + (f ? 1 : -1); p->len = (uint8_t)(v < 1 ? 1 : v > NSTEP ? NSTEP : v); if (s_cur >= p->len) s_cur = p->len - 1; }
        if (f == 2) p->div = (uint8_t)((p->div + 1) % NDIV);
        if (f == 3) { sq_over = !sq_over; if (!sq_over) release_all(); }
        if (f == 4) { sq_rec = !sq_rec; }
        if (f == 5) seq_save();
        return;
    }
}
static void step_toggle(int i)
{
    pat_t *p = &SB.p[SB.pat];
    if (i < 0 || i >= p->len) return;
    s_cur = i;
    if (sq_rec) { p->s[i].vel = 0; s_cur = i + 1 < p->len ? i + 1 : 0; }
    else p->s[i].vel = p->s[i].vel ? 0 : 90;
}


static void stage_event(const vibe_event *e);
/* ---------------------------------------------------------------- events */
static int pad_note[16];
static vibe_scale_info scl;
void vibe_on_event(const vibe_event *e)
{
    int id, r = vf_event(e, &id);
    if (r != VF_NO) return;
    if (splash && (e->type == VIBE_EV_BUTTON || e->type == VIBE_EV_ENCODER || e->type == VIBE_EV_NOTE || e->type == VIBE_EV_TOUCH)) splash = 0;
    switch (e->type) {
    case VIBE_EV_NOTE:
        if (e->down) key_on(e->id, e->value, 60 + 12 * (vibe_keys_octave_get() - 1));
        else note_off(e->id);
        break;
    case VIBE_EV_PAD:                                     /* the 16 pads: steps on SEQ, notes of the VIBE's key everywhere else */
        if (page == PG_SEQ) { if (e->down) step_toggle((s_cur / 16) * 16 + e->id); }
        else if (e->down) { pad_note[e->id] = vibe_scale_note(&scl, e->id, 36 + 12 * vibe_keys_octave_get()) + 1; key_on(pad_note[e->id] - 1, e->value, 60); }
        else if (pad_note[e->id]) { note_off(pad_note[e->id] - 1); pad_note[e->id] = 0; }
        break;
    case VIBE_EV_ENCODER: {
        float v = e->value;
        if (help) break;
        if (e->id <= VE_4) turn(e->id, v);
        else if (e->id == VE_A) {                         /* A: the tab (on SEQ: the step) */
            if (page == PG_SEQ) { int n = s_cur + (v > 0 ? 1 : -1), len = SB.p[SB.pat].len; s_cur = n < 0 ? len - 1 : n >= len ? 0 : n; }
            else { int n = ntabs(page); tab[page] = (tab[page] + (v > 0 ? 1 : n - 1)) % n; }
        } else if (e->id == VE_B) {                       /* B: the sound (on SEQ: the step's note) */
            if (page == PG_SEQ) seq_knob(0, v); else preset_step(v >= 1.0f || v <= -1.0f ? (int)v : v > 0 ? 1 : -1);
        } else if (e->id == VE_DATA) {                    /* DATA: the pattern (on the list: scroll) */
            if (page == PG_PLAY && tab[0] == 3) preset_step(v > 0 ? 1 : -1);
            else if (page == PG_SOUND) pick(slot(), v > 0 ? 1 : -1);
            else { int n = (int)SB.pat + (v > 0 ? 1 : -1); SB.pat = (uint8_t)(n < 0 ? 0 : n >= NPAT ? NPAT - 1 : n); { char pn[6]; pn[0] = 'P'; vg_itoa(SB.pat + 1, pn + 1); say(pn, QNAME[SB.pat]); } }
        }
        break; }
    case VIBE_EV_BUTTON:
        if (e->id == VB_SHIFT) { shift = e->down; break; }
        if (!e->down) break;
        if (e->id == VB_HOME) { help = !help; break; }
        if (help && e->id == VB_RETURN) { help = 0; break; }
        help = 0;
        if (e->id >= VB_K1 && e->id <= VB_K6) { int p = e->id - VB_K1 + 1; if (page == p) tab[p] = (tab[p] + 1) % ntabs(p); else page = p; }
        else if (e->id == VB_RETURN) { page = PG_PLAY; if (tab[0] == 3) tab[0] = 0; }
        else if (e->id >= VB_F1 && e->id <= VB_F6) fkey(e->id - VB_F1);
        else if (e->id == VB_PLAY) { sq_go = sq_on ? 2u : 1u; if (!sq_on) { sq_trans = 0; release_all(); } }
        else if (e->id == VB_STOP) sq_go = 2u;
        else if (e->id == VB_REC) { sq_rec = !sq_rec; if (sq_rec) page = PG_SEQ; }
        else if (e->id == VB_DATA_PUSH || e->id == VB_ENTER) { if (page == PG_SEQ) step_toggle(s_cur); else if (page == PG_LOOP) loop_cmd(LC_PRESS); else if (page == PG_PLAY) { tab[0] = tab[0] == 3 ? 0 : 3; } }
        break;
    case VIBE_EV_TOUCH: {
        int x = VIBE_TOUCH_X(e), y = VIBE_TOUCH_Y(e), n = ntabs(page);
        if (e->id != VIBE_TOUCH_DOWN || help) break;
        if (y >= 40 && y < 68 && x >= 10 && x < 470) { tab[page] = (x - 10) * n / 460; if (tab[page] >= n) tab[page] = n - 1; }
        else if (page == PG_PLAY && tab[0] == 3 && y >= 72 && y < 200) { int row = (y - 74) / 25, base = pidx - 2 < 0 ? 0 : pidx - 2; if (base > NFAC + NUSER - 5) base = NFAC + NUSER - 5; preset_load(base + row); touched(); }
        else if (page == PG_SEQ && y >= 72 && y < 200) { pat_t *p = &SB.p[SB.pat]; int c = (x - 10) / 29, rr = (y - 74) / 62; if (c >= 0 && c < 16 && rr >= 0 && rr < 2) step_toggle(rr * 16 + c + (p->len > 32 ? 0 : 0)); }
        else if (y < 40 && x < 120) page = PG_PLAY;
        break; }
    case VIBE_EV_PARAM: {
        int i = e->id;
        if (i >= NPARAM) break;
        if (PKIND[i] == 'b') *PTR[i] = e->value >= 0.5f ? 100 : 0;
        else { int32_t v = (int32_t)(e->value + 0.5f); *PTR[i] = v; }
        if (PTR[i] == &voices) { if (voices < 1) voices = 1; release_all(); }
        if (PTR[i] == &want[0] && want[0] == want[1]) want[1] = (want[0] + 1) % NENG;
        if (PTR[i] == &want[1] && want[0] == want[1]) want[0] = (want[1] + 1) % NENG;
        touched();
        break; }
    case VIBE_EV_PEDAL:                                   /* a switch holds the drone; an expression pedal is the morph */
        if (e->id == VIBE_PEDAL_SWITCH) { hold = e->down; if (!hold) release_all(); }
        else set_knob(&gpar[G_MORPH], (int32_t)(e->value * 100.0f + 0.5f), 0);
        break;
    case VIBE_EV_CLOCK: clk_n = clk_n + 1; ext_clk = 1; clk_last = vibe_frames(); break;
    case VIBE_EV_SAVE: state_save(); vibe_store_write("seq.bin", &SB, sizeof SB); break;
    case VIBE_EV_STAGE: stage_event(e); break;
    default: break;
    }
}

/* ---------------------------------------------------------------- drawing */
static uint16_t *FBP;
#define C_OR 0xFF6A00
#define C_AM 0xFF9628
#define C_CR 0xFFDEAA
#define C_DM 0x702E00
#define C_DK 0x341600
#define C_BG 0x000000
static inline void px(int x, int y, uint32_t c) { if ((unsigned)x < 480u && (unsigned)y < 320u) FBP[y * 480 + x] = VIBE_HEX(c); }
static void line1(int x0, int y0, int x1, int y1, uint32_t c)   /* one pixel wide, fast */
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0, sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, er2 = dx + dy, e2; uint16_t v = VIBE_HEX(c);
    for (;;) {
        if ((unsigned)x0 < 480u && (unsigned)y0 < 320u) FBP[y0 * 480 + x0] = v;
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * er2;
        if (e2 >= dy) { er2 += dy; x0 += sx; }
        if (e2 <= dx) { er2 += dx; y0 += sy; }
    }
}

/* ---- text: Jost and IBM Plex Mono, 4-bit coverage blended into the framebuffer (the stage keeps the SDK's fonts) */
static int ft_code(const unsigned char **p)
{
    const unsigned char *s = *p; int c = s[0];
    if (c < 0x80) { *p = s + 1; return c >= 32 && c < 127 ? c - 32 : -1; }
    if (c == 0xC2 && s[1] == 0xB7) { *p = s + 2; return 95; }                 /* · */
    if (c == 0xE2 && s[1] == 0x80 && s[2] == 0x93) { *p = s + 3; return 96; } /* – */
    *p = s + 1; while ((**p & 0xC0) == 0x80) (*p)++; return -1;
}
static int ft_width(const char *t, int f)
{
    const ft_font *F = &FT[f]; const unsigned char *p = (const unsigned char *)t; int w = 0, n = 0, c;
    while (*p) { c = ft_code(&p); if (c < 0) continue; w += F->g[c].adv * 16 + F->track16; n++; }
    if (n) w -= F->track16;
    return (w + 8) >> 4;
}
static int ft_text_to(uint16_t *fb, int W, int H, const char *t, int x, int y, int f, uint32_t rgb, int al)
{
    const ft_font *F = &FT[f]; const unsigned char *p = (const unsigned char *)t; int w = ft_width(t, f), pen, c;
    int cr = (int)(rgb >> 19) & 31, cg = (int)(rgb >> 10) & 63, cb = (int)(rgb >> 3) & 31; uint16_t full = VIBE_HEX(rgb);
    if (al == VG_CENTER) x -= w / 2; else if (al == VG_RIGHT) x -= w;
    pen = x * 16;
    while (*p) {
        const ft_glyph *g; int gx, gy, i, j;
        c = ft_code(&p); if (c < 0) continue;
        g = &F->g[c]; gx = (pen >> 4) + g->x; gy = y + g->y;
        for (j = 0; j < g->h; j++) {
            int yy = gy + j; if ((unsigned)yy >= (unsigned)H) continue;
            for (i = 0; i < g->w; i++) {
                int k = j * g->w + i, a = (k & 1) ? F->d[g->off + (k >> 1)] & 15 : F->d[g->off + (k >> 1)] >> 4, xx = gx + i; uint16_t q; int r, gg, b;
                if (!a || (unsigned)xx >= (unsigned)W) continue;
                if (a == 15) { fb[yy * W + xx] = full; continue; }
                q = fb[yy * W + xx]; r = q >> 11; gg = (q >> 5) & 63; b = q & 31;
                r += (cr - r) * a / 15; gg += (cg - gg) * a / 15; b += (cb - b) * a / 15;
                fb[yy * W + xx] = (uint16_t)(r << 11 | gg << 5 | b);
            }
        }
        pen += g->adv * 16 + F->track16;
    }
    return w;
}
static int ft_text(const char *t, int x, int y, int f, uint32_t rgb, int al) { return ft_text_to(FBP, 480, 320, t, x, y, f, rgb, al); }
static int txt(const char *t, int x, int y, int font, uint32_t rgb, int al)   /* the SDK's sizes, in the new faces */
{
    static const uint8_t MAP[5] = {FT_SMALL, FT_KEY, FT_MED, FT_BIG, FT_BIG};
    if ((font & ~0xFF) || (font & 0xFF) > VG_HUGE) return vg_text(t, x, y, font, rgb, al);
    return ft_text(t, x, y, MAP[font & 0xFF], rgb, al);
}
static float isn(float turns) { return vd_sin(turns); }
static float lg2(float x) { union { float f; int32_t i; } u; u.f = x; return (float)((u.i >> 23) - 127) + (float)(u.i & 0x7FFFFF) * (1.0f / 8388608.0f); }
static void tfmt(int which, int32_t v, char *t)          /* attack 1 ms - 2.9 s, decay 10 ms - 6.3 s */
{
    float ms = which ? 10.0f * vd_exp2((float)v * 0.093f) : vd_exp2((float)v * 0.115f);
    if (ms < 1000.0f) { vg_itoa((int)(ms + 0.5f), t); strcpy(t + strlen(t), " ms"); } else { vg_ftoa(ms * 0.001f, 1, t); strcpy(t + strlen(t), " s"); }
}
static void value_text(int k, knob_t kn, char *t)
{
    int32_t v = *kn.v;
    if (page == PG_FILTER && tab[2] == 0 && k == 2) { strcpy(t, v <= 8 ? "LP" : v >= 92 ? "HP" : (v >= 42 && v <= 58) ? (fpar[F_BP] ? "BP" : "NOTCH") : vg_itoa(v, t)); return; }
    if (page == PG_FILTER && tab[2] == 1 && k < 2) { tfmt(k, v, t); return; }
    if (page == PG_LOOP && k == L_SPEED) { strcpy(t, v < 50 ? "HALF" : "FULL"); return; }
    if (kn.bip) { int b = (v - 50) * 2; t[0] = b > 0 ? '+' : 0; vg_itoa(b, t + (b > 0)); return; }
    vg_itoa(v, t);
}
static uint32_t arc_trk = C_DM;
static void arc(int cx, int cy, int rr, float v, int bip, uint32_t c)   /* a dial: 270 degrees, from the middle if bipolar */
{
    int i;
    for (i = 0; i <= 54; i++) {
        float a = -0.375f + 0.75f * (float)i / 54.0f, x = isn(a), y = -isn(a + 0.25f); int on = bip ? ((v >= 0.5f && (float)i / 54.0f >= 0.5f && (float)i / 54.0f <= v) || (v < 0.5f && (float)i / 54.0f <= 0.5f && (float)i / 54.0f >= v)) : (float)i / 54.0f <= v;
        vg_circle((float)cx + x * rr, (float)cy + y * rr, on ? 2.4f : 1.2f, on ? c : arc_trk);
    }
}
static void values(void)                                  /* the four columns above F1-F6: x 10-470, 115 px each */
{
    int k, act = -1; char t[24]; uint64_t now = vibe_frames(), best = 0;
    uint32_t pc = PGC[page];
    for (k = 0; k < 4; k++) if (kt[k] && now - kt[k] < (uint64_t)(sr * T_HOT) && kt[k] > best) { best = kt[k]; act = k; }
    for (k = 0; k < 4; k++) {
        int x = 10 + 115 * k, hot = kt[k] && now - kt[k] < (uint64_t)(sr * T_HOT), dim = act >= 0 && !hot, warm = act < 0 && kt[k] && now - kt[k] < (uint64_t)(sr * T_WARM);
        uint32_t cl = hot ? 0xFFD27A : dim ? 0x9A5A1E : warm ? 0xFFA040 : C_AM;          /* label */
        uint32_t ca = hot ? 0xFFD27A : dim ? 0xB04A00 : pc;                              /* dial */
        uint32_t cv = hot ? 0xFFFFFF : dim ? 0xA88A62 : warm ? 0xFFF0D2 : C_CR;          /* value */
        arc_trk = hot ? 0x8A4010 : dim ? 0x3A1804 : C_DM;
        vg_round(x + 2, 206, 111, 72, 6, klim[k] && now - klim[k] < (uint64_t)(sr * 0.15f) ? 0x4A2206 : 0x120700);
        if (page == PG_SEQ) {
            static const char *const N1[4] = {"NOTE", "VEL", "TYPE", "MORPH"}, *const N2[4] = {"BPM", "SWING", "GATE", "CHANCE"};
            static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, *const HOW[3] = {"NOTE", "TIE", "SLIDE"};
            const pat_t *p = &SB.p[SB.pat]; const step_t *q = &p->s[s_cur]; float f = 0.0f;
            t[0] = 0;
            if (tab[PG_SEQ] == 0) {
                if (k == 0) { if (q->vel) { strcpy(t, NN[q->note % 12]); vg_itoa(q->note / 12 - 1, t + strlen(t)); } else strcpy(t, "REST"); f = (float)q->note / 127.0f; }
                if (k == 1) { vg_itoa(q->vel, t); f = (float)q->vel / 127.0f; }
                if (k == 2) { strcpy(t, HOW[q->how & 3]); f = (float)(q->how & 3) / 2.0f; }
                if (k == 3) { if (q->morph) vg_itoa(q->morph - 1, t); else strcpy(t, "KNOB"); f = q->morph ? (float)(q->morph - 1) / 100.0f : 0.0f; }
            } else {
                if (k == 0) { if (follow_on) strcpy(t, "HOST"); else vg_itoa(p->bpm, t); f = (float)(p->bpm - 20) / 230.0f; }
                if (k == 1) { vg_itoa(p->swing, t); f = (float)p->swing / 60.0f; }
                if (k == 2) { vg_itoa(p->gate, t); f = (float)p->gate / 100.0f; }
                if (k == 3) { static const char *const CHS[4] = {"100%", "75%", "50%", "25%"}; strcpy(t, CHS[(q->how >> 2) & 3]); f = 1.0f - (float)((q->how >> 2) & 3) / 3.0f; }
            }
            ft_text((tab[PG_SEQ] ? N2 : N1)[k], x + 12, 211, FT_LABEL, cl, VG_LEFT);
            arc(x + 34, 252, 18, f, 0, ca); ft_text(t, x + 60, 237, (int)strlen(t) > 4 ? FT_MED : FT_BIG, cv, VG_LEFT);
            vibe_led_ring(VE_1 + k, f, 0);
            continue;
        }
        {   knob_t kn = knob(k);
            if (!kn.v) continue;
            value_text(k, kn, t);
            ft_text(kn.name, x + 12, 211, FT_LABEL, cl, VG_LEFT);
            if (hot && kv0[k] > -9999 && *kn.v != kv0[k]) {   /* how far this turn has moved it */
                char d[12]; int32_t dv = (*kn.v - kv0[k]) * (kn.bip ? 2 : 1); d[0] = dv > 0 ? '+' : 0; vg_itoa(dv, d + (dv > 0));
                ft_text(d, x + 106, 211, FT_SMALL, 0xFFB020, VG_RIGHT); }
            arc(x + 34, 252, 18, (float)*kn.v / 100.0f, kn.bip, ca);
            ft_text(t, x + 60, 237, (int)strlen(t) > 4 ? FT_MED : FT_BIG, cv, VG_LEFT);
            vibe_led_ring(VE_1 + k, (float)*kn.v / 100.0f, kn.bip); }
    }
    arc_trk = C_DM;
}
static void softkeys(void)
{
    int f;
    for (f = 0; f < 6; f++) {
        int x = f * 80, on = fon(f); const char *c = fcap(f);
        vg_round(x + 3, 285, 74, 32, 5, on ? PGC[page] : 0x1A0C02);
        ft_text(c, x + 40, 293, FT_KEY, on ? 0x000000 : C_CR, VG_CENTER);
        vibe_label(VB_F1 + f, c);
    }
}
static void header(void)
{
    char t[48], c[8]; int x; uint64_t now = vibe_frames();
    int right;
    vg_round(8, 6, 74, 28, 5, PGC[page]); ft_text(PGN[page], 46, 10, FT_TAB, 0x000000, VG_CENTER);
    x = 470;                                              /* status, from the right */
    {   int cells = loadp > 60.0f ? 3 : loadp > 30.0f ? 2 : 1, i;
        for (i = 2; i >= 0; i--) { if (i < cells) vg_rect(x - 8, 10, 7, 20, i == 2 ? C_CR : C_OR); else vg_frame(x - 8, 10, 7, 20, 1, C_DM); x -= 10; } }
    x -= 6;
    if (LP.state != LS_EMPTY) { static const char *const S[7] = {"", "LOOP RDY", "LOOP REC", "LOOP", "LOOP DUB", "LOOP STP", "LOOP REC"}; x -= txt(S[LP.state > 6 ? 0 : LP.state], x, 13, VG_SMALL, LP.state == LS_REC || LP.state == LS_DUB ? C_OR : C_AM, VG_RIGHT) + 10; }
    if (sq_on || page == PG_SEQ) { strcpy(t, sq_on ? (follow_on ? "HOST P" : ext_clk ? "CLK P" : "SEQ P") : "P"); vg_itoa(SB.pat + 1, t + strlen(t)); if (sq_rec) strcpy(t + strlen(t), " REC");
        x -= txt(t, x, 13, VG_SMALL, sq_rec ? C_OR : C_AM, VG_RIGHT) + 10; }
    if (hold) { x -= txt("HOLD", x, 13, VG_SMALL, C_CR, VG_RIGHT) + 10; }
    if (voices > 1) { strcpy(t, "POLY "); vg_itoa(voices, t + 5); x -= txt(t, x, 13, VG_SMALL, C_AM, VG_RIGHT) + 10; }
    right = x - 6;                                        /* the name fits between the page and the status */
    if (msg_until > now) { ft_text(msg, 94, 4, ft_width(msg, FT_NAME) > right - 94 ? FT_NAMES : FT_NAME, C_CR, VG_LEFT); }
    else {
        int f2;
        pcode(pidx, c); pname(pidx, t); if (preset(pidx)->used && edited()) strcpy(t + strlen(t), " *");
        f2 = ft_width(c, FT_NAME) + 12 + ft_width(t, FT_NAME) > right - 94 ? FT_NAMES : FT_NAME;
        if (ft_width(c, f2) + 12 + ft_width(t, f2) > right - 94) {   /* still too long beside the status: shorten it */
            char full[48]; int n; strcpy(full, t);
            for (n = (int)strlen(full) - 1; n > 2; n--) {
                int m = n; while (m > 1 && (full[m - 1] == ' ' || full[m - 1] == ',')) m--;
                memcpy(t, full, (size_t)m); t[m] = '.'; t[m + 1] = 0;
                if (ft_width(c, f2) + 12 + ft_width(t, f2) <= right - 94) break;
            } }
        x = 94 + ft_text(c, 94, f2 == FT_NAME ? 4 : 7, f2, C_OR, VG_LEFT) + 12;
        ft_text(t, x, f2 == FT_NAME ? 4 : 7, f2, C_CR, VG_LEFT);
    }
    vg_rect(8, 38, 464, 2, C_OR);
}
static void tabs(void)
{
    int n = ntabs(page), i, w;
    if (n < 2) { ft_text(TABS[page][0], 14, 44, FT_TAB, C_AM, VG_LEFT); return; }
    w = 460 / n;
    for (i = 0; i < n; i++) {
        int on = tab[page] == i; const char *lab = TABS[page][i]; char pl[28];
        if (page == PG_SEQ && i == 1) {                   /* the pattern tab carries the pattern's name */
            pl[0] = 'P'; vg_itoa(SB.pat + 1, pl + 1); strcpy(pl + strlen(pl), " \xC2\xB7 "); strcpy(pl + strlen(pl), QNAME[SB.pat]);
            lab = ft_width(pl, FT_TAB) <= w - 12 ? pl : QNAME[SB.pat];
        }
        vg_round(10 + i * w + 2, 42, w - 4, 24, 5, on ? PGC[page] : 0x1A0C02);
        ft_text(lab, 10 + i * w + w / 2, 44, FT_TAB, on ? 0x000000 : C_AM, VG_CENTER);
    }
}
/* views: x 10-470, y 72-200 */
#define VY 72
#define VH 128
#define WH 16
#define WP 116
static void ghost_pass(void);
static int scene_hot;                                     /* a value is turning: the picture brightens */
static int8_t hist[WH][WP]; static int hist_i; static int32_t agc = 2000; static int16_t ridge[WP];
static void view_play(void)                               /* the sound: each line a moment, the newest brightest */
{
    int32_t i, j, pk = 0, v[WP]; uint32_t w = scope_w, at = w - 2000u, k;
    for (k = 0; k < 600u; k++) if (scope[(at + k) & 2047u] < 0 && scope[(at + k + 1u) & 2047u] >= 0) { at += k; break; }
    for (i = 0; i < WP; i++) { int32_t a = 0; for (j = 0; j < 8; j++) a += scope[(at + (uint32_t)(i * 8 + j)) & 2047u]; v[i] = a / 8; a = v[i] < 0 ? -v[i] : v[i]; if (a > pk) pk = a; }
    agc += pk > agc ? (pk - agc) / 2 : (pk - agc) / 24; if (agc < 150) agc = 150;
    for (j = 0; j < 2; j++) { int32_t a = v[0]; for (i = 1; i + 1 < WP; i++) { int32_t b = v[i]; v[i] = (a + 2 * b + v[i + 1]) / 4; a = b; } }
    for (i = 0; i < WP; i++) { ridge[i] += (int16_t)((v[i] - ridge[i]) * 2 / 5); v[i] = ridge[i] * 3 / 2; }
    hist_i = (hist_i + 1) % WH;
    for (i = 0; i < WP; i++) { int32_t e = i < 12 ? i : WP - 1 - i < 12 ? WP - 1 - i : 12; int32_t q = v[i] * 60 / agc * e / 12; hist[hist_i][i] = (int8_t)(q < -64 ? -64 : q > 64 ? 64 : q); }
    for (j = 0; j < WH; j++) {
        const int8_t *h = hist[(hist_i + 1 + j) % WH]; int32_t off = (j - WH / 2) * 3, sc = 40 + j * 5; uint32_t c = j == WH - 1 ? C_CR : j > 10 ? C_AM : j > 5 ? C_OR : C_DM;
        if (scene_hot && j > 3) c = (j % 3 != 1) ? 0xFFE6BE : 0x7A3300;
        for (i = 0; i + 1 < WP; i++) line1(12 + i * 4, VY + 66 - h[i] * sc / 100 + off, 16 + i * 4, VY + 66 - h[i + 1] * sc / 100 + off, c);
    }
}
static void box(int x, int y, int w, int h, const char *s, int on)
{
    if (on) vg_round(x, y, w, h, 4, C_OR); else vg_frame(x, y, w, h, 2, C_CR);
    txt(s, x + w / 2, y + h / 2 - 8, VG_MED, on ? 0x000000 : C_CR, VG_CENTER);
}
static void view_engine(void)                             /* the signal path as it is wired now */
{
    int b = tab[PG_SOUND] & 1; char t[48]; int m = (int)(M.m * 100.0f + 0.5f), e = want[b];
    box(10, VY + 4, 120, 30, ENAME[want[0]], !b); box(10, VY + 50, 120, 30, ENAME[want[1]], b); box(10, VY + 94, 120, 30, "SUB", 0);
    vg_line(130, VY + 19, 160, VY + 19, 2, m < 100 ? C_CR : C_DM); vg_line(160, VY + 19, 160, VY + 33, 2, m < 100 ? C_CR : C_DM);
    vg_line(130, VY + 65, 160, VY + 65, 2, m > 0 ? C_CR : C_DM); vg_line(160, VY + 65, 160, VY + 51, 2, m > 0 ? C_CR : C_DM);
    vg_circle(160, VY + 42, 9, C_CR); vg_circle(160, VY + 42, 7, 0); vg_rect(155, VY + 41, 11, 2, C_OR); vg_rect(159, VY + 37, 2, 11, C_OR);
    vg_line(170, VY + 42, 196, VY + 42, 2, C_CR); box(198, VY + 27, 76, 30, "FILTER", 0);
    vg_line(274, VY + 42, 296, VY + 42, 2, C_CR); box(298, VY + 27, 70, 30, "LOOP", LP.state == LS_PLAY || LP.state == LS_DUB);
    vg_line(368, VY + 42, 386, VY + 42, 2, C_CR); box(388, VY + 27, 76, 30, "VAULT", 0);
    vg_line(426, VY + 57, 426, VY + 92, 2, C_CR); box(388, VY + 94, 76, 30, "OUT", 0); vg_line(130, VY + 109, 386, VY + 109, 2, C_CR);
    if (io[IO_IN] > 0) { txt("IN", 236, VY + 2, VG_SMALL, C_AM, VG_CENTER); vg_line(236, VY + 16, 236, VY + 26, 2, C_AM); }
    vg_itoa(m, t); strcpy(t + strlen(t), "% B"); txt(t, 160, VY + 56, VG_SMALL, C_AM, VG_CENTER);
    strcpy(t, e == ENG_FOLD ? "RATIO " : e == ENG_CLUSTER ? "CHORD " : "TUNING ");
    strcpy(t + strlen(t), e == ENG_FOLD ? RNAME[ratio] : e == ENG_CLUSTER ? CNAME[chord] : SNAME[e - ENG_RING][rset[e - ENG_RING]]);
    if (e == ENG_CLUSTER) { strcpy(t + strlen(t), "   WAVES "); strcpy(t + strlen(t), WNAME[want_set]); }
    txt(t, 198, VY + 72, VG_SMALL, C_CR, VG_LEFT);
}
#define NB 56
static float fre[1024], fim[1024]; static uint8_t bar[NB], top_[NB];
static void view_spectrum(void)                           /* 27 Hz to 11 kHz, a sixth of an octave a bar */
{
    uint32_t i, j, k, n, w = scope_w; int b, y;
    for (i = 0; i < 1024u; i++) { j = 0; for (k = 0; k < 10u; k++) j |= (i >> k & 1u) << (9u - k); fre[j] = (float)scope[(w - 1024u + i) & 2047u] * (0.5f - 0.5f * isn((float)i / 1024.0f + 0.25f)); fim[i] = 0.0f; }
    for (n = 2; n <= 1024u; n <<= 1) for (i = 0; i < n / 2u; i++) {
        float a = (float)i / (float)n, c = isn(a + 0.25f), s = -isn(a);
        for (j = i; j < 1024u; j += n) { uint32_t q = j + n / 2u; float x = fre[q] * c - fim[q] * s, yy = fre[q] * s + fim[q] * c; fre[q] = fre[j] - x; fim[q] = fim[j] - yy; fre[j] += x; fim[j] += yy; }
    }
    for (b = 0; b < NB; b++) {
        uint32_t lo = (uint32_t)(0.64f * vd_exp2((float)b * 0.1667f)), hi = (uint32_t)(0.64f * vd_exp2((float)(b + 1) * 0.1667f)); float e = 0.0f; int h;
        if (hi <= lo) hi = lo + 1u;
        for (k = lo; k < hi && k < 512u; k++) { float p = fre[k] * fre[k] + fim[k] * fim[k]; if (p > e) e = p; }
        h = (int)((lg2(e + 1.0f) - 22.0f) * 4.2f); h = h < 0 ? 0 : h > 118 ? 118 : h;
        bar[b] = (uint8_t)(h > bar[b] ? h : bar[b] - (bar[b] - h + 2) / 3); if (bar[b] >= top_[b]) top_[b] = bar[b]; else if (top_[b]) top_[b]--;
    }
    for (b = 0; b < NB; b++) { int x = 12 + b * 8, h = bar[b]; for (y = 0; y < h; y += 3) vg_rect(x, VY + 122 - y, 6, 2, y > h - 6 ? C_AM : C_OR); if (top_[b] > h + 2) vg_rect(x, VY + 122 - top_[b], 6, 2, C_CR); }
    txt("SPECTRUM OF THE OUTPUT", 470, VY, VG_SMALL, C_DM, VG_RIGHT);
}
static void view_filter(void)                             /* the response now: the envelope moves it */
{
    float fc = M.fcut, k = M.fk, mm = (float)fpar[F_MODE] * 0.01f, cl, cb, ch, n0; int x, py = 0, y; char t[16];
    static const int G[3] = {100, 1000, 10000}; static const char *const GL[3] = {"100", "1K", "10K"};
    if (!fpar[F_BP]) { cl = 1.0f - mm; cb = 0.0f; ch = mm; } else if (mm < 0.5f) { cl = 1.0f - 2.0f * mm; cb = 2.0f * mm; ch = 0.0f; } else { cl = 0.0f; cb = 2.0f - 2.0f * mm; ch = 2.0f * mm - 1.0f; }
    n0 = 1.0f / vd_sqrt(cl * cl + cb * cb + ch * ch + 1e-9f); cl *= n0; cb *= n0 * 0.9f; ch *= n0;
    if (k < 0.01f) k = 0.9f;
    if (fc < 1.0f) fc = 1000.0f;                          /* not yet run: a middle; a closed filter shows 20 Hz */
    for (x = 0; x < 3; x++) { int gx = 10 + (int)(lg2((float)G[x] / 20.0f) * 460.0f / 9.644f); vg_rect(gx, VY + 2, 1, 112, C_DK); txt(GL[x], gx, VY + 114, VG_SMALL, C_DM, VG_CENTER); }
    vg_rect(10, VY + 40, 460, 1, C_DK);
    for (x = 0; x < 460; x++) {
        float f = 20.0f * vd_exp2((float)x * (9.644f / 460.0f)), w = f / fc, w2 = w * w, re = 1.0f - w2, im = k * w, den = re * re + im * im;
        float nr = cl - ch * w2, ni = cb * w, m2 = (nr * nr + ni * ni) / den, db = 3.0103f * lg2(m2 + 1e-9f);
        y = VY + 40 - (int)(db * 1.7f); if (y < VY + 2) y = VY + 2; if (y > VY + 112) y = VY + 112;
        vg_rect(10 + x, y, 1, VY + 112 - y, (x & 1) ? C_DK : 0x1E0C00);
        if (x) vg_line((float)(9 + x), (float)py, (float)(10 + x), (float)y, scene_hot ? 2.6f : 2.0f, scene_hot ? 0xFFD27A : C_OR);
        py = y;
    }
    x = 10 + (int)(lg2(fc / 20.0f) * 460.0f / 9.644f); if (x > 469) x = 469; if (x < 10) x = 10;
    for (y = VY + 2; y < VY + 112; y += 6) vg_rect(x, y, 1, 3, C_CR);
    ghost_pass();                                         /* the trace goes under the moving label */
    if (fc < 1000.0f) { vg_itoa((int)fc, t); strcpy(t + strlen(t), " Hz"); } else { vg_ftoa(fc * 0.001f, 1, t); strcpy(t + strlen(t), " kHz"); }
    txt(t, x + (x > 380 ? -6 : 6), VY + 4, VG_MED, C_CR, x > 380 ? VG_RIGHT : VG_LEFT);
    txt(fpar[F_BP] ? "LP · BP · HP" : "LP · NOTCH · HP", 470, VY + 92, VG_SMALL, C_AM, VG_RIGHT);
}
static void view_contour(void)
{
    float ta = vd_exp2((float)fpar[F_ATT] * 0.115f), td = 10.0f * vd_exp2((float)fpar[F_DEC] * 0.093f), su = (float)fpar[F_SUS] * 0.01f, e = M.fe;
    int wa = 8 + (int)(lg2(ta) * 9.0f), wd = 16 + (int)(lg2(td / 10.0f) * 14.0f), x0 = 14, i, py = VY + 112, y, hold_w = 70; char t[24];
    if (e > 1.0f) e = 1.0f;
    for (i = 0; i <= wa; i++) { y = VY + 112 - (int)(100.0f * (1.0f - vd_exp2(-2.3f * (float)i / (float)wa)) / 0.797f); if (y < VY + 12) y = VY + 12; if (i) vg_line((float)(x0 + i - 1), (float)py, (float)(x0 + i), (float)y, 2, C_OR); py = y; }
    x0 += wa;
    for (i = 1; i <= wd; i++) { y = VY + 112 - (int)(100.0f * (su + (1.0f - su) * vd_exp2(-4.3f * (float)i / (float)wd))); vg_line((float)(x0 + i - 1), (float)py, (float)(x0 + i), (float)y, 2, C_OR); py = y; }
    x0 += wd; vg_line((float)x0, (float)py, (float)(x0 + hold_w), (float)py, 2, C_OR); x0 += hold_w;
    for (i = 1; i <= wd; i++) { y = VY + 112 - (int)(100.0f * su * vd_exp2(-4.3f * (float)i / (float)wd)); vg_line((float)(x0 + i - 1), (float)py, (float)(x0 + i), (float)y, 2, C_OR); py = y; }
    vg_rect(14, VY + 113, 390, 1, C_DM);
    vg_frame(430, VY + 6, 30, 108, 2, C_DM); y = (int)(e * 102.0f); if (y > 0) vg_rect(434, VY + 112 - y, 22, y, C_CR);
    strcpy(t, "ENV "); if (fpar[F_ENV] == 50) strcpy(t + 4, "OFF"); else { int a = (fpar[F_ENV] - 50) * 2; t[4] = a > 0 ? '+' : 0; vg_itoa(a, t + 4 + (a > 0)); }
    txt(t, 420, VY + 4, VG_MED, C_AM, VG_RIGHT); txt("RELEASE = DECAY", 420, VY + 96, VG_SMALL, C_DM, VG_RIGHT);
}
static uint8_t mtr[128]; static int mtr_i;
static void view_move(void)
{
    int i, py = 0, y; float ph = (float)M.lfo * (3.0f / 4294967296.0f) + 0.3125f; int dr = gpar[G_DRIFT] * 16 / 100 + 1, sw = gpar[G_SWELL] * 34 / 100;
    txt("DRIFT", 12, VY + 8, VG_BOLD, want_x >= 0 ? C_AM : C_AM, VG_LEFT); txt("SWELL", 12, VY + 50, VG_BOLD, C_AM, VG_LEFT); txt("MORPH", 12, VY + 92, VG_BOLD, C_AM, VG_LEFT);
    for (i = 0; i < 380; i++) { y = VY + 20 - (int)(isn(ph + (float)(i - 190) * 0.0018f) * dr); if (i) line1(89 + i, py, 90 + i, y, gpar[G_DRIFT] ? C_OR : C_DM); py = y; }
    vg_circle(280, VY + 20 - isn(ph) * dr, 4, C_CR);
    for (i = 0; i < 380; i++) { y = VY + 80 - (int)((1.0f - vd_exp2(-(float)i * 0.018f)) * (float)sw); if (i) line1(89 + i, py, 90 + i, y, sw ? C_OR : C_DM); py = y; }
    mtr[mtr_i] = (uint8_t)(M.m * 36.0f); mtr_i = (mtr_i + 1) % 128;
    vg_rect(90, VY + 88, 380, 1, C_DK); vg_rect(90, VY + 126, 380, 1, C_DK); txt("B", 80, VY + 84, VG_SMALL, C_DM, VG_RIGHT); txt("A", 80, VY + 114, VG_SMALL, C_DM, VG_RIGHT);
    for (i = 0; i < 127; i++) { int a = mtr[(mtr_i + i) % 128], b = mtr[(mtr_i + i + 1) % 128]; vg_line((float)(90 + i * 3), (float)(VY + 125 - a), (float)(93 + i * 3), (float)(VY + 125 - b), 2, i > 100 ? C_CR : C_OR); }
}
static void view_vault(void)                              /* size from TIME, weave from FEED, opening from FORM, spin from SHIFT */
{
    static float spin; int n = 10 + vpar[V_FEED] * 20 / 100, j, i, s = vpar[V_SHIFT] - 50; float rx = 90.0f + vpar[V_TIME] * 1.2f, ry = 22.0f + vpar[V_FORM] * 0.3f;
    spin += (float)s * 0.0004f + (s >= 0 ? 0.0008f : -0.0008f);
    for (j = 0; j < n; j++) {
        float a = (float)j / (float)(2 * n) + spin, ca = isn(a + 0.25f), sa = isn(a); int px0 = 0, py0 = 0; uint32_t c = vpar[V_MIX] < 2 ? C_DK : j % 4 == 0 ? C_AM : (j % 4 == 2 && vpar[V_DAMP] > 50) ? C_DM : C_OR;
        for (i = 0; i <= 30; i++) {
            float p = (float)i / 30.0f, u = isn(p + 0.25f) * 0.62f + 0.30f, v = isn(p) * 0.62f; int x = 240 + (int)((u * ca - v * sa) * rx), y = VY + 62 + (int)((u * sa + v * ca) * ry * 1.6f);
            if (i) line1(px0, py0, x, y, c);
            px0 = x; py0 = y;
        }
    }
    vg_rect(236, VY + 62, 9, 1, C_CR); vg_rect(240, VY + 58, 1, 9, C_CR);
}
static void view_loop(void)
{
    static const char *const ST[7] = {"EMPTY", "READY", "RECORDING", "PLAYING", "LAYERING", "STOPPED", "CLOSING"};
    static const char *const NX[7] = {"F1 · ARM, THEN PLAY", "PLAY A NOTE OR FEED THE INPUT", "F1 · CLOSE THE LOOP", "F1 · ADD A LAYER", "F1 · KEEP THE LAYER", "F2 · PLAY AGAIN", "CLOSING ON THE NEXT STEP"};
    uint32_t st = LP.state > 6u ? 0u : LP.state, len = LP.len, pos = LP.pos, rate = LP.half ? 22050u : 44100u, i; char t[32], b[16]; int rec = st == LS_REC || st == LS_ENDING;
    txt(ST[st], 12, VY, VG_BIG, rec || st == LS_DUB ? C_OR : C_CR, VG_LEFT);
    if (st == LS_EMPTY || st == LS_ARMED) rate = lpar[L_SPEED] < 50 ? 22050u : 44100u;
    t[0] = 0; if (st != LS_EMPTY && st != LS_ARMED) { vg_ftoa((float)pos / (float)rate, 1, t); strcpy(t + strlen(t), " / "); }
    vg_ftoa((float)(rec || !len ? LOOP_MAX : len) / (float)rate, 1, b); strcpy(t + strlen(t), b); strcpy(t + strlen(t), " s");
    txt(t, 470, VY + 4, VG_MED, C_AM, VG_RIGHT);
    if (rec || !len) len = LOOP_MAX;
    vg_frame(10, VY + 30, 460, 76, 1, C_DM);
    if (st != LS_EMPTY && st != LS_ARMED) {
        for (i = 0; i < 228u; i++) { uint32_t p = i * len / 228u, s = p / (LOOP_MAX / LP_SEG); int h; if (s >= LP_SEG) s = LP_SEG - 1u; if (rec && p > pos) break; h = 1 + lp_pk[s] * 35 / 255; vg_rect(12 + (int)i * 2, VY + 68 - h, 1, 2 * h, p < pos ? (st == LS_PLAY ? C_AM : C_OR) : C_DM); }
        i = 12u + pos * 456u / (len ? len : 1u); vg_rect((int)(i > 467u ? 467u : i), VY + 31, 2, 74, C_CR);
    }
    txt(st == LS_ARMED && sq_on ? "STARTS ON THE NEXT STEP" : NX[st], 12, VY + 110, VG_SMALL, C_AM, VG_LEFT);
    if (io[IO_IN] > 0) txt("INPUT IS IN THE LOOP", 470, VY + 110, VG_SMALL, C_DM, VG_RIGHT);
}
static void view_seq(void)
{
    const pat_t *p = &SB.p[SB.pat]; int i, lo = 127, hi = 0, on = sq_on ? sq_pos : -1;
    for (i = 0; i < p->len; i++) if (p->s[i].vel) { if (p->s[i].note < lo) lo = p->s[i].note; if (p->s[i].note > hi) hi = p->s[i].note; }
    for (i = 0; i < NSTEP; i++) {
        const step_t *q = &p->s[i]; int x = 12 + (i & 15) * 29, y = VY + 2 + (i >> 4) * 62, H = 58, h = 14, how = q->how & 3; uint32_t c = i == on ? C_CR : q->vel < 60 ? C_DM : C_OR;
        if (i >= p->len) { vg_frame(x, y, 26, H, 1, 0x1A0C02); continue; }
        vg_frame(x, y, 26, H, i == s_cur ? 2 : 1, i == s_cur ? C_CR : (i & 3) ? C_DK : C_DM);
        if (q->vel) {
            if (hi > lo) h = 8 + (q->note - lo) * (H - 20) / (hi - lo);
            if (how == ST_TIE) vg_rect(x - 3, y + H / 2, 30, 4, c);
            else { vg_rect(x + 4, y + H - 4 - h, 18, h, c); if (how == ST_SLIDE) vg_rect(x - 3, y + H - 4 - h, 7, 4, c); }
            if (q->morph) vg_rect(x + 19, y + 4, 4, 4, C_CR);
            if (q->how >> 2 & 3) { vg_rect(x + 4, y + 4, 2, 2, C_CR); vg_rect(x + 8, y + 4, 2, 2, C_CR); }
        } else if (i == on) vg_rect(x + 10, y + H / 2 - 3, 6, 6, C_CR);
    }

}
static void view_perform(void)
{
    int k, x0, h;
    for (k = 0; k < 4; k++) {
        knob_t kn = knob(k); x0 = 22 + 115 * k;
        h = *kn.v * 118 / 100;
        vg_frame(x0, VY + 2, 70, 124, 2, C_CR); vg_rect(x0 + 3, VY + 123 - h, 64, h, kt[k] ? C_AM : C_OR);
        if (k == 0) { int y = VY + 123 - (int)(M.m * 118.0f); vg_rect(x0 - 8, y - 2, 86, 4, C_CR); }
    }
}
static void view_io(void)                                 /* what comes in and goes out, live */
{
    char t[40]; const vibe_transport_info *tp = vibe_transport(); static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    int a = (int)(in_peak[0] * 200.0f), b = (int)(in_peak[1] * 200.0f), y;
    txt("IN", 12, VY + 2, VG_BOLD, C_AM, VG_LEFT);
    vg_frame(40, VY + 4, 204, 12, 1, C_DM); vg_rect(42, VY + 6, a > 200 ? 200 : a, 8, a > 180 ? C_CR : C_OR);
    vg_frame(40, VY + 20, 204, 12, 1, C_DM); vg_rect(42, VY + 22, b > 200 ? 200 : b, 8, b > 180 ? C_CR : C_OR);
    txt("FOLLOW", 12, VY + 40, VG_BOLD, C_AM, VG_LEFT); vg_frame(76, VY + 42, 168, 12, 1, C_DM); y = (int)(in_env * 164.0f); vg_rect(78, VY + 44, y, 8, C_CR);
    txt("CV IN", 12, VY + 62, VG_BOLD, C_AM, VG_LEFT); vg_frame(76, VY + 64, 168, 12, 1, C_DM); vg_rect(159, VY + 62, 2, 16, C_DM);
    y = (int)(cv_now * 16.0f); if (y > 0) vg_rect(160, VY + 66, y > 82 ? 82 : y, 8, C_OR); else if (y < 0) vg_rect(160 + (y < -82 ? -82 : y), VY + 66, y < -82 ? 82 : -y, 8, C_OR);
    txt(io[IO_IN] ? "INPUT INTO THE FILTER, LOOPER AND VAULT" : "F6 SWITCHES THE INPUT ON", 12, VY + 86, VG_SMALL, C_DM, VG_LEFT);
    /* outs */
    txt("NOTE OUT", 270, VY + 2, VG_BOLD, C_AM, VG_LEFT);
    if (out_note >= 0) { strcpy(t, NN[out_note % 12]); vg_itoa(out_note / 12 - 1, t + strlen(t)); } else strcpy(t, "-");
    txt(t, 360, VY - 2, VG_BIG, C_CR, VG_LEFT);
    vg_circle(452, VY + 10, 8, out_note >= 0 ? C_OR : C_DK); txt("GATE", 440, VY + 20, VG_SMALL, C_DM, VG_CENTER);
    strcpy(t, midi_out ? "MIDI OUT · CH 1" : "MIDI OUT OFF"); txt(t, 270, VY + 36, VG_SMALL, midi_out ? C_CR : C_DM, VG_LEFT);
    strcpy(t, cv_out ? "CV 1 V/OCT · C2 = 0 V" : "CV OUT OFF"); txt(t, 270, VY + 54, VG_SMALL, cv_out ? C_CR : C_DM, VG_LEFT);
    strcpy(t, "CLOCK: ");
    strcpy(t + 7, tp->has && tp->playing ? "HOST " : ext_clk ? "CLK IN" : "OWN ");
    if (tp->has && tp->bpm > 0) { vg_itoa((int)(tp->bpm + 0.5f), t + strlen(t)); strcpy(t + strlen(t), " BPM"); }
    txt(t, 270, VY + 72, VG_SMALL, C_CR, VG_LEFT);
    txt(clock_out ? "CLOCK OUT ON" : "CLOCK OUT OFF", 270, VY + 90, VG_SMALL, clock_out ? C_CR : C_DM, VG_LEFT);
}

static int ghost_done;                                    /* a view laid its trace before its moving labels */
static uint16_t ghost[480 * (VH + 2)];                    /* the view as it was before the turn began */
static int graphic_view(void)
{
    return (page == PG_PLAY && tab[0] == 0) || (page == PG_FILTER && tab[2] == 0) || page == PG_MOVE;
}
static void ghost_pass(void)                              /* after the view: keep it while calm, lay the old one under the new while turning */
{
    uint64_t now = vibe_frames(), last = 0; int k, i; float since, a;
    ghost_done = 1;
    for (k = 0; k < 4; k++) if (kt[k] > last) last = kt[k];
    since = last ? (float)(now - last) / sr : 99.0f;
    if (!graphic_view()) { ghost_ok = 0; return; }
    if (since > 1.3f) { memcpy(ghost, FBP + VY * 480, sizeof ghost); ghost_ok = 1; return; }
    if (!ghost_ok || since > T_HOT + 0.15f) return;
    a = since < T_HOT ? 0.30f : 0.30f * (1.0f - (since - T_HOT) / 0.15f);
    {   int q = (int)(a * 256.0f); uint16_t *d = FBP + VY * 480;
        for (i = 0; i < 480 * (VH + 2); i++) {
            uint16_t g = ghost[i], c; int r, gg, b, r2, g2, b2;
            if (!g) continue;
            c = d[i]; r = ((g >> 11) * q) >> 8; gg = (((g >> 5) & 63) * q) >> 8; b = ((g & 31) * q) >> 8;
            r2 = c >> 11; g2 = (c >> 5) & 63; b2 = c & 31;
            d[i] = (uint16_t)((r > r2 ? r : r2) << 11 | (gg > g2 ? gg : g2) << 5 | (b > b2 ? b : b2));
        }
    }
}
static void view_list(void)
{
    int r, base = pidx - 2 < 0 ? 0 : pidx - 2; char t[40], c[8];
    if (base > NFAC + NUSER - 5) base = NFAC + NUSER - 5;
    for (r = 0; r < 5; r++) {
        int i = base + r, y = VY + 2 + r * 25, on = i == pidx, e = !preset(i)->used;
        if (on) vg_round(10, y, 446, 24, 4, C_OR);
        pcode(i, c); txt(c, 20, y + 1, VG_BIG, on ? 0x000000 : e ? C_DM : C_AM, VG_LEFT);
        pname(i, t); if (on && !e && edited()) strcpy(t + strlen(t), " *"); txt(t, 72, y + 1, VG_BIG, on ? 0x000000 : e ? C_DM : C_CR, VG_LEFT);
    }
    vg_frame(462, VY + 2, 8, 124, 1, C_DM); vg_rect(463, VY + 3 + base * 104 / (NFAC + NUSER - 5), 6, 20, C_CR);
}
static void draw_splash(float s)                          /* the woven orb turns while the instrument wakes */
{
    int k, i; float spin = s * 0.08f; uint32_t j;
    for (k = 0; k < 18; k++) {
        float a = (float)k * 0.618034f, b = (float)k * 0.381966f + spin, ca = isn(a + 0.25f), sa = isn(a), cb = isn(b + 0.25f), sb = isn(b); int px0 = 0, py0 = 0;
        uint32_t front = (k == 2 || k == 7 || k == 13) ? 0xFFB020 : C_OR;
        for (i = 0; i <= 48; i++) {
            float p = (float)i / 48.0f, u = isn(p + 0.25f), v = isn(p), w = 1.0f + 0.03f * isn(p * 5.0f + (float)k * 0.13f), y = v * ca * w, z = v * sa * w, x = (u * cb + z * sb) * w, d = z * cb - u * sb;
            int X = 240 + (int)(x * 90.0f), Y = 104 + (int)(y * 90.0f);
            if (i) line1(px0, py0, X, Y, d > 0.15f ? front : d > -0.5f ? 0x5A2400 : C_DK);
            px0 = X; py0 = Y;
        }
    }
    for (j = 0; j < (uint32_t)(WM_W * WM_H); j++) {      /* the wordmark: Jost, letter-spaced */
        uint32_t a = (j & 1u) ? WM_D[j >> 1] & 15u : WM_D[j >> 1] >> 4; int x = 240 - WM_W / 2 + (int)(j % WM_W), y = 212 + (int)(j / WM_W);
        if (a) px(x, y, (255u * a / 15u) << 16 | (222u * a / 15u) << 8 | (170u * a / 15u));
    }
    ft_text("MASSIVE DRONE SYNTHESIS", 242, 258, FT_SUB, 0xFF8C1A, VG_CENTER);
    ft_text("ODD ASSEMBLY", 12, 8, FT_SMALL, 0xB86A28, VG_LEFT);
    ft_text("1.0", 468, 8, FT_SMALL, 0xB86A28, VG_RIGHT);
    vg_frame(170, 286, 140, 6, 1, C_DM); vg_rect(171, 287, (int)(138.0f * (s > 1.0f ? 1.0f : s)), 4, C_OR);
}
static const char *const *help_rows(int *n)
{
    static const char *const R_PLAY[] = {"KEYS / MIDI", "play (mono)", "PADS", "notes in key", "ENC 1-4", "the 4 values", "A", "tab", "B", "sound (preset)",
        "DATA", "pattern", "DATA PUSH", "preset list", "F5", "1-4 voices", "F1-F6", "as labelled", "K1-K6", "the pages", "RETURN", "this page",
        "PLAY / STOP", "sequencer", "REC", "record steps", "- / +", "octave", "PEDAL", "hold / morph", "SHIFT+ENC", "fine steps"};
    static const char *const R_SOUND[] = {"ENC 1-4", "engine / tone", "A", "A, B, TONE A, B", "DATA", "this engine", "F1 / F2", "engine", "F3 / F4", "tuning",
        "F5", "wave set", "F6", "layer", "B", "sound (preset)", "RETURN", "play page"};
    static const char *const R_FILTER[] = {"ENC 1-4", "the 4 values", "A", "filter / contour", "F1", "band-pass", "F2 F3 F4", "LP notch HP",
        "F5", "envelope off", "F6", "open", "B", "sound (preset)"};
    static const char *const R_MOVE[] = {"ENC 1-4", "the 4 values", "F1 / F2", "blend type", "F3 / F4", "morph A / B", "F5", "no drift", "F6", "morph middle",
        "EXPR PEDAL", "morph", "FOLLOW", "input pushes it", "CV IN", "pushes it"};
    static const char *const R_LOOP[] = {"F1 / DATA", "rec close layer", "F2", "stop / play", "F3 TWICE", "clear", "F4", "full / half", "ENC 1-4", "the 4 values",
        "LONGEST", "60 s / 120 s", "INPUT", "is recorded", "SEQUENCER", "starts on step"};
    static const char *const R_VAULT[] = {"ENC 1-4", "the 4 values", "A", "the two tabs", "F1-F5", "voicings", "F6", "no shift"};
    static const char *const R_SEQ[] = {"A", "step", "B", "step's note", "DATA", "pattern", "DATA PUSH", "step on / off", "PADS", "steps", "TAP", "step on / off",
        "ENC 1-4", "the 4 values", "F1 / F2", "length", "F3", "step size", "F4", "keys mode", "F5 / REC", "record", "F6", "save patterns",
        "PLAY / STOP", "transport", "DAW / CLOCK", "followed", "CLK IN", "a step a pulse"};
    switch (page) {
    case PG_SOUND: *n = 9; return R_SOUND;
    case PG_FILTER: *n = 7; return R_FILTER;
    case PG_MOVE: *n = 8; return R_MOVE;
    case PG_LOOP: *n = 8; return R_LOOP;
    case PG_VAULT: *n = 4; return R_VAULT;
    case PG_SEQ: *n = 15; return R_SEQ;
    default: *n = 16; return R_PLAY;
    }
}
static int lab_page = -1;
void vibe_on_draw(uint16_t *fb)
{
    uint64_t now = vibe_frames(); float secs = (float)now / sr; int f;
    FBP = fb; vg_begin(fb); vg_clear(C_BG);
    if (splash && secs < 2.2f) { draw_splash(secs / 2.0f); return; }
    splash = 0;
    if (confirm && now > confirm_until) confirm = 0;
    if (ext_clk && now - clk_last > (uint64_t)(sr * 2.0f)) ext_clk = 0;
    if (dirty_state && now - dirty_at > (uint64_t)(sr * 3.0f)) state_save();
    if (help) { int n; const char *const *rows = help_rows(&n); char t[24]; strcpy(t, "ORBWEAVER · "); strcpy(t + 12, PGN[page]); vg_controls(t, rows, n); return; }
    header(); tabs();
    ghost_done = 0;
    {   int k; scene_hot = 0; for (k = 0; k < 4; k++) if (kt[k] && now - kt[k] < (uint64_t)(sr * T_HOT)) scene_hot = 1; }
    switch (page) {
    case PG_PLAY: if (tab[0] == 1) view_perform(); else if (tab[0] == 2) view_io(); else if (tab[0] == 3) view_list(); else view_play(); break;
    case PG_SOUND: if (tab[1] < 2) view_engine(); else view_spectrum(); break;
    case PG_FILTER: if (tab[2] == 0) view_filter(); else view_contour(); break;
    case PG_MOVE: view_move(); break;
    case PG_LOOP: view_loop(); break;
    case PG_VAULT: view_vault(); break;
    default: view_seq(); break;
    }
    if (!ghost_done) ghost_pass();
    values(); softkeys();
    vf_begin();
    for (f = 0; f < 4; f++) vf_encoder(VE_1 + f, 12 + 115 * f, 206, 111, 72);
    for (f = 0; f < 6; f++) vf_key(VB_F1 + f, f * 80 + 3, 285, 74, 32);
    vf_end(PGC[page]);
    if (lab_page != page) {                               /* the keys' captions and lights */
        static const char *const KL[6] = {"SOUND", "FILTER", "MOVE", "LOOP", "VAULT", "SEQ"};
        for (f = 0; f < 6; f++) { vibe_label(VB_K1 + f, KL[f]); vibe_led_button(VB_K1 + f, PGC[f + 1], page == f + 1 ? 1.0f : 0.25f); }
        lab_page = page;
    }
    vibe_led_button(VB_PLAY, 0xFF6A00, sq_on ? 1.0f : 0.0f); vibe_led_button(VB_REC, 0xFF2000, sq_rec ? 1.0f : 0.0f);
    {   const pat_t *p = &SB.p[SB.pat]; int b = (s_cur / 16) * 16;
        for (f = 0; f < 16; f++) {
            if (page == PG_SEQ) { int i = b + f; vibe_led_pad(f, i == sq_pos && sq_on ? 0xFFDEAA : 0xFF6A00, i >= p->len ? 0.0f : i == sq_pos && sq_on ? 1.0f : p->s[i].vel ? 0.6f : 0.08f); }
            else vibe_led_pad(f, f % 7 == 0 ? 0xFFDEAA : 0xFF6A00, held >= 0 && pad_note[f] ? 1.0f : 0.2f);
        } }
    vibe_link_page(PGN[page]);
}

/* ---------------------------------------------------------------- the stage (SDK 23): a second, bigger picture in the plugin and the
 * web player. Never the only way: everything on it is also on the display and the controls, and says which control it is. */
#define SW 800
#define SH 450
#define stext(t, x, y, f, c, al) ft_text_to(SFB, SW, SH, t, x, y, f, c, al)
static uint16_t stage_px[SW * SH];
static uint16_t *SFB;
static int sdrag = -1; static float sdrag_y;
static inline void spx(int x, int y, uint32_t c) { if ((unsigned)x < SW && (unsigned)y < SH) SFB[y * SW + x] = VIBE_HEX(c); }
static void sline(int x0, int y0, int x1, int y1, uint32_t c)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0, sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, er2 = dx + dy, e2; uint16_t v = VIBE_HEX(c);
    for (;;) {
        if ((unsigned)x0 < SW && (unsigned)y0 < SH) SFB[y0 * SW + x0] = v;
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * er2;
        if (e2 >= dy) { er2 += dy; x0 += sx; }
        if (e2 <= dx) { er2 += dx; y0 += sy; }
    }
}
static float st_spin, st_amp, wv[128];
void vibe_on_stage(uint16_t *fb, int w, int h)
{
    static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    float cx = 290.0f, cy = 222.0f, R = 165.0f, a, m = M.m; int k, i, v; char t[48], c[8]; uint32_t sw = scope_w; int32_t pk = 0;
    uint64_t now = vibe_frames(), best = 0; int act = -1;
    (void)w; (void)h; SFB = fb;
    for (k = 0; k < 4; k++) if (kt[k] && now - kt[k] < (uint64_t)(sr * T_HOT) && kt[k] > best) { best = kt[k]; act = k; }
    vg_clear(0x000000);
    for (i = 0; i < 512; i++) { int32_t q = scope[(sw - 512u + (uint32_t)i) & 2047u]; if (q < 0) q = -q; if (q > pk) pk = q; }
    a = (float)pk / 32000.0f; st_amp += (a - st_amp) * (a > st_amp ? 0.5f : 0.08f);
    {   static float wv0[128]; int j;                     /* the waveform, smoothed: it ripples the circles, never tears them */
        for (i = 0; i < 128; i++) { int32_t acc = 0; for (j = 0; j < 12; j++) acc += scope[(sw - 1600u + (uint32_t)(i * 12 + j)) & 2047u]; wv0[i] += ((float)acc / (12.0f * 32000.0f) - wv0[i]) * 0.35f; }
        for (i = 0; i < 128; i++) { float q = wv0[i] * 2.0f; wv[i] = q > 1.0f ? 1.0f : q < -1.0f ? -1.0f : q; } }
    st_spin += 0.002f + 0.012f * (float)gpar[G_DRIFT] * 0.01f + 0.004f * st_amp;
    /* the orb: great circles, tilted by the morph, breathing with the sound, each point pushed by the waveform */
    for (k = 0; k < 20; k++) {
        float ta = (float)k * 0.618034f + m * 0.25f, tb = (float)k * 0.381966f + st_spin, ca = isn(ta + 0.25f), sa = isn(ta), cb = isn(tb + 0.25f), sb = isn(tb); int px0 = 0, py0 = 0;
        for (i = 0; i <= 72; i++) {
            float p = (float)i / 72.0f, u = isn(p + 0.25f), vv = isn(p), y = vv * ca, z = vv * sa, x = u * cb + z * sb, d = z * cb - u * sb;
            float push = 1.0f + 0.05f * st_amp + wv[(k * 23 + i * 16 / 9) & 127] * 0.16f;
            int X = (int)(cx + x * R * push), Y = (int)(cy + y * R * push);
            if (i) { uint32_t col = d > 0.15f ? (act >= 0 && (k % 3) != 1 ? 0xFFD27A : 0xFF6A00) : d > -0.5f ? 0x702E00 : 0x2A1200; sline(px0, py0, X, Y, col); if (d > 0.4f) sline(px0 + 1, py0, X + 1, Y, col); }
            px0 = X; py0 = Y;
        }
    }
    /* the loop around it: its outline, and where it plays */
    if (LP.state != LS_EMPTY && LP.state != LS_ARMED) {
        uint32_t len = LP.state == LS_REC || LP.state == LS_ENDING || !LP.len ? LOOP_MAX : LP.len;
        for (i = 0; i < 180; i++) {
            uint32_t p = (uint32_t)i * len / 180u, sg = p / (LOOP_MAX / LP_SEG); float ang = (float)i / 180.0f, r0 = R + 28.0f, r1;
            if (sg >= LP_SEG) sg = LP_SEG - 1u;
            r1 = r0 + 4.0f + (float)lp_pk[sg] * 0.12f;
            sline((int)(cx + isn(ang) * r0), (int)(cy - isn(ang + 0.25f) * r0), (int)(cx + isn(ang) * r1), (int)(cy - isn(ang + 0.25f) * r1), p < LP.pos ? 0xFF9628 : 0x3A1800);
        }
        a = (float)LP.pos / (float)(len ? len : 1u); vg_circle(cx + isn(a) * (R + 28.0f), cy - isn(a + 0.25f) * (R + 28.0f), 6, 0xFFDEAA);
    }
    /* the voices: a moon for each note that sounds */
    for (v = 0; v < NVOICE; v++) if (MV[v].level > 0.01f) {
        float ang = (float)v / (float)NVOICE + st_spin * 0.3f, rr = R + 60.0f; int x = (int)(cx + isn(ang) * rr), y = (int)(cy - isn(ang + 0.25f) * rr * 0.55f);
        vg_circle((float)x, (float)y, 5.0f + 9.0f * MV[v].level, v == ui_voice ? 0xFFDEAA : 0xFF9628);
        if (ono[v] >= 0) { strcpy(t, NN[ono[v] % 12]); vg_itoa(ono[v] / 12 - 1, t + strlen(t)); stext(t, x, y + 14, FT_LABEL, 0xFFDEAA, VG_CENTER); }
    }
    /* the sequencer: its steps along the bottom (the same as the SEQ page) */
    {   const pat_t *p = &SB.p[SB.pat];
        for (i = 0; i < p->len && i < 32; i++) { int x = 40 + i * 15, on = sq_on && i == sq_pos; vg_rect(x, 428, 11, 14, on ? 0xFFDEAA : p->s[i].vel ? 0xFF6A00 : 0x2A1200); } }
    /* the right side: the sound, the page, the four values - each says which control it is */
    stext("ORBWEAVER", 24, 16, FT_TAB, 0xB86A28, VG_LEFT);
    pcode(pidx, c); stext("B \xC2\xB7 SOUND", 560, 18, FT_SMALL, 0xB86A28, VG_LEFT);
    stext(c, 558, 32, FT_SCODE, 0xFF6A00, VG_LEFT); pname(pidx, t);
    stext(t, 560, 84, ft_width(t, FT_SNAME) > 230 ? FT_NAME : FT_SNAME, 0xFFDEAA, VG_LEFT);
    vg_rect(560, 124, 220, 2, PGC[page]); stext(PGN[page], 560, 132, FT_SPAGE, PGC[page], VG_LEFT);
    if (voices > 1) { strcpy(t, "VOICES "); vg_itoa(voices, t + 7); stext(t, 780, 140, FT_LABEL, 0xFF9628, VG_RIGHT); }
    for (k = 0; k < 4; k++) {
        int y = 180 + k * 58, hot = kt[k] && now - kt[k] < (uint64_t)(sr * T_HOT), dim = act >= 0 && !hot, warm = act < 0 && kt[k] && now - kt[k] < (uint64_t)(sr * T_WARM);
        uint32_t cl = hot ? 0xFFD27A : dim ? 0x9A5A1E : warm ? 0xFFA040 : 0xFF9628, cv = hot ? 0xFFFFFF : dim ? 0xA88A62 : warm ? 0xFFF0D2 : 0xFFDEAA;
        uint32_t cb = hot ? 0xFFD27A : dim ? 0xB04A00 : PGC[page], ct = hot ? 0x4A2206 : dim ? 0x1A0A00 : 0x2A1200;
        float f = 0.0f; char val[24], lab[32]; knob_t kn = knob(k);
        strcpy(lab, "ENC "); vg_itoa(k + 1, lab + 4);
        if (page == PG_SEQ) { static const char *const N1[4] = {"NOTE", "VEL", "TYPE", "MORPH"}, *const N2[4] = {"BPM", "SWING", "GATE", "CHANCE"}; strcpy(lab + strlen(lab), "  "); strcpy(lab + strlen(lab), (tab[PG_SEQ] ? N2 : N1)[k]); val[0] = 0; }
        else if (kn.v) { strcpy(lab + strlen(lab), "  "); strcpy(lab + strlen(lab), kn.name); value_text(k, kn, val); f = (float)*kn.v / 100.0f; }
        else { val[0] = 0; }
        stext(lab, 560, y, FT_LABEL, sdrag == k ? 0xFFFFFF : cl, VG_LEFT);
        if (hot && kn.v && page != PG_SEQ && kv0[k] > -9999 && *kn.v != kv0[k]) {
            char d[12]; int32_t dv = (*kn.v - kv0[k]) * (kn.bip ? 2 : 1); d[0] = dv > 0 ? '+' : 0; vg_itoa(dv, d + (dv > 0));
            stext(d, 690, y + 2, FT_SMALL, 0xFFB020, VG_RIGHT); }
        stext(val, 780, y - 8, FT_SVAL, cv, VG_RIGHT);
        vg_rect(560, y + 26, 220, 6, ct); vg_rect(560, y + 26, (int)(220.0f * f), 6, cb);
    }
    stext("drag a value \xC2\xB7 click the sound: B", 780, 426, FT_SMALL, 0xB86A28, VG_RIGHT);
    stext("ODD ASSEMBLY", 24, 40, FT_SMALL, 0x8A4A18, VG_LEFT);
}
static void stage_event(const vibe_event *e)              /* clicks on the stage stand for encoders 1-4 and B */
{
    int x = VIBE_STAGE_X(e), y = VIBE_STAGE_Y(e);
    if (e->id == VIBE_STAGE_DOWN) {
        sdrag = -1; sdrag_y = (float)y;
        if (x >= 550 && y >= 170 && y < 170 + 4 * 58) sdrag = (y - 170) / 58;
        else if (x >= 550 && y >= 30 && y < 120) preset_step(x < 670 ? -1 : 1);
    } else if (e->id == VIBE_STAGE_MOVE && sdrag >= 0) {
        float d = (sdrag_y - (float)y) / 6.0f;
        if (d >= 1.0f || d <= -1.0f) { turn(sdrag, (float)(int)d); sdrag_y = (float)y; }
    } else if (e->id == VIBE_STAGE_UP) sdrag = -1;
    else if (e->id == VIBE_STAGE_WHEEL && x >= 550 && y >= 170 && y < 170 + 4 * 58) turn((y - 170) / 58, e->value);
}

/* ---------------------------------------------------------------- start */
void vibe_on_init(float sample_rate)
{
    int i;
    sr = sample_rate > 8000.0f ? sample_rate : 44100.0f;
    direct = sr > 44099.0f && sr < 44101.0f;
    kernel(ko, sr < ESR ? 0.94f * sr / ESR : 0.94f);       /* out: below the lower Nyquist */
    kernel(ki, sr > ESR ? 0.94f * ESR / sr : 0.94f);       /* in: the same, the other way */
    epos = -(double)(RT / 2 + 2); ipos = 0.0;
    for (i = 0; i < NVOICE; i++) mass_init(&MV[i]);
    mass_init(&MM);
    if (vibe_store_read("bank.bin", &bank, sizeof bank) != (int)sizeof bank || bank.magic != BANK_MAGIC) bank_clear();
    if (vibe_store_read("seq.bin", &SB, sizeof SB) != (int)sizeof SB || SB.magic != SEQ_MAGIC) seq_defaults();
    seq_check();
    state_load();
    if (bank.nfac != NFAC) { bank.nfac = NFAC; vibe_store_write("bank.bin", &bank, sizeof bank); state_save(); }
    eng[0] = want[0]; eng[1] = want[1]; xmode = want_x;
    if (want_set != have_set) { wave_set((uint32_t)want_set); have_set = want_set; }
    vibe_notes(VIBE_NOTES);
    vibe_extras_own(1);
    vibe_scale(&scl);
    vf_mode(VF_ON_HOLD);
    vibe_params(PLIST, NPARAM); vibe_param_groups(PGROUP); params_all();
    vibe_editor_accent(0xFF6A00);
    vibe_input_mode(0, in_mode); vibe_input_mode(1, in_mode); vibe_input_link(in_link);
    if (io[IO_IN] > 0) vibe_request(VIBE_REQ_AUDIO_INPUT);
    vibe_clock_out(clock_out); vibe_tempo_set((float)SB.p[SB.pat].bpm);
    for (i = 0; i < 4; i++) kt[i] = 0;
    vibe_stage(stage_px, SW, SH, 0x000000, 0);
    page = PG_PLAY;
}
