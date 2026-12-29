// KEPT COPY, do not edit: modules/sv_recipe/src/EnumNames.h of commit 6b1e3487 (recipe schema 1.0), made by tools/make_compat10.py.
#pragma once
// Schema names of the recipe enumerations, indexed by the enumerator's value (internal).
#include "compat10/Recipe.h"
#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace sv::recipe10::detail {

template <typename E> struct Names;
template <> struct Names<Curve> { static constexpr std::array<std::string_view, 5> v { "linear", "equal_power", "exponential", "logarithmic", "s_curve" }; };
template <> struct Names<ChannelMode> { static constexpr std::array<std::string_view, 8> v { "preserve", "mono_sum", "left", "right", "swap", "mid", "side", "mono_to_stereo" }; };
template <> struct Names<RootSource> { static constexpr std::array<std::string_view, 4> v { "detected", "embedded", "filename", "user" }; };
template <> struct Names<PitchMode> { static constexpr std::array<std::string_view, 3> v { "repitch", "shift", "shift_formant" }; };
template <> struct Names<TimeMode> { static constexpr std::array<std::string_view, 4> v { "none", "ratio", "bpm_sync", "fit_frames" }; };
template <> struct Names<TimeAlgorithm> { static constexpr std::array<std::string_view, 5> v { "transparent", "akai_classic", "akai_revised", "akai_hard", "akaizer" }; };
template <> struct Names<LoopMode> { static constexpr std::array<std::string_view, 2> v { "forward", "ping_pong" }; };
template <> struct Names<NormaliseMode> { static constexpr std::array<std::string_view, 4> v { "none", "peak", "true_peak", "loudness" }; };
template <> struct Names<FilterShape> { static constexpr std::array<std::string_view, 4> v { "highpass", "lowpass", "bandpass", "notch" }; };
template <> struct Names<EqBandKind> { static constexpr std::array<std::string_view, 5> v { "peak", "low_shelf", "high_shelf", "highpass", "lowpass" }; };
template <> struct Names<EqPhase> { static constexpr std::array<std::string_view, 2> v { "minimum", "linear" }; };
template <> struct Names<Detector> { static constexpr std::array<std::string_view, 2> v { "peak", "rms" }; };
template <> struct Names<SaturationModel> { static constexpr std::array<std::string_view, 5> v { "tanh", "tape", "tube", "diode", "fold" }; };
template <> struct Names<SamplerMachine> { static constexpr std::array<std::string_view, 5> v { "sp1200", "mpc60", "s950", "s1000", "amiga" }; };

template <typename E>
std::string_view name (E e) { return Names<E>::v[(std::size_t) e]; }

template <typename E>
std::optional<E> fromName (std::string_view s)
{
    for (std::size_t i = 0; i < Names<E>::v.size(); ++i)
        if (Names<E>::v[i] == s) return (E) i;
    return std::nullopt;
}

/** Effect "type" names in the order of the EffectParams alternatives. */
inline constexpr std::array<std::string_view, 8> effectTypes { "filter", "eq", "compressor", "saturation", "soft_clip",
                                                                "transient_shaper", "stereo_width", "vintage_sampler" };

} // namespace sv::recipe10::detail
