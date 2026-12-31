// Export screens (Stream F; D-51). This file belongs to Stream F: see ExportSheets.h.
#include "ExportSheets.h"

#include "EditorHost.h"
#include "Widgets.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/core/Log.h"
#include "sv/editor/Audition.h"
#include "sv/editor/SaveAndAdd.h"
#include "sv/render/Render.h"
#include "sv/platform/Platform.h"
#include "sv/virtual/CollectionStore.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace sv::gui {

namespace fs = std::filesystem;
using exp::PlannedItem;

// ---- the host ----------------------------------------------------------------------------------------------

ExportHost::ExportHost (AppModel& m) : model (m) {}

ExportHost::~ExportHost()
{
    for (auto& w : tokens)
        if (auto t = w.lock()) t->cancel();
}

void ExportHost::track (std::shared_ptr<contracts::CancelToken> token)
{
    tokens.erase (std::remove_if (tokens.begin(), tokens.end(), [] (const auto& w) { return w.expired(); }), tokens.end());
    tokens.push_back (token);
}

exp::ExportServiceConfig ExportHost::configFor() const
{
    exp::ExportServiceConfig c;
    c.database = model.databaseFile();
    const auto dir = c.database.parent_path();
    std::error_code ec;
    if (fs::equivalent (dir, platform::appDataFolder(), ec))
    {
        c.cacheRoot = platform::cacheFolder();
        c.indexDir = platform::appDataFolder() / "Render cache";
        c.keptRoot = platform::appDataFolder() / "Rendered";
    }
    else
    {
        c.cacheRoot = dir / "export-cache";
        c.indexDir = dir / "export-index";
        c.keptRoot = dir / "Rendered";
    }
#ifdef SV_VERSION
    c.appVersion = SV_VERSION;
#endif
    return c;
}

std::shared_ptr<exp::ExportService> ExportHost::service()
{
    if (svc || ! error.empty()) return svc;
    auto s = exp::ExportService::open (configFor());
    if (! s) { error = s.error().message; return nullptr; }
    svc = std::shared_ptr<exp::ExportService> (std::move (*s));
    return svc;
}

std::map<exp::ItemRef, std::string> itemNames (AppModel& model, const std::vector<exp::ItemRef>& items)
{
    std::map<exp::ItemRef, std::string> out;
    auto& db = model.database();
    for (const auto& r : items)
    {
        if (r.kind == exp::ItemRef::Kind::sample)
        {
            auto st = db.prepare ("SELECT filename FROM sample_files WHERE id = ?1");
            st.bind (1, r.id);
            if (st.step()) out[r] = pathToUtf8 (utf8ToPath (st.text (0)).stem());
        }
        else
        {
            auto st = db.prepare ("SELECT name FROM virtual_samples WHERE id = ?1");
            st.bind (1, r.id);
            if (st.step()) out[r] = st.text (0);
        }
    }
    return out;
}

// ---- drawing helpers ---------------------------------------------------------------------------------------

namespace {

juce::Font fnt (float px, Weight w = Weight::regular) { return theme().fontPx (px, w); }

void text (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, float px, Weight w, juce::Colour c,
           juce::Justification j = juce::Justification::centredLeft)
{
    g.setColour (c);
    g.setFont (fnt (px, w));
    g.drawText (s, r, j, true);
}

/** Wrapped text at (x, y), `w` wide; returns its height. An optional bold lead in brighter ink. */
float para (juce::Graphics& g, const juce::String& s, float x, float y, float w, float px, juce::Colour c, Weight wt = Weight::regular,
            const juce::String& lead = {}, juce::Colour leadInk = {})
{
    juce::AttributedString a;
    if (lead.isNotEmpty()) a.append (lead, fnt (px, Weight::bold), leadInk);
    a.append (s, fnt (px, wt), c);
    a.setWordWrap (juce::AttributedString::byWord);
    a.setLineSpacing (px * 0.28f);
    juce::TextLayout tl;
    tl.createLayout (a, w);
    tl.draw (g, { x, y, w, tl.getHeight() });
    return tl.getHeight();
}

float paraHeight (const juce::String& s, float w, float px, Weight wt = Weight::regular)
{
    juce::AttributedString a;
    a.append (s, fnt (px, wt), juce::Colours::transparentBlack);
    a.setWordWrap (juce::AttributedString::byWord);
    a.setLineSpacing (px * 0.28f);
    juce::TextLayout tl;
    tl.createLayout (a, w);
    return tl.getHeight();
}

enum class Tone { warn, err, ok, copy, render, conv, neutral };

void toneColours (Tone t, juce::Colour& bg, juce::Colour& ink, juce::Colour& border)
{
    switch (t)
    {
        case Tone::warn: bg = col (C::warnBg); ink = col (C::warnInk); border = col (C::warnBorder); return;
        case Tone::err: bg = col (C::dangerBg); ink = col (C::dangerInk); border = col (C::dangerBorder); return;
        case Tone::ok: bg = col (C::safeBg); ink = col (C::safeInk); border = col (C::safeBorder); return;
        case Tone::copy: bg = col (C::raised); ink = col (C::ink2); border = col (C::raised); return;
        case Tone::render: bg = col (C::chipGenreBg); ink = col (C::chipGenreInk); border = col (C::chipGenreBg); return;
        case Tone::conv: bg = col (C::chipTempoBg); ink = col (C::chipTempoInk); border = col (C::chipTempoBg); return;
        case Tone::neutral: bg = col (C::raised); ink = col (C::ink); border = col (C::line); return;
    }
}

/** A badge (`.badge`: 26 px, round ends, 14 px bold); returns its width. */
float badge (juce::Graphics& g, float x, float y, const juce::String& s, Tone tone)
{
    juce::Colour bg, ink, border;
    toneColours (tone, bg, ink, border);
    const float w = textWidth (fnt (14, Weight::bold), s) + 20;
    juce::Rectangle<float> r (x, y, w, 26);
    g.setColour (bg);
    g.fillRoundedRectangle (r, 13);
    g.setColour (border);
    g.drawRoundedRectangle (r.reduced (0.5f), 13, 1);
    text (g, s, r, 14, Weight::bold, ink, juce::Justification::centred);
    return w;
}

void boxFill (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill, juce::Colour border, float radius = 8)
{
    g.setColour (fill);
    g.fillRoundedRectangle (r, radius);
    g.setColour (border);
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1);
}

void tick (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    juce::Path p;
    p.startNewSubPath (r.getX() + r.getWidth() * 0.18f, r.getCentreY() + r.getHeight() * 0.02f);
    p.lineTo (r.getX() + r.getWidth() * 0.42f, r.getBottom() - r.getHeight() * 0.22f);
    p.lineTo (r.getRight() - r.getWidth() * 0.14f, r.getY() + r.getHeight() * 0.24f);
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void cross (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    const auto q = r.reduced (r.getWidth() * 0.24f);
    juce::Path p;
    p.startNewSubPath (q.getTopLeft()); p.lineTo (q.getBottomRight());
    p.startNewSubPath (q.getTopRight()); p.lineTo (q.getBottomLeft());
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void dash (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    g.setColour (c);
    g.fillRoundedRectangle (r.withSizeKeepingCentre (r.getWidth() * 0.5f, 2.4f), 1.2f);
}

void bang (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c) { text (g, "!", r, 17, Weight::bold, c, juce::Justification::centred); }

/** The Sonic Vault mark (the rail's helix), in the selection colour. */
void mark (juce::Graphics& g, juce::Rectangle<float> r)
{
    juce::Path helix = juce::Drawable::parseSVGPath ("M1 10C6 0 10 0 16 10S26 20 31 10M1 10C6 20 10 20 16 10S26 0 31 10");
    helix.applyTransform (helix.getTransformToScaleToFit (r, true));
    g.setColour (col (C::sel));
    g.strokePath (helix, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

struct Seg { juce::String label; bool on = false; bool enabled = true; std::function<void()> action; juce::String reason; };

/** A segmented control (`.seg`: 34 px, 13 px padding, 15 px text); returns its width. */
float segs (juce::Graphics& g, float x, float y, const std::vector<Seg>& options, std::vector<Hotspot>& hot)
{
    float w = 0;
    for (const auto& o : options) w += textWidth (fnt (15, o.on ? Weight::bold : Weight::regular), o.label) + 26;
    juce::Rectangle<float> all (x, y, w, 34);
    boxFill (g, all, col (C::well), col (C::line));
    float cx = x;
    for (std::size_t i = 0; i < options.size(); ++i)
    {
        const auto& o = options[i];
        const float sw = textWidth (fnt (15, o.on ? Weight::bold : Weight::regular), o.label) + 26;
        juce::Rectangle<float> r (cx, y, sw, 34);
        if (o.on)
        {
            g.saveState();
            juce::Path clip;
            clip.addRoundedRectangle (all.reduced (0.5f), 8);
            g.reduceClipRegion (clip);
            g.setColour (col (C::sel));
            g.fillRect (r);
            g.restoreState();
        }
        if (i + 1 < options.size()) { g.setColour (col (C::line)); g.fillRect (r.getRight() - 1, y, 1.0f, 34.0f); }
        text (g, o.label, r, 15, o.on ? Weight::bold : Weight::regular, o.on ? col (C::selInk) : o.enabled ? col (C::ink2) : col (C::ink3),
              juce::Justification::centred);
        hot.push_back ({ r, o.action, o.enabled, o.reason, o.label });
        cx += sw;
    }
    return w;
}

void radio (juce::Graphics& g, float x, float y, const juce::String& s, bool on, bool enabled, std::function<void()> act, std::vector<Hotspot>& hot)
{
    juce::Rectangle<float> c (x, y + 4, 18, 18);
    g.setColour (on ? col (C::sel) : col (C::ink3));
    g.drawEllipse (c.reduced (1), 2);
    if (on) g.fillEllipse (c.reduced (5));
    text (g, s, { x + 28, y, textWidth (fnt (15.5f), s) + 4, 26 }, 15.5f, Weight::regular, enabled ? col (C::ink) : col (C::ink3));
    hot.push_back ({ { x, y, textWidth (fnt (15.5f), s) + 32, 26 }, std::move (act), enabled, {} });
}

void checkBox (juce::Graphics& g, float x, float y, const juce::String& s, bool on, bool enabled, std::function<void()> act, std::vector<Hotspot>& hot,
               const juce::String& reason = {})
{
    juce::Rectangle<float> c (x, y + 4, 18, 18);
    g.setColour (on && enabled ? col (C::sel) : col (C::ink3));
    g.drawRoundedRectangle (c.reduced (1), 4, 2);
    if (on) g.fillRoundedRectangle (c.reduced (4.5f), 2);
    text (g, s, { x + 28, y, textWidth (fnt (15.5f), s) + 4, 26 }, 15.5f, Weight::regular, enabled ? col (C::ink) : col (C::ink3));
    hot.push_back ({ { x, y, textWidth (fnt (15.5f), s) + 32, 26 }, std::move (act), enabled, reason, s });
}

/** A field (`.field`: 38 px, well, 1 px line); main text, an optional dim note after it, a caret. */
void field (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& main, const juce::String& note, bool caret)
{
    boxFill (g, r, col (C::well), col (C::line));
    const float mw = textWidth (fnt (15.5f, Weight::semibold), main);
    text (g, main, { r.getX() + 14, r.getY(), std::min (mw + 4, r.getWidth() - (caret ? 40.0f : 24.0f)), r.getHeight() }, 15.5f, Weight::semibold, col (C::ink));
    if (note.isNotEmpty())
        text (g, note, { r.getX() + 24 + mw, r.getY(), r.getWidth() - mw - 60, r.getHeight() }, 15, Weight::regular, col (C::ink3));
    if (caret)
    {
        juce::Path p;
        const float cx = r.getRight() - 18, cy = r.getCentreY();
        p.addTriangle (cx - 5, cy - 3, cx + 5, cy - 3, cx, cy + 4);
        g.setColour (col (C::ink2));
        g.fillPath (p);
    }
}

juce::String lbl (const char* s) { return juce::String::fromUTF8 (s); }
juce::String u8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

std::string fsLabel (exp::TargetFs f)
{
    switch (f)
    {
        case exp::TargetFs::apfs: return "APFS";
        case exp::TargetFs::hfsPlus: return "HFS+";
        case exp::TargetFs::exfat: return "exFAT";
        case exp::TargetFs::fat32: return "FAT32";
        case exp::TargetFs::ntfs: return "NTFS";
        case exp::TargetFs::ext4: return "ext4";
    }
    return "APFS";
}

juce::String bytesText (std::uint64_t b)
{
    const double mb = (double) b / 1e6;
    if (mb >= 1000) return juce::String (mb / 1000.0, 2) + " GB";
    if (mb >= 10) return juce::String ((int) std::lround (mb)) + " MB";
    return juce::String (mb, 1) + " MB";
}

juce::String plural (std::size_t n, const char* one, const char* many) { return juce::String ((int) n) + " " + (n == 1 ? one : many); }
/** Names as a person reads them, the first few and how many more. */
juce::String namesText (const std::vector<std::string>& names, std::size_t most)
{
    juce::String s;
    for (std::size_t i = 0; i < std::min (most, names.size()); ++i) s << (i == 0 ? "" : ", ") << "\"" << u8 (names[i]) << "\"";
    if (names.size() > most) s << " and " << plural (names.size() - most, "more", "more");
    return s;
}

const char* qaTitle (exp::QaCheck c)
{
    using Q = exp::QaCheck;
    switch (c)
    {
        case Q::nameCollision: return "Names that are one name on the target";
        case Q::nameInvalid: return "A name the target does not allow";
        case Q::nameTooLong: return "A name too long for the target";
        case Q::pathTooLong: return "A path too long for the target";
        case Q::missingSource: return "A source is offline or missing";
        case Q::sourceChanged: return "A source changed since the scan";
        case Q::formatNotAccepted: return "A format the profile does not list";
        case Q::duplicateContent: return "The same audio twice";
        case Q::missingFile: return "A file the manifest lists is missing";
        case Q::changedFile: return "A file differs from what was written";
        case Q::unlistedFile: return "A file the manifest does not list";
        case Q::unreadableFile: return "A file that cannot be read";
        case Q::mixedSampleRates: return "Mixed sample rates";
        case Q::missingTempo: return "A loop without a tempo";
        case Q::missingRootNote: return "No root note";
        case Q::notMeasured: return "Not measured";
        case Q::clipping: return "Clipping counted";
        case Q::truePeakOver: return "True peak over the limit";
        case Q::dcOffset: return "DC offset over the limit";
        case Q::leadingSilence: return "Leading silence over the limit";
        case Q::loudnessSpread: return "Loudness spread over the limit";
    }
    return "Finding";
}

juce::String refusalTitle (const std::string& code)
{
    namespace e = exp::errc;
    if (code == e::notEnoughSpace) return "Not enough space";
    if (code == e::destinationInsideLibrary) return "The destination is inside a library";
    if (code == e::libraryInsideDestination) return "A library is inside the destination";
    if (code == e::destinationExists) return "The pack is already there";
    if (code == e::destinationMissing) return "Choose a destination folder";
    if (code == e::nameCollision) return "Names clash on this destination";
    if (code == e::pathTooLong) return "A path is too long for the target";
    if (code == e::nameNotAccepted) return "The destination does not take these names";
    if (code == e::caseProbeFailed) return "How the destination compares names is not known";
    if (code == e::permissionDenied) return "The destination cannot be written";
    if (code == e::invalidPlan) return "The export cannot start";
    if (const auto words = u8 (exp::errorInWords (code)); words.isNotEmpty()) return words.substring (0, 1).toUpperCase() + words.substring (1);
    return "The export cannot start";
}

} // namespace

// ---- the export sheet --------------------------------------------------------------------------------------

ExportSheet* ExportSheet::show (juce::Component& owner, ExportHost& host, exp::ExportScope scope)
{
    auto* s = new ExportSheet (host, std::move (scope));
    s->setBounds (owner.getLocalBounds());
    owner.addAndMakeVisible (s);
    s->grabKeyboardFocus();
    return s;
}

ExportSheet::ExportSheet (ExportHost& h, exp::ExportScope sc) : host (h), scope (std::move (sc))
{
    setWantsKeyboardFocus (true);
    addChildComponent (loudQuestion);
    gate.onAsk = [this] (const engine::ClipLevel& level)
    {
        EditorHost::loadFonts();
        loudQuestion.setBounds (getLocalBounds());
        loudQuestion.showQuestion (editor::loudQuestion (level, nullptr), false);
    };
    gate.onWithdrawn = [this] { loudQuestion.close(); };
    gate.onRefused = [this] (const std::string& why) { status = "This preview does not play: " + juce::String::fromUTF8 (why.c_str()) + "."; repaint(); };
    loudQuestion.onChoice = [this] (bool, editor::gui::LoudPanel::Choice choice)
    {
        if (choice == editor::gui::LoudPanel::Choice::playAnyway) gate.playAnyway(); else gate.cancel();
        grabKeyboardFocus();
    };
    for (auto* b : { &cancelButton, &previewsButton, &qaButton, &exportButton, &backButton, &saveButton, &stopButton, &revealButton, &doneButton,
                     &makeAllButton, &releaseButton })
        addChildComponent (b);
    cancelButton.onClick = [this] { close(); };
    previewsButton.onClick = [this] { showPage (Page::previews); };
    makeAllButton.onClick = [this] { makeAllPreviews(); };
    releaseButton.onClick = [this] { releasePreviews(); };
    qaButton.onClick = [this] { showPage (Page::qa); };
    exportButton.onClick = [this] { pressExport(); };
    backButton.onClick = [this] { if (current == Page::report) replan(); showPage (Page::settings); };   // after a failure the checks run again
    saveButton.onClick = [this] { saveQaReport(); };
    stopButton.onClick = [this] { pressStop(); };
    revealButton.onClick = [this] { if (result && ! result->report.target.empty()) juce::File (u8 (pathToUtf8 (result->report.target))).revealToUser(); };
    doneButton.onClick = [this] { close(); };
    nameField.setTitle ("Pack name");
    nameField.setFont (fnt (21, Weight::bold));
    nameField.setIndents (14, 0);
    nameField.setJustification (juce::Justification::centredLeft);
    nameField.setSelectAllWhenFocused (true);
    nameField.setTextToShowWhenEmpty ("Type a name for the pack", col (C::ink3));
    nameField.setColour (juce::TextEditor::backgroundColourId, col (C::well));
    nameField.setColour (juce::TextEditor::textColourId, col (C::ink));
    nameField.setColour (juce::TextEditor::highlightColourId, col (C::sel));
    nameField.setColour (juce::TextEditor::highlightedTextColourId, col (C::selInk));
    nameField.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);        // its frame is drawn by the sheet
    nameField.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    nameField.setColour (juce::CaretComponent::caretColourId, col (C::ink));
    nameField.onTextChange = [this] { nameTyped(); };
    nameField.onEscapeKey = [this] { close(); };
    nameField.onReturnKey = [this] { grabKeyboardFocus(); };     // the name is taken as it is typed; Return never exports
    nameField.onFocusLost = [this] { repaint(); };
    addChildComponent (nameField);
    setProfile ("generic-folder");
    startTimerHz (10);
}

ExportSheet::~ExportSheet() { stopTimer(); }

void ExportSheet::close()
{
    if (current == Page::running) return;   // Stop first: the export stops between files and cleans up
    previewCancel->cancel();
    gate.withdraw();
    if (playingSide && host.appModel().playing()) host.appModel().stop();
    if (ownOwner)   // this sheet's own previews (a selection or folder): released; a pack project's stay for the project
        if (auto svc = host.service()) svc->endPreviewSession (pinOwner);   // a render still running for it leaves no pin
    setVisible (false);
    juce::Component::SafePointer<ExportSheet> self (this);
    juce::MessageManager::callAsync ([self] { if (self != nullptr) delete self.getComponent(); });
}

juce::Rectangle<int> ExportSheet::choiceArea (const juce::String& words) const
{
    for (const auto& h : hot) if (h.name == words && h.enabled) return h.area.toNearestInt();
    return {};
}

/** A small button drawn with the rest; returns its height. */
float ExportSheet::paintChoice (juce::Graphics& g, float x, float y, const juce::String& words, std::function<void()> action)
{
    const juce::Rectangle<float> r (x, y, textWidth (fnt (15.5f, Weight::semibold), words) + 30, 34);
    boxFill (g, r, col (C::raised), col (C::line));
    text (g, words, r, 15.5f, Weight::semibold, col (C::ink), juce::Justification::centred);
    hot.push_back ({ r, std::move (action), true, {}, words });
    return r.getHeight();
}

void ExportSheet::leaveOutUnavailable (bool on)
{
    options.leaveOutUnavailable = on;
    replan();
    showPage (Page::settings);
}

juce::Rectangle<int> ExportSheet::box() const
{
    return getLocalBounds().withSizeKeepingCentre (std::min (1400, getWidth() - 60), std::min (912, getHeight() - 50));
}

void ExportSheet::setProfile (const std::string& id)
{
    exp::ExportSettings base;
    base.pack.name = scope.label;
    base.identicalOnce = options.settings.identicalOnce;     // the person's choice, not the profile's
    auto s = exp::settingsForProfile (id, base);
    if (! s) { status = "The profile cannot be used: " + u8 (s.error().message); repaint(); return; }
    options.profileId = id;
    options.settings = *s;
    keepAudio = s->audio.mode == exp::AudioTarget::Mode::keepOriginal;
    options.programs.clear();
    for (const auto& f : s->programFormats)
        if (auto p = exp::programFormatFromName (f)) options.programs.push_back (*p);
    replan();
}

void ExportSheet::setDestination (const fs::path& folder) { options.destination = folder; options.replace.reset(); replan(); }

void ExportSheet::setConvert (bool convert, double rate, int bits)
{
    keepAudio = ! convert;
    auto& a = options.settings.audio;
    a.mode = convert ? exp::AudioTarget::Mode::convert : exp::AudioTarget::Mode::keepOriginal;
    if (convert) { a.sampleRate = rate; a.bitDepth = bits; a.floatOutput = false; }
    replan();
}

void ExportSheet::replan()
{
    ++generation;
    planningNow = true;
    auto svc = host.service();
    if (! svc) { planningNow = false; status = "Export is unavailable: " + u8 (host.openError()); repaint(); return; }
    replanAtMs = 0;
    updateNameNote();
    const auto gen = generation;
    juce::Component::SafePointer<ExportSheet> safe (this);
    auto alive = host.appModel().aliveFlag();
    host.appModel().startWorker ([svc, sc = scope, opt = options, known = nameKnown, gen, safe, alive] () mutable
    {
        if (! known)     // the field starts with the pack project's, collection's or folder's name; a caller's own label else; else empty
        {
            const auto own = svc->suggestedPackName (sc);
            opt.packName = own && ! own->empty() ? *own : sc.label;
        }
        auto r = std::make_shared<Result<exp::PreparedExport>> (svc->prepare (sc, opt));
        juce::MessageManager::callAsync ([r, gen, safe, alive, name = opt.packName.value_or (std::string())]
        {
            if (! alive->load() || safe == nullptr || safe->generation != gen) return;
            safe->planningNow = false;
            if (! safe->nameKnown)
            {
                safe->nameKnown = true;
                safe->options.packName = name;
                safe->nameField.setText (u8 (name), juce::dontSendNotification);
                if (name.empty() && safe->current == Page::settings && safe->isShowing()) safe->nameField.grabKeyboardFocus();   // it is asked for
            }
            if (*r) { safe->plan = std::make_shared<const exp::PreparedExport> (std::move (**r)); safe->status.clear(); }
            else { safe->plan.reset(); safe->status = "Cannot plan the export: " + u8 (r->error().message); }
            safe->updateNameNote();
            safe->resized();
            safe->repaint();
        });
    });
    repaint();
}

void ExportSheet::fitName()
{
    const float room = (float) nameField.getWidth() - 34;
    float px = 21;
    while (px > 15.5f && textWidth (fnt (px, Weight::bold), nameField.getText()) > room) px -= 0.5f;
    if (const auto f = fnt (px, Weight::bold); room > 0 && std::abs (nameField.getFont().getHeight() - f.getHeight()) > 0.1f) nameField.applyFontToAllText (f);
}

void ExportSheet::nameTyped()
{
    nameKnown = true;
    options.packName = nameField.getText().toStdString();
    options.replace.reset();
    ++generation;                       // a check under way is of another name
    planningNow = true;                 // Export waits for the checks of this one
    replanAtMs = juce::Time::getMillisecondCounterHiRes() + 250;
    updateNameNote();
    resized();
    repaint();
}

/** What the name becomes, at once while it is typed; whether a pack of that name is there is known after the checks. */
void ExportSheet::updateNameNote()
{
    if (! nameKnown) { shownOutput = juce::String::fromUTF8 ("\xE2\x80\x94"); shownNote.clear(); shownBad = false; return; }
    const auto c = exp::checkPackName (options.packName.value_or (std::string()), options.settings.rules, options.kind);
    shownBad = ! c.ok();
    shownOutput = c.ok() ? u8 (c.outputName) + (options.kind == exp::TargetKind::folder ? "/" : "") : juce::String::fromUTF8 ("\xE2\x80\x94");
    if (! c.ok()) { shownNote = u8 (c.problem); return; }
    if (plan && ! planningNow && plan->preflight.status.code == exp::errc::destinationExists)
    {
        shownBad = true;
        shownNote = "A pack with this name is already there. Choose another name.";
        return;
    }
    const bool noManifest = options.settings.manifest == exp::ManifestPlacement::none;
    if (c.notes.empty()) shownNote = noManifest ? "" : "The same name goes into the manifest.";
    else
    {
        const bool shorter = std::any_of (c.notes.begin(), c.notes.end(), [] (const std::string& n) { return n.find ("shortened") != std::string::npos; });
        const bool changed = c.notes.size() > (shorter ? 1u : 0u);
        shownNote = changed && shorter ? "Characters a file name cannot have were changed, and it was shortened."
                    : shorter ? "It was shortened to what the target allows." : "Characters a file name cannot have were changed.";
        if (! noManifest) shownNote << " The manifest keeps the name as typed.";
    }
}

void ExportSheet::showPage (Page p)
{
    if (current == Page::previews && p != Page::previews && playingSide && host.appModel().playing()) { host.appModel().stop(); playingSide = false; }
    current = p;
    if (p == Page::previews) { if (pinOwner.empty() && plan && ! plan->plan.items.empty()) previewItem (std::min (selectedItem, plan->plan.items.size() - 1), false); refreshPreviewStats(); }
    resized();
    repaint();
}

void ExportSheet::pressExport()
{
    if (! plan || planningNow) { status = "Still checking; try again in a moment."; repaint(); return; }
    if (! plan->canExport())
    {
        for (const auto& i : plan->plan.issues)      // the technical text of what the page says in plain words
            if (! i.technical.empty()) log::info ("export refused: " + i.code + ": " + i.technical);
        showPage (Page::refusals);
        return;
    }
    startExport();
}

void ExportSheet::startExport()
{
    auto svc = host.service();
    if (! svc || ! plan) return;
    cancel = std::make_shared<contracts::CancelToken>();
    progress = std::make_shared<exp::ExportProgress>();
    progress->total = plan->plan.items.size() - plan->skipped;
    host.track (cancel);
    result.reset();
    writtenQa.reset();
    runError.clear();
    startedMs = juce::Time::getMillisecondCounterHiRes();
    showPage (Page::running);
    juce::Component::SafePointer<ExportSheet> safe (this);
    auto alive = host.appModel().aliveFlag();
    auto prepared = plan;
    auto token = cancel;
    auto prog = progress;
    host.appModel().startWorker ([svc, prepared, token, prog, safe, alive]
    {
        auto r = std::make_shared<Result<exp::ExportOutcome>> (svc->run (*prepared, *token, *prog));
        auto qa = std::make_shared<std::optional<exp::QaReport>>();
        if (*r) *qa = exp::ExportService::checkWritten (*prepared, **r);
        juce::MessageManager::callAsync ([r, qa, safe, alive]
        {
            if (! alive->load() || safe == nullptr) return;
            if (*r) safe->result = **r; else safe->runError = u8 (r->error().message);
            safe->writtenQa = *qa;
            safe->showPage (Page::report);
        });
    });
}

void ExportSheet::pressStop()
{
    if (cancel) cancel->cancel();
    status = "Stopping after the current file; nothing half-written is left.";
    repaint();
}

void ExportSheet::timerCallback()
{
    if (replanAtMs > 0 && juce::Time::getMillisecondCounterHiRes() >= replanAtMs) replan();
    if (current == Page::running || (current == Page::previews && (previewJobs > 0 || (playingSide && host.appModel().playing())))) repaint();
    if (current == Page::previews && playingSide && ! host.appModel().playing()) { playingSide = false; repaint(); }
}

// ---- previews (screen 04) -----------------------------------------------------------------------------------

namespace {

std::int64_t nextPreviewClipId() { static std::atomic<std::int64_t> next { (std::int64_t) 1 << 42 }; return ++next; }   // called from workers

/** An audition clip of decoded preview audio at the device's rate, with a gain (level matching). */
engine::ClipPtr previewClip (const exp::PreviewAudio& a, double gainDb, double deviceRate)
{
    if (deviceRate <= 0 || a.frames <= 0) return nullptr;
    render::RenderedAudio r;
    r.sampleRate = (int) std::lround (a.sampleRate);
    const double g = std::pow (10.0, gainDb / 20.0);
    for (const auto& c : a.channels)
    {
        std::vector<double> d (c.size());
        for (std::size_t i = 0; i < c.size(); ++i) d[i] = (double) c[i] * g;
        r.channels.push_back (std::move (d));
    }
    const auto id = nextPreviewClipId();
    return editor::makeAuditionClip (r, deviceRate, id, {}, "preview " + std::to_string (id));
}

} // namespace

ExportSheet::PreviewState ExportSheet::previewState (std::size_t index) const
{
    const auto it = states.find (index);
    return it == states.end() ? PreviewState::none : it->second;
}

void ExportSheet::refreshPreviewStats()
{
    if (auto svc = host.service(); svc && ! pinOwner.empty()) stats = svc->previewStats (pinOwner);
}

void ExportSheet::previewItem (std::size_t index, bool play)
{
    auto svc = host.service();
    if (! svc || ! plan || index >= plan->plan.items.size()) return;
    if (pinOwner.empty())
    {
        ownOwner = plan->packProjectUuid.empty();
        pinOwner = ownOwner ? exp::ExportService::sessionPreviewOwner() : plan->packProjectUuid;
    }
    selectedItem = index;
    if (shownPreview && shownPreview->item == index && previewState (index) == PreviewState::made && clipB)
    {
        if (play) playSide (true);
        repaint();
        return;
    }
    if (playingSide && host.appModel().playing()) host.appModel().stop();
    playingSide = false;
    shownPreview.reset();
    clipA = clipB = nullptr;
    states[index] = PreviewState::making;
    ++previewJobs;
    const double rate = host.appModel().auditionDeviceRate();
    const bool lm = levelMatch;
    juce::Component::SafePointer<ExportSheet> safe (this);
    auto alive = host.appModel().aliveFlag();
    auto prepared = plan;
    auto token = previewCancel;
    const auto who = pinOwner;
    host.appModel().startWorker ([svc, prepared, index, who, token, rate, lm, play, safe, alive]
    {
        auto r = std::make_shared<Result<exp::PreviewResult>> (svc->preview (*prepared, index, who, *token));
        engine::ClipPtr a, b;
        if (*r) { a = previewClip ((*r)->source, 0, rate); b = previewClip ((*r)->exported, lm ? (*r)->levelMatchDb : 0.0, rate); }
        juce::MessageManager::callAsync ([r, a, b, index, play, safe, alive]
        {
            if (! alive->load() || safe == nullptr) return;
            --safe->previewJobs;
            if (! *r) { safe->states[index] = PreviewState::failed; safe->previewErrors[index] = r->error().message; safe->repaint(); return; }
            safe->states[index] = PreviewState::made;
            safe->previewErrors.erase (index);
            if (safe->selectedItem == index)
            {
                safe->shownPreview = std::make_shared<const exp::PreviewResult> (std::move (**r));
                safe->clipA = a;
                safe->clipB = b;
                if (play) safe->playSide (true);
            }
            safe->refreshPreviewStats();
            safe->repaint();
        });
    });
    repaint();
}

void ExportSheet::playSide (bool exported)
{
    auto& model = host.appModel();
    const auto& clip = exported ? clipB : clipA;
    if (! clip) { status = model.canAudition() ? "The preview is not ready yet." : "No audio output (Audio, MIDI and Preferences)."; repaint(); return; }
    if (playingSide && exportedSide == exported && model.playing()) { model.stop(); playingSide = false; repaint(); return; }
    std::int64_t start = 0;
    if (playingSide && model.playing()) start = (std::int64_t) std::llround (model.positionSeconds() * model.auditionDeviceRate());   // A/B: the same place
    if (start < 0 || start >= clip->frames()) start = 0;
    // D-74: a very loud preview is asked about; the other side does not play on under this one's name
    const auto outcome = gate.offer (editor::SoundGate::Way::transport, clip, [this, start, exported] (editor::LoudGuard::Pass pass)
    {
        host.appModel().playEditorClip (pass, false, start);
        playingSide = true;
        exportedSide = exported;
        repaint();
    });
    if (outcome != editor::SoundGate::Outcome::started && playingSide) { model.stop(); playingSide = false; }
    repaint();
}

void ExportSheet::setLevelMatch (bool on)
{
    if (levelMatch == on) return;
    levelMatch = on;
    if (shownPreview) { const auto i = shownPreview->item; const bool was = playingSide; shownPreview.reset(); states[i] = PreviewState::none; previewItem (i, was); }
    repaint();
}

void ExportSheet::makeAllPreviews()
{
    auto svc = host.service();
    if (! svc || ! plan) return;
    if (pinOwner.empty()) { ownOwner = plan->packProjectUuid.empty(); pinOwner = ownOwner ? exp::ExportService::sessionPreviewOwner() : plan->packProjectUuid; }
    std::vector<std::size_t> todo;
    for (const auto& item : plan->plan.items)
        if (! item.skipped && item.method == PlannedItem::Method::render && previewState (item.index) != PreviewState::made)
        {
            todo.push_back (item.index);
            states[item.index] = PreviewState::making;
        }
    if (todo.empty()) return;
    ++previewJobs;
    juce::Component::SafePointer<ExportSheet> safe (this);
    auto alive = host.appModel().aliveFlag();
    auto prepared = plan;
    auto token = previewCancel;
    const auto who = pinOwner;
    host.appModel().startWorker ([svc, prepared, todo, who, token, safe, alive]
    {
        for (auto index : todo)
        {
            if (token->cancelled()) break;
            auto r = svc->preview (*prepared, index, who, *token, false);   // renders only: nothing is decoded
            const bool ok = r.ok();
            const std::string why = ok ? std::string() : r.error().message;
            juce::MessageManager::callAsync ([index, ok, why, safe, alive]
            {
                if (! alive->load() || safe == nullptr) return;
                safe->states[index] = ok ? PreviewState::made : PreviewState::failed;
                if (! ok) safe->previewErrors[index] = why;
                safe->refreshPreviewStats();
                safe->repaint();
            });
        }
        juce::MessageManager::callAsync ([safe, alive] { if (alive->load() && safe != nullptr) { --safe->previewJobs; safe->repaint(); } });
    });
    repaint();
}

void ExportSheet::releasePreviews()
{
    auto svc = host.service();
    if (! svc || pinOwner.empty()) return;
    svc->releasePreviews (pinOwner);
    for (auto& [i, st] : states)
        if (plan && i < plan->plan.items.size() && plan->plan.items[i].method == PlannedItem::Method::render) st = PreviewState::none;
    refreshPreviewStats();
    status = "Previews released: they stay in the render cache until it needs the space.";
    repaint();
}

bool ExportSheet::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (current == Page::settings || current == Page::report) close(); else if (current != Page::running) showPage (Page::settings); return true; }
    return true;
}

void ExportSheet::mouseUp (const juce::MouseEvent& e)
{
    const auto p = e.position;
    for (const auto& h : hot)
        if (h.area.contains (p))
        {
            if (! h.enabled) { status = h.reason; repaint(); return; }
            if (h.action) h.action();
            return;
        }
}

void ExportSheet::chooseDestination()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose where the pack goes (never inside a library)", juce::File(), "");
    juce::Component::SafePointer<ExportSheet> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [safe] (const juce::FileChooser& fc)
    {
        if (safe == nullptr || fc.getResult() == juce::File()) return;
        safe->setDestination (utf8ToPath (fc.getResult().getFullPathName().toStdString()));
    });
}

void ExportSheet::chooseProfile (juce::Point<int> at)
{
    std::vector<OrgMenu::Item> items;
    bool devices = false;
    for (const auto& p : exp::builtInProfiles())
    {
        if (p.device() && ! devices) { devices = true; OrgMenu::Item l; l.kind = OrgMenu::Item::Kind::label; l.text = "Devices (all untested on the device)"; items.push_back (l); }
        OrgMenu::Item i;
        i.text = u8 (p.name) + "  " + u8 (p.version);
        i.action = [this, id = p.id] { setProfile (id); };
        items.push_back (i);
    }
    OrgMenu::show (*this, std::move (items), at, 440);
}

void ExportSheet::chooseNames (juce::Point<int> at)
{
    std::vector<OrgMenu::Item> items;
    for (auto f : { exp::TargetFs::apfs, exp::TargetFs::hfsPlus, exp::TargetFs::exfat, exp::TargetFs::fat32, exp::TargetFs::ntfs, exp::TargetFs::ext4 })
    {
        OrgMenu::Item i;
        i.text = u8 (fsLabel (f)) + (options.settings.rules.fs == f ? juce::String::fromUTF8 ("  \xE2\x80\xA2") : juce::String());
        i.action = [this, f]
        {
            const auto cs = options.settings.rules.charset;
            options.settings.rules = exp::NameRules::forFs (f);
            options.settings.rules.charset = cs;
            replan();
        };
        items.push_back (i);
    }
    OrgMenu::Item sep; sep.kind = OrgMenu::Item::Kind::separator; items.push_back (sep);
    for (auto cs : { exp::Charset::unicode, exp::Charset::ascii })
    {
        OrgMenu::Item i;
        i.text = juce::String (cs == exp::Charset::ascii ? "ASCII names" : "Unicode names") + (options.settings.rules.charset == cs ? juce::String::fromUTF8 ("  \xE2\x80\xA2") : juce::String());
        i.action = [this, cs] { options.settings.rules.charset = cs; replan(); };
        items.push_back (i);
    }
    OrgMenu::show (*this, std::move (items), at, 300);
}

void ExportSheet::saveQaReport()
{
    if (! plan) return;
    chooser = std::make_unique<juce::FileChooser> ("Save the pack QA report", juce::File(), "*.json");
    juce::Component::SafePointer<ExportSheet> safe (this);
    auto prepared = plan;
    chooser->launchAsync (juce::FileBrowserComponent::saveMode, [safe, prepared] (const juce::FileChooser& fc)
    {
        if (safe == nullptr || fc.getResult() == juce::File()) return;
        json::Value v = json::Value::object();
        v.set ("version", prepared->qa.version);
        v.set ("items_checked", (double) prepared->qa.itemsChecked);
        json::Value found = json::Value::array();
        for (const auto& f : prepared->qa.findings)
        {
            json::Value o = json::Value::object();
            o.set ("check", exp::qaCheckName (f.check));
            o.set ("severity", f.severity == exp::QaFinding::Severity::error ? "error" : "warning");
            o.set ("target", f.target);
            o.set ("path", f.path);
            o.set ("reason", f.reason);
            found.push (std::move (o));
        }
        v.set ("findings", std::move (found));
        json::Value nr = json::Value::array();
        for (const auto& n : prepared->qa.notRun) nr.push (n);
        v.set ("not_run", std::move (nr));
        if (! fc.getResult().replaceWithText (u8 (json::write (v)))) safe->status = "The report could not be saved there.";
        safe->repaint();
    });
}

// ---- layout ------------------------------------------------------------------------------------------------

void ExportSheet::resized()
{
    loudQuestion.setBounds (getLocalBounds());
    layoutFooter();
    const bool on = current == Page::settings;
    if (nameField.isVisible() != on) nameField.setVisible (on);
    const auto left = settingsColumns (settingsBody()).left;
    nameField.setBounds (juce::Rectangle<float> (left.getX() + 30, left.getY() + 48, left.getWidth() - 60, 52).reduced (3).toNearestInt());
    fitName();
}

void ExportSheet::layoutFooter()
{
    for (auto* b : { &cancelButton, &previewsButton, &qaButton, &exportButton, &backButton, &saveButton, &stopButton, &revealButton, &doneButton,
                     &makeAllButton, &releaseButton })
        b->setVisible (false);
    const auto b = box();
    const int y = b.getBottom() - 72 + 17;
    int x = b.getRight() - 36;
    auto place = [&] (OrgButton& button)
    {
        const int w = std::max (button.idealWidth() + 8, 96);
        x -= w;
        button.setBounds (x, y, w, 40);
        button.setVisible (true);
        x -= 14;
    };
    const std::size_t writes = plan ? plan->plan.items.size() - plan->skipped : 0;
    const bool nameOk = nameKnown && ! shownBad;      // what is wrong with it stands under the field
    switch (current)
    {
        case Page::settings:
            exportButton.setButtonText ("Export " + plural (writes, "file", "files"));
            exportButton.setEnabled (plan != nullptr && ! planningNow && writes > 0 && nameOk);
            place (exportButton); place (qaButton); place (previewsButton); place (cancelButton);
            qaButton.setEnabled (plan != nullptr);
            previewsButton.setEnabled (plan != nullptr && writes > 0);
            break;
        case Page::refusals:
            exportButton.setButtonText ("Export");
            exportButton.setEnabled (false);
            place (exportButton); place (backButton);
            break;
        case Page::qa:
            exportButton.setButtonText (plan && plan->qa.hasErrors() && options.qaErrorsBlock ? "Export (fix the errors first)" : "Export " + plural (writes, "file", "files"));
            exportButton.setEnabled (plan && plan->canExport());
            backButton.setButtonText ("Back");
            place (exportButton); place (backButton); place (saveButton);
            break;
        case Page::running:
            place (stopButton);
            break;
        case Page::previews:
            exportButton.setButtonText ("Export " + plural (writes, "file", "files"));
            exportButton.setEnabled (plan && plan->canExport());
            backButton.setButtonText ("Back");
            place (exportButton); place (backButton);
            break;
        case Page::report:
            place (doneButton);
            if (! result || result->report.count (exp::ItemState::done) == 0) place (backButton);      // failed or stopped: check again, choose anew
            revealButton.setEnabled (result && ! result->report.target.empty() && fs::exists (result->report.target));
            place (revealButton);
            break;
    }
    if (current != Page::qa && current != Page::previews) backButton.setButtonText ("Back to the settings");
    if (current == Page::previews)
    {
        // the right column's actions (the mockup's "Make all previews" and "Release previews")
        const float rightW = 420 * (float) b.getWidth() / 1400;
        const int rx = b.getRight() - (int) rightW + 30;
        const int ry = b.getY() + 69 + previewButtonsTop;
        makeAllButton.setBounds (rx, ry, makeAllButton.idealWidth() + 8, 40);
        releaseButton.setBounds (makeAllButton.getRight() + 12, ry, releaseButton.idealWidth() + 8, 40);
        makeAllButton.setVisible (true);
        releaseButton.setVisible (true);
    }
}

// ---- painting ----------------------------------------------------------------------------------------------

void ExportSheet::paintHeader (juce::Graphics& g, juce::Rectangle<float> b, const juce::String& title, const juce::String& sub)
{
    mark (g, { b.getX() + 24, b.getY() + 22, 34, 24 });
    const float tw = textWidth (fnt (20, Weight::bold), title);
    text (g, title, { b.getX() + 72, b.getY(), tw + 4, 68 }, 20, Weight::bold, col (C::ink));
    text (g, sub, { b.getX() + 90 + tw, b.getY(), b.getWidth() - tw - 170, 68 }, 15.5f, Weight::regular, col (C::ink2));
    // the close cross
    if (current != Page::running)
    {
        const juce::Rectangle<float> x (b.getRight() - 52, b.getY() + 20, 28, 28);
        cross (g, x.reduced (2), col (C::ink2));
        hot.push_back ({ x, [this] { close(); }, true, {} });
    }
}

void ExportSheet::paint (juce::Graphics& g)
{
    hot.clear();
    g.fillAll (col (C::scrim));
    const auto bi = box();
    const auto b = bi.toFloat();
    juce::DropShadow (col (C::scrim).withAlpha (0.6f), 70, { 0, 30 }).drawForRectangle (g, bi);
    boxFill (g, b, col (C::panel), col (C::line), 12);
    g.setColour (col (C::line));
    g.fillRect (b.getX(), b.getY() + 68, b.getWidth(), 1.0f);
    g.fillRect (b.getX(), b.getBottom() - 72, b.getWidth(), 1.0f);
    const auto body = juce::Rectangle<float> (b.getX(), b.getY() + 69, b.getWidth(), b.getHeight() - 69 - 72);

    const std::string pack = nameKnown && exp::checkPackName (options.packName.value_or (std::string()), options.settings.rules, options.kind).ok() ? *options.packName : std::string ("as pack");
    std::size_t originals = 0, virtuals = 0;
    if (plan) for (const auto& i : plan->plan.items) (i.info.ref.kind == exp::ItemRef::Kind::sample ? originals : virtuals)++;
    const juce::String what = plan ? plural (plan->plan.items.size(), "item", "items") + ": " + plural (originals, "original", "originals") + ", "
                                     + plural (virtuals, "edited sample", "edited samples")
                                   : juce::String ("checking...");
    juce::String footer;
    switch (current)
    {
        case Page::settings:
            paintHeader (g, b, "Export " + u8 (pack), what);
            paintSettings (g, body);
            footer = "Nothing is written until every check passes. Your source files are never changed.";
            break;
        case Page::refusals:
        {
            const auto n = plan ? plan->blockers.size() : 0;
            paintHeader (g, b, "Export can't start: " + plural (n, "problem", "problems"),
                         u8 (pack) + juce::String::fromUTF8 (" \xE2\x86\x92 ") + u8 (pathToUtf8 (options.destination)) + " (" + u8 (fsLabel (options.settings.rules.fs)) + ")");
            paintRefusals (g, body);
            footer = "Export stays off until every check passes.";
            break;
        }
        case Page::qa:
            paintHeader (g, b, "Pack QA: " + u8 (pack),
                         juce::String (keepAudio ? "the plan (audio kept as it is)" : "the plan (converted where the target needs it)") + ", checked against "
                         + u8 (fsLabel (options.settings.rules.fs)) + (plan && exp::findProfile (options.profileId) && exp::findProfile (options.profileId)->device()
                                                                       ? " and " + u8 (plan->profileName) : juce::String()));
            paintQa (g, body);
            footer = "Pack QA only reports. It never changes the pack or your files.";
            break;
        case Page::running:
            paintHeader (g, b, "Exporting " + u8 (pack), what);
            paintRunning (g, body);
            footer = "Stop ends the export between files; nothing half-written is left, and your sources are only read.";
            break;
        case Page::previews:
            paintHeader (g, b, "Previews: " + u8 (pack), "hear each file as the export will write it, before exporting");
            paintPreviews (g, body);
            footer = "Previews never change your files or the pack.";
            break;
        case Page::report:
            paintHeader (g, b, result ? reportHeadline() + u8 (pack)
                                      : juce::String ("Export failed"), what);
            paintReport (g, body);
            footer = result && result->report.state == exp::JobState::completed
                         ? "Every file was read back and checked against the plan. Your source files were only read."
                     : result && result->report.state == exp::JobState::completedWithErrors
                         ? "Some files could not be written; the report and the manifest list them. Your source files were only read."
                         : "The export did not complete, and no pack was left at the destination. Your source files were only read.";
            break;
    }
    if (status.isNotEmpty()) footer = status;
    float room = b.getRight() - 36;                       // up to the first button; two lines when one is not enough
    for (auto* button : { &cancelButton, &previewsButton, &qaButton, &exportButton, &backButton, &saveButton, &stopButton, &revealButton, &doneButton })
        if (button->isVisible()) room = std::min (room, (float) button->getX() - 18);
    if (const juce::Rectangle<float> r (b.getX() + 36, b.getBottom() - 70, room - b.getX() - 36, 68); r.getWidth() > 90)
    {
        g.setColour (status.isNotEmpty() ? col (C::warnInk) : col (C::ink2));
        g.setFont (fnt (16));
        g.drawFittedText (footer, r.toNearestInt(), juce::Justification::centredLeft, 3, 1.0f);
    }
}

juce::Rectangle<float> ExportSheet::settingsBody() const
{
    const auto b = box().toFloat();
    return { b.getX(), b.getY() + 69, b.getWidth(), b.getHeight() - 69 - 72 };
}

/** Three columns; two when the window (or a larger interface size) leaves no room for three: the choices and the checks
    then share one that scrolls. */
ExportSheet::SettingsColumns ExportSheet::settingsColumns (juce::Rectangle<float> body) const
{
    SettingsColumns c;
    c.two = body.getWidth() < 1080;
    if (c.two)
    {
        c.left = body.withWidth (std::max (330.0f, body.getWidth() * 0.45f));
        c.middle = c.right = body.withLeft (c.left.getRight() + 1);
        return c;
    }
    c.left = body.withWidth (440 * body.getWidth() / 1400);
    c.right = body.withLeft (body.getRight() - 420 * body.getWidth() / 1400);
    c.middle = body.withLeft (c.left.getRight() + 1).withRight (c.right.getX() - 1);
    return c;
}

void ExportSheet::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (current != Page::settings) return;
    for (const int k : { 3, 0, 1, 2 })
        if (columnView[k].contains (e.position) && contentHeight[k] > columnView[k].getHeight())
        {
            scrolled[k] = juce::jlimit (0.0f, contentHeight[k] - columnView[k].getHeight(), scrolled[k] - wheel.deltaY * 480.0f);
            repaint();
            return;
        }
}

namespace {
constexpr float writtenLine = 29;
constexpr std::size_t writtenRowsMost = 2000;      // of a larger pack the last line gives the number left
}

/** What will be written: the pack, its folders, every file with what it is (an original or an edited sample) and how it is
    made, the programs and the manifest. How a file is made goes under its name when both do not fit in one line. */
float ExportSheet::layoutWritten (float width)
{
    if (! plan) { written.clear(); writtenFor.clear(); return 0; }
    const auto& p = plan->plan;
    const bool zip = options.kind == exp::TargetKind::zip;
    const juce::String top = nameKnown ? shownOutput : u8 (p.rootName) + (zip ? ".zip" : "/");
    const auto key = juce::String::toHexString ((juce::pointer_sized_int) plan.get()) + "|" + juce::String (width, 1) + "|" + top;
    if (key != writtenFor)
    {
        writtenFor = key;
        written.clear();
        const float badgeW = std::max (textWidth (fnt (13, Weight::bold), "Original"), textWidth (fnt (13, Weight::bold), "Edited")) + 26;
        auto row = [&] (int indent, const char* kind, const juce::String& name, const juce::String& note, bool bold)
        {
            WrittenRow r { kind, name, note, indent, bold, 0 };
            const float room = width - 30 - (float) indent * 20 - (*kind != 0 ? badgeW : 0.0f);
            if (note.isNotEmpty() && textWidth (fnt (15.5f, bold ? Weight::bold : Weight::regular), name) + 12 + textWidth (fnt (15), note) > room)
                r.below = paraHeight (note, room, 15) + 4;           // all of it is read: as many lines as it needs
            written.push_back (std::move (r));
        };
        row (0, "", top, zip ? "a ZIP archive" : "a folder", true);
        std::map<std::string, std::vector<const PlannedItem*>> byFolder;
        for (const auto& i : p.items) byFolder[i.folder].push_back (&i);
        std::vector<std::string> folders { std::string() };
        for (const auto& f : p.folders) folders.push_back (f);
        for (const auto& [f, in] : byFolder)                           // folders of which every sample is left out
            if (! f.empty() && std::find (p.folders.begin(), p.folders.end(), f) == p.folders.end()) folders.push_back (f);
        std::size_t shown = 0;
        for (const auto& f : folders)
        {
            const auto it = byFolder.find (f);
            const auto n = it == byFolder.end() ? 0 : (std::size_t) std::count_if (it->second.begin(), it->second.end(), [] (const auto* i) { return ! i->skipped; });
            const bool notMade = ! f.empty() && std::find (p.folders.begin(), p.folders.end(), f) == p.folders.end();
            const int depth = f.empty() ? 1 : 1 + (int) std::count (f.begin(), f.end(), '/');
            if (! f.empty()) row (depth, "", u8 (notMade ? f : f.substr (f.rfind ('/') == std::string::npos ? 0 : f.rfind ('/') + 1)) + "/", notMade ? juce::String ("not made") : plural (n, "file", "files"), true);
            if (it == byFolder.end()) continue;
            for (const auto* item : it->second)
            {
                if (shown >= writtenRowsMost) break;
                const bool edited = item->info.ref.kind == exp::ItemRef::Kind::virtualSample;
                juce::String how = u8 (exp::methodText (*item, p.settings.audio));
                if (const auto r = plan->recipes.find (item->info.ref.id); edited && r != plan->recipes.end() && ! item->skipped)
                {
                    // "rendered: repitched +2 st, 2.52 s", then what methodText says of the word length and dither
                    auto what = u8 (editor::recipeSummary (*r->second));
                    what = what.substring (0, 1).toLowerCase() + what.substring (1);
                    const double seconds = r->second->source.sampleRate > 0 ? (double) render::outputFrames (*r->second) / (double) r->second->source.sampleRate : 0;
                    how = "rendered: " + what + ", " + juce::String (seconds, 2) + " s" + how.fromFirstOccurrenceOf ("rendered from its recipe", false, false);
                }
                const auto gone = plan->unavailable.find (item->index);
                if (item->sameAs) how = "not written again: the same sample as " + u8 (p.items[*item->sameAs].fileName);
                if (gone != plan->unavailable.end()) how = (item->skipped ? "left out: " : "not available: ") + u8 (gone->second);
                row (depth + (f.empty() ? 0 : 1), edited ? "Edited" : "Original", u8 (item->skipped ? item->info.name : item->fileName), how, false);
                written.back().bad = gone != plan->unavailable.end();
                ++shown;
            }
        }
        if (shown < p.items.size()) row (1, "", "and " + plural (p.items.size() - shown, "more file", "more files"), {}, true);
        for (const auto& prog : plan->programPaths) row (1, "", u8 (prog), "program", false);
        if (p.settings.manifest == exp::ManifestPlacement::inside) row (1, "", u8 (exp::manifestFileName), "manifest", false);
        if (p.settings.manifest == exp::ManifestPlacement::beside) row (0, "", u8 (exp::besideManifestName (p.rootName)), "beside the pack", true);
    }
    float h = 24;
    for (const auto& r : written) h += writtenLine + r.below;
    return h;
}

/** Draws the rows in view. */
void ExportSheet::paintWritten (juce::Graphics& g, juce::Rectangle<float> tree, float clipTop, float clipBottom)
{
    float ty = tree.getY() + 12;
    const float right = tree.getRight() - 12;
    for (const auto& r : written)
    {
        const float h = writtenLine + r.below;
        if (ty > clipBottom) break;
        if (ty + h > clipTop)
        {
            float x = tree.getX() + 16 + (float) r.indent * 20;
            if (r.kind.isNotEmpty())
            {
                const bool edited = r.kind == "Edited";
                const float bw = std::max (textWidth (fnt (13, Weight::bold), "Original"), textWidth (fnt (13, Weight::bold), "Edited")) + 16;
                const juce::Rectangle<float> b (x, ty + 4, bw, 21);
                g.setColour (edited ? col (C::chipGenreBg) : col (C::raised));
                g.fillRoundedRectangle (b, 10.5f);
                text (g, r.kind, b, 13, Weight::bold, edited ? col (C::chipGenreInk) : col (C::ink2), juce::Justification::centred);
                x += bw + 10;
            }
            const float nw = std::min (textWidth (fnt (15.5f, r.bold ? Weight::bold : Weight::regular), r.name) + 4, right - x);
            text (g, r.name, { x, ty, nw, writtenLine }, 15.5f, r.bold ? Weight::bold : Weight::regular, col (C::ink));
            const auto ink = col (r.bad ? C::dangerInk : C::ink3);
            if (r.below > 0) para (g, r.how, x, ty + writtenLine - 3, right - x, 15, ink);
            else if (r.how.isNotEmpty()) text (g, r.how, { x + nw + 8, ty, right - x - nw - 8, writtenLine }, 15, Weight::regular, ink);
        }
        ty += h;
    }
}

void ExportSheet::paintSettings (juce::Graphics& g, juce::Rectangle<float> body)
{
    const auto cols = settingsColumns (body);
    const auto left = cols.left, right = cols.right, mid = cols.middle;
    const float leftW = left.getWidth(), rightW = right.getWidth();
    g.setColour (col (C::line));
    g.fillRect (left.getRight(), body.getY(), 1.0f, body.getHeight());
    if (! cols.two) g.fillRect (right.getX() - 1, body.getY(), 1.0f, body.getHeight());
    // A column taller than its place scrolls by itself: drawn shifted, cut at its place, with a thumb at its right.
    std::size_t hotBefore = 0;
    auto open = [&] (int k, juce::Rectangle<float> view)
    {
        columnView[k] = view;
        scrolled[k] = juce::jlimit (0.0f, std::max (0.0f, contentHeight[k] - view.getHeight()), scrolled[k]);
        hotBefore = hot.size();
        g.saveState();
        g.reduceClipRegion (view.toNearestInt());
        return view.getY() - scrolled[k];                     // where the column's content begins
    };
    auto close = [&] (int k, float bottom)
    {
        const auto view = columnView[k];
        contentHeight[k] = bottom - (view.getY() - scrolled[k]);
        for (std::size_t n = hotBefore; n < hot.size(); ++n) hot[n].area = hot[n].area.getIntersection (view);     // nothing is clicked where it is not seen
        if (contentHeight[k] > view.getHeight() + 1)
        {
            const float h = std::max (30.0f, view.getHeight() * view.getHeight() / contentHeight[k]);
            const float at = scrolled[k] / (contentHeight[k] - view.getHeight()) * (view.getHeight() - h);
            g.setColour (col (C::scrollThumb));
            g.fillRoundedRectangle (view.getRight() - 9, view.getY() + at, 6, h, 3);
        }
        g.restoreState();
    };
    const auto* profile = exp::findProfile (options.profileId);
    const bool device = profile && profile->device();

    // ---- left: the pack's name and what it becomes (always in view), then package, destination, target, names, clashes, manifest, programs
    float x = left.getX() + 30, y = body.getY() + 18, w = leftW - 60;
    text (g, "Pack name", { x, y, w, 24 }, 17, Weight::bold, col (C::ink));
    {
        const juce::Rectangle<float> f (x, body.getY() + 48, w, 52);
        boxFill (g, f, col (C::well), shownBad ? col (C::coral) : col (C::sel));
        g.setColour (shownBad ? col (C::coral) : nameField.hasKeyboardFocus (true) ? col (C::focus) : col (C::sel));
        g.drawRoundedRectangle (f.reduced (1), 8, nameField.hasKeyboardFocus (true) ? 3.0f : 2.0f);
    }
    y = body.getY() + 110;
    {
        const float nh = shownNote.isEmpty() ? 0 : paraHeight (shownNote, w - 28, 15);
        const float oh = paraHeight (shownOutput, w - 28, 17, Weight::bold);
        const juce::Rectangle<float> f (x, y, w, 30 + oh + nh + 14);
        boxFill (g, f, col (C::well), col (C::line));
        text (g, "Will be written as", { x + 14, y + 6, w - 28, 22 }, 15, Weight::semibold, col (C::ink2));
        para (g, shownOutput, x + 14, y + 30, w - 28, 17, col (C::ink), Weight::bold);
        if (nh > 0) para (g, shownNote, x + 14, y + 32 + oh, w - 28, 15, shownBad ? col (C::dangerInk) : col (C::ink2));
        y = f.getBottom() + 14;
    }
    y = open (0, juce::Rectangle<float> (left.getX(), y, leftW, body.getBottom() - y));
    text (g, "Package as", { x, y, w, 20 }, 15, Weight::bold, col (C::ink2));
    y += 26;
    segs (g, x, y, { { "Folder", options.kind == exp::TargetKind::folder, true, [this] { setPackage (exp::TargetKind::folder); } },
                     { "ZIP archive", options.kind == exp::TargetKind::zip, true, [this] { setPackage (exp::TargetKind::zip); } } }, hot);
    y += 50;
    text (g, "Destination", { x, y, w, 20 }, 15, Weight::bold, col (C::ink2));
    y += 26;
    const float chooseW = 120;
    {
        // the end of the path is what tells folders apart: a long path keeps its end
        juce::String dest = options.destination.empty() ? juce::String ("Choose a folder") : u8 (pathToUtf8 (options.destination));
        const float room = w - chooseW - 12 - 28;
        while (dest.length() > 4 && textWidth (fnt (15.5f, Weight::semibold), dest) > room) dest = juce::String::fromUTF8 ("\xE2\x80\xA6") + dest.substring (2);
        field (g, { x, y, w - chooseW - 12, 42 }, dest, {}, false);
    }
    const juce::Rectangle<float> chooseR (x + w - chooseW, y, chooseW, 42);
    boxFill (g, chooseR, col (C::raised), col (C::line));
    text (g, juce::String::fromUTF8 ("Choose\xE2\x80\xA6"), chooseR, 15.5f, Weight::semibold, col (C::ink), juce::Justification::centred);
    hot.push_back ({ chooseR, [this] { chooseDestination(); }, true, {} });
    y += 56;
    text (g, "Target", { x, y, w, 20 }, 15, Weight::bold, col (C::ink2));
    y += 26;
    const juce::Rectangle<float> profileField (x, y, w, 42);
    field (g, profileField, profile ? u8 (profile->name) : u8 (options.profileId), profile ? u8 (profile->version) : juce::String(), true);
    hot.push_back ({ profileField, [this, profileField] { chooseProfile (profileField.getBottomLeft().roundToInt()); }, true, {} });
    y += 54;
    if (profile && profile->kind == "generic")
    {
        y += para (g, "A folder of audio files for any DAW or computer: no device limits.", x, y, w, 15, col (C::ink3)) + 18;
    }
    else if (profile)
    {
        float bx = x;
        if (const auto label = exp::profileScreenLabel (*profile); ! label.empty()) bx += badge (g, bx, y, u8 (label), Tone::warn) + 10;
        if (profile->factsToVerify > 0) badge (g, bx, y, plural (profile->factsToVerify, "fact to verify", "facts to verify"), Tone::warn);
        y += 38;
        const juce::String lead = device ? "Not yet checked on the device. " : "Not yet checked in a player. ";
        const juce::String rest = device ? "The profile's rates, depths, channels and name rules come from documents and memory, not a test. "
                                           "Sonic Vault does not claim this export loads. The owner test kit is ready."
                                         : "Files are written as the profile says; whether a player reads them as intended is still to verify.";
        const float h = paraHeight (lead + rest, w - 26, 15) + 22;
        boxFill (g, { x, y, w, h }, col (C::warnBg), col (C::warnBorder));
        para (g, rest, x + 13, y + 11, w - 26, 15, col (C::warnInk), Weight::regular, lead, col (C::ink));
        y += h + 18;
    }
    text (g, "Names", { x, y, w, 20 }, 15, Weight::bold, col (C::ink2));
    y += 26;
    const juce::Rectangle<float> namesField (x, y, w, 42);
    const auto& rules = options.settings.rules;
    field (g, namesField, u8 (fsLabel (rules.fs)) + (rules.fs == exp::TargetFs::fat32 || rules.fs == exp::TargetFs::exfat ? " card, " : ", ")
                          + (rules.charset == exp::Charset::ascii ? "ASCII names" : "Unicode names"), "from the profile", true);
    hot.push_back ({ namesField, [this, namesField] { chooseNames (namesField.getBottomLeft().roundToInt()); }, true, {} });
    y += 56;
    text (g, "If two names clash", { x, y, 150, 34 }, 15.5f, Weight::regular, col (C::ink2));
    const auto pol = options.settings.collisions;
    segs (g, x + 160, y, { { "Add _2", pol == exp::CollisionPolicy::suffix, true, [this] { options.settings.collisions = exp::CollisionPolicy::suffix; replan(); } },
                           { "Skip", pol == exp::CollisionPolicy::skip, true, [this] { options.settings.collisions = exp::CollisionPolicy::skip; replan(); } },
                           { "Stop", pol == exp::CollisionPolicy::fail, true, [this] { options.settings.collisions = exp::CollisionPolicy::fail; replan(); } } }, hot);
    y += 52;
    text (g, "Manifest", { x, y, w, 20 }, 15, Weight::bold, col (C::ink2));
    y += 26;
    const auto mp = options.settings.manifest;
    segs (g, x, y, { { "Inside the pack", mp == exp::ManifestPlacement::inside, true, [this] { options.settings.manifest = exp::ManifestPlacement::inside; replan(); } },
                     { "Beside the pack", mp == exp::ManifestPlacement::beside, true, [this] { options.settings.manifest = exp::ManifestPlacement::beside; replan(); } },
                     { "None", mp == exp::ManifestPlacement::none, true, [this] { options.settings.manifest = exp::ManifestPlacement::none; replan(); } } }, hot);
    y += 42;
    text (g, device ? "Device profiles keep it out of the sample folder." : "Lists every file, its source and checksum.", { x, y, w, 22 }, 15, Weight::regular, col (C::ink3));
    y += 34;
    // Programs (beside the samples, one per folder). Not drawn in mockup 01: added for D-51's program generation.
    text (g, "Programs", { x, y, w, 20 }, 15, Weight::bold, col (C::ink2));
    y += 26;
    auto has = [this] (exp::ProgramFormat f) { return std::find (options.programs.begin(), options.programs.end(), f) != options.programs.end(); };
    auto toggle = [this] (exp::ProgramFormat f)
    {
        auto& v = options.programs;
        if (auto it = std::find (v.begin(), v.end(), f); it != v.end()) v.erase (it); else v.push_back (f);
        replan();
    };
    checkBox (g, x, y, "SFZ", has (exp::ProgramFormat::sfz), true, [toggle] { toggle (exp::ProgramFormat::sfz); }, hot);
    checkBox (g, x + 90, y, "Decent Sampler", has (exp::ProgramFormat::decentSampler), true, [toggle] { toggle (exp::ProgramFormat::decentSampler); }, hot);
    checkBox (g, x + 260, y, "MPC (.xpm)", has (exp::ProgramFormat::mpcXpm), true, [toggle] { toggle (exp::ProgramFormat::mpcXpm); }, hot);
    for (auto format : exp::allProgramFormats())   // every chosen program format that is not verified says so (D-52)
        if (const juce::String label = exp::programScreenLabel (format); has (format) && label.isNotEmpty())
        {
            y += 34;
            badge (g, x, y, label, Tone::warn);
        }

    close (0, y + 44);

    // ---- middle: audio, then what will be written
    x = mid.getX() + 30; w = mid.getWidth() - 60;
    y = open (1, mid) + 22;
    const bool narrow = w < 440;        // the two rows of choices one under the other
    text (g, "What will be written", { x, y, w, 22 }, 17, Weight::bold, col (C::ink));
    y += 30;
    if (scope.kind == exp::ExportScope::Kind::node || scope.kind == exp::ExportScope::Kind::libraryFolder)
    {
        // D-62: the folders inside a divider or folder, kept as they are or all files together.
        const auto layout = options.settings.hierarchy;
        const auto choose = [this] (exp::Hierarchy h) { return [this, h] { options.settings.hierarchy = h; replan(); }; };
        std::vector<Seg> ways { { "Keep the folders", layout == exp::Hierarchy::tree, true, choose (exp::Hierarchy::tree) },
                                { "All in one folder", layout == exp::Hierarchy::flat, true, choose (exp::Hierarchy::flat) } };
        if (layout == exp::Hierarchy::sections) ways.push_back ({ "First level only", true, true, {} });              // what some devices take: their profile asks for it
        segs (g, x, y, ways, hot);
        y += 44;
        if (layout == exp::Hierarchy::flat)           // D-63 (R06-04); with folders kept every place has its file, so there is nothing to choose
        {
            checkBox (g, x, y, "Write each sample once", options.settings.identicalOnce, true, [this] { options.settings.identicalOnce = ! options.settings.identicalOnce; replan(); }, hot);
            y += 28;
            y += para (g, "For a sample that is in several folders. Edited samples stay separate files.", x + 28, y, w - 28, 15, col (C::ink3)) + 12;
        }
    }
    {
        // The room the choices below leave, and at least 190 px; the rows scroll in it when they are more.
        const juce::Rectangle<float> tree (x, y, w, std::max (190.0f, mid.getBottom() - y - audioHeight - 24 - scrolled[1]));
        boxFill (g, tree, col (C::well), col (C::line));
        const auto rows = tree.reduced (1, 4);
        contentHeight[3] = layoutWritten (w);
        scrolled[3] = juce::jlimit (0.0f, std::max (0.0f, contentHeight[3] - rows.getHeight()), scrolled[3]);
        columnView[3] = rows.getIntersection (mid);
        if (plan)
        {
            g.saveState();
            g.reduceClipRegion (rows.toNearestInt());
            paintWritten (g, rows.withY (rows.getY() - scrolled[3]).withHeight (contentHeight[3]), columnView[3].getY(), columnView[3].getBottom());
            if (contentHeight[3] > rows.getHeight() + 1)
            {
                const float th = std::max (30.0f, rows.getHeight() * rows.getHeight() / contentHeight[3]);
                g.setColour (col (C::scrollThumb));
                g.fillRoundedRectangle (rows.getRight() - 9, rows.getY() + scrolled[3] / (contentHeight[3] - rows.getHeight()) * (rows.getHeight() - th), 6, th, 3);
            }
            g.restoreState();
        }
        else text (g, planningNow ? "Planning..." : status, tree.reduced (16, 12).withHeight (24), 15.5f, Weight::regular, col (C::ink3));
        y = tree.getBottom() + 22;
    }
    const float audioTop = y;
    text (g, "Audio", { x, y, w, 20 }, 15, Weight::bold, col (C::ink2));
    y += 28;
    radio (g, x, y, "Keep every file exactly as it is", keepAudio, true, [this] { setConvert (false, 0, 0); }, hot);
    y += 32;
    radio (g, x, y, "Convert what the target does not take", ! keepAudio, true, [this]
    {
        const auto& a = options.settings.audio;
        setConvert (true, a.sampleRate > 0 ? a.sampleRate : 44100, a.bitDepth > 0 ? a.bitDepth : 24);
    }, hot);
    y += 34;
    y += para (g, "Files that already fit are copied byte for byte, with their metadata.", x, y + 1, w, 15, col (C::ink3)) + 18;
    auto& a = options.settings.audio;
    const bool conv = ! keepAudio;
    const juce::String needConvert = "Choose \"Convert what the target does not take\" first.";
    text (g, "Sample rate", { x, y, 240, 20 }, 15, Weight::bold, col (C::ink2));
    const float x2 = narrow ? x : x + w * 0.5f + 10, y2 = narrow ? 76.0f : 0.0f;
    text (g, "Bit depth", { x2, y + y2, 200, 20 }, 15, Weight::bold, col (C::ink2));
    y += 26;
    segs (g, x, y, { { "Keep", ! conv || a.sampleRate == 0, conv, [this] { options.settings.audio.sampleRate = 0; replan(); }, needConvert },
                     { "44.1 kHz", conv && a.sampleRate == 44100, conv, [this] { options.settings.audio.sampleRate = 44100; replan(); }, needConvert },
                     { "48 kHz", conv && a.sampleRate == 48000, conv, [this] { options.settings.audio.sampleRate = 48000; replan(); }, needConvert } }, hot);
    segs (g, x2, y + y2, { { "Keep", ! conv || a.bitDepth == 0, conv, [this] { options.settings.audio.bitDepth = 0; replan(); }, needConvert },
                                     { "16-bit", conv && a.bitDepth == 16, conv, [this] { options.settings.audio.bitDepth = 16; options.settings.audio.floatOutput = false; replan(); }, needConvert },
                                     { "24-bit", conv && a.bitDepth == 24, conv, [this] { options.settings.audio.bitDepth = 24; options.settings.audio.floatOutput = false; replan(); }, needConvert } }, hot);
    y += 50 + y2;
    text (g, "Channels", { x, y, 240, 20 }, 15, Weight::bold, col (C::ink2));
    text (g, "Dither", { x2, y + y2, 200, 20 }, 15, Weight::bold, col (C::ink2));
    y += 26;
    segs (g, x, y, { { "Keep", true, true, {} },
                     { "Mono", false, false, {}, "Mono needs the renderer's channel conversion (tg.channels/1), a proposed method that is not validated, so it is not offered." } }, hot);
    const bool tpdf = a.ditherMode == "tpdf";
    segs (g, x2, y + y2, { { "When reducing (TPDF)", tpdf, true, [this] { options.settings.audio.ditherMode = "tpdf"; replan(); } },
                                     { "Off", ! tpdf, true, [this] { options.settings.audio.ditherMode = "none"; replan(); } } }, hot);
    y += 42 + y2;
    if (narrow)
        y += para (g, "Mono is not offered yet: its conversion is not validated. Dither is never added to unchanged copies.", x, y, w, 15, col (C::ink3)) + 22;
    else
    {
        const float h1 = para (g, "Kept by default. Mono is not offered yet: its conversion is not validated.", x, y, w * 0.5f - 10, 15, col (C::ink3));
        const float h2 = para (g, "Never added to unchanged copies.", x + w * 0.5f + 10, y, w * 0.5f - 10, 15, col (C::ink3));
        y += std::max (h1, h2) + 22;
    }
    audioHeight = y - audioTop;
    if (! cols.two) close (1, y);

    // ---- right: the checks, then the summary
    x = right.getX() + 30; w = rightW - 60;
    y = cols.two ? y + 6 : open (2, right) + 22;
    text (g, "Checks before anything is written", { x, y, w, 24 }, 18, Weight::bold, col (C::ink));
    y += 44;
    checkLines.clear();
    auto check = [&] (int state, const juce::String& title, const juce::String& sub)   // 1 ok, 0 warn, -1 refused, 2 not run
    {
        checkLines.add (title + "\t" + sub);
        const juce::Rectangle<float> icon (x, y, 22, 22);
        if (state == 1) tick (g, icon, col (C::sel));
        else if (state == -1) cross (g, icon, col (C::coral));
        else if (state == 0) bang (g, icon, col (C::amber));
        else dash (g, icon, col (C::ink3));
        const float th = para (g, title, x + 36, y, w - 36, 16.5f, col (C::ink), Weight::bold);
        const float h = sub.isEmpty() ? 0 : para (g, sub, x + 36, y + th + 3, w - 36, 15, col (C::ink2)) + 3;
        y += std::max (22.0f, th) + h + 9;
    };
    if (! plan) check (2, planningNow ? "Checking..." : "Not checked", status);
    else
    {
        const auto& pf = plan->preflight;
        const auto code = pf.status.code;
        namespace e = exp::errc;
        const bool destOk = code != e::destinationMissing && code != e::destinationInsideLibrary && code != e::libraryInsideDestination && code != e::permissionDenied;
        bool usable = true;
        if (nameKnown)
        {
            const auto named = exp::checkPackName (options.packName.value_or (std::string()), options.settings.rules, options.kind);
            check (named.ok() ? 1 : -1, named.ok() ? "The name can be used" : "The pack needs a name", named.ok() ? juce::String() : u8 (named.problem));
            usable = named.ok();
        }
        check (destOk ? (code == e::destinationExists ? -1 : 1) : -1,
               destOk ? (code == e::destinationExists ? "A pack with this name is already there" : usable ? "Nothing with this name is there yet" : "Destination can be used") : refusalTitle (code),
               destOk ? (code == e::destinationExists ? "choose another name or destination; nothing is replaced" : "the destination is a folder you chose, not inside a library")
                      : u8 (pf.status.message));
        {
            std::size_t gone = 0, edited = 0;
            for (const auto& i : plan->plan.items)
            {
                if (i.info.ref.kind == exp::ItemRef::Kind::virtualSample && ! i.sameAs) ++edited;
            }
            gone = plan->unavailable.size();
            const auto n = plan->plan.items.size() - plan->writtenOnce;
            juce::String which;                                  // the first few by name; all of them stand in the list
            std::size_t named = 0;
            for (const auto& [k, why] : plan->unavailable)
            {
                if (named == 3) { which += "; and " + plural (gone - named, "more", "more"); break; }
                const auto& i = plan->plan.items[k].info;
                which += (named++ == 0 ? "" : "; ") + (i.name.empty() ? juce::String ("a sample") : u8 (i.name)) + ": " + u8 (why);
            }
            if (gone > 0 && options.leaveOutUnavailable)
            {
                check (0, plural (gone, "sample is", "samples are") + " left out", which);
                y += paintChoice (g, x + 36, y, "Do not leave out", [this] { leaveOutUnavailable (false); }) + 12;
            }
            else if (gone > 0)
            {
                check (-1, plural (gone, "source is", "sources are") + " not available", which);
                if (scope.kind != exp::ExportScope::Kind::kit) y += paintChoice (g, x + 36, y, gone == 1 ? "Leave it out" : "Leave them out", [this] { leaveOutUnavailable (true); }) + 12;
            }
            else check (1, n == 1 ? juce::String ("The source is available") : "All " + juce::String ((int) n) + " sources are available",
                        edited == 0 ? juce::String ("originals only") : plural (edited, "edited sample is", "edited samples are") + " rendered with " + (edited == 1 ? "its" : "their") + " processing");
        }
        if (plan->writtenOnce > 0)
        {
            juce::String places;                                 // the first few; all of them stand in the list and in the manifest
            std::size_t named = 0;
            for (const auto& i : plan->plan.issues)
                if (i.code == exp::writtenOnceIssueCode && ++named <= 2) places << (named == 1 ? "" : "; ") << u8 (i.detail);
            if (plan->writtenOnce > 2) places << "; and " << plural (plan->writtenOnce - 2, "more", "more");
            check (0, plural (plan->writtenOnce, "copy is", "copies are") + " not written again", places);
        }
        const bool checked = code != e::destinationMissing;   // the pre-flight stops before the destination's checks
        const bool spaceOk = code != e::notEnoughSpace;
        if (checked) check (spaceOk ? 1 : -1, "Space: " + bytesText (pf.requiredBytes) + " needed, " + bytesText (pf.availableBytes) + " free", "the estimate plus 10 %");
        else check (2, "Space", "checked when you choose a destination");
        if (pf.destinationCaseInsensitive)
            check (1, "Name case checked on the destination", *pf.destinationCaseInsensitive ? "it treats Kick and KICK as one name; a test file was written and removed"
                                                                                               : "it keeps Kick and KICK apart; a test file was written and removed");
        std::size_t collisions = 0;                               // names changed, or files left out, because another has the name
        juce::String renamed;
        for (const auto& i : plan->plan.issues)
            if (i.code == "collision-renamed" || i.code == "collision-skipped" || i.code == "collision")
                if (++collisions <= 2)
                {
                    const auto* of = i.item && *i.item < plan->plan.items.size() ? &plan->plan.items[*i.item] : nullptr;
                    renamed << (renamed.isEmpty() ? "" : "; ")
                            << (of == nullptr ? "a folder is written as " + u8 (i.detail).fromLastOccurrenceOf ("written as ", false, false)
                                : of->skipped ? "\"" + u8 (of->info.name) + "\" is left out" : "\"" + u8 (of->info.name) + "\" is written as \"" + u8 (of->fileName) + "\"");
                }
        if (collisions > 2) renamed << "; and " << plural (collisions - 2, "more", "more");
        check (pf.clashes.empty() ? (collisions ? 0 : 1) : -1, pf.clashes.empty() ? (collisions ? plural (collisions, "name clash", "name clashes") + " in the pack" : juce::String ("No name clashes")) : juce::String ("Names clash"),
               pf.clashes.empty() ? collisions ? renamed : plural (plan->plan.items.size() - plan->writtenOnce, "name", "names") + ", compared the way the target compares them"
                                  : plural (pf.clashes.size(), "clash", "clashes") + " on this destination");
        if (plan->plan.emptyFolders > 0) check (0, plural (plan->plan.emptyFolders, "empty folder is", "empty folders are") + " not written", namesText (plan->plan.emptyFolderNames, 3) + ": no sample goes into " + juce::String (plan->plan.emptyFolders == 1 ? "it" : "them"));
        for (const auto& i : plan->plan.issues)
            if (i.code == exp::tooDeepIssueCode) check (-1, "Too many folders inside each other", u8 (i.detail));
        std::size_t longest = 0;
        for (const auto& i : plan->plan.items) longest = std::max (longest, (std::size_t) juce::String::fromUTF8 ((plan->plan.rootName + "/" + i.relativePath).c_str()).length());
        if (checked)
            check (pf.longPaths.empty() ? 1 : -1, pf.longPaths.empty() ? "Every path within the target's limits" : "A path is too long",
                   pf.longPaths.empty() ? "longest: " + juce::String ((int) longest) + " characters" : u8 (pf.longPaths.front().reason));
        else check (2, "Path lengths", "checked when you choose a destination; longest in the pack: " + juce::String ((int) longest) + " characters");
        std::size_t errs = 0, warns = 0;
        for (const auto& f : plan->qa.findings) (f.severity == exp::QaFinding::Severity::error ? errs : warns)++;
        juce::String qaSub;
        for (const auto& f : plan->qa.findings) { qaSub += (qaSub.isEmpty() ? "" : "; ") + u8 (f.reason); if (qaSub.length() > 90) break; }
        check (errs ? -1 : warns ? 0 : 1, errs ? "Pack QA: " + plural (errs, "error", "errors") + (warns ? ", " + plural (warns, "warning", "warnings") : juce::String())
                                         : warns ? "Pack QA: " + plural (warns, "warning", "warnings") : juce::String ("Pack QA: nothing found"),
               qaSub);
        std::size_t unverified = 0, untested = 0;
        for (const auto& i : plan->plan.issues) { if (i.code == exp::unverifiedIssueCode) ++unverified; if (i.code == exp::formatUnverifiedIssueCode) ++untested; }
        if (unverified) check (0, "Hardware compatibility unverified", "said in the manifest and the report: " + plural (unverified, "note", "notes"));
        if (untested) check (0, "Untested in a player", "said in the manifest and the report: " + plural (untested, "note", "notes"));
    }
    // the summary box
    const float sh = 170;
    const juce::Rectangle<float> sum (x, cols.two ? y + 10 : std::max (y + 10, right.getBottom() - scrolled[2] - sh - 26), w, sh);
    boxFill (g, sum, col (C::well), col (C::line));
    auto sumRow = [&] (int i, const juce::String& k, std::size_t v)
    {
        const float ry = sum.getY() + 16 + i * 37;
        text (g, k, { sum.getX() + 22, ry, sum.getWidth() - 90, 30 }, 16.5f, Weight::regular, col (C::ink));
        text (g, juce::String ((int) v), { sum.getRight() - 90, ry, 68, 30 }, 16.5f, Weight::bold, col (C::ink), juce::Justification::centredRight);
    };
    if (plan)
    {
        sumRow (0, "Files to write", plan->plan.items.size() - plan->skipped);
        sumRow (1, "Copied as they are", plan->copies);
        sumRow (2, "Converted", plan->conversions);
        sumRow (3, "Rendered from recipes", plan->renders);
    }
    close (cols.two ? 1 : 2, sum.getBottom() + 26);
}

void ExportSheet::paintRefusals (juce::Graphics& g, juce::Rectangle<float> body)
{
    const float rightW = 400 * body.getWidth() / 1400;
    const auto left = body.withRight (body.getRight() - rightW - 1), right = body.withLeft (body.getRight() - rightW);
    g.setColour (col (C::line));
    g.fillRect (right.getX() - 1, body.getY(), 1.0f, body.getHeight());
    float x = left.getX() + 30, y = body.getY() + 26, w = left.getWidth() - 60;
    const juce::String bannerLead = "Nothing was written. ";
    const juce::String bannerRest = "These checks run before any file is created. The destination was only touched to test how it compares names; that test file was removed.";
    const float bh = paraHeight (bannerLead + bannerRest, w - 26, 15.5f) + 22;
    boxFill (g, { x, y, w, bh }, col (C::dangerBg), col (C::dangerBorder));
    para (g, bannerRest, x + 13, y + 11, w - 26, 15.5f, col (C::dangerInk), Weight::regular, bannerLead, col (C::ink));
    y += bh + 16;
    if (! plan) return;
    const auto& pf = plan->preflight;
    struct Card { juce::String title, code, reason; std::vector<juce::String> paths; std::vector<Seg> actions; std::size_t count = 1; };
    std::vector<Card> cards;
    std::set<std::string> covered;
    if (! exp::isNone (pf.status))
    {
        Card c { refusalTitle (pf.status.code), u8 (pf.status.code), u8 (pf.status.message), {}, {} };
        namespace e = exp::errc;
        if (pf.status.code == e::nameCollision)
            for (const auto& cl : pf.clashes) c.paths.push_back (u8 (cl.path) + " is the same name as " + u8 (cl.sameAs));
        if (pf.status.code == e::pathTooLong)
            for (const auto& lp : pf.longPaths) c.paths.push_back (u8 (lp.path) + "  (" + juce::String ((int) lp.units) + " of " + juce::String ((int) lp.limit) + ")");
        if (pf.status.code == e::notEnoughSpace || pf.status.code == e::destinationInsideLibrary || pf.status.code == e::destinationMissing
            || pf.status.code == e::libraryInsideDestination || pf.status.code == e::permissionDenied)
            c.actions.push_back ({ "Choose another destination", false, true, [this] { chooseDestination(); } });
        if (pf.status.code == e::nameCollision)
            c.actions.push_back ({ "Plan with this card's rules (adds _2)", false, true, [this]
            {
                options.settings.rules = exp::NameRules::forFs (exp::TargetFs::exfat);
                options.settings.collisions = exp::CollisionPolicy::suffix;
                replan();
                showPage (Page::settings);
            } });
        if (pf.status.code == e::pathTooLong)
            c.actions.push_back ({ "Use a flatter layout", false, true, [this] { options.settings.hierarchy = exp::Hierarchy::flat; replan(); showPage (Page::settings); } });
        cards.push_back (std::move (c));
        covered.insert (pf.status.message);
    }
    // Samples refused for the same reason share a card, in the order of the first of each.
    std::map<std::string, std::pair<std::string, std::string>> ofSample;      // a blocker's line -> the sample's name, the reason
    for (const auto& i : plan->plan.issues)
        if (i.severity == exp::PlanIssue::Severity::error && i.item && *i.item < plan->plan.items.size())
        {
            const auto& name = plan->plan.items[*i.item].info.name;
            ofSample["'" + name + "': " + i.detail] = { name, i.detail };
        }
    std::map<std::string, std::vector<std::string>> sameReason;
    for (const auto& b : plan->blockers)
        if (const auto it = ofSample.find (b); it != ofSample.end() && ! covered.count (b)) sameReason[it->second.second].push_back (it->second.first);
    for (const auto& b : plan->blockers)
    {
        if (covered.count (b)) continue;
        if (b.rfind ("pack QA: ", 0) == 0) continue;
        if (const auto it = ofSample.find (b); it != ofSample.end() && sameReason[it->second.second].size() > 1)
        {
            const auto& names = sameReason[it->second.second];
            if (names.front() != it->second.first || ! covered.insert (it->second.second).second) continue;   // on the first one's card
            constexpr std::size_t shown = 4;
            juce::StringArray first;
            for (std::size_t k = 0; k < std::min (shown, names.size()); ++k) first.add ("'" + u8 (names[k]) + "'");
            juce::String who = plural (names.size(), "sample", "samples") + " (" + first.joinIntoString (", ")
                             + (names.size() > shown ? " and " + plural (names.size() - shown, "more", "more") : juce::String()) + "): ";
            cards.push_back ({ "The plan cannot be written as it is", "invalid_plan", who + u8 (it->second.second), {}, {}, names.size() });
            continue;
        }
        const auto deep = std::any_of (plan->plan.issues.begin(), plan->plan.issues.end(), [&] (const exp::PlanIssue& i) { return i.code == exp::tooDeepIssueCode && i.detail == b; });
        if (deep)
            cards.push_back ({ "Too many folders inside each other", "too_deep", u8 (b), {},
                               { { "All in one folder", false, true, [this] { options.settings.hierarchy = exp::Hierarchy::flat; replan(); showPage (Page::settings); } } } });
        else cards.push_back ({ "The plan cannot be written as it is", "invalid_plan", u8 (b), {}, {} });
    }
    std::size_t qaErrors = 0;
    for (const auto& f : plan->qa.findings) if (f.severity == exp::QaFinding::Severity::error) ++qaErrors;
    if (const auto gone = options.leaveOutUnavailable ? 0 : plan->unavailable.size(); gone > 0 && qaErrors >= gone && options.qaErrorsBlock)
    {
        // Each of them is one of pack QA's errors; said here by name, with what can be done (D-62).
        Card c { plural (gone, "sample is", "samples are") + " not available", "missing_source", "Connect the library or put the file back, or leave " + juce::String (gone == 1 ? "it" : "them") + " out of the pack.", {}, {}, gone };
        for (const auto& [k, why] : plan->unavailable) c.paths.push_back (u8 (plan->plan.items[k].info.name) + ": " + u8 (why));
        constexpr std::size_t most = 5;
        if (c.paths.size() > most) { c.paths.resize (most - 1); c.paths.push_back ("and " + plural (gone - (most - 1), "more", "more")); }
        if (scope.kind != exp::ExportScope::Kind::kit) c.actions.push_back ({ gone == 1 ? "Leave it out" : "Leave them out", false, true, [this] { leaveOutUnavailable (true); } });
        cards.insert (cards.begin() + (exp::isNone (pf.status) ? 0 : 1), std::move (c));
        qaErrors -= gone;
    }
    if (qaErrors && options.qaErrorsBlock)
        cards.push_back ({ "Pack QA found " + plural (qaErrors, "error", "errors"), "pack_qa", "Errors block the export until they are fixed (owner question F-4, provisional).", {},
                           { { juce::String::fromUTF8 ("Pack QA\xE2\x80\xA6"), false, true, [this] { showPage (Page::qa); } } }, qaErrors });
    refusalsSaid = 0;
    std::size_t total = 0;
    for (const auto& c : cards) total += c.count;
    for (std::size_t k = 0; k < cards.size(); ++k)
    {
        auto& c = cards[k];
        const float rh = paraHeight (c.reason, w - 190, 15.5f);
        const auto height = [&] { return 22 + 30 + rh + 10 + (float) c.paths.size() * 46 + (c.actions.empty() ? 0 : 52) + 14; };
        const float bottom = body.getBottom() - 10 - (k + 1 < cards.size() ? 34 : 0);      // room for the last line
        if (k == 0 && y + height() > bottom && c.paths.size() > 1)       // one card longer than the page: its list is shortened, and says so
        {
            const auto all = c.paths.size();
            while (c.paths.size() > 1 && y + height() > bottom) c.paths.pop_back();
            c.paths.back() = "and " + plural (all - c.paths.size() + 1, "more name", "more names");
        }
        const float h = height();
        if (y + h > bottom)
        {
            text (g, "and " + plural (total - refusalsSaid, "more problem", "more problems"), { x, y, w, 26 }, 15.5f, Weight::bold, col (C::coral));
            refusalsSaid = total;
            break;
        }
        refusalsSaid += c.count;
        boxFill (g, { x, y, w, h }, col (C::well), col (C::dangerBorder));
        badge (g, x + 20, y + 20, "Refused", Tone::err);
        text (g, c.title, { x + 140, y + 18, w - 330, 30 }, 18, Weight::bold, col (C::ink));
        text (g, c.code, { x + w - 260, y + 18, 240, 30 }, 15, Weight::regular, col (C::ink3), juce::Justification::centredRight);
        float cy = y + 58;
        cy += para (g, c.reason, x + 140, cy, w - 170, 15.5f, col (C::ink2)) + 10;
        for (const auto& p : c.paths)
        {
            boxFill (g, { x + 140, cy, w - 160, 38 }, col (C::raised), col (C::raised), 6);
            text (g, p, { x + 152, cy, w - 184, 38 }, 15, Weight::regular, col (C::ink));
            cy += 46;
        }
        float ax = x + 140;
        for (const auto& a : c.actions)
        {
            const float aw = textWidth (fnt (15.5f, Weight::semibold), a.label) + 34;
            const juce::Rectangle<float> r (ax, cy + 4, aw, 38);
            boxFill (g, r, col (C::raised), col (C::line));
            text (g, a.label, r, 15.5f, Weight::semibold, col (C::ink), juce::Justification::centred);
            hot.push_back ({ r, a.action, true, {}, a.label });
            ax += aw + 12;
        }
        y += h + 14;
    }

    // right: all checks and the counts
    x = right.getX() + 30; y = body.getY() + 22; w = rightW - 60;
    text (g, "All checks", { x, y, w, 24 }, 18, Weight::bold, col (C::ink));
    y += 44;
    auto check = [&] (int state, const juce::String& title, const juce::String& sub)   // 1 passed, 0 refused, 2 not checked
    {
        if (state == 1) tick (g, { x, y, 22, 22 }, col (C::sel)); else if (state == 0) cross (g, { x, y, 22, 22 }, col (C::coral)); else dash (g, { x, y, 22, 22 }, col (C::ink3));
        text (g, title, { x + 36, y - 2, w - 36, 26 }, 16.5f, Weight::bold, col (C::ink));
        y += 34 + para (g, sub, x + 36, y + 25, w - 36, 15, col (C::ink2));
    };
    namespace e = exp::errc;
    const auto code = pf.status.code;
    check (code != e::destinationMissing && code != e::destinationInsideLibrary && code != e::libraryInsideDestination ? 1 : 0,
           code == e::destinationInsideLibrary ? "Destination is inside a library" : code == e::destinationMissing ? "Destination" : "Destination exists",
           code == e::destinationInsideLibrary || code == e::libraryInsideDestination ? u8 (pf.status.message)
                                                                                      : juce::String ("not inside a library, and no library inside it"));
    const bool checked = ! pf.target.empty();   // empty: the pre-flight stopped before the destination's checks
    check (checked ? (code != e::notEnoughSpace ? 1 : 0) : 2, "Space", checked ? bytesText (pf.requiredBytes) + " needed, " + bytesText (pf.availableBytes) + " free"
                                                                               : juce::String ("not checked: no usable destination"));
    if (pf.destinationCaseInsensitive) check (1, "Name case tested on the destination", *pf.destinationCaseInsensitive ? "case-insensitive; the test file was removed" : "case-sensitive; the test file was removed");
    check (pf.clashes.empty() ? 1 : 0, "Name clashes", pf.clashes.empty() ? juce::String ("none") : plural (pf.clashes.size(), "clash", "clashes"));
    check (checked ? (pf.longPaths.empty() ? 1 : 0) : 2, "Path lengths", ! checked ? juce::String ("not checked: no usable destination")
                                                                          : pf.longPaths.empty() ? juce::String ("within the limits") : plural (pf.longPaths.size(), "path", "paths") + " over the limit");
    std::size_t offline = 0;
    if (! options.leaveOutUnavailable) offline = plan->unavailable.size();
    check (offline == 0 ? 1 : 0, "Sources", offline ? plural (offline, "source is", "sources are") + " not available" : plural (plan->plan.items.size(), "source", "sources") + " online");
    const float sh = 130;
    const juce::Rectangle<float> sum (x, body.getBottom() - sh - 80, w, sh);
    boxFill (g, sum, col (C::well), col (C::line));
    // Every file that a check refuses, once each: by the pre-flight, by the plan's own errors and by pack QA.
    std::set<std::string> refusedFiles;
    const auto refuse = [&] (const std::optional<std::size_t>& item, const std::string& path)
    { refusedFiles.insert (item && *item < plan->plan.items.size() ? "item " + std::to_string (*item) : path); };
    std::map<std::string, std::size_t> itemAt;
    for (std::size_t i = 0; i < plan->plan.items.size(); ++i) itemAt.emplace (plan->plan.rootName + "/" + plan->plan.items[i].relativePath, i);
    for (const auto& c : pf.clashes) refuse (c.item, c.path);
    for (const auto& l : pf.longPaths) refuse (l.item, l.path);
    for (const auto& i : plan->plan.issues) if (i.severity == exp::PlanIssue::Severity::error && i.item) refuse (i.item, {});
    if (options.qaErrorsBlock)
        for (const auto& f : plan->qa.findings)
            if (f.severity == exp::QaFinding::Severity::error)
            {
                const auto it = itemAt.find (f.path);
                refuse (it == itemAt.end() ? std::nullopt : std::optional<std::size_t> (it->second), f.path);
            }
    const std::size_t refused = refusedFiles.size();
    refusedCount = refused;
    const std::pair<juce::String, std::size_t> rows[] = { { "Items in the plan", plan->plan.items.size() }, { "Refused by these checks", refused }, { "Written so far", 0 } };
    for (int i = 0; i < 3; ++i)
    {
        const float ry = sum.getY() + 14 + i * 37;
        text (g, rows[i].first, { sum.getX() + 22, ry, sum.getWidth() - 90, 30 }, 16.5f, Weight::regular, col (C::ink));
        text (g, juce::String ((int) rows[i].second), { sum.getRight() - 90, ry, 68, 30 }, 16.5f, Weight::bold, i == 1 && refused ? col (C::coral) : col (C::ink),
              juce::Justification::centredRight);
    }
    para (g, "Each refused item keeps its reason in the export report.", x, sum.getBottom() + 16, w, 15, col (C::ink3));
}

void ExportSheet::paintQa (juce::Graphics& g, juce::Rectangle<float> body)
{
    const float rightW = 400 * body.getWidth() / 1400;
    const auto left = body.withRight (body.getRight() - rightW - 1), right = body.withLeft (body.getRight() - rightW);
    g.setColour (col (C::line));
    g.fillRect (right.getX() - 1, body.getY(), 1.0f, body.getHeight());
    if (! plan) return;
    const auto& qa = plan->qa;
    std::size_t errs = 0, warns = 0;
    for (const auto& f : qa.findings) (f.severity == exp::QaFinding::Severity::error ? errs : warns)++;
    const bool contentRequested = options.qa.contentChecks;
    const std::vector<std::pair<juce::String, juce::String>> notRun = contentRequested
        ? std::vector<std::pair<juce::String, juce::String>> {}
        : std::vector<std::pair<juce::String, juce::String>> { { "True peak", "no limit set" }, { "DC offset", "no limit set" }, { "Leading silence", "no limit set" },
                                                               { "Loudness spread", "no limit set" }, { "Clipping", "not requested with the others" } };
    float x = left.getX() + 30, y = body.getY() + 22, w = left.getWidth() - 60;
    float bx = x;
    bx += badge (g, bx, y, plural (errs, "error", "errors"), Tone::err) + 10;
    bx += badge (g, bx, y, plural (warns, "warning", "warnings"), Tone::warn) + 10;
    badge (g, bx, y, plural (notRun.size() + qa.notRun.size(), "check not run", "checks not run"), Tone::copy);
    text (g, plural (qa.itemsChecked, "item checked", "items checked"), { x + w - 260, y, 260, 26 }, 15.5f, Weight::regular, col (C::ink2), juce::Justification::centredRight);
    y += 44;
    std::vector<const exp::QaFinding*> sorted;
    for (const auto& f : qa.findings) sorted.push_back (&f);
    std::stable_sort (sorted.begin(), sorted.end(), [] (auto* a, auto* b) { return a->severity == exp::QaFinding::Severity::error && b->severity != exp::QaFinding::Severity::error; });
    std::size_t drawn = 0;
    for (const auto* f : sorted)
    {
        const bool err = f->severity == exp::QaFinding::Severity::error;
        const juce::String code = juce::String (exp::qaCheckName (f->check)) + (f->target.empty() ? juce::String() : juce::String::fromUTF8 (" \xC2\xB7 ") + u8 (f->target));
        const float rh = paraHeight (u8 (f->reason), w - 170, 15.5f);
        const float h = 20 + 30 + rh + (f->path.empty() ? 12 : 40);
        if (y + h > body.getBottom() - 12) break;
        boxFill (g, { x, y, w, h }, col (C::well), err ? col (C::dangerBorder) : col (C::warnBorder));
        badge (g, x + 20, y + 18, err ? "Error" : "Warning", err ? Tone::err : Tone::warn);
        text (g, qaTitle (f->check), { x + 140, y + 16, w - 480, 30 }, 18, Weight::bold, col (C::ink));
        text (g, code, { x + w - 340, y + 16, 320, 30 }, 15, Weight::regular, col (C::ink3), juce::Justification::centredRight);
        float cy = y + 54;
        cy += para (g, u8 (f->reason), x + 140, cy, w - 170, 15.5f, col (C::ink2));
        if (! f->path.empty()) text (g, u8 (f->path), { x + 140, cy + 4, w - 170, 26 }, 15.5f, Weight::regular, col (C::ink));
        y += h + 14;
        ++drawn;
    }
    if (drawn < sorted.size()) text (g, juce::String::fromUTF8 ("\xE2\x80\xA6 and ") + juce::String ((int) (sorted.size() - drawn)) + " more (Save report lists them all)",
                                     { x, y, w, 24 }, 15, Weight::regular, col (C::ink3));
    if (sorted.empty()) text (g, "Nothing found in the plan.", { x, y, w, 26 }, 16, Weight::regular, col (C::ink2));

    x = right.getX() + 30; y = body.getY() + 22; w = rightW - 60;
    text (g, "Checks not run", { x, y, w, 24 }, 18, Weight::bold, col (C::ink));
    y += 42;
    auto item = [&] (int state, const juce::String& title, const juce::String& sub)
    {
        if (state == 1) tick (g, { x, y, 22, 22 }, col (C::sel)); else dash (g, { x, y, 22, 22 }, col (C::amber));
        text (g, title, { x + 36, y - 2, w - 36, 26 }, 16.5f, Weight::bold, col (C::ink));
        y += 34 + para (g, sub, x + 36, y + 25, w - 36, 15, col (C::ink2));
    };
    for (const auto& [t, s] : notRun) item (0, t, s);
    for (const auto& n : qa.notRun) item (0, u8 (n.substr (0, n.find (':'))), u8 (n.find (':') == std::string::npos ? std::string() : n.substr (n.find (':') + 2)));
    y += 6;
    const juce::String note = "These need limits you choose (true peak in dBTP, DC offset, leading silence in ms, loudness spread in LU; owner question F-3). "
                              "Until then they do not run, and the report says so.";
    const float nh = paraHeight (note, w - 26, 15) + 22;
    boxFill (g, { x, y, w, nh }, col (C::warnBg), col (C::warnBorder));
    para (g, note, x + 13, y + 11, w - 26, 15, col (C::warnInk));
    y += nh + 24;
    text (g, "Passed", { x, y, w, 24 }, 18, Weight::bold, col (C::ink));
    y += 42;
    const float passedLimit = body.getBottom() - 116 - 20;
    auto none = [&] (std::initializer_list<exp::QaCheck> checks)
    {
        for (const auto& f : qa.findings) for (auto c : checks) if (f.check == c) return false;
        return true;
    };
    using Q = exp::QaCheck;
    std::vector<std::pair<juce::String, juce::String>> passed;
    if (none ({ Q::missingSource, Q::sourceChanged })) passed.push_back ({ "Sources present and unchanged", "every source online, sizes as scanned" });
    if (none ({ Q::nameCollision, Q::nameInvalid, Q::nameTooLong, Q::pathTooLong })) passed.push_back ({ "Names and paths fit " + u8 (fsLabel (options.settings.rules.fs)), "no invalid or over-long names" });
    if (none ({ Q::duplicateContent })) passed.push_back ({ "No audio twice", "every copy and render is different" });
    if (none ({ Q::formatNotAccepted })) passed.push_back ({ "Formats", "every file in a format the target lists" });
    std::size_t listed = 0;
    for (const auto& [t, sub] : passed)
    {
        if (y + 52 > passedLimit - (listed + 1 < passed.size() ? 30 : 0)) break;
        item (1, t, sub);
        ++listed;
    }
    if (listed < passed.size())
    {
        juce::String rest;
        for (std::size_t i = listed; i < passed.size(); ++i) rest += (rest.isEmpty() ? "" : ", ") + passed[i].first;
        text (g, "Also passed: " + rest, { x, y, w, 24 }, 15, Weight::regular, col (C::ink2));
    }
    const juce::Rectangle<float> m (x, body.getBottom() - 116, w, 92);
    boxFill (g, m, col (C::well), col (C::line));
    text (g, "QA method", { m.getX() + 22, m.getY() + 12, 160, 30 }, 16.5f, Weight::regular, col (C::ink));
    text (g, u8 (qa.version), { m.getRight() - 180, m.getY() + 12, 158, 30 }, 16.5f, Weight::bold, col (C::ink), juce::Justification::centredRight);
    text (g, "Changes made by QA", { m.getX() + 22, m.getY() + 50, 200, 30 }, 16.5f, Weight::regular, col (C::ink));
    text (g, "none", { m.getRight() - 180, m.getY() + 50, 158, 30 }, 16.5f, Weight::bold, col (C::ink), juce::Justification::centredRight);
}

void ExportSheet::paintRunning (juce::Graphics& g, juce::Rectangle<float> body)
{
    if (! progress) return;
    const float x = body.getX() + 60, w = body.getWidth() - 120;
    float y = body.getY() + 80;
    const auto stage = progress->stage.load();
    const char* stageText = stage == exp::ExportProgress::writing ? "Writing files (copying, converting and rendering)"
                          : stage == exp::ExportProgress::verifying ? "Reading every written file back and checking it against the plan"
                          : stage == exp::ExportProgress::recording ? "Recording the export in the library"
                          : "Preparing";
    text (g, stageText, { x, y, w, 30 }, 20, Weight::bold, col (C::ink));
    y += 52;
    const auto total = std::max<std::size_t> (1, progress->total.load());
    const auto done = std::min (progress->done.load(), total);
    const juce::Rectangle<float> bar (x, y, w, 14);
    boxFill (g, bar, col (C::well), col (C::line), 7);
    g.setColour (col (C::sel));
    g.fillRoundedRectangle (bar.withWidth (std::max (14.0f, bar.getWidth() * (float) done / (float) total)), 7);
    y += 34;
    text (g, juce::String ((int) done) + " of " + plural (total, "file", "files") + juce::String::fromUTF8 (" \xC2\xB7 ") + plural ((std::size_t) progress->renders.load(), "render", "renders")
             + juce::String::fromUTF8 (" \xC2\xB7 ") + juce::String ((juce::Time::getMillisecondCounterHiRes() - startedMs) / 1000.0, 2) + " s",
          { x, y, w, 26 }, 16.5f, Weight::regular, col (C::ink2));
    y += 60;
    para (g, "Files are written into a hidden staging folder beside the destination and moved into place only when every one is written, "
             "so a stopped or failed export leaves nothing half-written. Renders go through the render cache, pinned for this export.",
          x, y, w * 0.7f, 16, col (C::ink2));
    if (cancel && cancel->cancelled()) text (g, "Stopping...", { x, y + 90, w, 26 }, 16.5f, Weight::bold, col (C::amber));
}


namespace {

juce::String kHzText (double rate)
{
    const double k = rate / 1000.0;
    if (std::fabs (k - std::round (k)) < 1e-9) return juce::String ((int) std::lround (k));
    juce::String r (k, 2);
    while (r.endsWithChar ('0')) r = r.dropLastCharacters (1);
    return r;
}

juce::String formatText (double rate, int bits, bool isFloat, int channels)
{
    const juce::String r = kHzText (rate);
    return r + juce::String::fromUTF8 (" kHz \xC2\xB7 ") + juce::String (bits) + (isFloat ? "-bit float" : "-bit") + juce::String::fromUTF8 (" \xC2\xB7 ")
         + (channels == 1 ? juce::String ("mono") : channels == 2 ? juce::String ("stereo") : juce::String (channels) + " ch");
}

juce::String stepsText (const PlannedItem& i, const exp::OutputFormat& f, const std::string& wordNote)
{
    if (i.method == PlannedItem::Method::copy) return "none: the file is copied byte for byte, with its metadata";
    juce::StringArray parts;
    if (i.info.ref.kind == exp::ItemRef::Kind::virtualSample) parts.add ("rendered from its recipe");
    if (std::fabs (f.sampleRate - i.info.sampleRate) > 1e-9) parts.add ("resampled to " + kHzText (f.sampleRate) + " kHz");
    if (! wordNote.empty()) parts.add (u8 (wordNote));
    else if (f.bitDepth != i.info.bitDepth || f.isFloat != i.info.isFloat)
        parts.add (juce::String (i.info.bitDepth) + juce::String::fromUTF8 (" \xE2\x86\x92 ") + juce::String (f.bitDepth) + (f.isFloat ? "-bit float" : "-bit"));
    if (f.container != i.info.container) parts.add (u8 (i.info.container) + juce::String::fromUTF8 (" \xE2\x86\x92 ") + u8 (f.container));
    if (parts.isEmpty()) parts.add ("written again in the same format");
    // Dither as it is applied to this file (the planner's decision, D-55), whether or not the depth changes.
    if (! f.isFloat) parts.add (f.dither == "tpdf" ? "TPDF dither, once, at the final word length"
                                : exp::reducesWordLength (i, f) ? "no dither (switched off)" : "no dither: the samples are exact at this word length");
    return parts.joinIntoString ("; ");
}

void playGlyph (juce::Graphics& g, juce::Rectangle<float> r, bool pause, juce::Colour c)
{
    g.setColour (c);
    if (pause)
    {
        const float w = r.getWidth() * 0.18f;
        g.fillRoundedRectangle ({ r.getCentreX() - w * 1.6f, r.getY() + r.getHeight() * 0.22f, w, r.getHeight() * 0.56f }, 1.5f);
        g.fillRoundedRectangle ({ r.getCentreX() + w * 0.6f, r.getY() + r.getHeight() * 0.22f, w, r.getHeight() * 0.56f }, 1.5f);
        return;
    }
    juce::Path t;
    t.addTriangle (r.getX() + r.getWidth() * 0.34f, r.getY() + r.getHeight() * 0.22f, r.getX() + r.getWidth() * 0.34f, r.getBottom() - r.getHeight() * 0.22f,
                   r.getRight() - r.getWidth() * 0.22f, r.getCentreY());
    g.fillPath (t);
}

} // namespace

void ExportSheet::paintPreviews (juce::Graphics& g, juce::Rectangle<float> body)
{
    const float rightW = 420 * body.getWidth() / 1400;
    const auto left = body.withRight (body.getRight() - rightW - 1), right = body.withLeft (body.getRight() - rightW);
    g.setColour (col (C::line));
    g.fillRect (right.getX() - 1, body.getY(), 1.0f, body.getHeight());
    if (! plan) return;
    auto& model = host.appModel();
    const auto& p = plan->plan;
    const auto* profile = exp::findProfile (options.profileId);
    const auto& a = p.settings.audio;

    // ---- left: target, the files, the selected file's waveform and the A/B switch
    float x = left.getX() + 30, y = body.getY() + 22, w = left.getWidth() - 60;
    juce::String target = (profile ? u8 (profile->name) + " " + u8 (profile->version) : u8 (options.profileId)) + ": ";
    if (a.mode == exp::AudioTarget::Mode::keepOriginal) target += "every file kept as it is";
    else
    {
        target += "convert to " + (a.sampleRate > 0 ? kHzText (a.sampleRate) + " kHz" : juce::String ("the same rate"))
                + ", " + (a.bitDepth > 0 ? juce::String (a.bitDepth) + "-bit" : juce::String ("the same depth")) + ", channels kept";
    }
    text (g, "Target", { x, y, 70, 26 }, 15.5f, Weight::bold, col (C::ink2));
    text (g, target, { x + 72, y, w - 330, 26 }, 15.5f, Weight::regular, col (C::ink));
    if (profile) if (const auto label = exp::profileScreenLabel (*profile); ! label.empty()) badge (g, x + w - 200, y, u8 (label), Tone::warn);
    y += 46;
    const float cFile = x + 66, cHow = x + w * 0.37f, cWrites = x + w * 0.55f, cPrev = x + w * 0.77f;
    text (g, "File in the pack", { cFile, y, 260, 26 }, 15.5f, Weight::bold, col (C::ink2));
    text (g, "How it is made", { cHow, y, 200, 26 }, 15.5f, Weight::bold, col (C::ink2));
    text (g, "Writes", { cWrites, y, 200, 26 }, 15.5f, Weight::bold, col (C::ink2));
    text (g, "Preview", { cPrev, y, 200, 26 }, 15.5f, Weight::bold, col (C::ink2));
    y += 34;
    g.setColour (col (C::line));
    g.fillRect (x, y, w, 1.0f);
    const float waveTop = body.getBottom() - 300;
    std::size_t shown = 0;
    for (const auto& item : p.items)
    {
        const float rh = 50;
        if (y + rh > waveTop - 10) break;
        const juce::Rectangle<float> row (x, y, w, rh);
        const bool sel = item.index == selectedItem;
        if (sel) { g.setColour (col (C::sel).withAlpha (0.14f)); g.fillRect (row.reduced (0, 1)); }
        const juce::Rectangle<float> btn (x + 14, y + 9, 32, 32);
        const bool thisPlaying = sel && playingSide && exportedSide && model.playing();
        g.setColour (thisPlaying ? col (C::sel) : col (C::raised));
        g.fillEllipse (btn);
        g.setColour (col (C::line));
        if (! thisPlaying) g.drawEllipse (btn.reduced (0.5f), 1);
        playGlyph (g, btn.reduced (6), thisPlaying, thisPlaying ? col (C::selInk) : (item.skipped || ! item.info.online ? col (C::ink3) : col (C::ink)));
        const bool usable = ! item.skipped && item.info.online;
        hot.push_back ({ btn, [this, i = item.index] { if (thisPlayingFor (i)) { host.appModel().stop(); playingSide = false; repaint(); } else previewItem (i, true); }, usable,
                         item.skipped ? u8 (item.skipReason) : juce::String ("The source is offline.") });
        hot.push_back ({ row.withLeft (btn.getRight() + 4), [this, i = item.index] { previewItem (i, false); }, true, {} });
        text (g, u8 (item.skipped ? item.info.name : item.relativePath), { cFile, y, cHow - cFile - 12, rh }, 16, Weight::regular, usable ? col (C::ink) : col (C::ink3));
        const bool copy = item.method == PlannedItem::Method::copy;
        const bool virt = item.info.ref.kind == exp::ItemRef::Kind::virtualSample;
        badge (g, cHow, y + 12, copy ? "Copied as it is" : virt ? "From its recipe" : "Converted", copy ? Tone::copy : virt ? Tone::render : Tone::conv);
        const auto f = exp::outputFormatFor (item, a);
        text (g, usable ? formatText (f.sampleRate, f.bitDepth, f.isFloat, f.channels) : juce::String::fromUTF8 ("\xE2\x80\x94"), { cWrites, y, cPrev - cWrites - 10, rh }, 15.5f,
              Weight::regular, col (C::ink));
        juce::String pv;
        juce::Colour pc = col (C::ink3);
        const auto st = previewState (item.index);
        if (! item.info.online) pv = "source offline";
        else if (item.skipped) pv = "not exported";
        else if (copy) pv = "the source file itself";
        else if (st == PreviewState::making) { pv = juce::String::fromUTF8 ("rendering\xE2\x80\xA6"); pc = col (C::ink2); }
        else if (st == PreviewState::made) { pv = "rendered, kept in the cache"; pc = col (C::ink); }
        else if (st == PreviewState::failed) { pv = "failed: " + u8 (previewErrors[item.index]); pc = col (C::coral); }
        else pv = "not made yet";
        text (g, pv, { cPrev, y, x + w - cPrev, rh }, 15.5f, Weight::regular, pc);
        y += rh;
        g.setColour (col (C::line));
        g.fillRect (x, y, w, 1.0f);
        ++shown;
    }
    if (shown < p.items.size())
        text (g, juce::String::fromUTF8 ("\xE2\x80\xA6 and ") + juce::String ((int) (p.items.size() - shown)) + " more files", { cFile, y + 4, 300, 24 }, 15, Weight::regular, col (C::ink3));

    // the selected file, as written (or its source while A plays)
    const PlannedItem* sel = selectedItem < p.items.size() ? &p.items[selectedItem] : nullptr;
    const bool showingSource = playingSide && ! exportedSide;
    if (sel)
        text (g, u8 (sel->info.name) + (showingSource ? ": the source" : ": as written for the target"), { x, waveTop, w, 26 }, 16.5f, Weight::bold, col (C::ink));
    const juce::Rectangle<float> wave (x, waveTop + 34, w, 190);
    boxFill (g, wave, col (C::well), col (C::line));
    const exp::PreviewAudio* audio = shownPreview ? (showingSource ? &shownPreview->source : &shownPreview->exported) : nullptr;
    const auto inner = wave.reduced (16, 14);
    if (audio && audio->frames > 0)
    {
        const int cols = (int) inner.getWidth();
        const double dur = (double) audio->frames / std::max (1.0, audio->sampleRate);
        double pos = playingSide && model.playing() ? model.positionSeconds() : -1;
        const float playX = pos >= 0 ? inner.getX() + inner.getWidth() * (float) std::min (1.0, pos / dur) : -1.0f;
        if (playX > 0) { g.setColour (col (C::sel).withAlpha (0.18f)); g.fillRect (inner.withRight (playX)); }
        g.setColour (col (C::waveTile));
        const float mid = inner.getCentreY(), half = inner.getHeight() * 0.5f;
        for (int c = 0; c < cols; ++c)
        {
            const auto from = (std::size_t) ((double) c / cols * (double) audio->frames), to = (std::size_t) ((double) (c + 1) / cols * (double) audio->frames);
            float lo = 0, hi = 0;
            for (const auto& ch : audio->channels)
                for (std::size_t k = from; k < std::max (from + 1, to) && k < ch.size(); ++k) { lo = std::min (lo, ch[k]); hi = std::max (hi, ch[k]); }
            g.fillRect (inner.getX() + (float) c, mid - hi * half, 1.0f, std::max (1.0f, (hi - lo) * half));
        }
        if (playX > 0) { g.setColour (col (C::amber)); g.fillRect (playX, inner.getY(), 2.0f, inner.getHeight()); }
    }
    else
        text (g, sel && previewState (selectedItem) == PreviewState::making ? juce::String::fromUTF8 ("Rendering the preview\xE2\x80\xA6")
                 : sel && previewState (selectedItem) == PreviewState::failed ? "The preview could not be made: " + u8 (previewErrors[selectedItem])
                 : juce::String ("Choose a file, or press its play button."), inner, 16, Weight::regular, col (C::ink3), juce::Justification::centred);
    float bx = x;
    const float by = wave.getBottom() + 20;
    for (int side = 0; side < 2; ++side)
    {
        const bool asExported = side == 1;
        const juce::String label = asExported ? "As exported" : "Source";
        const float bw = textWidth (fnt (16, Weight::semibold), label) + 56;
        const juce::Rectangle<float> r (bx, by, bw, 42);
        const bool on = playingSide && exportedSide == asExported && model.playing();
        const bool chosen = exportedSide == asExported;
        boxFill (g, r, col (C::raised), chosen ? col (C::sel) : col (C::line));
        playGlyph (g, { r.getX() + 12, r.getY() + 11, 20, 20 }, on, col (C::ink));
        text (g, label, r.withTrimmedLeft (38), 16, Weight::semibold, col (C::ink));
        hot.push_back ({ r, [this, asExported] { playSide (asExported); }, shownPreview != nullptr, "Make the preview first: press a file's play button." });
        bx += bw + 14;
    }
    // the mockup's line, and under it (F-8, provisional) the gain the level matching applies
    const float lmw = w - (bx - x) - 250;
    text (g, juce::String ("switch while playing to compare") + (levelMatch ? " (level matched)" : " (not level matched)"),
          { bx + 4, by - 1, lmw, 22 }, 15.5f, Weight::regular, col (C::ink2));
    const juce::String gain = ! shownPreview ? juce::String()
        : ! levelMatch ? juce::String ("both play at their own level")
        : shownPreview->levelMatchDb == 0.0 ? juce::String ("no gain needed")
        : "as exported " + juce::String (shownPreview->levelMatchDb >= 0 ? "+" : "") + juce::String (shownPreview->levelMatchDb, 1) + " dB, to the source's RMS";
    text (g, gain, { bx + 4, by + 21, lmw, 22 }, 15, Weight::regular, col (C::ink3));
    segs (g, x + w - 236, by + 4, { { "Level match", levelMatch, true, [this] { setLevelMatch (true); } }, { "Off", ! levelMatch, true, [this] { setLevelMatch (false); } } }, hot);

    // ---- right: the selected file, where previews are kept, the counts and actions
    x = right.getX() + 30; y = body.getY() + 22; w = rightW - 60;
    if (sel)
    {
        text (g, u8 (sel->fileName), { x, y, w, 28 }, 18, Weight::bold, col (C::ink));
        y += 44;
        const auto f = exp::outputFormatFor (*sel, a);
        const double secs = sel->info.sampleRate > 0 ? (double) sel->info.frames / sel->info.sampleRate : 0;
        auto row = [&] (const juce::String& k, const juce::String& v)
        {
            text (g, k, { x, y, 130, 26 }, 16, Weight::bold, col (C::ink2));
            y += std::max (34.0f, para (g, v, x + 140, y + 2, w - 140, 16, col (C::ink)) + 10);
        };
        row ("Source", formatText (sel->info.sampleRate, sel->info.bitDepth, sel->info.isFloat, sel->info.channels) + ", " + juce::String (secs, 2) + " s");
        row ("As exported", formatText (f.sampleRate, f.bitDepth, f.isFloat, f.channels));
        row ("Steps", stepsText (*sel, f, exp::wordLengthNote (*sel, plan->plan.settings.audio)));
        row ("Channels", f.channels == sel->info.channels ? "kept (" + juce::String (f.channels == 1 ? "mono" : f.channels == 2 ? "stereo" : juce::String (f.channels) + " ch") + ")"
                                                         : juce::String (sel->info.channels) + juce::String::fromUTF8 (" \xE2\x86\x92 ") + juce::String (f.channels));
    }
    y = std::max (y + 6, body.getY() + 270.0f);
    const juce::String lead = "Where previews are kept. ";
    const juce::String rest = plan->packProjectUuid.empty()
        ? "A converted or rendered preview is made once, in Sonic Vault's render cache, and kept while this sheet is open. The export uses the same file. "
          "Nothing is written into the pack or into your library."
        : "A converted or rendered preview is made once, in Sonic Vault's render cache, and kept for this pack project. The export uses the same file. "
          "Nothing is written into the pack or into your library.";
    const float nh = paraHeight (lead + rest, w - 26, 15) + 22;
    boxFill (g, { x, y, w, nh }, col (C::well), col (C::line));
    para (g, rest, x + 13, y + 11, w - 26, 15, col (C::ink2), Weight::regular, lead, col (C::ink));
    y += nh + 14;
    std::size_t toRender = 0, made = 0;
    for (const auto& item : p.items)
        if (! item.skipped && item.method == PlannedItem::Method::render) { ++toRender; if (previewState (item.index) == PreviewState::made) ++made; }
    const juce::Rectangle<float> sum (x, y, w, 132);
    boxFill (g, sum, col (C::well), col (C::line));
    const std::pair<juce::String, juce::String> rows[] = {
        { "Previews made", juce::String ((int) made) + " of " + juce::String ((int) toRender) + " to render" },
        { plan->packProjectUuid.empty() ? "Kept while open" : "Kept for this project", bytesText (stats.bytes) },
        { "Copies", "play the source" } };
    for (int i = 0; i < 3; ++i)
    {
        const float ry = sum.getY() + 12 + i * 38;
        text (g, rows[i].first, { sum.getX() + 20, ry, sum.getWidth() - 190, 30 }, 16.5f, Weight::regular, col (C::ink));
        text (g, rows[i].second, { sum.getRight() - 190, ry, 170, 30 }, 16.5f, Weight::bold, col (C::ink), juce::Justification::centredRight);
    }
    para (g, "Released previews stay in the cache until it needs the space.", x, body.getY() + previewButtonsTop + 56, w, 15, col (C::ink3));
}

juce::String ExportSheet::reportHeadline() const
{
    if (! result) return "Export failed";
    return result->report.state == exp::JobState::completed ? "Exported " : "Export ended: ";
}

juce::String ExportSheet::reportStateWord() const
{
    if (! result) return "Failed";
    switch (result->report.state)
    {
        case exp::JobState::completed: return "Completed";
        case exp::JobState::completedWithErrors: return "Completed with errors";
        case exp::JobState::cancelled: return "Stopped";
        case exp::JobState::failed: return "Failed";
    }
    return "Failed";
}

juce::String ExportSheet::readBackWord() const
{
    if (! result || result->report.count (exp::ItemState::done) == 0) return "Nothing was written";   // a failed or stopped job
    const auto& v = result->verify;
    if (v.passed() && result->report.state == exp::JobState::completedWithErrors) return "The files that were written read back correctly";
    return v.passed() ? juce::String ("Read back: every check passed") : "Read back: " + juce::String ((int) (v.failed + v.errors)) + " problems";
}

void ExportSheet::paintReport (juce::Graphics& g, juce::Rectangle<float> body)
{
    const float rightW = 460 * body.getWidth() / 1400;
    const auto left = body.withRight (body.getRight() - rightW - 1), right = body.withLeft (body.getRight() - rightW);
    g.setColour (col (C::line));
    g.fillRect (right.getX() - 1, body.getY(), 1.0f, body.getHeight());
    float x = left.getX() + 30, y = body.getY() + 22, w = left.getWidth() - 60;
    if (! result)
    {
        const float h = paraHeight (runError, w - 26, 16) + 24;
        boxFill (g, { x, y, w, h }, col (C::dangerBg), col (C::dangerBorder));
        para (g, runError, x + 13, y + 12, w - 26, 16, col (C::dangerInk));
        return;
    }
    const auto& r = *result;
    const auto& rep = r.report;
    const bool ok = rep.state == exp::JobState::completed;
    const juce::String stateWord = reportStateWord();
    float bx = x;
    bx += badge (g, bx, y, stateWord, ok ? Tone::ok : Tone::err) + 10;
    const bool nothingWritten = rep.count (exp::ItemState::done) == 0;   // a failed or stopped job: there is nothing to read back
    bx += badge (g, bx, y, readBackWord(), nothingWritten || ! r.verify.passed() ? Tone::err : ok ? Tone::ok : Tone::copy) + 10;
    y += 44;
    text (g, "Written to", { x, y, w, 22 }, 15, Weight::bold, col (C::ink2));
    y += 26;
    field (g, { x, y, w, 42 }, rep.target.empty() || nothingWritten ? juce::String ("nothing was written") : u8 (pathToUtf8 (rep.target)), {}, false);
    y += 60;
    if (! exp::isNone (rep.destinationError))
    {
        const juce::String lead = refusalTitle (rep.destinationError.code) + juce::String (". ");
        const float h = paraHeight (lead + u8 (rep.destinationError.message), w - 26, 15.5f, Weight::bold) + 22;   // measured with the bold lead, so it never overflows
        boxFill (g, { x, y, w, h }, col (C::dangerBg), col (C::dangerBorder));
        para (g, u8 (rep.destinationError.message), x + 13, y + 11, w - 26, 15.5f, col (C::dangerInk), Weight::regular, lead, col (C::ink));
        y += h + 14;
    }
    text (g, "Files", { x, y, w, 22 }, 15, Weight::bold, col (C::ink2));
    y += 28;
    const juce::Rectangle<float> list (x, y, w, body.getBottom() - y - 24);
    boxFill (g, list, col (C::well), col (C::line));
    float ly = list.getY() + 10;
    reportRows.clear();
    // What was not written comes first, so that it is never cut off by the files that were (D-59).
    // What was left out by choice stands at the end, with its reason: it is no failure.
    // Where files are named as the reason, the others that were stopped with them (cancelled) are one line, not one each.
    const auto failed = rep.count (exp::ItemState::failed), stopped = rep.count (exp::ItemState::cancelled);
    const auto notWritten = failed > 0 ? failed : rep.items.size() - rep.count (exp::ItemState::done) - rep.count (exp::ItemState::skipped);
    std::size_t said = 0;
    for (const auto& o : rep.items)
    {
        if (o.state == exp::ItemState::done || o.state == exp::ItemState::skipped || (failed > 0 && o.state == exp::ItemState::cancelled)) continue;
        if (ly + 28 * 2 > list.getBottom() - 6 && said + 1 < notWritten)
        {
            const auto rest = "and " + plural (notWritten - said, "more file", "more files") + " not written";
            reportRows.add (rest);
            text (g, rest,
                  { list.getX() + 46, ly, list.getWidth() - 62, 26 }, 15.5f, Weight::bold, col (C::coral));
            ly = list.getBottom();
            break;
        }
        ++said;
        cross (g, { list.getX() + 14, ly + 3, 20, 20 }, col (C::coral));
        const auto& item = plan->plan.items[o.index];
        const juce::String why = o.code.empty() ? juce::String (o.state == exp::ItemState::cancelled ? "not written: the export did not complete" : "not written")
                                                : u8 (exp::errorText (o.code, o.detail));
        reportRows.add (u8 (item.info.name));
        text (g, u8 (item.info.name) + juce::String::fromUTF8 (" \xE2\x80\x94 ") + why,
              { list.getX() + 46, ly, list.getWidth() - 62, 26 }, 15.5f, Weight::regular, col (C::coral));
        ly += 28;
    }
    if (failed > 0 && stopped > 0 && ly + 28 <= list.getBottom() - 6)
    {
        const auto rest = juce::String (stopped == 1 ? "The other file was" : "The other " + juce::String ((int) stopped) + " files were") + " not written either: a pack is written whole or not at all";
        reportRows.add (rest);
        dash (g, { list.getX() + 14, ly + 3, 20, 20 }, col (C::ink3));
        text (g, rest, { list.getX() + 46, ly, list.getWidth() - 62, 26 }, 15.5f, Weight::regular, col (C::ink2));
        ly += 28;
    }
    for (const auto& f : r.verify.files)
    {
        if (ly >= list.getBottom()) break;
        if (ly + 28 > list.getBottom() - 6) { text (g, juce::String::fromUTF8 ("\xE2\x80\xA6"), { list.getX() + 16, ly, 40, 24 }, 15, Weight::regular, col (C::ink3)); break; }
        const bool pass = f.passed();
        if (pass) tick (g, { list.getX() + 14, ly + 3, 20, 20 }, col (C::sel)); else cross (g, { list.getX() + 14, ly + 3, 20, 20 }, col (C::coral));
        juce::String note;
        if (! pass)
            for (const auto& c : f.checks) if (c.outcome != exp::VerifyOutcome::pass) { note = u8 (c.check) + ": expected " + u8 (c.expected) + ", found " + u8 (c.found); break; }
        if (pass && f.item && *f.item < result->report.items.size())
        {
            for (const auto& item : plan->plan.items) if (item.index == *f.item) { note = u8 (exp::methodText (item, plan->plan.settings.audio)); break; }
        }
        if (pass && ! f.item) note = f.kind == "program" ? "program" : f.kind == "manifest" ? "manifest" : "";
        const float pw = std::min (textWidth (fnt (15.5f), u8 (f.path)) + 4, list.getWidth() * 0.55f);
        reportRows.add (u8 (f.path));
        text (g, u8 (f.path), { list.getX() + 46, ly, pw, 26 }, 15.5f, Weight::regular, col (C::ink));
        text (g, note, { list.getX() + 56 + pw, ly, list.getWidth() - pw - 72, 26 }, 15, Weight::regular, pass ? col (C::ink3) : col (C::coral));
        ly += 28;
        if (f.item && *f.item < rep.items.size())   // SV-ENG-002: what was left out of this file, under it
            for (const auto& n : rep.items[*f.item].notes)
            {
                if (ly + 28 > list.getBottom() - 6) break;
                text (g, u8 (n), { list.getX() + 46, ly - 4, list.getWidth() - 62, 26 }, 15, Weight::regular, col (C::ink));
                ly += 28;
            }
    }

    for (const auto& o : rep.items)
    {
        if (o.state != exp::ItemState::skipped) continue;
        if (ly + 28 > list.getBottom() - 6)
        {
            if (ly < list.getBottom()) text (g, juce::String::fromUTF8 ("\xE2\x80\xA6"), { list.getX() + 16, ly, 40, 24 }, 15, Weight::regular, col (C::ink3));
            break;
        }
        const auto& item = plan->plan.items[o.index];
        juce::String line = u8 (item.info.name);
        if (! item.nodePath.empty()) { line << " in "; for (std::size_t k = 0; k < item.nodePath.size(); ++k) line << (k == 0 ? "" : "/") << u8 (item.nodePath[k]); }
        line << juce::String::fromUTF8 (" \xE2\x80\x94 ") << u8 (o.detail);
        reportRows.add (line);
        dash (g, { list.getX() + 14, ly + 3, 20, 20 }, col (C::ink3));
        text (g, line, { list.getX() + 46, ly, list.getWidth() - 62, 26 }, 15.5f, Weight::regular, col (C::ink2));
        ly += 28;
    }

    x = right.getX() + 30; y = body.getY() + 22; w = rightW - 60;
    text (g, "Summary", { x, y, w, 24 }, 18, Weight::bold, col (C::ink));
    y += 40;
    const auto once = nothingWritten ? 0 : plan->writtenOnce;
    const int lines = once > 0 ? 7 : 6;
    const juce::Rectangle<float> sum (x, y, w, 37 * (float) lines + 24);
    boxFill (g, sum, col (C::well), col (C::line));
    std::size_t copies = 0, conversions = 0, renders = 0;
    for (const auto& item : plan->plan.items)
    {
        if (item.index >= rep.items.size() || rep.items[item.index].state != exp::ItemState::done) continue;
        if (item.method == PlannedItem::Method::copy) ++copies;
        else if (item.info.ref.kind == exp::ItemRef::Kind::sample) ++conversions;
        else ++renders;
    }
    const std::pair<juce::String, juce::String> rows[] = {
        { "Files written", juce::String ((int) rep.count (exp::ItemState::done)) },
        { "Copied as they are", juce::String ((int) copies) },
        { "Converted", juce::String ((int) conversions) },
        { "Rendered from recipes", juce::String ((int) renders) },
        { "Not written", juce::String ((int) (rep.items.size() - rep.count (exp::ItemState::done) - once)) },
        { "Programs", juce::String ((int) rep.extraFiles.size()) },
        { "Copies not written again", juce::String ((int) once) } };
    for (int i = 0; i < lines; ++i)
    {
        const float ry = sum.getY() + 12 + i * 37;
        text (g, rows[i].first, { sum.getX() + 22, ry, sum.getWidth() - 110, 30 }, 16.5f, Weight::regular, col (C::ink));
        text (g, rows[i].second, { sum.getRight() - 110, ry, 88, 30 }, 16.5f, Weight::bold, col (C::ink), juce::Justification::centredRight);
    }
    y = sum.getBottom() + 22;
    if (! nothingWritten && plan->plan.emptyFolders > 0)
        y += para (g, namesText (plan->plan.emptyFolderNames, 3) + ".", x, y, w, 15.5f, col (C::ink2), Weight::regular,
                   plural (plan->plan.emptyFolders, "empty folder", "empty folders") + " not written: ", col (C::ink)) + 14;
    text (g, "Validation", { x, y, w, 24 }, 18, Weight::bold, col (C::ink));
    y += 36;
    y += para (g, u8 (r.verify.summary()) + " (" + u8 (r.verify.version) + ").", x, y, w, 15.5f, col (C::ink2)) + 8;
    for (const auto& n : r.verify.notRun) y += para (g, "Not run: " + u8 (n), x, y, w, 15, col (C::ink3)) + 6;
    if (writtenQa && ! nothingWritten)   // no pack: nothing for pack QA to say
    {
        std::size_t e = 0, wn = 0;
        for (const auto& f : writtenQa->findings) (f.severity == exp::QaFinding::Severity::error ? e : wn)++;
        y += para (g, "Pack QA on the written pack: " + plural (e, "error", "errors") + ", " + plural (wn, "warning", "warnings") + ".", x, y + 6, w, 15.5f, col (C::ink2)) + 14;
    }
    std::size_t unverified = 0, untested = 0;
    for (const auto& i : plan->plan.issues) { if (i.code == exp::unverifiedIssueCode) ++unverified; if (i.code == exp::formatUnverifiedIssueCode) ++untested; }
    if (untested)
    {
        const juce::String note = "Untested in a player: the SFZ or Decent Sampler files are written from the formats' documentation. Sonic Vault does not claim "
                                  "that a player reads them as intended. The manifest and the report say so.";
        const float nh = paraHeight (note, w - 26, 15) + 22;
        boxFill (g, { x, y, w, nh }, col (C::warnBg), col (C::warnBorder));
        para (g, note, x + 13, y + 11, w - 26, 15, col (C::warnInk));
        y += nh + 12;
    }
    if (unverified)
    {
        const juce::String note = "Hardware compatibility unverified: Sonic Vault does not claim that this pack loads on the device, or that an MPC program opens. "
                                  "The manifest and the report say so.";
        const float nh = paraHeight (note, w - 26, 15) + 22;
        boxFill (g, { x, y, w, nh }, col (C::warnBg), col (C::warnBorder));
        para (g, note, x + 13, y + 11, w - 26, 15, col (C::warnInk));
        y += nh + 12;
    }
    if (! r.recordError.empty()) y += para (g, "Not recorded in the library: " + u8 (r.recordError), x, y, w, 15, col (C::coral)) + 6;
    text (g, (r.seconds < 1.0 ? juce::String ((int) std::lround (r.seconds * 1000.0)) + " ms" : juce::String (r.seconds, 1) + " s") + juce::String::fromUTF8 (" \xC2\xB7 job ") + u8 (r.jobUuid.substr (0, 8)), { x, body.getBottom() - 44, w, 24 }, 15,
          Weight::regular, col (C::ink3));
}

// ---- the kit builder -----------------------------------------------------------------------------------------

namespace {
const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
juce::String noteName (int n) { return juce::String (noteNames[n % 12]) + juce::String (n / 12 - 2); }   // C1 = 36 (the mockup's naming)
} // namespace

KitBuilderSheet* KitBuilderSheet::show (juce::Component& owner, ExportHost& host, std::vector<exp::ItemRef> items, std::string name)
{
    auto* s = new KitBuilderSheet (host, std::move (items), std::move (name));
    s->setBounds (owner.getLocalBounds());
    owner.addAndMakeVisible (s);
    s->grabKeyboardFocus();
    return s;
}

KitBuilderSheet::KitBuilderSheet (ExportHost& h, std::vector<exp::ItemRef> items, std::string name) : host (h), pool (std::move (items))
{
    setWantsKeyboardFocus (true);
    names = itemNames (host.appModel(), pool);
    kit.name = name.empty() ? std::string ("Kit") : name;
    for (std::size_t i = 0; i < pool.size() && i < 16; ++i)
    {
        exp::KitPad pad;
        pad.note = 36 + (int) i;
        pad.label = names.count (pool[i]) ? names[pool[i]] : std::string();
        pad.layers.push_back ({ pool[i], 1, 127, 0 });
        kit.pads.push_back (std::move (pad));
    }
    for (int n = (int) kit.pads.size(); n < 16; ++n) { exp::KitPad pad; pad.note = 36 + n; kit.pads.push_back (pad); }
    for (auto* b : { &closeButton, &exportButton, &addButton, &splitButton, &rrButton, &removeButton }) addAndMakeVisible (b);
    closeButton.onClick = [this] { close(); };
    exportButton.onClick = [this]
    {
        if (! plan || ! plan->canExport() || ! onExportKit) { status = "Fix the kit's errors first."; repaint(); return; }
        exp::ExportScope s;
        s.kind = exp::ExportScope::Kind::kit;
        s.kit = kit;
        // empty pads are left out of the kit that is exported (they stay silent in the program)
        s.kit.pads.erase (std::remove_if (s.kit.pads.begin(), s.kit.pads.end(), [] (const exp::KitPad& p) { return p.layers.empty(); }), s.kit.pads.end());
        s.label = kit.name;
        auto f = onExportKit;
        close();
        f (s);
    };
    splitButton.onClick = [this] { splitVelocityEvenly(); };
    rrButton.onClick = [this] { makeRoundRobin(); };
    removeButton.onClick = [this] { removeLayer(); };
    addButton.onClick = [this]
    {
        std::vector<OrgMenu::Item> items;
        for (const auto& r : pool)
        {
            OrgMenu::Item i;
            i.text = u8 (names.count (r) ? names[r] : std::to_string (r.id)) + (r.kind == exp::ItemRef::Kind::virtualSample ? "  (virtual)" : "");
            i.action = [this, r] { addLayer (r); };
            items.push_back (i);
        }
        OrgMenu::show (*this, std::move (items), addButton.getBounds().getBottomLeft(), 360);
    };
    replan();
}

KitBuilderSheet::~KitBuilderSheet() = default;

void KitBuilderSheet::close()
{
    setVisible (false);
    juce::Component::SafePointer<KitBuilderSheet> self (this);
    juce::MessageManager::callAsync ([self] { if (self != nullptr) delete self.getComponent(); });
}

juce::Rectangle<int> KitBuilderSheet::box() const { return getLocalBounds().withSizeKeepingCentre (std::min (1400, getWidth() - 60), std::min (912, getHeight() - 50)); }

void KitBuilderSheet::addLayer (exp::ItemRef item)
{
    if (selected < 0 || selected >= (int) kit.pads.size()) return;
    auto& pad = kit.pads[(std::size_t) selected];
    pad.layers.push_back ({ item, 1, 127, 0 });
    if (pad.label.empty() && names.count (item)) pad.label = names[item];
    replan();
}

void KitBuilderSheet::splitVelocityEvenly()
{
    if (selected < 0 || selected >= (int) kit.pads.size()) return;
    auto& layers = kit.pads[(std::size_t) selected].layers;
    const int n = (int) layers.size();
    for (int i = 0; i < n; ++i)
    {
        layers[(std::size_t) i].loVel = 1 + (127 * i) / n;
        layers[(std::size_t) i].hiVel = (127 * (i + 1)) / n;
        layers[(std::size_t) i].roundRobin = 0;
    }
    replan();
}

void KitBuilderSheet::removeLayer()
{
    if (selected >= 0 && selected < (int) kit.pads.size() && ! kit.pads[(std::size_t) selected].layers.empty()) { kit.pads[(std::size_t) selected].layers.pop_back(); replan(); }
}

void KitBuilderSheet::makeRoundRobin()
{
    if (selected < 0 || selected >= (int) kit.pads.size()) return;
    auto& layers = kit.pads[(std::size_t) selected].layers;
    for (std::size_t i = 0; i < layers.size(); ++i) { layers[i].loVel = 1; layers[i].hiVel = 127; layers[i].roundRobin = layers.size() > 1 ? (int) i + 1 : 0; }
    replan();
}

void KitBuilderSheet::replan()
{
    ++generation;
    planningNow = true;
    auto svc = host.service();
    if (! svc) { planningNow = false; status = "Unavailable: " + u8 (host.openError()); repaint(); return; }
    exp::ExportScope s;
    s.kind = exp::ExportScope::Kind::kit;
    s.kit = kit;
    s.kit.pads.erase (std::remove_if (s.kit.pads.begin(), s.kit.pads.end(), [] (const exp::KitPad& p) { return p.layers.empty(); }), s.kit.pads.end());
    s.label = kit.name;
    exp::ExportOptions o;
    o.preflightChecks = false;   // planning only: no destination is touched while the kit is edited
    const auto gen = generation;
    juce::Component::SafePointer<KitBuilderSheet> safe (this);
    auto alive = host.appModel().aliveFlag();
    if (s.kit.pads.empty()) { planningNow = false; plan.reset(); repaint(); return; }
    host.appModel().startWorker ([svc, s, o, gen, safe, alive]
    {
        auto r = std::make_shared<Result<exp::PreparedExport>> (svc->prepare (s, o));
        juce::MessageManager::callAsync ([r, gen, safe, alive]
        {
            if (! alive->load() || safe == nullptr || safe->generation != gen) return;
            safe->planningNow = false;
            if (*r) safe->plan = std::make_shared<const exp::PreparedExport> (std::move (**r)); else { safe->plan.reset(); safe->status = u8 (r->error().message); }
            safe->repaint();
        });
    });
    repaint();
}

void KitBuilderSheet::resized()
{
    const auto b = box();
    const int fy = b.getBottom() - 72 + 17;
    int x = b.getRight() - 36;
    for (auto* button : { &exportButton, &closeButton })
    {
        const int w = std::max (button->idealWidth() + 8, 96);
        x -= w;
        button->setBounds (x, fy, w, 40);
        x -= 14;
    }
    const float leftW = 440 * b.getWidth() / 1400.0f, rightW = 380 * b.getWidth() / 1400.0f;
    // the pad's actions, in rows within the middle column
    const int mx = b.getX() + (int) leftW + 30, mright = b.getRight() - (int) rightW - 30;
    int ax = mx, by = b.getY() + 69 + 540;
    for (auto* button : { &addButton, &splitButton, &rrButton, &removeButton })
    {
        const int w = button->idealWidth() + 8;
        if (ax > mx && ax + w > mright) { ax = mx; by += 52; }
        button->setBounds (ax, by, w, 40);
        ax += w + 12;
    }
}

int KitBuilderSheet::padAt (juce::Point<float> p) const
{
    for (std::size_t i = 0; i < padAreas.size(); ++i) if (padAreas[i].contains (p)) return (int) i;
    return -1;
}

bool KitBuilderSheet::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;wave;aif;aiff;aifc;flac;mp3;ogg;m4a;caf")) return true;
    return false;
}

void KitBuilderSheet::filesDropped (const juce::StringArray& files, int x, int y)
{
    const int pad = padAt ({ (float) x, (float) y });
    dropPad = -1;
    if (pad < 0 || pad >= (int) kit.pads.size()) { status = "Drop samples on a pad."; repaint(); return; }
    auto& model = host.appModel();
    std::size_t added = 0, outside = 0;
    for (const auto& f : files)
    {
        // only samples of a registered library: the kit refers to the catalogue's samples, never to loose files
        const auto id = model.sampleIdForPath (utf8ToPath (f.toStdString()));
        if (! id) { ++outside; continue; }
        const exp::ItemRef ref { exp::ItemRef::Kind::sample, *id };
        if (std::find (pool.begin(), pool.end(), ref) == pool.end()) pool.push_back (ref);
        if (! names.count (ref)) for (auto& [r, n] : itemNames (model, { ref })) names[r] = n;
        auto& layers = kit.pads[(std::size_t) pad].layers;
        layers.push_back ({ ref, 1, 127, 0 });
        if (kit.pads[(std::size_t) pad].label.empty() && names.count (ref)) kit.pads[(std::size_t) pad].label = names[ref];
        ++added;
    }
    selected = pad;
    status = added ? plural (added, "sample", "samples") + " added to pad " + juce::String (pad + 1)
                       + (outside ? "; " + plural (outside, "file is", "files are") + " not in a library (add its folder as a library first)" : juce::String())
                   : juce::String ("Those files are not in a library: add their folder as a library first.");
    if (added) replan(); else repaint();
}

bool KitBuilderSheet::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { close(); return true; }
    return true;
}

void KitBuilderSheet::mouseUp (const juce::MouseEvent& e)
{
    for (const auto& h : hot)
        if (h.area.contains (e.position)) { if (h.enabled && h.action) h.action(); else { status = h.reason; repaint(); } return; }
}

void KitBuilderSheet::paint (juce::Graphics& g)
{
    hot.clear();
    g.fillAll (col (C::scrim));
    const auto bi = box();
    const auto b = bi.toFloat();
    juce::DropShadow (col (C::scrim).withAlpha (0.6f), 70, { 0, 30 }).drawForRectangle (g, bi);
    boxFill (g, b, col (C::panel), col (C::line), 12);
    g.setColour (col (C::line));
    g.fillRect (b.getX(), b.getY() + 68, b.getWidth(), 1.0f);
    g.fillRect (b.getX(), b.getBottom() - 72, b.getWidth(), 1.0f);
    std::size_t used = 0, layers = 0;
    std::set<exp::ItemRef> distinct;
    for (const auto& p : kit.pads) { if (! p.layers.empty()) ++used; layers += p.layers.size(); for (const auto& l : p.layers) distinct.insert (l.item); }
    mark (g, { b.getX() + 24, b.getY() + 22, 34, 24 });
    const juce::String title = "Kit builder: " + u8 (kit.name);
    const float tw = textWidth (fnt (20, Weight::bold), title);
    text (g, title, { b.getX() + 72, b.getY(), tw + 4, 68 }, 20, Weight::bold, col (C::ink));
    text (g, plural (used, "pad in use", "pads in use") + juce::String::fromUTF8 (" \xC2\xB7 ") + plural (layers, "layer", "layers") + juce::String::fromUTF8 (" \xC2\xB7 ")
             + plural (distinct.size(), "sample", "samples"), { b.getX() + 90 + tw, b.getY(), 600, 68 }, 15.5f, Weight::regular, col (C::ink2));
    const juce::Rectangle<float> xr (b.getRight() - 52, b.getY() + 20, 28, 28);
    cross (g, xr.reduced (2), col (C::ink2));
    hot.push_back ({ xr, [this] { close(); }, true, {} });
    text (g, status.isNotEmpty() ? status : juce::String ("Each sample is exported once, however many layers use it. Your source files are never changed."),
          { b.getX() + 36, b.getBottom() - 72, 900, 72 }, 16, Weight::regular, status.isNotEmpty() ? col (C::warnInk) : col (C::ink2));

    const auto body = juce::Rectangle<float> (b.getX(), b.getY() + 69, b.getWidth(), b.getHeight() - 69 - 72);
    const float leftW = 440 * b.getWidth() / 1400.0f, rightW = 380 * b.getWidth() / 1400.0f;
    const auto left = body.withWidth (leftW), right = body.withLeft (body.getRight() - rightW), mid = body.withLeft (left.getRight() + 1).withRight (right.getX() - 1);
    g.setColour (col (C::line));
    g.fillRect (left.getRight(), body.getY(), 1.0f, body.getHeight());
    g.fillRect (right.getX() - 1, body.getY(), 1.0f, body.getHeight());

    // issues per pad
    std::set<std::size_t> padError, padWarn;
    std::size_t errors = 0, warnings = 0;
    if (plan && plan->kit)
    {
        // the plan's pads are the kit's pads with layers, in order: map them back
        std::vector<std::size_t> withLayers;
        for (std::size_t i = 0; i < kit.pads.size(); ++i) if (! kit.pads[i].layers.empty()) withLayers.push_back (i);
        for (const auto& is : plan->kit->issues)
        {
            const bool err = is.severity == exp::KitIssue::Severity::error;
            (err ? errors : warnings)++;
            if (is.pad && *is.pad < withLayers.size()) (err ? padError : padWarn).insert (withLayers[*is.pad]);
        }
    }

    // ---- pads
    float x = left.getX() + 30, y = body.getY() + 22, w = leftW - 60;
    text (g, "Pads", { x, y, 120, 24 }, 18, Weight::bold, col (C::ink));
    text (g, "drop samples on a pad to add layers", { x + 80, y, w - 80, 24 }, 15, Weight::regular, col (C::ink3), juce::Justification::centredRight);
    y += 40;
    const float gap = 10, pw = (w - 3 * gap) / 4, ph = 132;
    padAreas.clear();
    for (std::size_t i = 0; i < kit.pads.size() && i < 16; ++i)
    {
        const auto& pad = kit.pads[i];
        const juce::Rectangle<float> r (x + (float) (i % 4) * (pw + gap), y + (float) (i / 4) * (ph + gap), pw, ph);
        padAreas.push_back (r);
        const bool on = (int) i == selected, empty = pad.layers.empty();
        g.setColour (empty ? col (C::well) : col (C::raised));
        g.fillRoundedRectangle (r, 8);
        if (empty)
        {
            juce::Path outline, dashed;
            outline.addRoundedRectangle (r.reduced (0.5f), 8);
            const float d[] = { 5, 4 };
            juce::PathStrokeType (1.2f).createDashedStroke (dashed, outline, d, 2);
            g.setColour (col (C::line));
            g.fillPath (dashed);
        }
        else { g.setColour (on ? (padError.count (i) ? col (C::coral) : col (C::sel)) : col (C::line)); g.drawRoundedRectangle (r.reduced (on ? 1.5f : 0.5f), 8, on ? 2.5f : 1.0f); }
        text (g, noteName (pad.note) + " " + juce::String (pad.note), { r.getX() + 12, r.getY() + 10, r.getWidth() - 30, 26 }, 15, Weight::semibold, col (C::ink2));
        if (padError.count (i)) cross (g, { r.getRight() - 30, r.getY() + 12, 20, 20 }, col (C::coral));
        else if (padWarn.count (i)) bang (g, { r.getRight() - 30, r.getY() + 10, 20, 24 }, col (C::amber));
        g.setColour (empty ? col (C::ink3) : col (C::ink));
        g.setFont (fnt (16, Weight::bold));
        g.drawFittedText (empty ? juce::String ("Empty") : u8 (pad.label).replaceCharacter ('_', ' '), juce::Rectangle<float> (r.getX() + 12, r.getY() + 38, r.getWidth() - 20, 46).toNearestInt(),
                          juce::Justification::topLeft, 2, 0.9f);
        juce::String sub = empty ? juce::String ("empty") : plural (pad.layers.size(), "layer", "layers");
        if (std::any_of (pad.layers.begin(), pad.layers.end(), [] (const exp::KitLayer& l) { return l.roundRobin > 0; })) sub += juce::String::fromUTF8 (" \xC2\xB7 round robin");
        text (g, sub, { r.getX() + 14, r.getBottom() - 38, r.getWidth() - 24, 28 }, 15, Weight::regular, empty ? col (C::ink3) : col (C::ink2));
        hot.push_back ({ r, [this, i] { selectPad ((int) i); }, true, {} });
        if ((int) i == dropPad) { g.setColour (col (C::sel)); g.drawRoundedRectangle (r.reduced (1.5f), 8, 3.0f); }
    }
    y += 4 * (ph + gap) + 8;
    float bx = x;
    const std::size_t ready = used >= padError.size() ? used - padError.size() : 0;
    bx += badge (g, bx, y, plural (ready, "pad ready", "pads ready"), Tone::ok) + 10;
    if (errors) bx += badge (g, bx, y, plural (errors, "error", "errors"), Tone::err) + 10;
    if (warnings) badge (g, bx, y, plural (warnings, "warning", "warnings"), Tone::warn);

    // ---- the selected pad
    x = mid.getX() + 30; y = body.getY() + 22; w = mid.getWidth() - 60;
    if (selected >= 0 && selected < (int) kit.pads.size())
    {
        const auto& pad = kit.pads[(std::size_t) selected];
        const juce::String head = "Pad " + juce::String (selected + 1) + ": " + (pad.label.empty() ? juce::String ("empty") : u8 (pad.label));
        const float hw = textWidth (fnt (19, Weight::bold), head);
        text (g, head, { x, y, hw + 4, 28 }, 19, Weight::bold, col (C::ink));
        const float nb = badge (g, x + hw + 14, y + 1, "note " + noteName (pad.note) + " (" + juce::String (pad.note) + ")", Tone::copy);
        text (g, "plays at its own pitch: the note is also the root", { x + hw + nb + 26, y, w - hw - nb - 26, 28 }, 15, Weight::regular, col (C::ink3));
        y += 44;
        text (g, "Velocity layers", { x, y, w, 22 }, 15, Weight::bold, col (C::ink2));
        y += 28;
        const float mapH = 40 + 46 * (float) std::max<std::size_t> (1, pad.layers.size()) + 30;
        const juce::Rectangle<float> map (x, y, w, mapH);
        boxFill (g, map, col (C::well), col (C::line));
        const float lx = map.getX() + 190, lw = map.getWidth() - 210;
        for (std::size_t i = 0; i < pad.layers.size(); ++i)
        {
            const auto& l = pad.layers[i];
            const float ly = map.getY() + 16 + 46 * (float) i;
            text (g, u8 (names.count (l.item) ? names[l.item] : std::to_string (l.item.id)), { map.getX() + 18, ly, 166, 36 }, 15.5f, Weight::regular, col (C::ink));
            const float x0 = lx + lw * (float) (l.loVel - 1) / 126.0f, x1 = lx + lw * (float) (l.hiVel - 1) / 126.0f;
            const auto bar = juce::Rectangle<float> (x0, ly + 2, std::max (8.0f, x1 - x0), 32);
            g.setColour (l.roundRobin > 0 ? col (C::violet) : col (C::sky));
            g.fillRoundedRectangle (bar, 6);
            text (g, juce::String (l.loVel) + juce::String::fromUTF8 ("\xE2\x80\x93") + juce::String (l.hiVel) + (l.roundRobin > 0 ? juce::String::fromUTF8 (" \xC2\xB7 step ") + juce::String (l.roundRobin) : juce::String()),
                  bar.reduced (10, 0), 15, Weight::bold, col (C::selInk));
        }
        const float axisY = map.getBottom() - 30;
        for (int v : { 1, 32, 64, 96, 127 })
            text (g, juce::String (v), { lx + lw * (float) (v - 1) / 126.0f - 20, axisY, 40, 24 }, 14.5f, Weight::regular, col (C::ink3), juce::Justification::centred);
        y += mapH + 18;
        text (g, "Sample", { x, y, 200, 26 }, 15.5f, Weight::bold, col (C::ink2));
        text (g, "Velocity", { x + w * 0.42f, y, 120, 26 }, 15.5f, Weight::bold, col (C::ink2));
        text (g, "Round robin", { x + w * 0.62f, y, 140, 26 }, 15.5f, Weight::bold, col (C::ink2));
        y += 32;
        for (const auto& l : pad.layers)
        {
            g.setColour (col (C::line));
            g.fillRect (x, y, w, 1.0f);
            text (g, u8 (names.count (l.item) ? names[l.item] : std::to_string (l.item.id)), { x, y + 6, w * 0.4f, 30 }, 16, Weight::regular, col (C::ink));
            text (g, juce::String (l.loVel) + juce::String::fromUTF8 ("\xE2\x80\x93") + juce::String (l.hiVel), { x + w * 0.42f, y + 6, 120, 30 }, 16, Weight::regular, col (C::ink));
            text (g, l.roundRobin > 0 ? "step " + juce::String (l.roundRobin) : juce::String::fromUTF8 ("\xE2\x80\x94"), { x + w * 0.62f, y + 6, 140, 30 }, 16, Weight::regular, col (C::ink));
            y += 42;
            if (y > body.getY() + 520) break;
        }
    }

    // ---- issues, program, limits, summary
    x = right.getX() + 30; y = body.getY() + 22; w = rightW - 60;
    text (g, "Issues", { x, y, w, 24 }, 18, Weight::bold, col (C::ink));
    y += 40;
    if (plan && plan->kit)
    {
        int shown = 0;
        const float issuesBottom = body.getBottom() - 150 - 250;   // room for the program, the limits and the summary
        std::vector<exp::KitIssue> ordered = plan->kit->issues;   // errors first: they block the kit
        std::stable_sort (ordered.begin(), ordered.end(), [] (const exp::KitIssue& a, const exp::KitIssue& b)
                          { return a.severity == exp::KitIssue::Severity::error && b.severity != exp::KitIssue::Severity::error; });
        for (const auto& is : ordered)
        {
            const bool err = is.severity == exp::KitIssue::Severity::error;
            const float rh = paraHeight (u8 (is.detail), w - 26, 15);
            const float h = 20 + 30 + rh + 14;
            if (shown > 0 && y + h > issuesBottom)
            {
                text (g, "and " + plural (plan->kit->issues.size() - (std::size_t) shown, "more issue", "more issues"), { x, y, w, 24 }, 15, Weight::regular, col (C::ink2));
                y += 30;
                break;
            }
            boxFill (g, { x, y, w, h }, col (C::well), err ? col (C::dangerBorder) : col (C::warnBorder));
            badge (g, x + 14, y + 14, err ? "Error" : "Warning", err ? Tone::err : Tone::warn);
            juce::String title = is.code == exp::unverifiedIssueCode ? juce::String ("Hardware compatibility unverified")
                               : is.code == "program-refused" ? juce::String ("The program cannot hold this")
                               : u8 (is.code).replaceCharacter ('-', ' ');
            title = title.substring (0, 1).toUpperCase() + title.substring (1);
            text (g, title, { x + (err ? 96.0f : 118.0f), y + 12, w - 130, 30 }, 15.5f, Weight::bold, col (C::ink));
            para (g, u8 (is.detail), x + 13, y + 50, w - 26, 15, col (C::ink2));
            y += h + 10;
            ++shown;
        }
        if (plan->kit->issues.empty()) { tick (g, { x, y, 22, 22 }, col (C::sel)); text (g, "No issues", { x + 34, y - 2, w, 26 }, 16.5f, Weight::bold, col (C::ink)); y += 36; }
    }
    y += 8;
    text (g, "Program", { x, y, w, 22 }, 15, Weight::bold, col (C::ink2));
    y += 26;
    segs (g, x, y, { { "SFZ", kit.format == exp::ProgramFormat::sfz, true, [this] { setFormat (exp::ProgramFormat::sfz); } },
                     { "Decent Sampler", kit.format == exp::ProgramFormat::decentSampler, true, [this] { setFormat (exp::ProgramFormat::decentSampler); } },
                     { "MPC (.xpm)", kit.format == exp::ProgramFormat::mpcXpm, true, [this] { setFormat (exp::ProgramFormat::mpcXpm); } } }, hot);
    y += 42;
    text (g, "Written beside the samples: " + u8 (kit.name) + "." + exp::programFormatName (kit.format), { x, y, w, 22 }, 15, Weight::regular, col (C::ink3));
    y += 30;
    if (const juce::String label = exp::programScreenLabel (kit.format); label.isNotEmpty()) { badge (g, x, y, label, Tone::warn); y += 36; }
    text (g, "Target limits", { x, y, w, 22 }, 15, Weight::bold, col (C::ink2));
    y += 28;
    const juce::String lim = juce::String ("16 pads") + juce::String::fromUTF8 (" \xC2\xB7 ") + (kit.format == exp::ProgramFormat::mpcXpm ? "4 layers per pad" : "no layer limit");
    text (g, lim, { x, y, textWidth (fnt (16), lim) + 4, 26 }, 16, Weight::regular, col (C::ink));
    badge (g, x + textWidth (fnt (16), lim) + 14, y, "to verify", Tone::warn);
    const juce::Rectangle<float> sum (x, body.getBottom() - 150, w, 124);
    boxFill (g, sum, col (C::well), col (C::line));
    const bool canExport = plan && plan->canExport();
    const std::pair<juce::String, juce::String> rows[] = {
        { "Samples exported", juce::String ((int) distinct.size()) },
        { "Layers sharing a sample", juce::String ((int) (layers - distinct.size())) },
        { "Ready to export", planningNow ? juce::String ("checking") : canExport ? juce::String ("yes") : "no: " + plural (errors ? errors : 1, "error", "errors") } };
    for (int i = 0; i < 3; ++i)
    {
        const float ry = sum.getY() + 12 + i * 36;
        text (g, rows[i].first, { sum.getX() + 20, ry, sum.getWidth() - 150, 30 }, 16, Weight::regular, col (C::ink));
        text (g, rows[i].second, { sum.getRight() - 150, ry, 130, 30 }, 16, Weight::bold, i == 2 && ! canExport && ! planningNow ? col (C::coral) : col (C::ink),
              juce::Justification::centredRight);
    }
    exportButton.setEnabled (canExport && ! planningNow);
}


// ---- the Pack builder tab ------------------------------------------------------------------------------------

PackBuilderPanel::PackBuilderPanel (ExportHost& h, std::function<void (exp::ExportScope)> e, std::function<void (std::vector<exp::ItemRef>, std::string)> k,
                                    std::function<std::optional<exp::ExportScope>()> sel)
    : host (h), exportScope (std::move (e)), kitBuilder (std::move (k)), selection (std::move (sel))
{
    refresh();
}

void PackBuilderPanel::refresh()
{
    rows.clear();
    problem.clear();
    try
    {
        auto& model = host.appModel();
        auto store = virt::makeDatabaseStore (model.database(), model.vocabulary());
        // Each row counts its own items and its sub-folders' (what an export of it writes).
        std::function<std::int64_t (std::optional<exp::NodeId>, int)> walk = [&] (std::optional<exp::NodeId> parent, int depth) -> std::int64_t
        {
            std::int64_t total = 0;
            auto kids = store->children (parent);
            if (! kids) return 0;
            for (const auto& id : *kids)
            {
                auto info = store->info (id);
                if (! info) continue;
                const auto k = info->kind;
                const bool listed = k == exp::NodeKind::packProject || k == exp::NodeKind::collection || k == exp::NodeKind::smartFolder || k == exp::NodeKind::folder;
                const std::size_t at = rows.size();
                if (listed)
                    rows.push_back ({ id, info->name, k == exp::NodeKind::packProject ? "Pack project" : k == exp::NodeKind::collection ? "Collection"
                                                    : k == exp::NodeKind::smartFolder ? "Smart folder" : "Folder", 0, depth });
                auto own = store->count (id);
                const std::int64_t sub = rows.size() < 200 ? walk (id, depth + (k == exp::NodeKind::group ? 0 : 1)) : 0;
                const std::int64_t all = (own ? *own : 0) + sub;
                if (listed) rows[at].items = all;
                total += all;
            }
            return total;
        };
        walk (std::nullopt, 0);
        std::stable_sort (rows.begin(), rows.end(), [] (const Entry& a, const Entry& b) { return (a.kind == "Pack project") > (b.kind == "Pack project"); });
    }
    catch (const std::exception& e) { problem = u8 (e.what()); }
    repaint();
}

std::vector<PackBuilderPanel::Chosen> PackBuilderPanel::chosen() const
{
    const auto scope = selection ? selection() : std::nullopt;
    return scope ? describe (scope->items, 0, scope->items.size()) : std::vector<Chosen>();
}

std::vector<PackBuilderPanel::Chosen> PackBuilderPanel::describe (const std::vector<exp::ItemRef>& items, std::size_t from, std::size_t count) const
{
    std::vector<Chosen> out;
    auto& db = host.appModel().database();
    auto sample = db.prepare ("SELECT s.filename, l.name, fo.rel_path, s.status, l.state FROM sample_files s JOIN libraries l ON l.id = s.library_id JOIN folders fo ON fo.id = s.folder_id WHERE s.id = ?1");
    auto made = db.prepare ("SELECT v.name, s.filename FROM virtual_samples v JOIN sample_files s ON s.id = v.source_sample_id WHERE v.id = ?1");
    for (std::size_t i = from; i < items.size() && i < from + count; ++i)
    {
        const auto& ref = items[i];
        const bool original = ref.kind == exp::ItemRef::Kind::sample;
        auto& st = original ? sample : made;
        st.reset();
        st.bind (1, ref.id);
        if (! st.step()) { out.push_back ({ ref, "(no longer in the library)", {} }); continue; }
        if (original)
            out.push_back ({ ref, st.text (0), st.text (1) + (st.text (2).empty() ? std::string() : " \xE2\x80\xBA " + st.text (2))
                                               + (st.text (4) == "offline" ? " (offline)" : st.text (3) == "missing" ? " (file missing)" : "") });
        else out.push_back ({ ref, st.text (0), "virtual sample made from " + st.text (1) });
    }
    return out;
}

juce::String PackBuilderPanel::statement (std::size_t n, const std::string& first) const
{
    if (n == 0) return "Nothing is selected. Select samples in Browse (Command-click adds one, Shift-click a range), or export a collection or pack project below.";
    if (n == 1) return "1 sample will be exported: " + u8 (first);
    return juce::String ((int) n) + " samples will be exported: exactly the ones listed here.";
}

void PackBuilderPanel::leaveOut (const exp::ItemRef& ref)
{
    const bool original = ref.kind == exp::ItemRef::Kind::sample;
    host.appModel().deselect ({ { original ? ref.id : -ref.id, original ? RowKind::original : RowKind::virtualSample } });
    repaint();
}

void PackBuilderPanel::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (! chosenArea.contains (e.position) || ! chosenScrolls)
    {
        scrollY = juce::jlimit (0.0f, std::max (0.0f, contentHeight - (float) getHeight()), scrollY - w.deltaY * 220.0f);
        repaint();
        return;
    }
    firstChosen = std::max (0, firstChosen + (w.deltaY < 0 ? 1 : w.deltaY > 0 ? -1 : 0));   // paint keeps it inside the list
    repaint();
}

void PackBuilderPanel::paint (juce::Graphics& g)
{
    hot.clear();
    g.fillAll (col (C::panel));
    const float x = 36, w = (float) getWidth() - 72;
    scrollY = juce::jlimit (0.0f, std::max (0.0f, contentHeight - (float) getHeight()), scrollY);   // contentHeight: as last drawn
    float y = 28 - scrollY;
    text (g, "Pack builder", { x, y, w, 30 }, 22, Weight::bold, col (C::ink));
    y += 40;
    y += para (g, "Export a pack project, a collection or the selection to a folder or ZIP you choose, with device profiles, programs (SFZ, Decent Sampler, MPC) "
                  "and a manifest. Every export is checked before anything is written and read back afterwards. Build a drum kit from a collection with Kit builder.",
               x, y, std::min (w, 980.0f), 16, col (C::ink2)) + 10;
    y += para (g, "Not built yet: the pack metadata editor, naming templates and batch variations of the Phase 0 pack builder design, and previews. "
                  "Device profiles are untested on the devices.", x, y, std::min (w, 980.0f), 15, col (C::ink3)) + 22;
    auto action = [&] (float ax, float ay, const juce::String& label, std::function<void()> f)
    {
        const float bw = textWidth (fnt (15.5f, Weight::semibold), label) + 32;
        const juce::Rectangle<float> r (ax, ay, bw, 36);
        boxFill (g, r, col (C::raised), col (C::line));
        text (g, label, r, 15.5f, Weight::semibold, col (C::ink), juce::Justification::centred);
        hot.push_back ({ r, std::move (f), true, {} });
        return bw;
    };
    // SV-BETA-011 (D-57): the samples selected in Browse, by their real file names: what is listed is what is exported.
    {
        constexpr float rowH = 30;
        constexpr int most = 7;
        const auto sel = selection ? selection() : std::nullopt;
        const int n = sel ? (int) sel->items.size() : 0, shown = std::min (n, most);
        firstChosen = juce::jlimit (0, std::max (0, n - most), firstChosen);
        chosenScrolls = n > most;
        const auto items = sel ? describe (sel->items, (std::size_t) firstChosen, (std::size_t) shown) : std::vector<Chosen>();
        const float h = 64 + (n > 0 ? (float) shown * rowH + 12 : 0) + (n > most ? 26.0f : 0.0f);
        boxFill (g, { x, y, w, h }, col (C::well), col (C::line));
        text (g, "The selection", { x + 18, y, 140, 60 }, 17, Weight::bold, col (C::ink));
        const juce::String exportLabel = n > 1 ? "Export " + juce::String (n) + juce::String::fromUTF8 (" samples\xE2\x80\xA6") : juce::String::fromUTF8 ("Export\xE2\x80\xA6");
        float ax = x + w - 18;
        auto place = [&] (const juce::String& label, std::function<void()> f)
        {
            ax -= textWidth (fnt (15.5f, Weight::semibold), label) + 32;
            action (ax, y + 12, label, std::move (f));
            ax -= 10;
        };
        if (n > 0)
        {
            place (exportLabel, [this, scope = *sel] { exportScope (scope); });
            place ("Clear", [this] { host.appModel().clearSelection(); repaint(); });
        }
        chooseArea = {};
        if (onChooseInBrowse)
        {
            place (n > 0 ? "Add or change in Browse" : "Choose in Browse", [this] { onChooseInBrowse(); });
            if (! hot.empty()) chooseArea = hot.back().area;
        }
        text (g, statement ((std::size_t) n, items.empty() ? std::string() : items.front().name), { x + 160, y, ax - x - 170, 60 }, 15.5f, Weight::regular, col (n > 0 ? C::ink : C::ink2));
        float ry = y + 62;
        chosenArea = { x, ry, w, (float) shown * rowH };
        for (const auto& c : items)
        {
            text (g, u8 (c.name), { x + 18, ry, w * 0.45f, rowH }, 15.5f, Weight::semibold, col (C::ink));
            text (g, u8 (c.where), { x + 28 + w * 0.45f, ry, w * 0.55f - 80, rowH }, 14.5f, Weight::regular, col (C::ink2));
            const juce::Rectangle<float> cross (x + w - 44, ry + 3, 24, 24);
            {
                const auto m = cross.getCentre();
                juce::Path p;
                p.startNewSubPath (m.x - 5, m.y - 5); p.lineTo (m.x + 5, m.y + 5);
                p.startNewSubPath (m.x + 5, m.y - 5); p.lineTo (m.x - 5, m.y + 5);
                g.setColour (col (C::ink2));
                g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            hot.push_back ({ cross, [this, ref = c.ref] { leaveOut (ref); }, true, "Take " + u8 (c.name) + " out of the selection" });
            ry += rowH;
        }
        if (n > most)
            text (g, "Showing " + juce::String (firstChosen + 1) + " to " + juce::String (firstChosen + shown) + " of " + juce::String (n) + ". Scroll here for the rest; all of them are exported.",
                  { x + 18, ry + 2, w - 40, 24 }, 14.5f, Weight::regular, col (C::ink2));
        y += h + 24;
    }
    text (g, "Pack projects and collections", { x, y, w, 26 }, 17, Weight::bold, col (C::ink));
    y += 36;
    if (problem.isNotEmpty() || rows.empty()) contentHeight = y + scrollY + 42;
    if (problem.isNotEmpty()) { text (g, problem, { x, y, w, 26 }, 15.5f, Weight::regular, col (C::coral)); return; }
    if (rows.empty()) { text (g, "There are none yet: make a pack project or a collection with New in the sidebar.", { x, y, w, 26 }, 15.5f, Weight::regular, col (C::ink3)); return; }
    for (const auto& r : rows)
    {
        if (y + 52 < 0 || y > (float) getHeight()) { y += 52; continue; }
        g.setColour (col (C::line));
        g.fillRect (x, y + 51, w, 1.0f);
        theme().drawIcon (g, r.kind == "Pack project" ? "ui.pack-project" : r.kind == "Smart folder" ? "ui.smart" : r.kind == "Folder" ? "ui.folder" : "ui.collection",
                          { x + 6 + r.depth * 18.0f, y + 15, 22, 22 }, col (C::ink2));
        text (g, u8 (r.name), { x + 40 + r.depth * 18.0f, y, 380, 52 }, 16.5f, Weight::semibold, col (C::ink));
        text (g, juce::String (r.kind) + juce::String::fromUTF8 (" \xC2\xB7 ") + plural ((std::size_t) r.items, "item", "items"), { x + 440, y, 300, 52 }, 15.5f,
              Weight::regular, col (C::ink2));
        float ax = x + w;
        const auto node = r.node;
        const auto name = r.name;
        ax -= action (ax - 170, y + 8, juce::String::fromUTF8 ("Kit builder\xE2\x80\xA6"), [this, node, name]
        {
            auto& model = host.appModel();
            auto store = virt::makeDatabaseStore (model.database(), model.vocabulary());
            auto items = store->items (node);
            if (items) kitBuilder (*items, name);
        });
        action (ax - 132 - 14, y + 8, juce::String::fromUTF8 ("Export\xE2\x80\xA6"), [this, node, name]
        {
            exp::ExportScope s;
            s.kind = exp::ExportScope::Kind::node;
            s.node = node;
            s.label = name;
            exportScope (s);
        });
        y += 52;
    }
    const float total = y + scrollY + 16;
    const bool changed = std::abs (total - contentHeight) > 0.5f;
    contentHeight = total;
    if (contentHeight > (float) getHeight() + 1.0f)
    {
        // There is more than fits: where in it this is.
        const float hh = (float) getHeight(), bar = std::max (30.0f, hh * hh / contentHeight);
        g.setColour (col (C::line));
        g.fillRoundedRectangle ((float) getWidth() - 10, (hh - bar) * scrollY / (contentHeight - hh), 6, bar, 3);
    }
    if (changed && scrollY > contentHeight - (float) getHeight()) repaint();   // the list became shorter
}

void PackBuilderPanel::mouseUp (const juce::MouseEvent& e)
{
    for (const auto& h : hot)
        if (h.area.contains (e.position))
        {
            const auto action = h.action;   // a copy: "Choose in Browse" leaves the tab, which deletes this panel and its actions
            if (action) action();
            return;
        }
}

} // namespace sv::gui
