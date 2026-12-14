#pragma once
// Partials of a segment, shared by the octave check, the polyphony check and the root-note refinement: C++
// port of pitch.partials, _near and explained in prototypes/ai-dsp/svproto/pitch.py. Stream D, phase-4/ai-dsp.
// A Hann-windowed spectrum zero-padded to max(2^15, the next power of two >= 4 x the segment), its peaks above
// -40 dB re the strongest between 20 Hz and min(5 kHz, 0.45 fs), magnitudes normalised to the strongest = 1.
// Not for the audio thread (allocates).
#include <vector>

namespace sv::analysis::ml {

struct Partials
{
    std::vector<double> f, a;     // Hz, linear magnitude (strongest = 1)
    double resolutionHz = 0;      // 2 fs / length (fs / length when there are no partials)
};

Partials partialsOf (const std::vector<double>& segment, double sampleRate);
/** 2^(30/1200) - 1: the 30-cent tolerance as a frequency factor. */
double centsFactor30();
/** Magnitude of the strongest partial within 30 cents (or 1.5 analysis bins) of target; 0 if none. */
double nearMagnitude (const Partials& P, double target);
/** Fraction of partial energy within 30 cents (or 1.5 bins) of a harmonic (h >= 1) of f0. */
double explainedBy (const Partials& P, double f0);
/** The same with a tolerance of `cents` (pitch.explained(P, f0, cents_tol)). */
double explainedBy (const Partials& P, double f0, double cents);
/** root-note/0.5.0: geometric over arithmetic mean of the power spectrum (the partials' spectrum) from 20 Hz to
    min(5 kHz, 0.45 fs) (pitch.spectral_flatness). */
double spectralFlatness (const std::vector<double>& segment, double sampleRate);
/** root-note/0.5.0: the energy-weighted mean log-frequency of the partials from the lowest strong partial (within
    20 dB of the strongest, from 25 Hz) to 120 cents above it; a negative value without a strong partial
    (pitch.series_centre). */
double seriesCentre (const Partials& P);

} // namespace sv::analysis::ml
