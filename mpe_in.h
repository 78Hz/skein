/* SPDX-License-Identifier: MPL-2.0 */
/* SKEIN (from MPETEST): MIDI in -> what each channel holds, and a tally of what the controller has shown it can do.
 *
 * One rule keeps this simple: a channel is a voice. That is how MPE sends notes (one note to a Member Channel), and
 * a controller that is NOT in MPE gives itself away at once, because its chords collapse to one note.
 *
 * Lower Zone only: channel 1 is the Master, 2..16 the Members (MPE's power-on layout). Values:
 *   press, timbre   0..0x3F80   (the 7-bit value << 7) | CC87's 7 bits    MPE+ tops out at 0x3F80, not 0x3FFF
 *   bend            -(1<<20)..  (the 14-bit bend << 7) | CC87's 7 bits, less the centre
 * CC87 comes BEFORE the message it refines (channel pressure, CC74 or bend) on the same channel; it is used once, then
 * it is zero again: https://www.hakenaudio.com/mpe */
#pragma once
#include <stdint.h>

#define MPE_MAX14 0x3F80
#define MPE_BEND1 (1 << 20)              /* a full bend */

enum { K_NOTE, K_OFF, K_BEND, K_PRESS, K_CC74, K_CC87, K_RPN, K_N };   /* the tally */

typedef struct {
    uint8_t on, note, vel, rel;
    uint8_t lsb, has_lsb, rpn_m, rpn_l;
    uint16_t press, timbre;
    int32_t bend;
} mpe_ch_t;

typedef struct {
    mpe_ch_t c[16];
    uint8_t range, master_range;         /* semitones: the Members' (48 until told), the Master's (2) */
    uint8_t use87;                       /* 0: CC87 is counted and thrown away */
    uint8_t focus;                       /* the channel of the newest note */
    uint8_t range_told;                  /* the range came from the controller (RPN 0) */
    /* what has come in since the test began */
    uint32_t n[K_N];                     /* on Member Channels */
    uint32_t used87[3];                  /* CC87s that refined a bend, a press, a CC74 */
    uint32_t stray87;                    /* CC87s that refined nothing */
    uint32_t ch1_notes;                  /* notes on channel 1: not MPE */
    uint32_t doubled;                    /* a note begun while the same note was already sounding */
    uint32_t shared;                     /* a different note begun on a channel that was already playing one */
    uint8_t chord;                       /* the most Member Channels sounding at once */
    uint16_t press_max, timbre_max;
    int32_t bend_min, bend_max;
} mpe_t;

static void mpe_test_restart(mpe_t *m)   /* the tally only: sounding notes and channel values stay */
{
    int k;
    for (k = 0; k < K_N; k++) m->n[k] = 0;
    for (k = 0; k < 3; k++) m->used87[k] = 0;
    m->stray87 = m->ch1_notes = m->doubled = m->shared = 0;
    m->chord = 0;
    m->press_max = m->timbre_max = 0;
    m->bend_min = m->bend_max = 0;
}

static void mpe_all_off(mpe_t *m)
{
    int k;
    for (k = 0; k < 16; k++) m->c[k].on = 0;
}

static void mpe_reset(mpe_t *m)
{
    int k;
    for (k = 0; k < 16; k++) {
        mpe_ch_t *c = &m->c[k];
        c->on = c->note = c->vel = c->rel = 0;
        c->lsb = c->has_lsb = 0;
        c->rpn_m = c->rpn_l = 127;
        c->press = c->timbre = 0;
        c->bend = 0;
    }
    m->range = 48;
    m->master_range = 2;
    m->range_told = 0;
    m->use87 = 1;
    m->focus = 1;
    mpe_test_restart(m);
}

static uint32_t take87(mpe_t *m, mpe_ch_t *c, int which)    /* the low 7 bits for this message, once */
{
    uint32_t v = c->lsb;
    if (c->has_lsb) m->used87[which]++;
    c->lsb = c->has_lsb = 0;
    return m->use87 ? v : 0u;
}

static void mpe_note_on(mpe_t *m, int ch, int note, int vel)
{
    mpe_ch_t *c = &m->c[ch];
    int k, twin = 0, sounding = 0;
    for (k = 0; k < 16; k++)
        if (m->c[k].on && m->c[k].note == note) twin = 1;
    if (twin) m->doubled++;
    else if (c->on) m->shared++;
    c->on = 1;
    c->note = (uint8_t)note;
    c->vel = (uint8_t)vel;
    m->focus = (uint8_t)ch;
    if (ch == 0) m->ch1_notes++;
    else m->n[K_NOTE]++;
    for (k = 1; k < 16; k++) sounding += m->c[k].on;
    if (sounding > m->chord) m->chord = (uint8_t)sounding;
}

static void mpe_note_off(mpe_t *m, int ch, int note, int vel)
{
    mpe_ch_t *c = &m->c[ch];
    if (ch) m->n[K_OFF]++;
    if (c->on && c->note == note) {
        c->on = 0;
        c->rel = (uint8_t)vel;
    }
}

static void mpe_data_entry(mpe_t *m, int ch, int v)         /* CC6 */
{
    mpe_ch_t *c = &m->c[ch];
    if (c->rpn_m != 0) return;
    if (c->rpn_l == 0) {                                    /* RPN 0: the bend range; one Member sets them all */
        if (ch == 0) m->master_range = (uint8_t)v;
        else { m->range = (uint8_t)v; m->range_told = 1; m->n[K_RPN]++; }
    } else if (c->rpn_l == 6 && ch == 0) {                  /* RPN 6, the MPE Configuration Message: ranges to default */
        m->range = 48;
        m->master_range = 2;
        m->range_told = 0;
    }
}

static void mpe_in(mpe_t *m, int status, int d1, int d2)    /* a channel message */
{
    int ch = status & 15;
    mpe_ch_t *c = &m->c[ch];
    d1 &= 127;
    d2 &= 127;
    switch (status & 0xF0) {
    case 0x90:
        if (d2) mpe_note_on(m, ch, d1, d2);
        else mpe_note_off(m, ch, d1, 64);
        break;
    case 0x80: mpe_note_off(m, ch, d1, d2); break;
    case 0xD0:
        c->press = (uint16_t)((uint32_t)d1 << 7 | take87(m, c, 1));
        if (c->press > MPE_MAX14) c->press = MPE_MAX14;
        if (ch) { m->n[K_PRESS]++; if (c->press > m->press_max) m->press_max = c->press; }
        break;
    case 0xE0:
        c->bend = (int32_t)((uint32_t)(d1 | d2 << 7) << 7 | take87(m, c, 0)) - MPE_BEND1;
        if (ch) {
            m->n[K_BEND]++;
            if (c->bend < m->bend_min) m->bend_min = c->bend;
            if (c->bend > m->bend_max) m->bend_max = c->bend;
        }
        break;
    case 0xB0:
        switch (d1) {
        case 74:
            c->timbre = (uint16_t)((uint32_t)d2 << 7 | take87(m, c, 2));
            if (c->timbre > MPE_MAX14) c->timbre = MPE_MAX14;
            if (ch) { m->n[K_CC74]++; if (c->timbre > m->timbre_max) m->timbre_max = c->timbre; }
            break;
        case 87:
            if (c->has_lsb) m->stray87++;                   /* the one before it was never used */
            c->lsb = (uint8_t)d2;
            c->has_lsb = 1;
            if (ch) m->n[K_CC87]++;
            break;
        case 101: c->rpn_m = (uint8_t)d2; break;
        case 100: c->rpn_l = (uint8_t)d2; break;
        case 99: case 98: c->rpn_m = c->rpn_l = 127; break; /* an NRPN (MPE+ sends some): its data is not a range */
        case 6: mpe_data_entry(m, ch, d2); break;
        case 121: c->bend = 0; c->lsb = c->has_lsb = 0; break;
        case 120: case 123: mpe_all_off(m); break;
        default: break;
        }
        break;
    default: break;
    }
}

/* the verdict: the first thing wrong, or what is still to be tried */
enum { V_WAIT, V_CH1, V_DOUBLED, V_SHARED, V_MORE, V_MPE, V_MPE_PLUS };
static int mpe_moved(const mpe_t *m) { return m->bend_min != m->bend_max; }
static int mpe_verdict(const mpe_t *m)
{
    if (!m->n[K_NOTE] && !m->ch1_notes) return V_WAIT;
    if (m->doubled) return V_DOUBLED;
    if (!m->n[K_NOTE]) return V_CH1;
    if (m->shared) return V_SHARED;
    if (m->chord < 2 || !mpe_moved(m) || !m->press_max || !m->timbre_max || !m->n[K_OFF]) return V_MORE;
    return m->used87[0] + m->used87[1] + m->used87[2] ? V_MPE_PLUS : V_MPE;
}
