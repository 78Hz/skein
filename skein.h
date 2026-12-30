/* SPDX-License-Identifier: MPL-2.0 */
/* SKEIN's engine: raw scanned synthesis. A note is a string of 64 masses that moves at 5 to several hundred Hz while
 * it is read, end to end, at the note's pitch. The motion is heard as partials between the harmonics. No filter, no
 * levelling, no locked phases: TRACK keeps the clang's intervals
 * the same from key to key; LEASH, a knob and a gesture, pulls the motion itself onto the note. Both start at nothing. */
#pragma once
#include <stdint.h>
#define SK_V 6
#define SK_N 64
#define SK_B 128                         /* the block; the strings step every 16 samples (2,757 a second) */
enum { P_TENS, P_UNEV, P_HARD, P_LOSS,  P_STRK, P_BOW, P_POINT, P_WIDTH,  P_PATH, P_EDGE, P_SPREAD, P_LEVEL,
       P_PT, P_DT, P_DL, P_DP,  P_TRACK, P_LEASH, P_REL, P_TUNE, SK_NP };  /* 0..99; P_PATH 0..3; P_PT..P_DP, P_TUNE 1..99, 50 none */
typedef struct { char name[12]; uint8_t p[SK_NP]; } sk_sound_t;
#define SK_FACTORY 12
extern const sk_sound_t sk_factory[SK_FACTORY];
extern uint8_t sk_p[SK_NP];
typedef struct {
    float y[SK_N], v[SK_N];              /* the string */
    float r0[SK_N], r1[SK_N];            /* what is read: the last step's shape and this one's */
    float ph, inc, env, g, at, leash, prs, dp;
    float semi, press, deep;             /* set by the app every block */
    float vel;
    uint32_t age;
    uint8_t state, note, ch, next, nnote, nch, nvel;   /* state: 0 free, 1 held, 2 let go */
} sk_voice_t;
extern sk_voice_t sk_v[SK_V];
extern int sk_max;                       /* voices allowed (the overload lowers it) */
void sk_init(void);
void sk_note_on(int ch, int note, int vel);
void sk_note_off(int ch, int note);
void sk_all_off(int now);
void sk_render(float *l, float *r);      /* SK_B samples */
float sk_path(int path, float ph);       /* where on the string (0..1) a phase reads */
