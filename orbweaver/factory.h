/* SPDX-License-Identifier: MPL-2.0 – ORBWEAVER */
/* Presets: one sound in 52 bytes, the same in the factory list (flash code) and the saved bank. */
#include <stdint.h>
typedef struct {
    uint8_t used, level;                  /* level: output, 100 = unity */
    uint8_t par[4][7];                    /* FOLD, CLUSTER, RING, COMBS: three own knobs, WEIGHT MOTION TONE DRIVE */
    uint8_t g[4], v[6];                   /* MORPH DRIFT SWELL BLEND; MIX TIME FEED FORM SHIFT DAMP */
    uint8_t a, b, xmode, chord, ratio, ring_t, comb_t, waves, mode, voice, spare[2];
} patch_t;
_Static_assert(sizeof(patch_t) == 52, "a saved sound's layout");
#define D_FOLD {45, 40, 0, 80, 60, 90, 30}
#define D_CLUS {40, 35, 40, 80, 50, 70, 30}
#define D_RING {55, 16, 40, 80, 60, 80, 45}
#define D_COMB {80, 35, 50, 80, 50, 85, 60}
#define V_ABYSS {64, 80, 92, 90, 44, 64}
#define NFAC 40
#define NOLD 16                           /* factory sounds before the melodic ones */
typedef struct { uint8_t cut, reso, mode, bp, env, att, dec, sus, track, boost, rsv[2]; } filt_t;   /* the filter: F_ order; boost: dB after it */
_Static_assert(sizeof(filt_t) == 12, "a saved filter's layout");
#define FILT0 {50, 0, 0, 0, 50, 0, 50, 100, 0, 0, {0, 0}}
enum { FO, CL_, RI, CO };                 /* engines */
/* Names by the Chairman. */
static const char *const FNAME[NFAC] = {
    "APPROVED, LOUDLY", "NOT PURSUED", "LARGE ITEM, LATE", "NO QUORUM", "ADJOURNED", "SALVAGE CLAIM", "SENT BACK TWICE", "OTHER BUSINESS",
    "ON ICE, PENDING", "NOT INSURED", "UNDER PROTEST", "THE BACK STAIRS", "NO REPLY", "STANDING ITEM", "ACQUIRED, LARGE", "FOR THE RECORD",
    "BRASS, ON LOAN", "HANDLE WITH CARE", "MINUTES READ", "APOLOGIES SENT", "BELOW STAIRS", "SECONDED", "NOTED, BRIEFLY", "WITH THANKS",
    "ACCOUNTED TWICE", "LOST PROPERTY", "THE CARTOGRAPHER", "INVOICE ENCLOSED", "THE SECOND RIDGE", "BORROWED, KEPT", "REGRETS ONLY", "NO PREJUDICE",
    "IN CAMERA", "THE LONG MEMO", "FILED UNDER M", "CASTING VOTE", "BY APPOINTMENT", "OVERDUE NOTICE", "RECEIVED, DAMP", "AS MINUTED"};
static const patch_t FACTORY[NFAC] = {
/*            fold                           cluster                        ring                           combs                     morph              vault                   a    b   x ch ra ri co wa mo vo */
{.used=1,.level=100,.par={D_FOLD, D_CLUS, D_RING, D_COMB}, .g={0,0,0,0}, .v=V_ABYSS, .a=CL_,.b=RI,.xmode=0,.chord=2,.ratio=2,.ring_t=0,.comb_t=1,.waves=0,.voice=4},
{.used=1,.level=76,.par={D_FOLD, {34,45,50,85,60,68,40}, {70,38,55,85,70,78,55}, D_COMB}, .g={0,0,90,45}, .v={62,76,90,88,40,58}, .a=CL_,.b=RI,.xmode=1,.chord=1,.ratio=2,.ring_t=0,.comb_t=1,.waves=0,.voice=4},
{.used=1,.level=73,.par={{52,48,20,95,70,66,45}, {28,60,55,95,60,64,45}, D_RING, D_COMB}, .g={38,30,0,55}, .v={56,70,88,86,46,60}, .a=FO,.b=CL_,.xmode=0,.chord=1,.ratio=0,.ring_t=0,.comb_t=1,.waves=2,.voice=4},
{.used=1,.level=71,.par={D_FOLD, {42,30,62,75,80,74,30}, D_RING, {88,50,62,75,60,76,50}}, .g={22,45,0,0}, .v={66,74,91,92,52,50}, .a=CL_,.b=CO,.xmode=0,.chord=3,.ratio=2,.ring_t=0,.comb_t=2,.waves=1,.voice=4},
{.used=1,.level=107,.par={D_FOLD, {45,18,45,85,100,48,20}, {35,6,50,85,100,52,25}, D_COMB}, .g={40,80,0,0}, .v={70,84,93,94,47,72}, .a=CL_,.b=RI,.xmode=0,.chord=2,.ratio=2,.ring_t=3,.comb_t=1,.waves=0,.voice=4},
{.used=1,.level=65,.par={D_FOLD, D_CLUS, {50,20,40,80,60,66,40}, {92,46,82,85,80,78,60}}, .g={18,30,0,30}, .v={60,78,91,90,45,60}, .a=CO,.b=RI,.xmode=0,.chord=2,.ratio=2,.ring_t=0,.comb_t=1,.waves=0,.voice=4},
{.used=1,.level=107,.par={D_FOLD, D_CLUS, {42,3,12,70,40,86,30}, {96,20,12,70,40,90,45}}, .g={48,0,0,50}, .v={68,82,93,88,50,42}, .a=RI,.b=CO,.xmode=0,.chord=2,.ratio=2,.ring_t=2,.comb_t=3,.waves=0,.voice=4},
{.used=1,.level=77,.par={D_FOLD, {86,82,78,78,95,92,60}, {88,70,80,78,95,90,60}, D_COMB}, .g={62,90,0,45}, .v={46,30,80,40,66,22}, .a=RI,.b=CL_,.xmode=0,.chord=5,.ratio=2,.ring_t=1,.comb_t=1,.waves=1,.voice=3},
{.used=1,.level=94,.par={D_FOLD, {46,32,58,68,70,62,40}, D_RING, {90,30,40,65,60,72,30}}, .g={25,50,0,0}, .v={80,90,95,96,56,58}, .a=CL_,.b=CO,.xmode=0,.chord=4,.ratio=2,.ring_t=0,.comb_t=2,.waves=2,.voice=4},
{.used=1,.level=70,.par={{78,70,35,88,80,84,85}, D_CLUS, {85,45,50,88,80,82,80}, D_COMB}, .g={45,35,0,95}, .v={42,50,74,82,52,46}, .a=FO,.b=RI,.xmode=1,.chord=2,.ratio=4,.ring_t=1,.comb_t=1,.waves=0,.voice=2},
{.used=1,.level=88,.par={{22,30,10,100,80,32,40}, {42,40,50,100,80,34,40}, D_RING, D_COMB}, .g={50,70,0,0}, .v={50,72,88,92,42,76}, .a=FO,.b=CL_,.xmode=0,.chord=1,.ratio=1,.ring_t=0,.comb_t=1,.waves=0,.voice=4},
{.used=1,.level=107,.par={D_FOLD, D_CLUS, {40,8,30,70,50,80,30}, {88,20,0,75,40,95,75}}, .g={0,0,55,0}, .v={62,48,86,18,70,24}, .a=CO,.b=RI,.xmode=0,.chord=2,.ratio=2,.ring_t=3,.comb_t=1,.waves=0,.voice=3},
{.used=1,.level=94,.par={{60,85,50,75,90,88,60}, {88,62,60,75,90,86,55}, D_RING, D_COMB}, .g={20,60,0,70}, .v={40,22,66,70,36,30}, .a=CL_,.b=FO,.xmode=0,.chord=0,.ratio=6,.ring_t=0,.comb_t=1,.waves=0,.voice=1},
{.used=1,.level=107,.par={D_FOLD, {36,62,30,85,30,72,25}, {22,0,22,85,30,76,25}, D_COMB}, .g={42,10,0,0}, .v={54,58,80,94,50,46}, .a=RI,.b=CL_,.xmode=0,.chord=1,.ratio=2,.ring_t=0,.comb_t=1,.waves=1,.voice=2},
{.used=1,.level=69,.par={{66,20,60,100,35,58,85}, {12,72,30,100,35,56,80}, D_RING, D_COMB}, .g={44,20,0,85}, .v={48,86,90,84,40,74}, .a=FO,.b=CL_,.xmode=1,.chord=1,.ratio=0,.ring_t=0,.comb_t=1,.waves=2,.voice=4},
{.used=1,.level=106,.par={D_FOLD, {44,18,60,68,70,64,35}, {34,0,62,68,70,66,40}, D_COMB}, .g={0,30,80,0}, .v={74,66,92,95,54,52}, .a=RI,.b=CL_,.xmode=0,.chord=3,.ratio=2,.ring_t=1,.comb_t=1,.waves=0,.voice=4},
/* melodic: the pitch stays clear (unison or octaves, harmonic tunings), less sub, a shorter vault; the filter plays */
{.used=1,.level=107,.par={{34,22,0,45,30,46,45}, D_CLUS, D_RING, D_COMB}, .g={0,8,0,0}, .v={24,12,45,70,50,34}, .a=FO,.b=CL_,.xmode=0,.chord=0,.ratio=1,.ring_t=0,.comb_t=0,.waves=0,.voice=1},
{.used=1,.level=100,.par={D_FOLD, {34,30,10,30,25,58,30}, D_RING, D_COMB}, .g={0,12,0,0}, .v={30,30,50,60,50,40}, .a=CL_,.b=RI,.xmode=0,.chord=0,.ratio=1,.ring_t=0,.comb_t=0,.waves=1,.mode=2,.voice=1},
{.used=1,.level=100,.par={D_FOLD, D_CLUS, D_RING, {70,55,0,35,10,60,40}}, .g={0,0,0,0}, .v={34,54,60,84,54,44}, .a=CO,.b=CL_,.xmode=0,.chord=0,.ratio=1,.ring_t=0,.comb_t=0,.waves=0,.voice=2},
{.used=1,.level=100,.par={D_FOLD, {46,10,8,20,30,40,50}, D_RING, D_COMB}, .g={0,15,0,0}, .v={28,30,50,60,50,40}, .a=CL_,.b=RI,.xmode=0,.chord=0,.ratio=1,.ring_t=0,.comb_t=0,.waves=0,.mode=2,.voice=1},
{.used=1,.level=80,.par={{40,30,0,95,20,40,60}, D_CLUS, D_RING, D_COMB}, .g={0,0,0,0}, .v={0,30,50,60,50,40}, .a=FO,.b=CL_,.xmode=0,.chord=0,.ratio=1,.ring_t=0,.comb_t=0,.waves=0,.voice=0},
{.used=1,.level=100,.par={D_FOLD, {40,40,30,40,50,60,25}, D_RING, D_COMB}, .g={0,20,0,0}, .v={44,54,72,84,54,44}, .a=CL_,.b=RI,.xmode=0,.chord=1,.ratio=1,.ring_t=0,.comb_t=0,.waves=1,.voice=2},
{.used=1,.level=100,.par={{18,40,0,30,20,70,40}, D_CLUS, D_RING, D_COMB}, .g={0,0,0,0}, .v={40,42,82,24,68,24}, .a=FO,.b=CL_,.xmode=0,.chord=0,.ratio=5,.ring_t=0,.comb_t=0,.waves=0,.mode=2,.voice=3},
{.used=1,.level=100,.par={D_FOLD, {38,24,24,50,50,56,20}, {30,0,30,50,50,60,20}, D_COMB}, .g={0,25,60,20}, .v={46,72,88,92,44,64}, .a=CL_,.b=RI,.xmode=0,.chord=0,.ratio=1,.ring_t=0,.comb_t=0,.waves=0,.voice=4},
/* sixteen more, 2026-12: the cases the first twenty-four left open */
{.used=1,.level=83,.par={D_FOLD, {30,40,70,85,70,60,35}, {60,25,70,80,70,62,40}, D_COMB}, .g={50,70,30,50}, .v={58,70,88,86,48,58}, .a=CL_,.b=RI,.xmode=1,.chord=0,.ratio=2,.ring_t=0,.comb_t=1,.waves=1,.voice=4},
{.used=1,.level=95,.par={D_FOLD, D_CLUS, {48,30,35,78,55,72,35}, {85,40,70,78,60,70,40}}, .g={35,40,0,40}, .v={54,64,86,60,62,40}, .a=CO,.b=RI,.xmode=0,.chord=2,.ratio=2,.ring_t=1,.comb_t=3,.waves=2,.voice=3},
{.used=1,.level=94,.par={D_FOLD, {40,30,60,80,60,66,30}, D_RING, {80,40,60,80,60,74,40}}, .g={40,60,40,30}, .v={62,82,90,82,56,60}, .a=CL_,.b=CO,.xmode=0,.chord=2,.ratio=2,.ring_t=0,.comb_t=1,.waves=0,.voice=3},
{.used=1,.level=92,.par={D_FOLD, D_CLUS, {35,0,20,40,40,70,30}, D_COMB}, .g={0,10,0,0}, .v={34,40,60,70,52,40}, .a=RI,.b=CL_,.xmode=0,.chord=0,.ratio=1,.ring_t=2,.comb_t=0,.waves=0,.mode=2,.voice=2},
{.used=1,.level=82,.par={{40,35,10,90,70,60,35}, {44,28,50,90,80,58,30}, D_RING, D_COMB}, .g={30,40,85,40}, .v={66,80,92,90,46,62}, .a=CL_,.b=FO,.xmode=0,.chord=1,.ratio=1,.ring_t=0,.comb_t=1,.waves=0,.voice=4},
{.used=1,.level=107,.par={{28,55,0,40,30,72,25}, D_CLUS, {40,0,20,40,30,70,25}, D_COMB}, .g={30,8,0,0}, .v={30,30,50,60,50,40}, .a=FO,.b=RI,.xmode=0,.chord=0,.ratio=3,.ring_t=0,.comb_t=0,.waves=0,.mode=2,.voice=1},
{.used=1,.level=94,.par={D_FOLD, {38,40,45,95,60,40,30}, {50,12,40,90,60,44,30}, D_COMB}, .g={30,40,20,30}, .v={64,84,93,92,40,70}, .a=CL_,.b=RI,.xmode=0,.chord=4,.ratio=2,.ring_t=0,.comb_t=1,.waves=1,.voice=4},
{.used=1,.level=88,.par={{70,65,40,90,80,70,80}, D_CLUS, D_RING, {75,35,55,85,70,72,55}}, .g={50,40,0,90}, .v={40,46,70,70,50,44}, .a=FO,.b=CO,.xmode=1,.chord=2,.ratio=2,.ring_t=0,.comb_t=1,.waves=0,.voice=2},
{.used=1,.level=107,.par={D_FOLD, {36,20,25,60,40,56,25}, D_RING, {70,70,30,60,40,50,30}}, .g={20,20,0,0}, .v={36,24,60,40,50,60}, .a=CO,.b=CL_,.xmode=0,.chord=1,.ratio=2,.ring_t=0,.comb_t=0,.waves=0,.voice=1},
{.used=1,.level=90,.par={D_FOLD, {42,24,62,88,40,62,30}, {38,6,55,88,40,66,30}, D_COMB}, .g={35,25,100,30}, .v={72,92,96,96,46,66}, .a=CL_,.b=RI,.xmode=0,.chord=1,.ratio=2,.ring_t=3,.comb_t=1,.waves=0,.voice=4},
{.used=1,.level=93,.par={D_FOLD, D_CLUS, {44,5,10,40,40,74,45}, {82,40,0,40,40,72,50}}, .g={25,10,0,0}, .v={36,46,62,70,56,40}, .a=RI,.b=CO,.xmode=0,.chord=0,.ratio=1,.ring_t=0,.comb_t=0,.waves=2,.mode=2,.voice=2},
{.used=1,.level=62,.par={{50,40,10,100,60,50,70}, {30,30,20,100,50,48,50}, D_RING, D_COMB}, .g={40,15,0,60}, .v={30,30,50,60,50,40}, .a=FO,.b=CL_,.xmode=0,.chord=0,.ratio=1,.ring_t=0,.comb_t=0,.waves=0,.voice=1},
{.used=1,.level=105,.par={D_FOLD, {32,18,20,70,25,62,30}, {30,0,15,70,25,62,30}, D_COMB}, .g={50,8,0,0}, .v={50,60,80,86,50,50}, .a=RI,.b=CL_,.xmode=0,.chord=1,.ratio=1,.ring_t=0,.comb_t=0,.waves=0,.voice=3},
{.used=1,.level=55,.par={{62,55,30,95,70,62,85}, D_CLUS, {60,30,40,90,70,60,70}, D_COMB}, .g={35,20,0,80}, .v={28,30,50,40,50,50}, .a=FO,.b=RI,.xmode=1,.chord=0,.ratio=0,.ring_t=0,.comb_t=0,.waves=0,.voice=1},
{.used=1,.level=107,.par={D_FOLD, {34,20,15,50,30,50,25}, D_RING, {60,85,20,50,30,50,30}}, .g={30,10,0,0}, .v={40,36,66,50,50,70}, .a=CO,.b=CL_,.xmode=0,.chord=0,.ratio=1,.ring_t=0,.comb_t=1,.waves=0,.mode=2,.voice=2},
{.used=1,.level=56,.par={{30,25,0,40,20,56,30}, D_CLUS, D_RING, D_COMB}, .g={0,6,0,0}, .v={32,34,60,60,50,46}, .a=FO,.b=CL_,.xmode=0,.chord=0,.ratio=1,.ring_t=0,.comb_t=0,.waves=0,.mode=2,.voice=2},
};
/* cut reso mode bp env att dec sus track */
static const filt_t FFILT[NFAC] = {FILT0, FILT0, FILT0, FILT0, FILT0, FILT0, FILT0, FILT0, FILT0, FILT0, FILT0, FILT0, FILT0, FILT0, FILT0, FILT0,
    {44, 30, 0, 0, 80, 36, 46, 60, 50, 0, {0}},      /* SEM BRASS: the classic: the envelope opens a resonant low-pass */
    {50, 55, 0, 0, 62, 0, 50, 70, 80, 3, {0}},       /* GLASS LEAD */
    {40, 42, 0, 0, 88, 0, 34, 0, 60, 7, {0}},        /* PLUCK HARP: a fast decay to nothing */
    {46, 64, 36, 100, 56, 30, 50, 90, 100, 9, {0}},  /* HOLLOW FLUTE: low-pass and band-pass, following the key */
    {34, 62, 0, 0, 84, 0, 36, 20, 30, 0, {0}},       /* MOON BASS */
    {54, 30, 30, 0, 60, 56, 60, 80, 40, 3, {0}},     /* CHOIR KEYS: low-pass leaning to notch */
    {50, 36, 62, 0, 72, 0, 44, 30, 50, 9, {0}},      /* BELL TRACE: high-pass leaning, struck */
    {46, 24, 0, 0, 70, 74, 70, 70, 30, 2, {0}},      /* SILK PAD: a slow swell */
    FILT0, FILT0, FILT0,
    {50, 40, 0, 0, 80, 0, 40, 10, 70, 6, {0}},       /* INVOICE ENCLOSED: struck, then let go */
    FILT0,
    {56, 30, 0, 0, 60, 0, 46, 40, 80, 3, {0}},       /* BORROWED, KEPT */
    FILT0, FILT0, FILT0, FILT0,
    {48, 55, 0, 0, 66, 0, 44, 60, 90, 4, {0}},       /* FILED UNDER M: a resonant lead that follows the keys */
    {38, 48, 0, 0, 70, 0, 42, 50, 30, 4, {0}},       /* CASTING VOTE */
    FILT0,
    {40, 58, 0, 0, 76, 0, 38, 30, 40, 6, {0}},       /* OVERDUE NOTICE: the envelope bites */
    {44, 36, 0, 0, 84, 0, 30, 0, 60, 6, {0}},        /* RECEIVED, DAMP: plucked, damped */
    {40, 52, 0, 0, 90, 0, 32, 0, 70, 6, {0}},        /* AS MINUTED: the sequencer's own pluck */
};
