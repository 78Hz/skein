/* SPDX-License-Identifier: MPL-2.0 */
/* SKEIN's engine alone, measured: that it stays wild when let off, in tune on the leash, and safe. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "skein.h"
#define FS 44117.6
static float L[2000000], R[2000000];
static int fails;
#define CHECK(c, ...) do { int ok_ = (c); fails += !ok_; printf(ok_ ? "ok    " : "FAIL  "); printf(__VA_ARGS__); puts(""); } while (0)
static void sound(int n) { memset(sk_v, 0, sizeof sk_v); sk_init(); memcpy(sk_p, sk_factory[n].p, SK_NP); }
static int run(int at, double sec, float p, float d, float bend)
{
    int b, i;
    for (b = 0; b < (int)(sec * FS / SK_B); b++, at += SK_B) {
        for (i = 0; i < SK_V; i++) if (sk_v[i].state == 1) { sk_v[i].press = p; sk_v[i].deep = d; sk_v[i].semi = sk_v[i].note + bend; }
        sk_render(L + at, R + at);
    }
    return at;
}
static double mag(int a, int n, double hz)
{
    double c = 0, s = 0; int i;
    for (i = 0; i < n; i++) { double w = .42 - .5 * cos(2 * M_PI * i / n) + .08 * cos(4 * M_PI * i / n), p = 2 * M_PI * hz * i / FS; c += w * L[a + i] * cos(p); s += w * L[a + i] * sin(p); }
    return c * c + s * s;
}
static double off(int a, double f0)      /* the energy between the harmonics, below 12 of them, % */
{
    double in = 0, all = 0, f;
    for (f = 40; f < 12.5 * f0; f += 1) { double m = mag(a, 44100, f), k = floor(f / f0 + .5); all += m; if (k > 0 && fabs(f - k * f0) < 5) in += m; }
    return 100 * (1 - in / all);
}
static double rms(int a, int b) { double s = 0; int i; for (i = a; i < b; i++) s += L[i] * L[i]; return sqrt(s / (b - a)); }
int main(void)
{
    int n, a, e, i;
    double f0 = 110;
    for (n = 0; n < SK_FACTORY; n++) {
        double pk = 0, r1, r2, w; int t;
        sound(n); sk_note_on(1, 45, 100); a = run(0, 1, 0, 0, 0); r1 = rms(1000, 20000); e = run(a, 3, .7f, 0, 0); r2 = rms(a + 44100, e);
        w = off(e - 50000, f0); sk_note_off(1, 45); a = run(e, 20, 0, 0, 0); for (i = 0; i < a; i++) pk = fmax(pk, fabs(L[i]));
        t = sk_v[0].state;
        CHECK(isfinite(pk) && pk > .08 && pk < 3 && !t, "%-11s struck %.3f  pressed %.3f  peak %.2f  between harmonics %3.0f %%%s", sk_factory[n].name, r1, r2, pk, w, t ? "  STILL SOUNDING" : "");
    }
    sound(0); sk_note_on(1, 45, 100); a = run(0, 1, .7f, 0, 0); run(a, 2, .7f, 0, 0);
    { double w = off(a, f0); CHECK(w > 80, "off the leash: %.0f %% between the harmonics", w); }
    for (n = 0; n < 4; n++) {            /* the leash: struck and bowed, four registers, bent a semitone */
        static const int N[4] = {33, 45, 57, 69}; int bow;
        for (bow = 0; bow < 2; bow++) {
            double w, g = 440 * pow(2, (N[n] + 1 - 69) / 12.), b = 0, bf = 0, f;
            sound(0); sk_p[P_LEASH] = 99; sk_note_on(1, N[n], 100); a = run(0, 1, bow * .7f, 0, 1); run(a, 2.5, bow * .7f, 0, 1);
            w = off(a, g); for (f = g * .97; f < g * 1.03; f += g * .0002) { double m = mag(a, 80000, f); if (m > b) b = m, bf = f; }
            CHECK(w < 8 && fabs(1200 * log2(bf / g)) < 4, "leashed %3.0f Hz, %s: %.1f %% between, %+.1f cents", g, bow ? "bowed " : "struck", w, 1200 * log2(bf / g));
        }
    }
    for (n = 0; n < 4; n++) {            /* every knob at its ends, six voices, full touch */
        double pk = 0; sound(0); for (i = 0; i < SK_NP; i++) sk_p[i] = i == P_PATH ? n : (n & 1) ^ (i & 1 && n > 1) ? 99 : 1;
        for (i = 0; i < 6; i++) sk_note_on(1 + i, 30 + 14 * i, 127);
        e = run(0, 15, 1, 1, 0); for (i = 0; i < e; i++) pk = fmax(pk, fabs(L[i])); CHECK(isfinite(pk) && pk < 20, "extremes %d, six voices: peak %.1f", n, pk); }
    return fails != 0;
}
