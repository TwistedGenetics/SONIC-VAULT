// Runs Paula's Revenge cyclicStretch on fixed inputs and prints raw float output. Not part of the product.
#include "TimeStretch.h"
#include <cstdio>
#include <cstdlib>
#include <string>
int main (int c, char** v)   // in.f32 channels mode ratio cycle rate out.f32
{
    FILE* f = fopen (v[1], "rb"); int nc = atoi (v[2]); std::vector<float> x; float b; while (fread (&b, 4, 1, f) == 1) x.push_back (b); fclose (f);
    std::vector<std::vector<float>> ch ((size_t) nc); for (size_t i = 0; i < x.size(); ++i) ch[i % (size_t) nc].push_back (x[i]);
    prv::StretchSettings s; s.mode = (prv::StretchSettings::Mode) atoi (v[3]); s.timeFactor = atof (v[4]); s.cycleLength = atoi (v[5]); s.sampleRate = atof (v[6]);
    auto y = prv::cyclicStretch (ch, s); f = fopen (v[7], "wb"); for (size_t i = 0; i < y[0].size(); ++i) for (auto& q : y) fwrite (&q[i], 4, 1, f); fclose (f);
}
