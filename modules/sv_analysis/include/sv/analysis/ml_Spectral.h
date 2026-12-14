#pragma once
// Spectral building blocks for Stream D's DSP methods (tempo, key, octave check). Stream D, phase-4/ai-dsp.
//
// These reproduce, in double precision, the operations of the Python reference implementation
// (prototypes/ai-dsp/svproto: NumPy and SciPy), so the C++ ports can be compared with it for parity:
// symmetric Hann window (np.hanning), framing with end padding, magnitude spectra, interpolated peaks,
// SciPy's resample_poly (Kaiser-windowed FIR, beta 5, the same padding and alignment), median filtering
// with 'nearest' edges (scipy.ndimage.median_filter), SciPy's find_peaks (height and distance) and NumPy's
// linear percentile. The FFT is our own radix-2 implementation (no third-party code).
// Not for the audio thread: everything here allocates.
#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace sv::analysis::ml {

/** In-place radix-2 complex FFT; size must be a power of two. inverse = true computes the unnormalised
    inverse (divide by size yourself). */
void fft (std::vector<std::complex<double>>& a, bool inverse = false);

/** |rfft(x zero-padded to nfft)|, nfft a power of two >= x.size(); nfft / 2 + 1 values. */
std::vector<double> rfftMagnitude (const std::vector<double>& x, std::size_t nfft);

std::size_t nextPowerOfTwo (std::size_t n);

/** Bin spacing of np.fft.rfftfreq(nfft, 1 / sampleRate): 1 / (nfft * (1 / sampleRate)), computed the same way. */
double rfftBinHz (std::size_t nfft, double sampleRate);

/** Python's float modulo (the result takes the sign of the divisor). */
double pyMod (double a, double b);

/** np.hanning(n): 0.5 - 0.5 cos(2 pi k / (n - 1)). */
std::vector<double> hann (std::size_t n);

/** Magnitude spectrogram, row-major frames x (n / 2 + 1): Hann window of n, frames every hop, the signal
    zero-padded at the end so the last samples are covered (svproto.spectral.frames / stft_mag). */
struct Spectrogram
{
    std::size_t frames = 0, bins = 0;
    std::vector<double> mag;
    double& at (std::size_t t, std::size_t k) { return mag[t * bins + k]; }
    double at (std::size_t t, std::size_t k) const { return mag[t * bins + k]; }
};
Spectrogram stftMagnitude (const std::vector<double>& x, std::size_t n, std::size_t hop);

struct Peak { double hz = 0, mag = 0; };
/** Local maxima of a magnitude spectrum at or above floorDb re its largest value, with parabolic
    interpolation in log magnitude; only those with fmin <= frequency <= fmax. Sorted by frequency.
    binHz = frequency step between bins (bin k is at k * binHz). */
std::vector<Peak> peaks (const double* mag, std::size_t bins, double binHz, double floorDb, double fmin, double fmax);

/** np.sum of a contiguous 1-D float64 array, bit for bit: NumPy's pairwise summation (blocks of up to 128
    values summed with 8 accumulators, larger arrays split in two). */
double npSum (const double* a, std::size_t n);
/** RMS level in dBFS; -infinity for silence or an empty signal. */
double rmsDb (const std::vector<double>& x);

/** scipy.signal.resample_poly(x, up, down) with its default window ('kaiser', 5.0) and zero padding.
    up and down are reduced by their gcd first. */
std::vector<double> resamplePoly (const std::vector<double>& x, int up, int down);
/** Resamples to targetRate when sampleRate differs (integer rates); otherwise returns x. */
std::vector<double> resampleTo (const std::vector<double>& x, double sampleRate, int targetRate);

/** Soft harmonic mask H^2 / (H^2 + P^2 + 1e-30) of median-filtering HPSS (Fitzgerald 2010): H = median over
    timeKernel frames, P = median over freqKernel bins, both with 'nearest' edges. Same shape as s.mag. */
std::vector<double> hpssHarmonicMask (const Spectrogram& s, int timeKernel, int freqKernel);

/** The percussive mask P^2 / (H^2 + P^2 + 1e-30) of the same separation (tempo/0.5.0). */
std::vector<double> hpssPercussiveMask (const Spectrogram& s, int timeKernel, int freqKernel);

/** NumPy percentile with linear interpolation. */
double percentileLinear (std::vector<double> v, double q);

/** scipy.signal.find_peaks(x, height = minHeight, distance = distance): indices of the peaks kept. */
std::vector<std::size_t> findPeaks (const std::vector<double>& x, double minHeight, std::size_t distance);

/** Linear interpolation r[lag]; 0 outside [0, size - 1). */
double interpolate (const std::vector<double>& r, double lag);

} // namespace sv::analysis::ml
