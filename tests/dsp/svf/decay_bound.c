/* How long the recursion of SPEC-SVF-1 section 3 takes until every state is exactly 0 after a sound. A check of the SPECIFICATION
   (addendum 1), written before the product and sharing nothing with it.
     cc -O2 -ffp-contract=off -o decay_bound decay_bound.c -lm && ./decay_bound
   10 s of full-scale noise, and of a full-scale square wave at the cut-off, then silence. One line for each rate and cut-off:
   the slowest case, the bound of the addendum, and the largest share of the bound that any case used. Exit 1 when one is over it. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#define PI 3.14159265358979323846
typedef struct { double a1, a2, a3, k, g, s1, s2; } S;
static double limit;
static S make (double fc, double q, double fs)
{ S s; s.g = tan (PI * fc / fs); s.k = 1 / q; s.a1 = 1 / (1 + s.g * (s.g + s.k)); s.a2 = s.g * s.a1; s.a3 = s.g * s.a2; s.s1 = s.s2 = 0; return s; }
static double step (S* s, double x, int mode)
{
    double v3 = x - s->s2, v1 = s->a1 * s->s1 + s->a2 * v3, v2 = s->s2 + s->a2 * s->s1 + s->a3 * v3, y;
    s->s1 = 2 * v1 - s->s1; s->s2 = 2 * v2 - s->s2;
    if (fabs (s->s1) < limit) s->s1 = 0;
    if (fabs (s->s2) < limit) s->s2 = 0;
    y = mode == 0 ? v2 : mode == 1 ? (x - s->k * v1) - v2 : mode == 2 ? s->k * v1 : x - s->k * v1;
    return fabs (y) < limit ? 0 : y;
}
/* nepers per frame at which a stage's swing falls: the slower pole of the bilinear transform */
static double fall (const S* s)
{
    double g = s->g, k = s->k;
    if (k < 2) return -.5 * log ((1 + g * g - g * k) / (1 + g * g + g * k));
    double w = (k - sqrt (k * k - 4)) / 2, p = (1 - g * w) / (1 + g * w), p2 = (1 - g / w) / (1 + g / w);
    return -log (fmax (fabs (p), fabs (p2)));
}
/* the bound, frames: 100 nepers of the slowest stage, and for each stage the time its second state needs from 2^-100 / (2 a2) to 2^-100 alone */
static double bound (const S* s, int n)
{
    double d = 1e9, b = 0; int i;
    for (i = 0; i < n; ++i) { d = fmin (d, fall (s + i)); b += fmax (0, -log (2 * s[i].a2)) / -log (fabs (1 - 2 * s[i].a3)); }
    return 100 / d + b + 16;
}
int main (void)
{
    static const double rates[] = { 8000, 44100, 48000, 96000, 192000 }, rs[] = { 0, 0.0939509, 0.25, 0.5, 0.75, 1 };
    static const char* names[] = { "low", "high", "band", "notch" };
    const double qa = 1 / (2 * cos (PI / 8)), narrow = sqrt (sqrt (2) - 1); int a, c, m, sl, i, sig, bad = 0; limit = pow (2, -100);
    for (a = 0; a < 5; ++a)
    {
        const double fs = rates[a], top = fmin (30000, .45 * fs), cs[] = { 20, 100, 1000, 8000, top };
        for (c = 0; c < 5; ++c)
        {
            double worst = 0, share = 0, longest = 0; char what[80] = "";
            if (c < 4 && cs[c] >= top) continue;
            for (m = 0; m < 4; ++m) for (sl = 1; sl <= 2; ++sl) for (i = 0; i < 6; ++i) for (sig = 0; sig < 2; ++sig)
            {
                const double q = .5 * pow (40, rs[i]), fc = cs[c]; S s[2]; long n, len = (long) (10 * fs), t; unsigned long long x = 6909; double b;
                if (sl == 1) { if (m) continue; s[0] = make (fc, q, fs); }     /* one stage: its states do not depend on the shape */
                else if (m < 2) { s[0] = make (fc, qa, fs); s[1] = make (fc, q / qa, fs); }
                else s[0] = s[1] = make (fc, m == 2 ? q * narrow : q / narrow, fs);
                b = bound (s, sl);
                for (n = 0; n < len; ++n)
                {
                    double v;
                    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
                    v = sig ? (fmod (fc * (n + .5) / fs, 1) < .5 ? 1 : -1) : (double) (x >> 12) / 2251799813685248.0 - 1;
                    v = step (s, v, m); if (sl == 2) step (s + 1, v, m);
                }
                for (t = 0; t < 2 * b + 1e6 && (s[0].s1 != 0 || s[0].s2 != 0 || (sl == 2 && (s[1].s1 != 0 || s[1].s2 != 0))); ++t)
                { double v = step (s, 0, m); if (sl == 2) step (s + 1, v, m); }
                bad += t > b; share = fmax (share, t / b); longest = fmax (longest, b);
                if (t > worst) { worst = t; sprintf (what, "%s %d, r %g, %s", sl == 1 ? "one stage" : names[m], 12 * sl, rs[i], sig ? "square" : "noise"); }
            }
            printf ("%6.0f Hz, cut-off %7.0f: slowest %8.2f s (%s); longest bound %8.2f s; at most %.2f of its bound\n", fs, cs[c], worst / fs, what, longest / fs, share); fflush (stdout);
        }
    }
    printf ("%d over the bound\n", bad); return bad > 0;
}
