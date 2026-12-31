#include "sv/editor/LoudnessText.h"
#include "sv/editor/EditorController.h"
#include "sv/recipe/RecipeIO.h"
#include <cmath>
#include <cstdio>

namespace sv::editor {

namespace { const std::string minus = "\xe2\x88\x92"; }

std::string soundName (const recipe::Recipe& r) { return "edit " + recipe::recipeHash (r); }

std::string decibels (double v, bool plus)
{
    char b[32];
    std::snprintf (b, sizeof b, "%.1f", std::abs (v));
    const std::string n = b;
    return (n == "0.0" ? "" : v < 0 ? minus : plus ? "+" : "") + n;
}

std::string excess (double peak)
{
    const double dB = render::levelDb (peak);
    return dB < 0.1 ? "under 0.1 dB" : decibels (dB) + " dB";
}

LoudLine peakLine (const Headroom& h, bool original)
{
    using L = LoudLine::Look;
    const std::string who = original ? "original" : "edit";
    const std::string what = original ? "The highest sample of the original, as it was read (sample peak)." : "The highest sample of the finished edit, after Gain and Normalise (sample peak).";
    LoudLine l;
    if (original) l.note = "Original";
    switch (h.state())
    {
        case Headroom::State::nothing:
        case Headroom::State::measuring: l.text = "Peak: measuring\xe2\x80\xa6"; l.tooltip = "The sound of this " + who + " is being made and measured."; break;
        case Headroom::State::failed: l.text = "Peak not known"; l.tooltip = "It does not play: " + h.reason() + "."; break;
        case Headroom::State::silent: l.look = L::plain; l.text = "Silent"; l.tooltip = "Every sample is zero, so there is no peak in dB."; break;
        case Headroom::State::fits: l.look = L::plain; l.text = "Peak " + decibels (render::levelDb (h.report()->peak)) + " dBFS"; l.tooltip = what; break;
        case Headroom::State::over:
        {
            l.look = L::warning;
            const bool tiny = render::levelDb (h.report()->peak) < 0.1;
            l.text = "Over by " + excess (h.report()->peak);
            l.button = tiny ? "" : "Details";            // no room beside "under 0.1 dB": the line itself opens them
            l.note.clear();
            l.details = true;
            l.tooltip = "The " + who + " exceeds full scale. It may clip or distort, depending on the device and the gain. Click for the numbers.";
            break;
        }
    }
    return l;
}

LoudLine outputLine (const engine::OutputReport& r)
{
    using L = LoudLine::Look;
    if (r.over > 0)
        return { L::warning, "Output over 0 dBFS", "Clear", {}, "At least one sample left the app over full scale, after the volume. It stays until Clear. Whether your device clipped is not measured.", false };
    if (r.notFinite > 0)
        return { L::quiet, "Output not known", "Clear", {}, "Something that is not a number was put out. It counts neither as quiet nor as loud.", false };
    if (! (r.peak > 0)) return { L::quiet, "Output: nothing played yet", {}, {}, "Nothing was measured since the start or the last Clear.", false };
    return { L::plain, "Output not over 0 dBFS", {}, {}, "Everything this app sent out since the start or the last Clear, after the volume (sample peak).", false };
}

LoudDetails loudDetails (const Headroom& h, double rate, int channels)
{
    LoudDetails d;
    if (h.state() != Headroom::State::over) return d;
    const auto& r = *h.report();
    d.title = "Output exceeds full scale by " + excess (r.peak);
    const double s = rate > 0 ? (double) r.frame / rate : 0;
    char at[32];
    std::snprintf (at, sizeof at, "%d:%06.3f", (int) (s / 60), s - 60.0 * (int) (s / 60));
    const auto dB = render::levelDb (r.peak);
    const std::string side = channels == 1 ? "" : r.channel == 0 ? "left" : r.channel == 1 ? "right" : "channel " + std::to_string (r.channel + 1);
    d.rows.push_back ({ "Highest value", "**" + (dB < 0.1 ? std::string ("under +0.1") : decibels (dB, true)) + " dBFS** (sample peak)" + (side.empty() ? "" : ", " + side) + ", at " + at });
    const auto n = [] (std::int64_t v) { return groupedNumber (v) + (v == 1 ? " sample" : " samples"); };
    if (r.clipped16 == r.clipped24) d.rows.push_back ({ "16- or 24-bit file", "**" + n (r.clipped16) + " would clip** (no dither)" });
    else
    {
        d.rows.push_back ({ "16-bit file", "**" + n (r.clipped16) + " would clip** (no dither)" });
        d.rows.push_back ({ "24-bit file", "**" + n (r.clipped24) + " would clip** (no dither)" });
    }
    d.rows.push_back ({ "32-bit float file", "**keeps every value**" });
    return d;
}

LoudQuestion loudQuestion (const engine::ClipLevel& l, const Fit* fit)
{
    LoudQuestion q;
    q.title = "This is " + excess (l.peak) + " over full scale";
    q.says = "The output exceeds full scale. It may clip or distort, depending on the device and the gain.";
    q.advice = "Turn your volume down before you play it.";
    if (fit == nullptr) { if (l.original) q.fit = "This is the original. Sonic Vault does not change it."; return q; }
    q.canFit = fit->ok();
    q.fit = fit->ok() ? "Turn Down to Fit sets Gain to " + decibels (fit->gainDb, true) + " dB. That is one step, and Undo takes it back." : fit->why;
    return q;
}

} // namespace sv::editor
