/* SPDX-License-Identifier: MPL-2.0. Renders Palmistry on a computer: raw s16 stereo 44.1 kHz to stdout.
 * render SECONDS A B morph drift swell blend xmode mix time feed form mode TUNEA TUNEB  parA(7) parB(7)  notes: t:midi:dur:vel ... */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <time.h>
#include "../palmistry/dsp.h"
static mass_t M; static ctl_t C;
int main(int n, char **v)
{
    int i = 1, j, nn; float secs = atof(v[i++]); long ch, N = (long)(secs * SR_HZ / CHUNK); int32_t ob[CHUNK * 2]; struct { float t, d, v; int m; } no[256]; double pk = 0; int on = -1; clock_t c0;
    mass_init(&M); C.a = atoi(v[i++]); C.b = atoi(v[i++]); for (j = 0; j < 4; j++) C.g[j] = atof(v[i++]) * .01f; C.xmode = atoi(v[i++]);
    for (j = 0; j < 4; j++) C.v[j] = atof(v[i++]) * .01f; C.v[V_SHIFT] = .5f; C.v[V_DAMP] = .5f; C.mode = atoi(v[i++]);
    C.chords[C.a] = atoi(v[i++]); j = atoi(v[i++]); if (C.b != C.a) C.chords[C.b] = j;
    for (j = 0; j < 7; j++) C.p[C.a][j] = atof(v[i++]) * .01f;
    for (j = 0; j < 7; j++) { float x = atof(v[i++]) * .01f; if (C.b != C.a) C.p[C.b][j] = x; }
    C.f[F_CUT] = .5f; C.f[F_ENV] = .5f; C.f[F_DEC] = .5f; C.f[F_SUS] = 1; C.f[F_BOOST] = 1; C.gain = 1.0f; C.gain = 7800000.0f; C.duck = 1; C.glide = .15f; C.hz = 110; C.k[L_LEVEL] = 0;
    for (nn = 0; i < n && nn < 256; i++, nn++) sscanf(v[i], "%f:%d:%f:%f", &no[nn].t, &no[nn].m, &no[nn].d, &no[nn].v);
    c0 = clock();
    for (ch = 0; ch < N; ch++) { float t = ch * (float)CHUNK / SR_HZ; int k = -1;
        for (j = 0; j < nn; j++) if (t >= no[j].t && t < no[j].t + no[j].d) k = j;
        if (k != on) { on = k; if (k >= 0) { C.hz = 440.0f * powf(2, (no[k].m - 69) / 12.0f); C.gate = no[k].v; C.trig++; } else C.gate = 0; }
        mass_chunk(&M, ob, &C);
        for (j = 0; j < (int)CHUNK * 2; j++) { double x = ob[j] / 8388608.0; int16_t q; if (x != x) { fprintf(stderr, "NaN at %f\n", t); return 2; } if (fabs(x) > pk) pk = fabs(x); q = (int16_t)(x > .999 ? 32735 : x < -.999 ? -32735 : x * 32767); fwrite(&q, 2, 1, stdout); } }
    fprintf(stderr, "peak %.3f cpu %.2f%%\n", pk, 100.0 * (clock() - c0) / CLOCKS_PER_SEC / secs); return 0;
}
