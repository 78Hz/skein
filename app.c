/* SPDX-License-Identifier: MPL-2.0 */
/* SKEIN: MIDI, the knobs, the sounds and the screen. The engine is skein.c.
 * SEL / SELECT the page, HOME the first; K1..K4 its values; ALGORITHM the LEASH, on any page; PRESET the sound;
 * SAVE keeps the sound (in a user place) and starts with it, on SETUP the settings alone; GLO the USB port, device or host; PLAY all notes off;
 * OCT- / OCT+ the FM-1's own keys. */
#include "fastmath.h"
#include "mpe_in.h"
#include "skein.h"

#define LOCAL 16                         /* the "channel" of the FM-1's own keys */
#define PG 6
#define PG_SETUP 5
#define NUSER 12
static mpe_t M;
static volatile uint32_t load_pm;        /* the render's time, per mille of a block */
static uint8_t own_prs[NKEYS], own_note[NKEYS], wheel;
#define EVN 32u                          /* the FM-1's own keys, from the main loop to the render */
static struct { uint8_t on, note, vel; } ev[EVN];
static volatile uint32_t ev_w, ev_r;

/* ------------------------------------------------------------------------------------------ the store --- */
#define STORE_V1 0x314B5353u             /* "SSK1": before TRACK, with the reverb */
#define STORE_MAGIC 0x324B5353u          /* "SSK2" */
enum { G_KEYS, G_MIDI, G_PAPER, G_USB, G_N };               /* the settings, the SETUP page's knobs */
static struct { uint32_t magic; uint8_t start, g[G_N], rsv[3]; sk_sound_t u[NUSER]; } st;      /* u[].name[0] 0: empty */

/* ------------------------------------------------------------------------------------- the velocity curves --- */
enum { VC_N = 7 };
static const char *const VCN[VC_N] = {"SOFTER", "SOFT", "LINEAR", "HARD", "HARDER", "S-CURVE", "FIXED"};
static uint8_t hit_in[2], hit_out[2];    /* the last note's velocity, before and after: keys, MIDI */
static int vcurve(int c, int vel)        /* 1..127 -> 1..127 */
{
    static const float G[5] = {0.4f, 0.65f, 1.0f, 1.6f, 2.5f};
    float x = (float)vel * (1.0f / 127.0f);
    if (c == 6) return 100;
    if (c == 5) x = x * x * (3.0f - 2.0f * x);
    else x = fm_exp2f(fm_log2f(x) * G[c]);
    return (int)clamp((int32_t)(x * 127.0f + 0.5f), 1, 127);
}
static int velocity(int which, int vel)
{
    int out = vcurve(st.g[which], vel);
    hit_in[which] = (uint8_t)vel; hit_out[which] = (uint8_t)out;
    return out;
}

/* ------------------------------------------------------------------------------------- the spectrum's ear --- */
#define EAR 512
static float ear[EAR];                   /* the sound, thinned to about 20 samples a cycle of the note shown */
static volatile uint32_t ear_w, ear_d = 1;
static void listen(const float *l, uint32_t n)
{
    static float acc;
    static uint32_t c;
    uint32_t i;
    for (i = 0; i < n; i++) {
        acc += l[i];
        if (++c >= ear_d) { ear[ear_w % EAR] = acc / (float)c; ear_w++; acc = 0.0f; c = 0; }
    }
}

/* ------------------------------------------------------------------------------------------- MIDI --- */
static void midi_in(void)
{
    uint32_t pkt;
    int port;
    while (ev_r != ev_w) {
        if (ev[ev_r % EVN].on) sk_note_on(LOCAL, ev[ev_r % EVN].note, velocity(G_KEYS, ev[ev_r % EVN].vel ? ev[ev_r % EVN].vel : 1));
        else sk_note_off(LOCAL, ev[ev_r % EVN].note);
        ev_r++;
    }
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu;
        int d1 = (int)(pkt >> 16 & 0x7Fu), d2 = (int)(pkt >> 24 & 0x7Fu), ch = (int)(st & 15u);
        if (st < 0x80u || st >= 0xF0u) continue;
        mpe_in(&M, (int)st, d1, d2);
        if ((st & 0xF0u) == 0x90u && d2) sk_note_on(ch, d1, velocity(G_MIDI, d2));
        else if ((st & 0xE0u) == 0x80u) sk_note_off(ch, d1);
        else if ((st & 0xF0u) == 0xB0u) {
            if (d1 == 1) wheel = (uint8_t)d2;
            else if (d1 == 120 || d1 == 123) sk_all_off(0);
        }
    }
    if (plat_usb_lost()) sk_all_off(0);
}
static void touch_voices(void)           /* each voice's touch, from its channel */
{
    int i;
    for (i = 0; i < SK_V; i++) {
        sk_voice_t *v = &sk_v[i];
        const mpe_ch_t *c;
        float b, m;
        if (v->state != 1) continue;     /* let go: it keeps its last pitch */
        if (v->ch == LOCAL) {
            int k;
            for (k = 0; k < NKEYS; k++) if (own_note[k] == v->note) v->press = (float)own_prs[k] * (1.0f / 127.0f);
            v->deep = (float)wheel * (1.0f / 127.0f);
            continue;
        }
        c = &M.c[v->ch];
        b = (float)c->bend * (1.0f / (float)MPE_BEND1); m = (float)M.c[0].bend * (1.0f / (float)MPE_BEND1);
        v->semi = (float)v->note + (v->ch ? b * (float)M.range + m * (float)M.master_range : b * (float)M.master_range);
        v->deep = (float)c->timbre * (1.0f / (float)MPE_MAX14);
        if (v->ch ? M.press_max > 0 : c->press > 0) v->press = (float)c->press * (1.0f / (float)MPE_MAX14);
        else {                           /* a keyboard without pressure: the wheel bows; a sound that is all bow, velocity */
            float w = (float)wheel * (1.0f / 127.0f);
            v->press = sk_p[P_STRK] < 40 ? fm_maxf(w, v->vel * 0.7f) : w;
        }
    }
}
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float l[SK_B], r[SK_B], gain_now;
    float gain = (float)master_q12 * (7500000.0f / 4096.0f);
    uint32_t i, t0 = plat_ticks24(), t;
    midi_in();
    touch_voices();
    sk_render(l, r);
    listen(l, n);
    for (i = 0; i < n; i++) {
        gain_now += (gain - gain_now) * 0.004f;
        lr[2 * i] = (int32_t)(fm_tanhf(l[i] * 0.8f) * gain_now);
        lr[2 * i + 1] = (int32_t)(fm_tanhf(r[i] * 0.8f) * gain_now);
    }
    t = (plat_ticks24() - t0) * 10u / 696u;                  /* 24 MHz ticks; a block is 69,632 */
    load_pm = t > load_pm ? t : load_pm - (load_pm - t) / 64u;
}
void app_panic(void) { sk_all_off(1); }
void app_overload(void) { if (sk_max > 3) sk_max--; }

/* --------------------------------------------------------------------------------------- the UI's state --- */
static struct {
    char msg[2][24];
    uint32_t msg_until, keys, btn, drawn;
    uint8_t page, snd, dirty, edited, unkept;                /* unkept: a setting SAVE has not stored */
    int8_t oct;
} ui;
static int sound_ok(const sk_sound_t *s)
{
    int i;
    for (i = 0; i < SK_NP; i++) if (s->p[i] > (i == P_PATH ? 3 : 99)) return 0;
    return s->name[11] == 0;
}
static int filled(int n) { return n < SK_FACTORY || st.u[n - SK_FACTORY].name[0]; }
static const sk_sound_t *sound(int n) { return n < SK_FACTORY ? &sk_factory[n] : &st.u[n - SK_FACTORY]; }

/* --------------------------------------------------------------------------------------------- text --- */
static void cat(char *d, const char *s) { while (*d) d++; while (*s) *d++ = *s++; *d = 0; }
static void catn(char *d, int32_t v)
{
    char t[12];
    int n = 0;
    while (*d) d++;
    if (v < 0) { *d++ = '-'; v = -v; }
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) *d++ = t[--n];
    *d = 0;
}
void app_say(const char *a, const char *b)
{
    int i;
    char t[48];
    for (i = 0; i < 23 && a && a[i]; i++) ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23 && b && b[i]; i++) ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1200u;
    ui.dirty = 1;
    if (ann_on()) { t[0] = 0; cat(t, ui.msg[0]); cat(t, " "); cat(t, ui.msg[1]); ann_say(t, 0, ANN_NOW); }
}
static const char *const PGN[PG] = {"STRING", "TOUCH", "SCAN", "HAND", "TUNE", "SETUP"};
static const char *const PN[SK_NP] = {"TENSION", "UNEVEN", "HARDEN", "LOSS", "STRIKE", "BOW", "POINT", "WIDTH", "PATH", "EDGE", "SPREAD", "LEVEL",
    "P>TENS", "D>TENS", "D>LEASH", "D>POINT", "TRACK", "LEASH", "RELEASE", "FINE"};
static const char *const GN[G_N] = {"KEYS VEL", "MIDI VEL", "PAPER", "USB"};
static const char *const PAPN[2] = {"INK", "SMOKED"};
static const char *const PATHN[4] = {"STRAIGHT", "RETURN", "SKIP", "WEAVE"};
static int hand(int p) { return (p >= P_PT && p <= P_DP) || p == P_TUNE; }     /* both ways from 0 */
static void value(int p, char *t)
{
    int v = sk_p[p];
    t[0] = 0;
    if (p == P_PATH) cat(t, PATHN[v & 3]);
    else if (hand(p)) { if (v > 50) cat(t, "+"); catn(t, v - 50); }
    else catn(t, v);
}

/* --------------------------------------------------------------------------------------------- UI --- */
static void load_sound(int n)
{
    int i;
    ui.snd = (uint8_t)n;
    ui.edited = 0;
    for (i = 0; i < SK_NP; i++) sk_p[i] = sound(n)->p[i];
}
static void turn_sound(int d)
{
    int n = ui.snd;
    char t[16] = "";
    do n = (n + d + SK_FACTORY + NUSER) % (SK_FACTORY + NUSER); while (!filled(n));
    load_sound(n);
    if (n >= SK_FACTORY) { cat(t, "USER "); catn(t, n - SK_FACTORY + 1); }
    app_say(sound(n)->name, t);
}
static void save(void)                   /* a user sound over itself; a factory one into the first empty user place */
{
    int n = ui.snd, i;
    char t[16] = "USER ";
    if (ui.page == PG_SETUP) {           /* the settings alone */
        st.magic = STORE_MAGIC;
        if (plat_store_save(OBJ_SOUNDS, &st, sizeof st) != 0) { app_say("SAVE", "FAILED"); return; }
        ui.unkept = 0;
        app_say("SETTINGS", "SAVED");
        return;
    }
    if (n < SK_FACTORY && ui.edited) {
        for (i = 0; i < NUSER && st.u[i].name[0]; i++) { }
        if (i == NUSER) { app_say("USER PLACES", "FULL"); return; }
        for (n = 0; n < 12; n++) st.u[i].name[n] = sk_factory[ui.snd].name[n];
        n = SK_FACTORY + i;
    }
    if (n >= SK_FACTORY) for (i = 0; i < SK_NP; i++) st.u[n - SK_FACTORY].p[i] = sk_p[i];
    st.start = (uint8_t)n;
    st.magic = STORE_MAGIC;
    if (plat_store_save(OBJ_SOUNDS, &st, sizeof st) != 0) { app_say("SAVE", "FAILED"); return; }
    ui.snd = (uint8_t)n;
    ui.edited = ui.unkept = 0;
    if (n >= SK_FACTORY) { catn(t, n - SK_FACTORY + 1); app_say("SAVED", t); }
    else app_say("STARTS WITH", "THIS");
}
static int st_ok(void)
{
    int i;
    if (st.magic != STORE_MAGIC || st.start >= SK_FACTORY + NUSER || st.g[G_KEYS] >= VC_N || st.g[G_MIDI] >= VC_N || st.g[G_USB] > 1) return 0;
    for (i = 0; i < NUSER; i++) if (st.u[i].name[0] && !sound_ok(&st.u[i])) return 0;
    return 1;
}
static void from_v1(void)                /* the first build's record: its sounds, the reverb's knobs left behind */
{
    struct { uint32_t magic; uint8_t start, usb_host, rsv[2]; sk_sound_t u[NUSER]; } o;
    int i, k;
    if (plat_store_load(OBJ_SOUNDS, &o, sizeof o) != (int)sizeof o || o.magic != STORE_V1) return;
    st.start = o.start < SK_FACTORY + NUSER ? o.start : 0;
    st.g[G_USB] = o.usb_host == 1;
    for (i = 0; i < NUSER; i++) {
        const uint8_t *p = o.u[i].p;
        uint8_t *q = st.u[i].p;
        if (!o.u[i].name[0] || !sound_ok(&o.u[i])) continue;
        for (k = 0; k < 12; k++) st.u[i].name[k] = o.u[i].name[k];
        for (k = 0; k < SK_NP; k++) q[k] = p[k];             /* 0..10 and the hand are where they were */
        q[P_LEVEL] = p[19]; q[P_TRACK] = 0; q[P_LEASH] = p[11]; q[P_REL] = p[18]; q[P_TUNE] = 50;
    }
    st.magic = STORE_MAGIC;
}
void app_init(void)
{
    int i;
    mpe_reset(&M);
    sk_init();
    if (plat_store_load(OBJ_SOUNDS, &st, sizeof st) != (int)sizeof st || !st_ok()) {
        uint8_t *b = (uint8_t *)&st;
        for (i = 0; i < (int)sizeof st; i++) b[i] = 0;
        st.g[G_KEYS] = st.g[G_MIDI] = 2;                     /* LINEAR */
        from_v1();
    }
    if (st.g[G_PAPER] > 1) st.g[G_PAPER] = 0;                /* (the last build's palettes) */
    load_sound(filled(st.start) ? st.start : 0);
    if (st.g[G_USB]) plat_usb_host(1);
}
static void key_ev(int on, uint32_t note, uint32_t vel)
{
    if (ev_w - ev_r >= EVN) return;
    ev[ev_w % EVN].on = (uint8_t)on; ev[ev_w % EVN].note = (uint8_t)note; ev[ev_w % EVN].vel = (uint8_t)vel;
    __asm__ volatile("" ::: "memory");
    ev_w++;
}
static void knob(int p, int32_t e)
{
    char t[16];
    sk_p[p] = (uint8_t)clamp((int32_t)sk_p[p] + e, hand(p) ? 1 : 0, p == P_PATH ? 3 : 99);
    ui.edited = 1;
    value(p, t);
    app_say(PN[p], t);
}
static void setting(int g, int32_t e)
{
    static const uint8_t TOP[G_N] = {VC_N - 1, VC_N - 1, 1, 1};
    uint8_t was = st.g[g];
    st.g[g] = (uint8_t)clamp((int32_t)was + e, 0, TOP[g]);
    if (g == G_USB && st.g[g] != was) plat_usb_host(st.g[g]);
    if (st.g[g] != was) ui.unkept = 1;
    app_say(GN[g], g < G_PAPER ? VCN[st.g[g]] : g == G_PAPER ? PAPN[st.g[g] & 1] : st.g[g] ? "HOST" : "DEVICE");
}
static void input(void)
{
    uint32_t keys, btn = plat_buttons(), hit = btn & ~ui.btn, k;
    int32_t e;
    char t[8];
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit)) { own_prs[k] = 0; own_note[k] = (uint8_t)(53 + (int)k + 12 * ui.oct); key_ev(1, own_note[k], touch_vel(k)); }
        else if (!(keys & bit) && (ui.keys & bit)) { key_ev(0, own_note[k], 0); own_note[k] = 0; }
        else if (keys & bit) own_prs[k] = touch_pressure(k);
    }
    if (hit >> B_SEL & 1u) { ui.page = (uint8_t)((ui.page + 1u) % PG); ui.dirty = 1; }
    if (hit >> B_HOME & 1u) { ui.page = 0; ui.dirty = 1; }
    if (hit >> B_PLAY & 1u) { uint32_t f = plat_lock(); sk_all_off(0); plat_unlock(f); app_say("NOTES", "OFF"); }
    if (hit >> B_SAVE & 1u) save();
    if (hit >> B_GLO & 1u) setting(G_USB, st.g[G_USB] ? -1 : 1);
    if (hit & (1u << B_OCTDN | 1u << B_OCTUP)) {
        ui.oct = (int8_t)clamp(ui.oct + (hit >> B_OCTUP & 1u ? 1 : -1), -3, 3);
        t[0] = 0; if (ui.oct > 0) cat(t, "+"); catn(t, ui.oct);
        app_say("OCTAVE", t);
    }
    if ((e = plat_enc(EN_SELECT)) != 0) { ui.page = (uint8_t)((ui.page + (e > 0 ? 1u : PG - 1u)) % PG); ui.dirty = 1; }
    if ((e = plat_enc(EN_PRESET)) != 0) turn_sound(e > 0 ? 1 : -1);
    if ((e = plat_enc(EN_ALGO)) != 0) knob(P_LEASH, e);
    for (k = 0; k < 4u; k++) if ((e = plat_enc(EN_K1 + (int)k)) != 0) { if (ui.page == PG_SETUP) setting((int)k, e); else knob(ui.page * 4 + (int)k, e); }
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);
    plat_leds(btn | (ui.edited || ui.unkept ? 1u << B_SAVE : 0u) | (st.g[G_USB] ? 1u << B_GLO : 0u), keys);
}
void app_input_only(void) { input(); }

/* ----------------------------------------------------------------------------------------- the screen --- */
/* A chart recorder. Ink on printed paper: what the string does is drawn in ink, and whatever acts on it, or measures it,
 * is the red needle. The other paper is smoked, as the first seismographs used: the needle scratches it white. */
typedef struct { uint16_t paper, grid, panel, ink, soft, red; } paper_t;
static const paper_t PAPERS[2] = {
    {RGB(238, 228, 202), RGB(216, 200, 164), RGB(226, 213, 182), RGB(24, 32, 56), RGB(104, 94, 80), RGB(204, 38, 34)},
    {RGB(20, 18, 17), RGB(50, 45, 41), RGB(33, 29, 27), RGB(244, 238, 224), RGB(172, 162, 148), RGB(255, 92, 66)}};
#define PP (&PAPERS[st.g[G_PAPER] & 1u])
#define TRAIL 5
static float trail[TRAIL][SK_N];
static float fr[EAR], fi[EAR];
static uint16_t mix(uint16_t a, uint16_t b, int k)           /* k eighths of a on b */
{
    int r = ((a >> 11) * k + (b >> 11) * (8 - k)) / 8, g = ((a >> 5 & 63) * k + (b >> 5 & 63) * (8 - k)) / 8, u = ((a & 31) * k + (b & 31) * (8 - k)) / 8;
    return (uint16_t)(r << 11 | g << 5 | u);
}
static void lab(int32_t x, int32_t y, const char *s, uint16_t c) { cv_text(x, y, &FONT_XS, s, c); }
static void labr(int32_t x, int32_t y, const char *s, uint16_t c) { cv_text(x - text_w(&FONT_XS, s), y, &FONT_XS, s, c); }
static void chart(void)                  /* the printed paper */
{
    int32_t i;
    for (i = 10; i < 128; i += 9) cv_rect(0, i, 240, 1, PP->grid);
    for (i = 6; i < 240; i += 19) cv_rect(i, 0, 1, 128, PP->grid);
}
static void inked(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)        /* a line two dots thick */
{
    cv_line(x0, y0, x1, y1, c);
    cv_line(x0, y0 + 1, x1, y1 + 1, c);
}
static void point(int32_t x, int32_t y)  /* the needle's end */
{
    cv_rect(x - 2, y - 3, 5, 7, PP->red);
    cv_rect(x - 3, y - 2, 7, 5, PP->red);
}
static int32_t rise(float y) { return 64 - (int32_t)(58.0f * fm_tanhf(y * 1.15f)); }  /* small motion shows, large still fits */
static void curve(const float *y, uint16_t c, int bold)
{
    int j;
    int32_t px = 0, py = 0;
    for (j = 0; j < SK_N; j++) {
        int32_t x = 6 + j * 227 / (SK_N - 1), v = rise(y[j]);
        if (j && bold) inked(px, py, x, v, c);
        else if (j) cv_line(px, py, x, v, c);
        px = x; py = v;
    }
}
static void ruler(int32_t x, int32_t y, int32_t w, int n)    /* n divisions, the ends and the middle longer */
{
    int i;
    for (i = 0; i <= n; i++) { int32_t h = i == 0 || i == n || 2 * i == n ? 7 : 4; cv_rect(x + i * w / n, y - h, 1, h, PP->soft); }
}
static void pointer(int32_t x, int32_t y)                    /* a red wedge under a ruler, its tip up at y */
{
    int i;
    for (i = 0; i < 5; i++) cv_rect(x - i, y + i, 2 * i + 1, 1, PP->red);
}
static void gauge(int32_t x, const char *name, float v)      /* on the TOUCH page */
{
    lab(x, 109, name, PP->soft);
    ruler(x + 44, 119, 62, 8);
    pointer(x + 44 + (int32_t)(v * 62.0f), 120);
}
static void reach(int32_t y, const char *a, const char *b, int amt, float live)      /* on the HAND page */
{
    int32_t w = (amt - 50) * 48 / 49, m = 172, d = (int32_t)((float)w * live);
    lab(8, y, a, PP->soft); lab(54, y, b, PP->ink);
    cv_rect(w < 0 ? m + w : m, y + 1, w < 0 ? -w : w, 9, mix(PP->ink, PP->paper, 3));
    ruler(m - 48, y + 10, 96, 8);
    pointer(m + d, y + 11);
}
static void spectrum(const sk_voice_t *v)                    /* the partials in ink, the note's own harmonics in red */
{
    float f0 = 440.0f * fm_exp2f((v->semi - 69.0f) * (1.0f / 12.0f)), mx = 1e-9f, bin;
    uint32_t w = ear_w, d = (uint32_t)(44117.6f / (f0 * 20.0f));
    int i, j = 0, len;
    char t[4];
    if (d < 1u) d = 1;
    bin = 44117.6f / (float)ear_d / (float)EAR / f0;         /* a bin, in harmonics */
    for (i = 0; i < EAR; i++) { fr[i] = ear[(w + (uint32_t)i) % EAR] * (0.5f - 0.5f * fm_cosf(6.2831853f * (float)i / (float)EAR)); fi[i] = 0.0f; }
    ear_d = d;
    for (i = 1; i < EAR; i++) {
        int bit = EAR >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { float x = fr[i]; fr[i] = fr[j]; fr[j] = x; }
    }
    for (len = 2; len <= EAR; len <<= 1) {
        int half = len >> 1, k;
        for (k = 0; k < half; k++) {
            float a = 6.2831853f * (float)k / (float)len, c = fm_cosf(a), s = -fm_sinf(a);
            for (i = k; i < EAR; i += len) {
                float xr = fr[i + half] * c - fi[i + half] * s, xi = fr[i + half] * s + fi[i + half] * c;
                fr[i + half] = fr[i] - xr; fi[i + half] = fi[i] - xi;
                fr[i] += xr; fi[i] += xi;
            }
        }
    }
    for (i = 1; i < EAR / 2; i++) { fr[i] = fr[i] * fr[i] + fi[i] * fi[i]; mx = fm_maxf(mx, fr[i]); }
    int32_t py = 104;
    for (i = 1; i <= 8; i++) {
        int32_t x = 6 + (int32_t)(((float)i - 0.3f) * (228.0f / 7.9f));
        cv_rect(x, 3, 1, 104, PP->red);
        cv_rect(x - 5, 111, 11, 15, PP->paper);
        t[0] = 0; catn(t, i); lab(x - 3, 111, t, PP->ink);
    }
    for (i = 0; i < 228; i++) {
        int k = (int)((0.3f + 7.9f * (float)i / 228.0f) / bin + 0.5f);
        int32_t h = 0;
        if (mx >= 1e-7f && k >= 1 && k < EAR / 2) h = clamp((int32_t)((3.0103f * fm_log2f(fr[k] / mx + 1e-9f) + 45.0f) * 2.15f), 0, 97);
        if (i) inked(5 + i, py, 6 + i, 104 - h, PP->ink);
        py = 104 - h;
    }
}
static int newest(void)
{
    int i, n = -1;
    for (i = 0; i < SK_V; i++) if (sk_v[i].state && (n < 0 || sk_v[i].age > sk_v[n].age)) n = i;
    return n;
}
static void view(const sk_voice_t *v, int live)
{
    int i, j;
    cv_begin(240, 128, PP->paper);
    if (ui.page != 3) chart();
    if (ui.page == 0) {                  /* the string in ink, where it was fading behind it, and the needle reading along it */
        int32_t x, y;
        float at = (float)(plat_ms() % 2400u) * (1.0f / 2400.0f) * (float)(SK_N - 1);
        for (i = TRAIL - 1; i >= 0; i--) curve(trail[i], mix(PP->ink, PP->paper, 5 - i), 0);
        for (i = 0; i < SK_V; i++) if (sk_v[i].state && &sk_v[i] != v) curve(sk_v[i].y, mix(PP->ink, PP->paper, 3), 0);
        curve(v->y, PP->ink, 1);
        if (!live) at = (float)(SK_N - 1) * 0.6f;
        j = (int)at;
        x = 6 + (int32_t)(at * 227.0f / (float)(SK_N - 1));
        y = rise(v->y[j] + (v->y[j + 1] - v->y[j]) * (at - (float)j));
        inked(x, y, x + (120 - x) / 5 + 14, 0, PP->red);
        point(x, y);
        if (!live) lab(8, 108, "STRIKE, PRESS, PUSH DEEP", PP->soft);
    } else if (ui.page == 1) {           /* the bow: a red needle resting on the string, longer as it presses */
        float at = live ? v->at : 2.0f + 59.0f * (float)sk_p[P_POINT] / 99.0f;
        int32_t x = 6 + (int32_t)(at * 227.0f / 63.0f), w = 7 + sk_p[P_WIDTH] * 29 / 99, a = clamp(x - w, 0, 239), b = clamp(x + w, 1, 240), y;
        j = clamp((int32_t)at, 0, SK_N - 1);
        y = rise(v->y[j]);
        cv_rect(a, 0, b - a, 105, mix(PP->red, PP->paper, 1));
        curve(v->y, PP->ink, 1);
        cv_rect(x - 1, 0, 3, y, PP->red);
        cv_rect(x - 3 - (int32_t)(v->prs * 9.0f), y - 3, 7 + 2 * (int32_t)(v->prs * 9.0f), 5, PP->red);
        cv_rect(0, 105, 240, 23, PP->paper);
        gauge(8, "PRESS", v->prs);
        gauge(126, "DEEP", v->dp);
    } else if (ui.page == 2) {           /* the needle's way along the string in red, the sound it draws in ink */
        int32_t py = 0, qy = 0;
        float h = 1.0f + 14.0f * (float)sk_p[P_EDGE] * (float)sk_p[P_EDGE] / 9801.0f;
        for (i = 0; i <= 228; i++) {
            float x = sk_path(sk_p[P_PATH], (float)(i % 228) / 228.0f), u = x * 63.0f, y;
            int32_t a, b;
            j = (int)u > 62 ? 62 : (int)u;
            u -= (float)j;
            u = fm_clampf((u * u * (3.0f - 2.0f * u) - 0.5f) * h + 0.5f, 0.0f, 1.0f);
            y = v->y[j] + (v->y[j + 1] - v->y[j]) * u;
            a = 53 - (int32_t)(x * 34.0f); b = 101 - (int32_t)(25.0f * fm_tanhf(y * 1.15f));
            if (i) { inked(5 + i, py, 6 + i, a, PP->red); inked(5 + i, qy, 6 + i, b, PP->ink); }
            py = a; qy = b;
        }
        cv_rect(6, 0, text_w(&FONT_XS, "NEEDLE'S PATH") + 6, 15, PP->paper); lab(8, 0, "NEEDLE'S PATH", PP->red);
        cv_rect(6, 59, text_w(&FONT_XS, "ONE CYCLE") + 6, 15, PP->paper); lab(8, 59, "ONE CYCLE", PP->ink);
    } else if (ui.page == 3) {
        lab(8, 2, "WHAT YOUR FINGER MOVES", PP->soft);
        reach(27, "PRESS", "TENSION", sk_p[P_PT], v->prs);
        reach(52, "DEEP", "TENSION", sk_p[P_DT], v->dp * v->dp);
        reach(77, "DEEP", "LEASH", sk_p[P_DL], v->dp);
        reach(102, "DEEP", "POINT", sk_p[P_DP], v->dp);
    } else if (ui.page == 4) {
        spectrum(v);
    } else {                             /* the velocity curves, the needle where the last note fell on each */
        for (i = 0; i < 2; i++) {
            int32_t x0 = 6 + i * 122, py = 0;
            cv_rect(x0 - 6, 0, 122, 18, PP->paper);
            lab(x0, 1, i ? "MIDI" : "KEYS", PP->ink);
            if (hit_in[i]) {
                char t[12] = "";
                catn(t, hit_in[i]); cat(t, " > "); catn(t, hit_out[i]);
                labr(x0 + 106, 1, t, PP->soft);
            }
            cv_rect(x0, 20, 1, 105, PP->ink); cv_rect(x0, 124, 107, 1, PP->ink);
            for (j = 1; j <= 127; j += 3) {
                int32_t x = x0 + j * 106 / 127, y = 123 - vcurve(st.g[i], j) * 100 / 127;
                if (j > 1) inked(x - 2, py, x, y, PP->ink);
                py = y;
            }
            if (hit_in[i]) {
                int32_t x = x0 + hit_in[i] * 106 / 127, y = 124 - hit_out[i] * 100 / 127;
                for (j = y; j < 124; j += 4) cv_rect(x, j, 1, 2, PP->red);
                point(x, y);
            }
        }
    }
    cv_blit(0, 28);
}
static void draw(void)
{
    static const char N[12][3] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    static const uint8_t X[PG] = {6, 49, 91, 126, 163, 199};
    static sk_voice_t still;             /* nothing plays: a string at rest */
    int n = newest(), i;
    const sk_voice_t *v = n >= 0 ? &sk_v[n] : &still;
    char t[24];
    if (still.semi < 1.0f) still.semi = 57.0f;
    cv_begin(240, 28, PP->paper);
    if (plat_ms() < ui.msg_until) {
        int32_t x = cv_text(6, 3, &FONT_B, ui.msg[0], PP->ink);
        cv_text(x + 8, 3, &FONT_B, ui.msg[1], PP->red);
    } else {
        int32_t x = cv_text(6, 3, &FONT_B, sound(ui.snd)->name, PP->ink);
        if (ui.edited) cv_text(x + 3, 3, &FONT_B, "*", PP->red);
        t[0] = 0; cat(t, "LOAD "); catn(t, (int32_t)(load_pm / 10u)); cat(t, "%");
        if (sk_max < SK_V) { cat(t, " V"); catn(t, sk_max); }
        labr(196, 7, t, sk_max < SK_V ? PP->red : PP->soft);
        t[0] = 0;
        if (n >= 0) { cat(t, N[v->note % 12]); catn(t, v->note / 12 - 1); }
        cv_text(234 - text_w(&FONT_B, t), 3, &FONT_B, t, PP->red);
    }
    cv_rect(0, 27, 240, 1, PP->ink);
    cv_blit(0, 0);
    view(v, n >= 0);
    cv_begin(240, 84, PP->panel);        /* the recorder's own plate */
    cv_rect(0, 0, 240, 1, PP->ink);
    for (i = 0; i < PG; i++) {
        if (i == ui.page) cv_rect(X[i] - 4, 3, text_w(&FONT_XS, PGN[i]) + 8, 18, PP->ink);
        lab(X[i], 4, PGN[i], i == ui.page ? PP->panel : PP->soft);
    }
    for (i = 0; i < 4; i++) {
        int p = ui.page * 4 + i, x = 8 + i * 59;
        if (ui.page == PG_SETUP) {
            int g = st.g[i];
            lab(x, 28, GN[i], PP->soft);
            lab(x, 46, i < G_PAPER ? VCN[g] : i == G_PAPER ? PAPN[g & 1] : !g ? "DEVICE" : plat_usb_host_state() == USBH_CONNECTED ? "HOST OK" : "HOST...", PP->ink);
            continue;
        }
        value(p, t);
        lab(x, 28, PN[p], PP->soft);
        cv_text(x, p == P_PATH ? 45 : 43, p == P_PATH ? &FONT_XS : &FONT_B, t, PP->ink);
        ruler(x, 73, 48, p == P_PATH ? 3 : 10);
        pointer(x + (p == P_PATH ? sk_p[p] * 48 / 3 : hand(p) ? 24 + (sk_p[p] - 50) * 24 / 49 : sk_p[p] * 48 / 99), 74);
    }
    cv_blit(0, 156);
    for (i = TRAIL - 1; i > 0; i--) { int j; for (j = 0; j < SK_N; j++) trail[i][j] = trail[i - 1][j]; }
    for (i = 0; i < SK_N; i++) trail[0][i] = v->y[i];
}
void app_ui_init(void)
{
    palette_set(1);
    touch_on(1);
    lcd_fill(0, 0, 240, 240, PP->paper);
    ui.dirty = 1;
}
void app_frame(void)
{
    static uint32_t quiet;
    uint32_t now = plat_ms();
    input();
    ann_tick(now);
    if (newest() >= 0) quiet = 0;
    if (ui.msg_until && now >= ui.msg_until) { ui.msg_until = 0; ui.dirty = 1; }
    if ((ui.dirty || quiet < TRAIL + 2u) && now - ui.drawn >= 33u) {
        ui.dirty = 0;
        ui.drawn = now;
        quiet++;                         /* (a few more once it stops: the trail settles) */
        draw();
    }
}
#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    int i;
    *got = 0;
    if (!strcmp(what, "voices")) for (i = 0; i < SK_V; i++) *got += sk_v[i].state != 0;
    else if (!strcmp(what, "held")) for (i = 0; i < SK_V; i++) *got += sk_v[i].state == 1;
    else if (!strcmp(what, "sound")) *got = ui.snd;
    else if (!strcmp(what, "page")) *got = ui.page;
    else if (!strcmp(what, "leash")) *got = sk_p[P_LEASH];
    else if (!strcmp(what, "track")) *got = sk_p[P_TRACK];
    else if (!strcmp(what, "keyvel")) *got = hit_out[0];
    else if (!strcmp(what, "midivel")) *got = hit_out[1];
    else if (!strcmp(what, "paper")) *got = st.g[G_PAPER];
    else if (!strcmp(what, "tension")) *got = sk_p[P_TENS];
    else if (!strcmp(what, "leashed")) *got = newest() < 0 ? -1 : (int)(sk_v[newest()].leash * 100.0f);
    else return 0;
    return 1;
}
#endif
