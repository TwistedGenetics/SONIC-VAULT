#include "SimilarPanel.h"
#include "Theme.h"
#include "Widgets.h"
#include "sv/db/Database.h"
#include "sv/core/Util.h"
#include "sv/library/SamplePaths.h"
#include <cmath>

namespace sv::gui {

namespace svc = similarity::service;
using similarity::Classification;
using similarity::PairDecision;

namespace {

/** The approved screen's "Compare by" chips, in its order. Only the two that exist in this build can be chosen. */
struct Chip { const char* text; std::optional<svc::CompareBy> mode; const char* why; };
const Chip chips[] = {
    { "Overall", std::nullopt, "Overall similarity needs an audio embedding model. None is chosen yet (decision D-13), so it is not available." },
    { "Timbre", std::nullopt, "Not available in this build." },
    { "Spectral", svc::CompareBy::spectral, nullptr },
    { "Transient", std::nullopt, "Not available in this build." },
    { "Envelope", std::nullopt, "Not available in this build." },
    { "Tonal", std::nullopt, "Not available in this build." },
    { "Rhythmic", std::nullopt, "Not available in this build." },
    { "Pitch-independent", svc::CompareBy::pitchIndependent, nullptr },
};

juce::String secondsText (std::int64_t ms)
{
    if (ms < 0) return {};
    return juce::String ((double) ms / 1000.0, 2) + " s";
}

juce::String withThousands (std::int64_t n)
{
    auto s = juce::String (n);
    for (int i = s.length() - 3; i > 0; i -= 3) s = s.substring (0, i) + "," + s.substring (i);
    return s;
}

} // namespace

class SimilarPanel::Content final : public juce::Component, public juce::TooltipClient
{
public:
    explicit Content (SimilarPanel& p) : owner (p) {}

    struct Hit
    {
        enum class Kind { chip, decision, match, filter, nearSwitch, review, listen, show, reveal } kind = Kind::chip;
        juce::Rectangle<float> area;
        std::optional<svc::CompareBy> mode;
        std::int64_t sample = 0;
        int button = 0;
        juce::String tip;
    };

    /** Lays out (and with a context, draws) everything; returns the height used. */
    float draw (juce::Graphics* g)
    {
        const auto& t = theme();
        hits.clear();
        const float w = (float) getWidth();
        float y = 0;
        auto text = [&] (const juce::String& s, juce::Font f, juce::Colour c, float h, float x = 0, float width = -1,
                         juce::Justification j = juce::Justification::centredLeft)
        {
            if (g) { g->setColour (c); g->setFont (f); g->drawText (s, juce::Rectangle<float> (x, y, width < 0 ? w - x : width, h), j, true); }
        };
        auto paragraph = [&] (const juce::String& s, juce::Font f, juce::Colour c)
        {
            juce::AttributedString a;
            a.append (s, f, c);
            a.setWordWrap (juce::AttributedString::byWord);
            juce::TextLayout tl;
            tl.createLayout (a, w);
            if (g) tl.draw (*g, { 0, y, w, tl.getHeight() });
            y += tl.getHeight() + 6;
        };
        auto section = [&] (const juce::String& s, const juce::String& right = {})
        {
            y += 10;
            text (s, t.font (F::secondary, Weight::semibold), t.colour (C::ink3), 22);
            if (right.isNotEmpty()) text (right, t.font (F::secondary), t.colour (C::ink3), 22, 0, w, juce::Justification::centredRight);
            y += 26;
        };
        if (! owner.sampleId)
        {
            text ("Select a sample to see its duplicates and similar sounds.", t.font (F::body), t.colour (C::ink2), 26);
            return 40;
        }
        // Reference (the screen's top panel)
        text ("Reference", t.font (F::secondary), t.colour (C::ink3), 20);
        y += 20;
        text (juce::String (reference.filename), t.font (F::heading, Weight::bold), t.colour (C::ink), 26);
        y += 26;
        if (! reference.meta.isEmpty()) { text (reference.meta, t.font (F::secondary), t.colour (C::ink2), 20); y += 20; }

        // SV-BETA-010: the answer first, in words, before anything has to be scrolled to
        {
            const auto answer = owner.duplicateAnswer();
            y += 10;
            const float h = 92;
            const auto box = juce::Rectangle<float> (0, y, w, h);
            if (g)
            {
                g->setColour (t.colour (C::raised));
                g->fillRoundedRectangle (box, 8);
                g->setColour (answer.any ? t.colour (C::sel) : t.colour (C::line));
                g->drawRoundedRectangle (box.reduced (answer.any ? 1.0f : 0.5f), 8, answer.any ? 2.0f : 1.0f);
                g->setColour (t.colour (C::ink));
                g->setFont (t.font (F::body, Weight::bold));
                g->drawText (juce::String (answer.headline), juce::Rectangle<float> (12, y + 8, w - 24, 22), juce::Justification::centredLeft, true);
                g->setColour (t.colour (C::ink2));
                g->setFont (t.font (F::secondary));
                g->drawText (juce::String (answer.where), juce::Rectangle<float> (12, y + 30, w - 24, 20), juce::Justification::centredLeft, true);
            }
            const auto f = t.font (F::secondary, Weight::semibold);
            const juce::String label = "Review all duplicates...";
            const auto area = juce::Rectangle<float> (12, y + 56, pillWidth (label, f, 11.0f), 26);
            if (g)
            {
                drawPill (*g, area, label, t.colour (C::well), t.colour (C::ink), f);
                g->setColour (t.colour (C::ink3));
                g->drawRoundedRectangle (area.reduced (0.5f), area.getHeight() / 2, 1.0f);
            }
            hits.push_back ({ Hit::Kind::review, area, std::nullopt, 0, 0, "Every group of identical files and same audio in your libraries (also in the Library menu)" });
            y += h + 4;
        }

        // The six classes are kept apart (D-43, D-57): the two certain ones here; near duplicates, repitched copies and
        // other notes under "Experimental suggestions" (one switch, off by default, D-58); similar sounds last.
        section ("Identical files and same audio");
        if (! owner.dup)
        {
            text (owner.pending ? "Looking..." : "", t.font (F::body), t.colour (C::ink2), 24);
            y += 28;
        }
        else
        {
            for (const auto& e : owner.dup->entries)
                if (e.kind != Classification::nearDuplicate) exactRow (g, e, w, y);
            if (! owner.duplicateAnswer().any)
                paragraph (juce::String (owner.duplicateAnswer().where), t.font (F::body), t.colour (C::ink2));
        }

        section ("Experimental suggestions");
        const bool experimental = owner.model.similarity() != nullptr && owner.model.similarity()->experimentalNearDuplicates();
        {
            const auto f = t.font (F::secondary, Weight::semibold);
            const juce::String label = experimental ? "Experimental suggestions: on" : "Experimental suggestions: off";
            const float cw = pillWidth (label, f, 11.0f), h = t.size (S::chipHeight);
            const auto area = juce::Rectangle<float> (0, y, cw, h);
            if (g)
            {
                drawPill (*g, area, label, experimental ? t.colour (C::sel) : t.colour (C::raised), experimental ? t.colour (C::selInk) : t.colour (C::ink), f);
                if (! experimental) { g->setColour (t.colour (C::ink3)); g->drawRoundedRectangle (area.reduced (0.5f), h / 2, 1.0f); }
            }
            hits.push_back ({ Hit::Kind::nearSwitch, area, std::nullopt, 0, 0, "Switch near duplicates, repitched copies and other notes on or off. Identical files, same audio and similar sounds are not affected." });
            y += h + 8;
            paragraph (juce::String (experimental ? SimilarPanel::experimentalExplanation : SimilarPanel::hiddenExplanation), t.font (F::secondary), t.colour (C::ink2));
        }
        if (experimental)
        {
        section ("Near duplicates");
        if (owner.dup)
        {
            const auto& d = *owner.dup;
            int listed = 0;
            for (const auto& e : d.entries)
            {
                if (e.kind != Classification::nearDuplicate || owner.pitchEntry (e.sampleId))
                    continue;   // D-44: the shift explains the pair better; listed below as a pitch relationship
                ++listed;
                const auto label = juce::String (similarity::classificationLabel (e.kind));
                const auto pf = t.font (F::label, Weight::semibold);
                const float pw = pillWidth (label, pf, 8.0f);
                if (g) drawPill (*g, { 0, y + 2, pw, 22 }, label, t.colour (C::chipTempoBg), t.colour (C::chipTempoInk), pf);
                text (juce::String (e.filename), t.font (F::body, Weight::semibold), t.colour (C::ink), 26, pw + 8);
                y += 26;
                juce::String detail;
                if (e.scored && e.score)
                    detail << "score " << juce::String (*e.score, 3) << (e.confidence == similarity::Confidence::high ? ", high confidence" : ", medium confidence");
                else
                    detail << "confirmed by you (no verified score)";
                if (! e.relation.empty()) detail << ", likely " << juce::String (e.relation);
                if (! e.folder.empty()) detail << " - " << juce::String (e.folder);
                text (detail, t.font (F::secondary), t.colour (C::ink2), 20);
                y += 22;
                {
                    const auto bf = t.font (F::secondary, Weight::semibold);
                    float x = 0;
                    auto button = [&] (const juce::String& s, int which)
                    {
                        const float bw = pillWidth (s, bf, 10.0f);
                        const auto area = juce::Rectangle<float> (x, y, bw, 24);
                        if (g)
                        {
                            g->setColour (t.colour (C::raised));
                            g->fillRoundedRectangle (area, 6);
                            g->setColour (t.colour (C::line));
                            g->drawRoundedRectangle (area.reduced (0.5f), 6, 1);
                            g->setColour (t.colour (C::ink));
                            g->setFont (bf);
                            g->drawText (s, area, juce::Justification::centred);
                        }
                        hits.push_back ({ Hit::Kind::decision, area, std::nullopt, e.sampleId, which, {} });
                        x += bw + 8;
                    };
                    if (e.yours)
                    {
                        const juce::String said = *e.yours == PairDecision::notDuplicate ? "You said: not a duplicate" : "You said: a duplicate";
                        if (g) { g->setColour (t.colour (C::ink)); g->setFont (t.font (F::secondary, Weight::semibold)); g->drawText (said, juce::Rectangle<float> (0, y, w, 24), juce::Justification::centredLeft); }
                        x = textWidth (t.font (F::secondary, Weight::semibold), said) + 10;
                        button ("Undo", 2);
                    }
                    else
                    {
                        button ("Not a duplicate", 0);
                        button ("Is a duplicate", 1);
                    }
                    y += 30;
                }
                y += 6;
            }
            if (listed == 0)
                paragraph (d.nearChecked ? juce::String ("No near duplicates found.") : juce::String (d.reason), t.font (F::body), t.colour (C::ink2));
            else if (! d.nearChecked && ! d.reason.empty())
                paragraph (juce::String (d.reason), t.font (F::secondary), t.colour (C::ink2));
        }

        // D-44, D-45: pitch relationships of the selected sample, with D-45's own filter
        section ("Repitched copies and other notes");
        {
            const auto f = t.font (F::secondary, Weight::semibold);
            const juce::String label = owner.showOtherNotes ? "Showing \"Same sound, other note\"" : "Hiding \"Same sound, other note\"";
            const float cw = pillWidth (label, f, 11.0f), h = t.size (S::chipHeight);
            const auto area = juce::Rectangle<float> (0, y, cw, h);
            if (g)
            {
                drawPill (*g, area, label, owner.showOtherNotes ? t.colour (C::sel) : t.colour (C::raised), owner.showOtherNotes ? t.colour (C::selInk) : t.colour (C::ink), f);
                if (! owner.showOtherNotes) { g->setColour (t.colour (C::ink3)); g->drawRoundedRectangle (area.reduced (0.5f), h / 2, 1.0f); }
            }
            hits.push_back ({ Hit::Kind::filter, area, std::nullopt, 0, 0, "Show or hide \"Same sound, other note\" (other notes of one instrument, or one sound pitch-shifted with its length kept)" });
            y += h + 8;
        }
        if (! owner.pitch)
            paragraph (owner.pitchPending ? juce::String ("Checking the closest sounds by pitch-independent features (each is decoded)...") : juce::String(),
                       t.font (F::body), t.colour (C::ink2));
        else if (owner.pitch->state != svc::PitchResult::State::ok)
            paragraph (juce::String (owner.pitch->reason), t.font (F::body), t.colour (C::ink2));
        else
        {
            const auto& p = *owner.pitch;
            int shown = 0, hidden = 0;
            for (const auto& e : p.entries)
            {
                if (e.kind == Classification::sameSoundOtherNote && ! owner.showOtherNotes) { ++hidden; continue; }
                ++shown;
                const auto label = juce::String (similarity::classificationLabel (e.kind));
                const auto pf = t.font (F::label, Weight::semibold);
                const float pw = pillWidth (label, pf, 8.0f);
                if (g) drawPill (*g, { 0, y + 2, pw, 22 }, label, t.colour (C::chipNoteBg), t.colour (C::chipNoteInk), pf);
                text (juce::String (e.filename), t.font (F::body, Weight::semibold), t.colour (C::ink), 26, pw + 8);
                y += 26;
                juce::String detail;
                detail << (e.semitones >= 0 ? "+" : "") << juce::String (e.semitones, 1) << " semitones";
                if (e.noteSelf && e.noteOther) detail << " (" << juce::String (*e.noteSelf) << " to " << juce::String (*e.noteOther) << ")";
                else if (e.noteOther) detail << " (" << juce::String (*e.noteOther) << ")";
                detail << ", score " << juce::String (e.score, 3) << (e.confidence == similarity::Confidence::high ? ", high confidence" : ", medium confidence");
                if (! e.folder.empty()) detail << " - " << juce::String (e.folder);
                text (detail, t.font (F::secondary), t.colour (C::ink2), 20);
                y += 28;
            }
            juce::String summary;
            if (shown == 0 && hidden == 0) summary << "None among the " << p.candidates << " closest by pitch-independent features.";
            if (hidden > 0) summary << (summary.isEmpty() ? "" : " ") << hidden << (hidden == 1 ? " \"Same sound, other note\" hidden." : " \"Same sound, other note\" hidden.");
            summary << (summary.isEmpty() ? "" : " ") << "Experimental (" << juce::String (p.method) << "): measured on generated audio only.";
            paragraph (summary, t.font (F::secondary), t.colour (C::ink2));
        }

        }   // experimental

        // Similar sounds (the approved screen's "Closest matches"): never copies, only sounds that measure alike
        section ("Closest matches", juce::String (svc::modeInfo (owner.compareBy).label).toLowerCase() + " mode");
        // Compare by
        text ("Compare by", t.font (F::secondary), t.colour (C::ink3), 20);
        y += 24;
        {
            const auto f = t.font (F::secondary, Weight::semibold);
            const float h = t.size (S::chipHeight);
            float x = 0;
            for (const auto& c : chips)
            {
                const float cw = pillWidth (c.text, f, 11.0f);
                if (x > 0 && x + cw > w) { x = 0; y += h + 6; }
                const auto area = juce::Rectangle<float> (x, y, cw, h);
                const bool on = c.mode && *c.mode == owner.compareBy;
                const bool enabled = c.mode.has_value();
                if (g)
                {
                    // not available in this build: dimmed, without an outline (the reason is in the tooltip)
                    const auto bg = on ? t.colour (C::sel) : enabled ? t.colour (C::raised) : t.colour (C::well);
                    const auto ink = on ? t.colour (C::selInk) : enabled ? t.colour (C::ink) : t.colour (C::ink3).withMultipliedAlpha (0.7f);
                    drawPill (*g, area, c.text, bg, ink, f);
                    if (! on && enabled) { g->setColour (t.colour (C::ink3)); g->drawRoundedRectangle (area.reduced (0.5f), h / 2, 1.0f); }
                }
                hits.push_back ({ Hit::Kind::chip, area, c.mode, 0, 0, c.why ? juce::String (c.why) : juce::String (svc::modeInfo (*c.mode).explanation) });
                x += cw + 6;
            }
            y += h + 10;
        }
        paragraph (juce::String (svc::modeInfo (owner.compareBy).explanation)
                       + " These are similar sounds, not copies. The score compares the average sound of about the first 10 seconds, not the length: a short sound and a long recording can "
                         "score high without being related. Experimental: how well it finds similar sounds has not been measured on real libraries.",
                   t.font (F::secondary), t.colour (C::ink2));

        if (! owner.sim)
        {
            text (owner.pending ? "Searching..." : "", t.font (F::body), t.colour (C::ink2), 24);
            y += 28;
        }
        else if (owner.sim->state != svc::SimilarResult::State::ok)
            paragraph (juce::String (owner.sim->reason), t.font (F::body), t.colour (C::ink2));
        else
        {
            const auto& r = *owner.sim;
            if (r.matches.empty())
                paragraph ("Nothing else has been compared yet.", t.font (F::body), t.colour (C::ink2));
            for (const auto& m : r.matches)
            {
                const float h = 54;
                const auto box = juce::Rectangle<float> (0, y, w, h);
                const bool hot = hover == m.sampleId;
                if (g)
                {
                    g->setColour (hot ? t.colour (C::raised) : t.colour (C::well));
                    g->fillRoundedRectangle (box, 8);
                    g->setColour (t.colour (C::line));
                    g->drawRoundedRectangle (box.reduced (0.5f), 8, 1);
                    const auto sf = t.fontPx (16.0f, Weight::bold);
                    g->setColour (t.colour (C::ink));
                    g->setFont (sf);
                    g->drawText (juce::String (m.score, 2), box.withTrimmedRight (10).withTrimmedLeft (w - 64), juce::Justification::centredRight);
                    g->setFont (t.font (F::body, Weight::semibold));
                    g->drawText (juce::String (m.filename), juce::Rectangle<float> (10, y + 6, w - 80, 22), juce::Justification::centredLeft, true);
                    juce::String meta;
                    float mx = 10;
                    const auto* pe = owner.pitchEntry (m.sampleId);
                    if (pe || m.duplicate)
                    {
                        const auto label = juce::String (similarity::classificationLabel (pe ? pe->kind : *m.duplicate));
                        const auto pf = t.font (F::label, Weight::semibold);
                        const float pw = pillWidth (label, pf, 6.0f);
                        drawPill (*g, { mx, y + 30, pw, 18 }, label, pe ? t.colour (C::chipNoteBg) : t.colour (C::chipTempoBg),
                                  pe ? t.colour (C::chipNoteInk) : t.colour (C::chipTempoInk), pf);
                        mx += pw + 6;
                    }
                    meta << secondsText (m.durationMs);
                    if (! m.folder.empty()) meta << (meta.isEmpty() ? "" : " - ") << juce::String (m.folder);
                    if (m.copies > 0) meta << " (+" << m.copies << (m.copies == 1 ? " copy)" : " copies)");
                    g->setColour (t.colour (C::ink2));
                    g->setFont (t.font (F::secondary));
                    g->drawText (meta, juce::Rectangle<float> (mx, y + 29, w - 80 - mx, 20), juce::Justification::centredLeft, true);
                }
                hits.push_back ({ Hit::Kind::match, box, std::nullopt, m.sampleId, 0, "Click to listen" });
                y += h + 8;
            }
        }
        y += 6;
        text (juce::String (owner.statusLine()), t.font (F::label), t.colour (C::ink3), 20);
        y += 24;
        return y;
    }

    /** An identical file or a file with the same audio: its name, where it is, whether its drive is away, and what can be done. */
    void exactRow (juce::Graphics* g, const svc::DuplicateEntry& e, float w, float& y)
    {
        const auto& t = theme();
        const auto place = owner.places.find (e.sampleId);
        const bool available = place == owner.places.end() || place->second.available;
        const float top = y, height = available ? 108.0f : 128.0f;
        const auto label = juce::String (similarity::classificationLabel (e.kind));
        const auto pf = t.font (F::label, Weight::semibold), bf = t.font (F::secondary, Weight::semibold);
        const float pw = pillWidth (label, pf, 8.0f);
        const bool same = e.kind == Classification::identicalFile;
        juce::String where = juce::String (e.library);
        if (! e.folder.empty()) where << " > " << juce::String (e.folder).replace ("/", " > ");
        if (g)
        {
            const auto box = juce::Rectangle<float> (0, top, w, height);
            g->setColour (t.colour (C::well));
            g->fillRoundedRectangle (box, 8);
            g->setColour (t.colour (C::line));
            g->drawRoundedRectangle (box.reduced (0.5f), 8, 1);
            drawPill (*g, { 10, y + 8, pw, 20 }, label, t.colour (same ? C::chipCategoryBg : C::chipNoteBg), t.colour (same ? C::chipCategoryInk : C::chipNoteInk), pf);
            g->setColour (t.colour (C::ink2));
            g->setFont (t.font (F::secondary));
            g->drawText (same ? "the same bytes" : "other bytes, the same sound", juce::Rectangle<float> (18 + pw, y + 8, w - pw - 28, 20), juce::Justification::centredLeft, true);
            g->drawText (where, juce::Rectangle<float> (10, y + 50, w - 20, 20), juce::Justification::centredLeft, true);
            g->setColour (t.colour (C::ink));
            g->setFont (t.font (F::body, Weight::semibold));
            g->drawText (juce::String (e.filename), juce::Rectangle<float> (10, y + 29, w - 20, 22), juce::Justification::centredLeft, true);
            if (! available)
            {
                g->setColour (t.colour (C::amber));
                g->setFont (bf);
                g->drawText ("Offline: " + juce::String (place->second.reason), juce::Rectangle<float> (10, y + 70, w - 20, 20), juce::Justification::centredLeft, true);
            }
        }
        const float by = top + height - 34;
        float x = 10;
        auto button = [&] (const char* s, Hit::Kind kind, const juce::String& tip)
        {
            const auto area = juce::Rectangle<float> (x, by, pillWidth (s, bf, 8.0f), 24);
            if (g)
            {
                g->setColour (t.colour (C::raised));
                g->fillRoundedRectangle (area, 6);
                g->setColour (t.colour (C::ink3));
                g->drawRoundedRectangle (area.reduced (0.5f), 6, 1);
                g->setColour (t.colour (C::ink));
                g->setFont (bf);
                g->drawText (s, area, juce::Justification::centred);
            }
            hits.push_back ({ kind, area, std::nullopt, e.sampleId, 0, tip });
            x += area.getWidth() + 6;
        };
        if (available) button ("Listen", Hit::Kind::listen, "Plays this file");
        button ("Show in Browser", Hit::Kind::show, "Lists every sample and selects this one");
        button ("Reveal", Hit::Kind::reveal, "Reveal in Finder: " + where);
        // last, so the buttons above win a click: the whole row's tooltip is where the file is
        hits.push_back ({ Hit::Kind::chip, { 0, top, w, height }, std::nullopt, 0, 0, juce::String (e.filename) + "\n" + where });
        y = top + height + 8;
    }

    void paint (juce::Graphics& g) override { draw (&g); }

    void mouseMove (const juce::MouseEvent& e) override
    {
        std::int64_t now = 0;
        for (const auto& h : hits)
            if (h.kind == Hit::Kind::match && h.area.contains (e.position)) now = h.sample;
        if (now != hover) { hover = now; repaint(); }
        bool clickable = false;
        for (const auto& h : hits)
            if (h.area.contains (e.position) && (h.kind != Hit::Kind::chip || h.mode)) clickable = true;   // filter: clickable
        setMouseCursor (clickable ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseExit (const juce::MouseEvent&) override { if (hover) { hover = 0; repaint(); } }

    void mouseUp (const juce::MouseEvent& e) override
    {
        for (const auto& h : hits)
        {
            if (! h.area.contains (e.position)) continue;
            switch (h.kind)
            {
                case Hit::Kind::chip:
                    if (h.mode) owner.setMode (*h.mode);
                    return;
                case Hit::Kind::match:
                case Hit::Kind::listen:
                    owner.model.auditionSample (h.sample);
                    return;
                case Hit::Kind::review:
                    if (owner.onReviewDuplicates) owner.onReviewDuplicates (owner.sampleId);
                    return;
                case Hit::Kind::show:
                    if (owner.onShowInBrowser) owner.onShowInBrowser (h.sample);
                    return;
                case Hit::Kind::reveal:
                {
                    if (const auto at = owner.places.find (h.sample); at != owner.places.end())
                    {
                        juce::File f (juce::String::fromUTF8 (pathToUtf8 (at->second.path).c_str()));
                        while (! f.exists() && f.getParentDirectory() != f) f = f.getParentDirectory();   // drive away: the nearest folder that exists
                        f.revealToUser();
                    }
                    return;
                }
                case Hit::Kind::nearSwitch:
                    owner.setNearDuplicateSuggestions (! (owner.model.similarity() && owner.model.similarity()->experimentalNearDuplicates()));
                    return;
                case Hit::Kind::filter:
                    owner.setShowOtherNotes (! owner.showOtherNotes);
                    return;
                case Hit::Kind::decision:
                    if (auto why = owner.pressDecision (h.sample, h.button))
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Your decision was not saved", juce::String (*why));
                    return;
            }
        }
    }

    juce::String getTooltip() override
    {
        const auto p = getMouseXYRelative().toFloat();
        for (const auto& h : hits)
            if (h.area.contains (p)) return h.tip;
        return {};
    }

    struct Reference { std::string filename; juce::String meta; } reference;
    SimilarPanel& owner;
    std::vector<Hit> hits;
    std::int64_t hover = 0;
};

SimilarPanel::SimilarPanel (AppModel& m) : model (m), content (std::make_unique<Content> (*this))
{
    viewport.setViewedComponent (content.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
    viewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, theme().colour (C::scrollThumb));
    addAndMakeVisible (viewport);
}

SimilarPanel::~SimilarPanel() { stopTimer(); }

void SimilarPanel::resized()
{
    viewport.setBounds (getLocalBounds());
    content->setSize (std::max (100, viewport.getWidth() - 12), 10);
    content->setSize (content->getWidth(), (int) std::ceil (content->draw (nullptr)) + 8);
}

void SimilarPanel::visibilityChanged()
{
    if (isVisible()) { startTimer (400); refresh(); }
    else stopTimer();
}

void SimilarPanel::setSample (std::optional<std::int64_t> id)
{
    if (id == sampleId) return;
    sampleId = id;
    dup.reset();
    sim.reset();
    dropPitch();
    places.clear();
    content->reference = {};
    if (isVisible()) refresh();
    resized();
    repaint();
}

void SimilarPanel::setMode (CompareBy m)
{
    if (m == compareBy) return;
    compareBy = m;
    sim.reset();
    refresh();
    resized();
    repaint();
}

void SimilarPanel::refresh()
{
    auto* service = model.similarity();
    if (! sampleId || service == nullptr) { pending = false; return; }
    const auto mySerial = ++serial;
    const auto id = *sampleId;
    const auto m = compareBy;
    pending = true;
    lastRefreshMs = juce::Time::getMillisecondCounter();
    shownGeneration = service->status().generation;
    juce::Component::SafePointer<SimilarPanel> safe (this);
    auto flag = model.aliveFlag();
    model.startBackgroundJob ([service, id, m, mySerial, safe, flag] (db::Database& ro)
    {
        // the reference's name and place, read here too, so the message thread reads nothing (SV-R26)
        std::string filename;
        juce::String meta;
        {
            auto q = ro.prepare ("SELECT s.filename, l.name, COALESCE(fo.rel_path, ''), COALESCE(s.duration_ms, -1) FROM sample_files s"
                                 " JOIN libraries l ON l.id = s.library_id LEFT JOIN folders fo ON fo.id = s.folder_id WHERE s.id = ?");
            q.bind (1, id);
            if (q.step())
            {
                filename = q.text (0);
                meta << juce::String (q.text (1));
                if (! q.text (2).empty()) meta << " > " << juce::String (q.text (2)).replace ("/", " > ");
                if (q.int64 (3) >= 0) meta << ", " << secondsText (q.int64 (3));
            }
        }
        bool scanned = false;
        {
            auto q = ro.prepare ("SELECT content_hash IS NOT NULL FROM sample_files WHERE id = ?");
            q.bind (1, id);
            scanned = q.step() && q.int64 (0) != 0;
        }
        auto d = service->duplicatesOf (ro, id);
        std::map<std::int64_t, Place> where;   // the exact copies: where each file is, and whether it can be opened now
        {
            library::SamplePaths paths (ro);
            for (const auto& e : d.entries)
                if (e.kind != Classification::nearDuplicate)
                {
                    const auto p = paths.sample (e.sampleId);
                    where[e.sampleId] = { p.available(), p.reason, p.revealPath() };
                }
        }
        auto s = service->findSimilar (ro, id, m, 20);
        juce::MessageManager::callAsync ([safe, flag, mySerial, filename, meta, scanned, where = std::move (where), d = std::move (d), s = std::move (s)] () mutable
        {
            if (! flag->load() || safe == nullptr || mySerial != safe->serial) return;
            safe->content->reference = { filename, meta };
            safe->places = std::move (where);
            safe->hashed = scanned;
            safe->apply (mySerial, std::move (d), std::move (s));
        });
    });
    // the pitch relationships decode files: a second job, so the lists above do not wait for it
    // (not again for a change of "Compare by": they do not depend on it)
    // One switch (D-58): with the experimental suggestions off nothing is looked for, so nothing is decoded either.
    if (! service->experimentalNearDuplicates()) { dropPitch(); return; }
    const auto key = std::make_pair (id, shownGeneration);
    if (pitchKey != key || (! pitch && ! pitchPending))
    {
        pitchKey = key;
        const auto myPitch = ++pitchSerial;
        pitchPending = true;
        model.startBackgroundJob ([service, id, myPitch, safe, flag] (db::Database& ro)
        {
            auto p = service->pitchRelationsOf (ro, id, 10);
            juce::MessageManager::callAsync ([safe, flag, myPitch, p = std::move (p)] () mutable
            {
                if (! flag->load() || safe == nullptr) return;
                safe->applyPitch (myPitch, std::move (p));
            });
        });
    }
}

void SimilarPanel::dropPitch()
{
    pitch.reset();
    pitchKey.reset();
    pitchPending = false;
    ++pitchSerial;   // a query still running is no longer wanted
}

SimilarPanel::Answer SimilarPanel::duplicateAnswer() const
{
    if (! dup) return { false, pending ? "Looking for copies..." : "", "" };
    int same = 0, audio = 0, away = 0;
    for (const auto& e : dup->entries)
    {
        if (e.kind == Classification::nearDuplicate) continue;
        ++(e.kind == Classification::identicalFile ? same : audio);
        if (const auto p = places.find (e.sampleId); p != places.end() && ! p->second.available) ++away;
    }
    if (same + audio == 0)
        return hashed ? Answer { false, "No duplicates of this file", "No identical file and no file with the same audio in your libraries." }
                      : Answer { false, "Not checked yet", "This file has not been scanned, so its copies are not known yet." };
    std::string s;
    if (same > 0) s = std::to_string (same) + (same == 1 ? " identical file" : " identical files");
    if (audio > 0) s += (s.empty() ? "" : ", ") + std::to_string (audio) + (same > 0 ? " more" : audio == 1 ? " file" : " files") + " with the same audio";
    return { true, s, std::string ("Listed just below, with where ") + (same + audio == 1 ? "it is" : "they are") + (away > 0 ? " (" + std::to_string (away) + " offline)." : ".") };
}

void SimilarPanel::applyPitch (std::uint64_t mySerial, svc::PitchResult p)
{
    if (mySerial != pitchSerial) return;
    ++pitchQueries;
    pitchPending = false;
    pitch = std::move (p);
    resized();
    repaint();
}

const svc::PitchEntry* SimilarPanel::pitchEntry (std::int64_t id) const
{
    if (! pitch || pitch->state != svc::PitchResult::State::ok) return nullptr;
    for (const auto& e : pitch->entries)
        if (e.sampleId == id) return &e;
    return nullptr;
}

void SimilarPanel::setNearDuplicateSuggestions (bool on)
{
    model.chooseExperimentalNearDuplicates (on);
    refresh();
    resized();
    repaint();
}

void SimilarPanel::setShowOtherNotes (bool on)
{
    if (on == showOtherNotes) return;
    showOtherNotes = on;
    resized();
    repaint();
}

void SimilarPanel::apply (std::uint64_t mySerial, svc::DuplicateResult d, svc::SimilarResult s)
{
    if (mySerial != serial) return;   // a newer query is on its way
    ++queries;
    pending = false;
    dup = std::move (d);
    sim = std::move (s);
    resized();
    repaint();
}

void SimilarPanel::timerCallback()
{
    auto* service = model.similarity();
    if (service == nullptr || ! sampleId) return;
    const auto st = service->status();
    // new results may exist: ask again, at most every 2 s while indexing runs (each query searches every item)
    const auto now = juce::Time::getMillisecondCounter();
    if (! pending && st.generation != shownGeneration && now - lastRefreshMs >= 2000) refresh();
    content->repaint();
}

std::optional<std::string> SimilarPanel::pressDecision (std::int64_t other, int button)
{
    if (! sampleId || ! dup) return std::string ("Nothing is selected.");
    std::optional<double> score;
    bool found = false;
    for (const auto& e : dup->entries)
        if (e.sampleId == other && e.kind == Classification::nearDuplicate) { score = e.score; found = true; }
    if (! found) return std::string ("That pair is no longer listed.");
    auto why = model.recordPairDecision (*sampleId, other, button == 2 ? std::optional<PairDecision>() :
                                         std::optional<PairDecision> (button == 0 ? PairDecision::notDuplicate : PairDecision::confirmedDuplicate), score);
    if (! why) refresh();
    return why;
}

std::string SimilarPanel::statusLine() const
{
    auto* service = model.similarity();
    if (service == nullptr) return "Similarity is not available in this build.";
    const auto st = service->status();
    std::string s = "Similarity index: " + withThousands (st.indexed).toStdString() + " sounds";
    if (st.state == svc::Status::State::indexing && st.pending > 0) s += ", indexing (" + withThousands (st.pending).toStdString() + " waiting)";
    else if (st.state == svc::Status::State::paused) s += ", paused";
    else s += std::string (", ") + st.stateText();
    if (sim && sim->state == svc::SimilarResult::State::ok)
        s += ". Compared with " + withThousands (sim->searched).toStdString() + " in " + juce::String (sim->milliseconds, 1).toStdString() + " ms";
    if (! st.lastError.empty()) s += ". Last error: " + st.lastError;
    return s + ".";
}

} // namespace sv::gui
