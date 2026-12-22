#include "SimilarPanel.h"
#include "Theme.h"
#include "Widgets.h"
#include "sv/db/Database.h"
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
        enum class Kind { chip, decision, match, filter, nearSwitch } kind = Kind::chip;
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

        // Compare by
        section ("Compare by");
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
                       + " Experimental: how well it finds similar sounds has not been measured on real libraries.",
                   t.font (F::secondary), t.colour (C::ink2));

        // Duplicates (D-43 wording)
        section ("Duplicates");
        {
            // The experimental near-duplicate suggestions switch (D-52; default: service::experimentalNearDuplicatesDefault)
            auto* service = owner.model.similarity();
            const bool on = service != nullptr && service->experimentalNearDuplicates();
            const auto f = t.font (F::secondary, Weight::semibold);
            const juce::String label = on ? "Near-duplicate suggestions: on (experimental)" : "Near-duplicate suggestions: off (experimental)";
            const float cw = pillWidth (label, f, 11.0f), h = t.size (S::chipHeight);
            const auto area = juce::Rectangle<float> (0, y, cw, h);
            if (g)
            {
                drawPill (*g, area, label, on ? t.colour (C::sel) : t.colour (C::raised), on ? t.colour (C::selInk) : t.colour (C::ink), f);
                if (! on) { g->setColour (t.colour (C::ink3)); g->drawRoundedRectangle (area.reduced (0.5f), h / 2, 1.0f); }
            }
            hits.push_back ({ Hit::Kind::nearSwitch, area, std::nullopt, 0, 0, "Switch near-duplicate suggestions on or off. Identical files, same audio and closest matches are not affected." });
            y += h + 8;
            paragraph (juce::String (SimilarPanel::experimentalExplanation), t.font (F::secondary), t.colour (C::ink2));
        }
        if (! owner.dup)
        {
            text (owner.pending ? "Looking..." : "", t.font (F::body), t.colour (C::ink2), 24);
            y += 28;
        }
        else
        {
            const auto& d = *owner.dup;
            int listed = 0;
            for (const auto& e : d.entries)
            {
                if (e.kind == Classification::nearDuplicate && owner.pitchEntry (e.sampleId))
                    continue;   // D-44: the shift explains the pair better; listed below as a pitch relationship
                ++listed;
                const auto label = juce::String (similarity::classificationLabel (e.kind));
                const auto pf = t.font (F::label, Weight::semibold);
                const float pw = pillWidth (label, pf, 8.0f);
                const auto pillBg = e.kind == Classification::nearDuplicate ? t.colour (C::chipTempoBg) : t.colour (C::chipCategoryBg);
                const auto pillInk = e.kind == Classification::nearDuplicate ? t.colour (C::chipTempoInk) : t.colour (C::chipCategoryInk);
                if (g) drawPill (*g, { 0, y + 2, pw, 22 }, label, pillBg, pillInk, pf);
                text (juce::String (e.filename), t.font (F::body, Weight::semibold), t.colour (C::ink), 26, pw + 8);
                y += 26;
                juce::String detail;
                if (e.kind == Classification::nearDuplicate)
                {
                    if (e.scored && e.score)
                        detail << "score " << juce::String (*e.score, 3) << (e.confidence == similarity::Confidence::high ? ", high confidence" : ", medium confidence");
                    else
                        detail << "confirmed by you (no verified score)";
                    if (! e.relation.empty()) detail << ", likely " << juce::String (e.relation);
                }
                else
                    detail = e.kind == Classification::identicalFile ? "the same bytes" : "other bytes, the same decoded audio";
                if (! e.folder.empty()) detail << " - " << juce::String (e.folder);
                text (detail, t.font (F::secondary), t.colour (C::ink2), 20);
                y += 22;
                if (e.kind == Classification::nearDuplicate)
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
            {
                const juce::String none = d.nearSwitchedOff ? "No identical files or same audio."
                                        : d.nearChecked ? "No identical files, same audio or near duplicates found."
                                                        : juce::String (d.reason.empty() ? "No identical files or same audio." : "No identical files or same audio. " + d.reason);
                paragraph (none, t.font (F::body), t.colour (C::ink2));
            }
            else if (! d.nearChecked && ! d.nearSwitchedOff && ! d.reason.empty())
                paragraph (juce::String (d.reason), t.font (F::secondary), t.colour (C::ink2));
        }

        // D-44, D-45: pitch relationships of the selected sample, with D-45's own filter
        section ("Other notes and repitched copies");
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

        // Closest matches (the screen's ranked list)
        section ("Closest matches", juce::String (svc::modeInfo (owner.compareBy).label).toLowerCase() + " mode");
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
                    owner.model.auditionSample (h.sample);
                    return;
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
    pitch.reset();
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
        auto d = service->duplicatesOf (ro, id);
        auto s = service->findSimilar (ro, id, m, 20);
        juce::MessageManager::callAsync ([safe, flag, mySerial, filename, meta, d = std::move (d), s = std::move (s)] () mutable
        {
            if (! flag->load() || safe == nullptr || mySerial != safe->serial) return;
            safe->content->reference = { filename, meta };
            safe->apply (mySerial, std::move (d), std::move (s));
        });
    });
    // the pitch relationships decode files: a second job, so the lists above do not wait for it
    // (not again for a change of "Compare by": they do not depend on it)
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
