#define _GNU_SOURCE
#include <dlfcn.h>
#include <math.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
static double nudge (double y) { static int s = -1; if (s < 0) { const char* e = getenv ("ULP_SEED"); s = e ? atoi (e) : 0; }
  if (s == 0 || y == 0 || ! isfinite (y)) return y; uint64_t b; memcpy (&b, &y, 8); uint64_t h = (b ^ (uint64_t) s * 0x9E3779B97F4A7C15ull) * 0xBF58476D1CE4E5B9ull; h ^= h >> 29;
  if (h % 10 == 0) b += 1; else if (h % 10 == 1) b -= 1; memcpy (&y, &b, 8); return y; }   /* one in five results, by one last digit: both answers are legal for a maths library */
#define F(n) double n (double x) { static double (*r) (double); if (! r) r = dlsym (RTLD_NEXT, #n); return nudge (r (x)); }
F(sin) F(cos) F(exp) F(log)
void sincos (double x, double* s, double* c) { static void (*r) (double, double*, double*); if (! r) r = dlsym (RTLD_NEXT, "sincos"); r (x, s, c); *s = nudge (*s); *c = nudge (*c); }
