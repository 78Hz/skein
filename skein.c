/* SPDX-License-Identifier: MPL-2.0 */
#include "skein.h"
#include "fastmath.h"
#include "plat.h"
#define FS 44117.6f

const sk_sound_t sk_factory[SK_FACTORY] = {
    /*             TEN UNE HRD LOS  STR BOW PNT WID  PTH EDG SPR LSH  P>T D>T D>L D>P  ROM DEC REL LEV */
    {"WIRE CHOIR", {22, 45, 40, 18, 75, 70, 16, 30,  1, 20, 70,  0,  56, 60, 95, 50,  22, 45, 45, 70}},
    {"SCRAP BELL", {48, 80, 20,  4, 95,  0, 28, 12,  0,  5, 80,  0,  50, 50, 95, 50,  30, 60, 75, 75}},
    {"GROWL",      { 9, 20, 75, 30, 35, 90, 12, 20,  1, 45, 50, 10,  80, 65, 90, 50,  12, 35, 25, 70}},
    {"TWO WORLDS", {30, 60, 45, 12, 70, 75, 20, 25,  1, 10, 85, 30,  50, 50, 99, 50,  30, 55, 50, 70}},
    {"LOOSE ROPE", { 3, 10, 30,  8, 60, 80, 40, 60,  3,  0, 60, 25,  62, 80, 50, 70,  35, 60, 60, 75}},
    {"BREAKOUT",   {26, 55, 60, 20, 60, 85, 15, 25,  1, 30, 75, 85,  55, 80,  5, 50,  20, 45, 35, 68}},
    {"TIN GAMELAN",{62, 95, 15,  6, 99, 10, 36,  8,  2, 12, 90, 20,  50, 50, 80, 50,  35, 65, 80, 70}},
    {"SCRAPE",     {35, 70, 85, 45, 10, 99,  6,  6,  0, 80, 60,  0,  70, 50, 90, 80,  15, 35, 20, 62}},
    {"HOLLOW ICE", {70, 30, 10,  5, 80, 45, 50, 40,  3,  0, 95, 15,  45, 20, 85, 50,  55, 80, 80, 75}},
    {"SWARM",      {15, 99, 50, 10, 30, 95, 60, 15,  2, 25, 99,  0,  65, 75, 90, 25,  30, 60, 50, 62}},
    {"TETHERED",   {40, 50, 35, 15, 85, 60, 18, 28,  1,  8, 60, 60,  50, 70, 20, 50,  25, 50, 45, 70}},
    {"SLOW METAL", { 6, 85, 55,  3, 45, 85, 30, 45,  1, 15, 85,  5,  58, 90, 75, 35,  50, 85, 90, 72}},
};
uint8_t sk_p[SK_NP];
sk_voice_t sk_v[SK_V];
int sk_max = SK_V;
static uint32_t ages;
static float pathT[4][258], leashT[258], unevT[SK_N];

static float wrap(float x) { return x - fm_floorf(x); }
float sk_path(int p, float x)
{
    float a;
    if (p == 0) return x;                                    /* STRAIGHT */
    if (p == 1) return x < 0.5f ? 2.0f * x : 2.0f - 2.0f * x;                  /* RETURN */
    if (p == 2) { a = wrap(3.0f * x); return (a + fm_floorf(3.0f * x)) * (1.0f / 6.0f) + a * 0.5f; }                       /* SKIP */
    return 0.5f - 0.36f * fm_sin_turns(x) - 0.14f * fm_sin_turns(wrap(3.0f * x));                                          /* WEAVE */
}
void sk_init(void)
{
    int i, k;
    for (i = 0; i < 258; i++) {
        float x = (float)(i & 255) * (1.0f / 256.0f);
        for (k = 0; k < 4; k++) pathT[k][i] = sk_path(k, x);
        leashT[i] = fm_sin_turns(x) + 0.4f * fm_sin_turns(wrap(2.0f * x)) + 0.25f * fm_sin_turns(wrap(3.0f * x));
    }
    pathT[0][256] = pathT[2][256] = 1.0f;                    /* these two run off the end: both ends are tied, so silent */
    for (i = 0; i < SK_N; i++) unevT[i] = fm_sin_turns((float)(i * 7 % 63) * (1.0f / 63.0f));
    for (i = 0; i < SK_NP; i++) sk_p[i] = sk_factory[0].p[i];
}
static float P(int i) { return (float)sk_p[i] * (1.0f / 99.0f); }
static float B(int i) { return ((float)sk_p[i] - 50.0f) * (1.0f / 49.0f); }

/* ------------------------------------------------------------------------------------------ the notes --- */
static void start(sk_voice_t *v, int ch, int note, int vel)
{
    int j;
    float w = 2.0f + 12.0f * P(P_WIDTH), at = 2.0f + 59.0f * P(P_POINT), s = 1.1f * P(P_STRK) * (float)vel * (1.0f / 127.0f);
    for (j = 0; j < SK_N; j++) {
        float d = fm_fabsf((float)j - at) / w;
        v->v[j] = v->r0[j] = v->r1[j] = 0.0f;
        v->y[j] = j > 0 && j < SK_N - 1 && d < 1.0f ? s * (0.5f + 0.5f * fm_sin_turns(0.25f + 0.5f * d)) : 0.0f;
    }
    v->ph = 0.0f; v->inc = 0.0f; v->env = 0.0f; v->g = 1.0f; v->at = at; v->leash = P(P_LEASH);
    v->press = v->deep = v->prs = v->dp = 0.0f;
    v->vel = (float)vel * (1.0f / 127.0f); v->semi = (float)note;
    v->note = (uint8_t)note; v->ch = (uint8_t)ch; v->next = 0;
    v->age = ++ages;
    v->state = 1;
}
void sk_note_on(int ch, int note, int vel)
{
    int i, best = 0;
    float score = 1e9f;
    for (i = 0; i < sk_max; i++) {       /* a free voice, else the quietest let go, else the oldest held */
        sk_voice_t *v = &sk_v[i];
        float s = !v->state ? -1.0f : v->next ? 1e8f : v->state == 2 ? v->g * v->env : 1e6f - (float)(ages - v->age);
        if (s < score) { score = s; best = i; }
    }
    if (!sk_v[best].state) { start(&sk_v[best], ch, note, vel); return; }
    sk_v[best].next = 1;                 /* it fades for a block first */
    sk_v[best].nch = (uint8_t)ch; sk_v[best].nnote = (uint8_t)note; sk_v[best].nvel = (uint8_t)vel;
}
void sk_note_off(int ch, int note)
{
    int i;
    for (i = 0; i < SK_V; i++) {
        sk_voice_t *v = &sk_v[i];
        if (v->next && v->nch == ch && v->nnote == note) { v->next = 0; v->state = 2; }
        else if (v->state == 1 && !v->next && v->ch == ch && v->note == note) v->state = 2;
    }
}
void sk_all_off(int now)
{
    int i;
    for (i = 0; i < SK_V; i++) { sk_v[i].next = 0; if (sk_v[i].state) sk_v[i].state = now ? 0 : 2; }
}

/* ----------------------------------------------------------------------------------------- the string --- */
typedef struct { float K, un, h, lo, w, iw, f, soft; } coef_t;
static void step(sk_voice_t *v, const coef_t *c)
{
    float K, lo = c->lo, f, e = 0.0f, left, at, vb;
    int j;
    v->prs += ((v->state == 1 ? v->press : 0.0f) - v->prs) * 0.25f;            /* ~1.5 ms: MIDI's steps, not a filter */
    v->dp += (v->deep - v->dp) * 0.25f;
    K = fm_clampf(c->K + 0.4f * B(P_PT) * v->prs + 0.62f * B(P_DT) * v->dp * v->dp, 0.002f, 0.55f);
    f = v->prs * c->f;
    if (v->state == 2) lo += 0.0025f * (1.1f - P(P_REL));
    at = v->at = fm_clampf(2.0f + 59.0f * (P(P_POINT) + 0.5f * B(P_DP) * v->dp), 2.0f, 61.0f);
    v->leash = fm_clampf(P(P_LEASH) + B(P_DL) * v->dp, 0.0f, 1.0f);
    vb = 0.05f * v->prs;
    left = v->y[0];
    for (j = 1; j < SK_N - 1; j++) {                         /* left: the neighbour's place before it moved */
        float y = v->y[j], u = v->v[j], k = K * (1.0f + c->un * unevT[j]), a;
        if (k > 0.95f) k = 0.95f;
        a = k * (left - 2.0f * y + v->y[j + 1]) - 0.00002f * y - c->h * y * y * y - lo * u + 0.004f * (v->v[j - 1] - 2.0f * u + v->v[j + 1]);
        if (f > 0.0f) {
            float d = fm_fabsf((float)j - at) * c->iw;
            if (d < 1.0f) { float x = (vb - u) * 125.0f; a += f * (1.0f - d) * 2.0f * x / (1.0f + x * x); }
        }
        u += a;
        v->v[j] = u;
        left = y;
        y = fm_clampf(y + u, -3.0f, 3.0f);
        v->y[j] = y;
        e += fm_fabsf(y);
    }
    v->env += (e * (1.0f / (float)SK_N) - v->env) * 0.02f;
    for (j = 0; j < SK_N; j++) v->r0[j] = v->r1[j];
    if (c->soft > 0.0f)                                      /* high notes only: the finest wrinkles would alias */
        for (j = 1; j < SK_N - 1; j++) v->r1[j] = v->y[j] + c->soft * (0.5f * (v->y[j - 1] + v->y[j + 1]) - v->y[j]);
    else
        for (j = 1; j < SK_N - 1; j++) v->r1[j] = v->y[j];
}
static inline __attribute__((always_inline)) float look(const float *a, const float *b, float u, float m, float hard)
{
    int j = (int)u;
    float p, q;
    if (j > SK_N - 2) j = SK_N - 2;
    u -= (float)j;
    u = u * u * (3.0f - 2.0f * u);
    u = (u - 0.5f) * hard + 0.5f;                            /* EDGE: slopes to stairs */
    if (u < 0.0f) u = 0.0f; else if (u > 1.0f) u = 1.0f;
    p = a[j] + (a[j + 1] - a[j]) * u;
    q = b[j] + (b[j + 1] - b[j]) * u;
    return p + (q - p) * m;
}
static void voice(sk_voice_t *v, float *l, float *r)
{
    coef_t c;
    const float *pt = pathT[sk_p[P_PATH] & 3];
    float inc1 = 440.0f / FS * fm_exp2f((v->semi - 69.0f) * (1.0f / 12.0f)), inc, dinc, hard, top, sp = P(P_SPREAD), ph = v->ph, g = v->g, dg;
    int i, k;
    if (inc1 > 0.35f) inc1 = 0.35f;
    inc = v->inc > 0.0f ? v->inc : inc1;
    dinc = (inc1 - inc) * (1.0f / (float)SK_B);
    v->inc = inc1;
    c.K = 0.003f + 0.62f * P(P_TENS) * P(P_TENS);
    c.un = 0.95f * P(P_UNEV); c.h = 0.10f * P(P_HARD) * P(P_HARD); c.lo = 0.00012f + 0.006f * P(P_LOSS) * P(P_LOSS);
    c.w = 2.0f + 8.0f * P(P_WIDTH); c.iw = 1.0f / c.w; c.f = 0.018f * P(P_BOW);
    c.soft = fm_clampf(inc1 * 60.0f - 0.7f, 0.0f, 0.9f);     /* from about C5 up */
    hard = 1.0f + 14.0f * P(P_EDGE) * P(P_EDGE);
    top = 0.33f / (inc1 * 63.0f);                            /* a stair's riser takes a few samples at least */
    if (hard > top) hard = top < 1.0f ? 1.0f : top;
    dg = v->next ? -g * (1.0f / (float)SK_B) : v->state == 2 ? -g * 0.0006f * fm_exp2f(-6.0f * P(P_REL)) : 0.0f;
    for (k = 0; k < SK_B / 16; k++) {
        float lv, rest, m = 0.0f;
        step(v, &c);
        lv = v->leash * v->env * 2.2f; rest = 1.0f - 0.75f * v->leash;
        for (i = 0; i < 16; i++) {
            float x = ph * 256.0f, u, a, b, s;
            int n = (int)x;
            x -= (float)n;
            m += 1.0f / 16.0f;
            u = (pt[n] + (pt[n + 1] - pt[n]) * x) * (float)(SK_N - 1);
            a = look(v->r0, v->r1, u, m, hard) * rest;
            b = look(v->r0, v->r1, (float)(SK_N - 1) - u, m, hard) * rest;
            s = lv > 0.0f ? lv * (leashT[n] + (leashT[n + 1] - leashT[n]) * x) : 0.0f;
            g += dg;
            *l++ += (s + a) * g;
            *r++ += (s + a + (b - a) * sp) * g;
            inc += dinc;
            ph += inc;
            if (ph >= 1.0f) ph -= 1.0f;
        }
    }
    v->ph = ph; v->g = g;
    if (v->next) start(v, v->nch, v->nnote, v->nvel);
    else if (v->state == 2 && (g < 0.001f || g * v->env < 0.00004f)) v->state = 0;
}

/* ------------------------------------------------------------------------------------------ the room --- */
static float d0[1433] PLAT_POOL, d1[1901] PLAT_POOL, d2[2473] PLAT_POOL, d3[3119] PLAT_POOL;
void sk_render(float *l, float *r)
{
    static float dl, dr, z0, z1, z2, z3;
    static uint32_t w0, w1, w2, w3;
    float wet = P(P_ROOM), fb = 0.55f + 0.42f * P(P_DECAY), lev = 1.1f * P(P_LEVEL);
    int i;
    for (i = 0; i < SK_B; i++) l[i] = r[i] = 0.0f;
    for (i = 0; i < SK_V; i++) if (sk_v[i].state) voice(&sk_v[i], l, r);
    for (i = 0; i < SK_B; i++) {
        float x, s;
        dl += 0.003f * (l[i] - dl) + 1e-18f; dr += 0.003f * (r[i] - dr) + 1e-18f;
        l[i] = (l[i] - dl) * lev; r[i] = (r[i] - dr) * lev;
        x = (l[i] + r[i]) * 0.2f + 1e-18f;
        z0 += 0.6f * (d0[w0] - z0); z1 += 0.6f * (d1[w1] - z1); z2 += 0.6f * (d2[w2] - z2); z3 += 0.6f * (d3[w3] - z3);
        s = 0.5f * (z0 + z1 + z2 + z3);
        d0[w0] = x + (z0 - s) * fb; d1[w1] = x + (z1 - s) * fb; d2[w2] = x + (z2 - s) * fb; d3[w3] = x + (z3 - s) * fb;
        if (++w0 >= 1433u) w0 = 0;
        if (++w1 >= 1901u) w1 = 0;
        if (++w2 >= 2473u) w2 = 0;
        if (++w3 >= 3119u) w3 = 0;
        l[i] += wet * (z0 - z2); r[i] += wet * (z1 - z3);
    }
}
