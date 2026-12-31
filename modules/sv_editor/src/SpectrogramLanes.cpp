#include "sv/editor/SpectrogramLanes.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sv::editor {

dsp::SpectrumSettings displaySpectrumSettings (const SpectroRequest& r)
{
    dsp::SpectrumSettings s;
    s.fftSize = 2048;
    s.maxFftSize = 8192;
    s.maxFramesPerColumn = 1;
    s.bands = std::max (1, r.bands);
    s.minHz = r.minHz;
    s.channel = r.channel;
    return s;
}

namespace {
std::vector<double> logEdges (double minHz, double nyquist, int bands)
{
    std::vector<double> e ((std::size_t) bands + 1);
    for (int k = 0; k <= bands; ++k) e[(std::size_t) k] = minHz * std::pow (nyquist / minHz, (double) k / bands);
    return e;
}
} // namespace

SpectroLane computeSpectroLane (const SpectroSide& side, const SpectroRequest& r)
{
    SpectroLane out;
    out.columns = std::max (0, r.columns);
    out.bands = std::max (0, r.bands);
    out.viewStart = r.viewStart;
    out.viewEnd = r.viewEnd;
    out.db.assign ((std::size_t) out.columns * (std::size_t) out.bands, spectroFloorDb);
    if (! side.pcm || side.pcm->channels.empty() || out.columns == 0 || out.bands == 0 || r.viewEnd <= r.viewStart) return out;
    const auto& pcm = *side.pcm;
    const double rate = pcm.sampleRate;
    out.bandEdgesHz = logEdges (r.minHz, rate / 2.0, out.bands);
    std::vector<const float*> ptrs;
    for (const auto& c : pcm.channels) ptrs.push_back (c.data());
    const dsp::PlanarView v { ptrs.data(), (int) ptrs.size(), pcm.frames() };
    auto settings = displaySpectrumSettings (r);
    if (settings.channel >= v.numChannels) settings.channel = -1;

    // the part of the view the audio covers, on the source timeline
    const double s0 = r.viewStart, s1 = r.viewEnd, perColumn = (s1 - s0) / out.columns;
    const double lo = side.identity ? 0.0 : (double) side.regionStart;
    const double hi = side.identity ? (double) pcm.frames() : (double) side.regionEnd;
    const double c0 = std::max (s0, lo), c1 = std::min (s1, hi);
    if (c1 <= c0) return out;
    const int ca = std::clamp ((int) std::floor ((c0 - s0) / perColumn), 0, out.columns);
    const int cb = std::clamp ((int) std::ceil ((c1 - s0) / perColumn), ca, out.columns);
    if (cb <= ca) return out;
    const double a = std::max (c0, s0 + ca * perColumn), b = std::min (c1, s0 + cb * perColumn);
    if (! side.identity && ! side.slices.empty())
    {   // slice by slice: each run of columns whose middles lie in what is heard of one slice, from that slice's own place in the render
        const auto pieceAt = [&] (int column) -> const render::SlicePlace*
        {
            const double s = s0 + (column + 0.5) * perColumn;
            const auto next = std::upper_bound (side.slices.begin(), side.slices.end(), s, [] (double v, const render::SlicePlace& p) { return v < (double) p.source; });
            if (next == side.slices.begin()) return nullptr;
            const auto& p = *std::prev (next);
            return s < (double) (p.source + std::min (p.material, p.slot)) ? &p : nullptr;
        };
        for (int c = ca; c < cb;)
        {
            const auto* p = pieceAt (c);
            int e = c + 1;
            while (e < cb && pieceAt (e) == p) ++e;
            if (p != nullptr)
            {
                const auto place = [&] (double s) { return (double) p->output + std::clamp (s - (double) p->source, 0.0, (double) std::min (p->material, p->slot)); };
                const auto from = std::clamp<std::int64_t> ((std::int64_t) std::floor (place (s0 + c * perColumn)), 0, pcm.frames());
                const auto to = std::clamp<std::int64_t> ((std::int64_t) std::ceil (place (s0 + e * perColumn)), from, pcm.frames());
                if (to > from)
                {
                    const auto sg = dsp::spectrogram (v, rate, from, to, e - c, settings);
                    out.fftsComputed += sg.fftsComputed;
                    if (sg.columns == e - c && sg.bands == out.bands)
                    {
                        if (! sg.bandEdgesHz.empty()) out.bandEdgesHz = sg.bandEdgesHz;
                        std::copy (sg.db.begin(), sg.db.end(), out.db.begin() + (std::ptrdiff_t) c * out.bands);
                    }
                }
            }
            c = e;
        }
        return out;
    }
    // source frames to the audio's frames (the processed render: offset into the region / ratio, reversed or not)
    auto toAudio = [&] (double s)
    {
        if (side.identity) return s;
        return side.reversed ? ((double) side.regionEnd - s) / side.ratio : (s - (double) side.regionStart) / side.ratio;
    };
    double a0 = toAudio (a), a1 = toAudio (b);
    if (a0 > a1) std::swap (a0, a1);
    const auto A0 = std::clamp<std::int64_t> ((std::int64_t) std::floor (a0), 0, pcm.frames());
    const auto A1 = std::clamp<std::int64_t> ((std::int64_t) std::ceil (a1), A0, pcm.frames());
    if (A1 <= A0) return out;
    const int n = cb - ca;
    const auto sg = dsp::spectrogram (v, rate, A0, A1, n, settings);
    out.fftsComputed = sg.fftsComputed;
    if (sg.columns != n || sg.bands != out.bands) return out;
    if (! sg.bandEdgesHz.empty()) out.bandEdgesHz = sg.bandEdgesHz;
    for (int j = 0; j < n; ++j)
    {
        const int from = side.reversed && ! side.identity ? n - 1 - j : j;   // a reversed region runs backwards in the audio
        std::copy_n (sg.db.begin() + (std::ptrdiff_t) from * out.bands, out.bands, out.db.begin() + (std::ptrdiff_t) (ca + j) * out.bands);
    }
    return out;
}

std::string spectroKey (const SpectroSide& side, const SpectroRequest& r)
{
    char buf[256];
    std::snprintf (buf, sizeof buf, "|%s|display/1|%.3f-%.3f|%dx%d|ch%d|%.3f", dsp::spectrumMethodVersion, r.viewStart, r.viewEnd, r.columns, r.bands,
                   r.channel, r.minHz);
    return side.key + buf;
}

int spectroSizeClass (int n, int lo, int hi)
{
    int c = 1;
    while (c < n && c < hi) c <<= 1;
    return std::clamp (c, lo, hi);
}

float spectroUnit (float db)
{
    if (! (db > spectroFloorDb)) return 0.0f;
    return std::min (1.0f, (db - spectroFloorDb) / (spectroTopDb - spectroFloorDb));
}

double spectroAxisPosition (double hz, double minHz, double maxHz)
{
    return std::log (hz / minHz) / std::log (maxHz / minHz);
}

} // namespace sv::editor
