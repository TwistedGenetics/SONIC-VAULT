#include "DuplicateReviewWindow.h"
#include "Theme.h"
#include "Widgets.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include <set>

namespace sv::gui {

namespace svc = similarity::service;
using similarity::Classification;

namespace {

juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

juce::String filesText (std::int64_t n) { return juce::String (n) + (n == 1 ? " file" : " files"); }

juce::String sizeText (std::int64_t bytes)
{
    if (bytes < 0) return {};
    return bytes < 1000000 ? juce::String ((double) bytes / 1000.0, 1) + " KB" : juce::String ((double) bytes / 1000000.0, 1) + " MB";
}

juce::Colour pillBack (Classification k) { return col (k == Classification::identicalFile ? C::chipCategoryBg : C::chipNoteBg); }
juce::Colour pillInk (Classification k) { return col (k == Classification::identicalFile ? C::chipCategoryInk : C::chipNoteInk); }

} // namespace

class DuplicateReviewWindow::Content final : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    Content (DuplicateReviewWindow& w, AppModel& m) : window (w), model (m), copies (*this)
    {
        const auto& t = theme();
        search.setTextToShowWhenEmpty ("Search file, folder or library", t.colour (C::ink3));
        search.setFont (t.font (F::body));
        search.setColour (juce::TextEditor::backgroundColourId, t.colour (C::well));
        search.setColour (juce::TextEditor::textColourId, t.colour (C::ink));
        search.setColour (juce::TextEditor::outlineColourId, t.colour (C::line));
        search.setColour (juce::TextEditor::focusedOutlineColourId, t.colour (C::focus));
        search.onTextChange = [this] { startTimer (250); };
        addAndMakeVisible (search);
        which.setColour (juce::ComboBox::backgroundColourId, t.colour (C::well));
        which.setColour (juce::ComboBox::outlineColourId, t.colour (C::line));
        which.setColour (juce::ComboBox::textColourId, t.colour (C::ink));
        which.addItem ("Identical files and same audio", 1);
        which.addItem ("Identical files only", 2);
        which.addItem ("Same audio only", 3);
        which.setSelectedId (1, juce::dontSendNotification);
        which.onChange = [this] { load ({}); };
        addAndMakeVisible (which);
        list.setModel (this);
        list.setRowHeight (56);
        list.setColour (juce::ListBox::backgroundColourId, t.colour (C::well));
        list.setColour (juce::ListBox::outlineColourId, t.colour (C::line));
        list.setOutlineThickness (1);
        addAndMakeVisible (list);
        viewport.setViewedComponent (&copies, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (8);
        viewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, t.colour (C::scrollThumb));
        addAndMakeVisible (viewport);
        refreshButton.onClick = [this] { load ({}); };
        addAndMakeVisible (refreshButton);
        setSize (1160, 740);
    }
    ~Content() override { list.setModel (nullptr); }

    // ---- reading ---------------------------------------------------------------------------------------
    svc::ReviewFilter filter() const
    {
        svc::ReviewFilter f;
        if (which.getSelectedId() == 2) f.kind = Classification::identicalFile;
        if (which.getSelectedId() == 3) f.kind = Classification::sameAudio;
        f.text = search.getText().trim().toStdString();
        return f;
    }

    void load (std::optional<std::int64_t> showSample)
    {
        const int mine = ++serial;
        pending = true;
        repaint();
        juce::Component::SafePointer<Content> safe (this);
        auto flag = model.aliveFlag();
        model.startBackgroundJob ([safe, flag, mine, showSample, f = filter()] (db::Database& ro)
        {
            svc::DuplicateReview r;
            std::string problem;
            try { r = svc::reviewDuplicates (ro, f); }
            catch (const std::exception& e) { problem = e.what(); }
            juce::MessageManager::callAsync ([safe, flag, mine, showSample, problem, r = std::move (r)] () mutable
            {
                if (flag->load() && safe != nullptr && mine == safe->serial) safe->show (std::move (r), problem, showSample);
            });
        });
    }

    void loadNow (std::optional<std::int64_t> showSample)
    {
        ++serial;
        show (svc::reviewDuplicates (model.database(), filter()), {}, showSample);
    }

    void show (svc::DuplicateReview r, const std::string& problem, std::optional<std::int64_t> showSample)
    {
        const auto* g = group();
        const auto kind = g ? std::optional (g->kind) : std::nullopt;
        const auto key = g ? g->key : std::string();
        data = std::move (r);
        error = problem;
        pending = false;
        ++loads;
        int row = -1;
        for (int i = 0; i < (int) data.groups.size() && row < 0; ++i)
        {
            const auto& x = data.groups[(std::size_t) i];
            if (showSample) { for (const auto& c : x.copies) if (c.sampleId == *showSample) row = i; }
            else if (kind && x.kind == *kind && x.key == key) row = i;
        }
        list.updateContent();
        list.selectRow (row >= 0 ? row : data.groups.empty() ? -1 : 0);
        list.repaint();
        groupChanged();
        repaint();
    }

    const svc::ReviewGroup* group() const
    {
        const int r = list.getSelectedRow();
        return r >= 0 && r < (int) data.groups.size() ? &data.groups[(std::size_t) r] : nullptr;
    }

    std::optional<std::string> keep (std::int64_t sampleId, bool on)
    {
        const int r = list.getSelectedRow();
        if (r < 0 || r >= (int) data.groups.size()) return std::string ("No group is chosen.");
        auto& g = data.groups[(std::size_t) r];
        if (auto why = model.chooseDuplicateToKeep (g.kind, g.key, on ? std::optional (sampleId) : std::nullopt)) return why;
        for (auto& c : g.copies) c.chosen = on && c.sampleId == sampleId;
        copies.repaint();
        list.repaintRow (r);
        return std::nullopt;
    }

    // ---- layout and drawing ------------------------------------------------------------------------------
    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        r.removeFromTop (92);                       // the heading, the totals and the promise (paint)
        r.removeFromBottom (4);
        auto left = r.removeFromLeft (juce::jlimit (340, 460, getWidth() * 2 / 5));
        r.removeFromLeft (14);
        auto controls = left.removeFromTop (34);
        refreshButton.setBounds (controls.removeFromRight (90));
        controls.removeFromRight (8);
        search.setBounds (controls);
        left.removeFromTop (8);
        which.setBounds (left.removeFromTop (32));
        left.removeFromTop (8);
        list.setBounds (left);
        viewport.setBounds (r);
        groupChanged();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        g.fillAll (t.colour (C::panel));
        auto r = getLocalBounds().reduced (16).removeFromTop (92).toFloat();
        g.setColour (t.colour (C::ink));
        g.setFont (t.font (F::heading, Weight::bold));
        g.drawText ("Review duplicates", r.removeFromTop (28), juce::Justification::centredLeft);
        g.setFont (t.font (F::body, Weight::semibold));
        g.drawText (totals(), r.removeFromTop (26), juce::Justification::centredLeft, true);
        g.setColour (t.colour (C::ink2));
        g.setFont (t.font (F::body));
        g.drawText ("Nothing here deletes, moves or replaces a file. \"Keep this one\" is a note to yourself.", r.removeFromTop (24), juce::Justification::centredLeft, true);
    }

    juce::String totals() const
    {
        if (! error.empty()) return "Could not read the library database: " + utf8 (error);
        if (pending && loads == 0) return "Looking through the library...";
        juce::String s;
        s << "Identical files: " << filesText (data.identicalFiles) << " in " << data.identicalGroups << (data.identicalGroups == 1 ? " group" : " groups")
          << ".   Same audio, other bytes: " << filesText (data.sameAudioFiles) << " in " << data.sameAudioGroups << (data.sameAudioGroups == 1 ? " group." : " groups.");
        if (data.matching > (std::int64_t) data.groups.size()) s << "   Showing the first " << (int) data.groups.size() << " of " << data.matching << " groups: search to narrow the list.";
        if (data.notScanned > 0) s << "   " << filesText (data.notScanned) << " not scanned yet.";
        return s;
    }

    int getNumRows() override { return (int) data.groups.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) data.groups.size()) return;
        const auto& t = theme();
        const auto& x = data.groups[(std::size_t) row];
        if (selected) { g.setColour (t.colour (C::sel)); g.fillRoundedRectangle (4.0f, 2.0f, (float) w - 8, (float) h - 4, 6); }
        const auto ink = selected ? t.colour (C::selInk) : t.colour (C::ink);
        g.setColour (ink);
        g.setFont (t.font (F::body, Weight::semibold));
        g.drawText (utf8 (x.copies.front().filename), 14, 6, w - 28, 22, juce::Justification::centredLeft, true);
        const auto label = juce::String (similarity::classificationLabel (x.kind));
        const auto pf = t.font (F::label, Weight::semibold);
        const float pw = pillWidth (label, pf, 7.0f);
        drawPill (g, { 14.0f, 30.0f, pw, 19.0f }, label, pillBack (x.kind), pillInk (x.kind), pf);
        std::set<std::int64_t> libraries;
        int away = 0;
        bool noted = false;
        for (const auto& c : x.copies) { libraries.insert (c.libraryId); away += c.available ? 0 : 1; noted = noted || c.chosen; }
        juce::String s;
        s << filesText ((std::int64_t) x.copies.size());
        if (libraries.size() > 1) s << ", " << (int) libraries.size() << " libraries";
        if (away > 0) s << ", " << away << " offline";
        if (noted) s << ", one marked to keep";
        g.setColour (selected ? ink : t.colour (C::ink2));
        g.setFont (t.font (F::secondary));
        g.drawText (s, juce::Rectangle<float> (22.0f + pw, 29.0f, (float) w - 36.0f - pw, 21.0f), juce::Justification::centredLeft, true);
    }
    void selectedRowsChanged (int) override { viewport.setViewPosition (0, 0); groupChanged(); }

    void groupChanged()
    {
        copies.setSize (std::max (200, viewport.getWidth() - 12), 10);
        copies.setSize (copies.getWidth(), std::max (viewport.getHeight(), (int) std::ceil (copies.draw (nullptr)) + 8));
        copies.repaint();
    }

    void timerCallback() override { stopTimer(); load ({}); }

    void press (const juce::String& button, std::int64_t id)
    {
        const auto* g = group();
        if (! g) return;
        const svc::ReviewCopy* c = nullptr;
        for (const auto& x : g->copies) if (x.sampleId == id) c = &x;
        if (! c) return;
        if (button == listenText) model.auditionSample (id);
        else if (button == showText) { if (window.onShowInBrowser) window.onShowInBrowser (id); }
        else if (button == editText) { if (window.onOpenInEditor) window.onOpenInEditor (id); }
        else if (button == revealText)
        {
            juce::File f (utf8 (pathToUtf8 (c->path)));
            while (! f.exists() && f.getParentDirectory() != f) f = f.getParentDirectory();   // drive away: the nearest folder that exists
            f.revealToUser();
        }
        else if (button == keepText || button == keptText)
        {
            if (auto why = keep (id, button == keepText))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Your note was not saved", utf8 (*why));
        }
    }

    static constexpr const char *listenText = "Listen", *showText = "Show in Browser", *editText = "Open in Editor", *revealText = "Reveal in Finder",
                                *keepText = "Keep this one", *keptText = "You keep this one";

    /** The chosen group's files. */
    struct Copies final : juce::Component
    {
        explicit Copies (Content& c) : owner (c) {}
        struct Hit { juce::Rectangle<float> area; juce::String button; std::int64_t sample; };

        float draw (juce::Graphics* g)
        {
            const auto& t = theme();
            hits.clear();
            const float w = (float) getWidth();
            float y = 0;
            auto line = [&] (const juce::String& s, juce::Font f, juce::Colour c, float h, float x = 0)
            {
                if (g) { g->setColour (c); g->setFont (f); g->drawText (s, juce::Rectangle<float> (x, y, w - x - 12, h), juce::Justification::centredLeft, true); }
                y += h;
            };
            const auto* grp = owner.group();
            if (! grp)
            {
                if (owner.pending || ! owner.error.empty()) return 40;
                line (owner.data.identicalGroups + owner.data.sameAudioGroups == 0 ? "No duplicates: every scanned file is different." : "No group matches the search.",
                      t.font (F::body), t.colour (C::ink2), 28);
                return y;
            }
            const bool audio = grp->kind == Classification::sameAudio;
            line (audio ? filesText ((std::int64_t) grp->copies.size()) + " with the same audio" : filesText ((std::int64_t) grp->copies.size()) + ", all identical",
                  t.font (F::heading, Weight::bold), t.colour (C::ink), 28);
            line (audio ? juce::String ("The sound is the same; the files differ (tags, or another format). Files with the same number are byte for byte the same.")
                        : juce::String ("Every byte is the same, whatever the file is called."), t.font (F::secondary), t.colour (C::ink2), 22);
            y += 8;
            for (const auto& c : grp->copies)
            {
                const float top = y, height = c.available ? 110.0f : 132.0f;
                if (g)
                {
                    const auto box = juce::Rectangle<float> (0, top, w, height);
                    g->setColour (t.colour (C::raised));
                    g->fillRoundedRectangle (box, 8);
                    g->setColour (c.chosen ? t.colour (C::sel) : t.colour (C::line));
                    g->drawRoundedRectangle (box.reduced (c.chosen ? 1.0f : 0.5f), 8, c.chosen ? 2.0f : 1.0f);
                }
                y += 8;
                line (utf8 (c.filename), t.font (F::body, Weight::semibold), t.colour (C::ink), 24, 14);
                juce::String where = utf8 (c.library);
                if (! c.folder.empty()) where << " > " << utf8 (c.folder).replace ("/", " > ");
                juce::String facts;
                if (audio) facts << "File " << c.version;
                if (c.durationMs >= 0) facts << (facts.isEmpty() ? "" : ", ") << juce::String ((double) c.durationMs / 1000.0, 2) << " s";
                if (c.sizeBytes >= 0) facts << (facts.isEmpty() ? "" : ", ") << sizeText (c.sizeBytes);
                line (where + (facts.isEmpty() ? juce::String() : "   (" + facts + ")"), t.font (F::secondary), t.colour (C::ink2), 22, 14);
                if (! c.available) line ("Offline: " + utf8 (c.unavailableReason), t.font (F::secondary, Weight::semibold), t.colour (C::amber), 22, 14);
                y += 8;
                const auto bf = t.font (F::secondary, Weight::semibold);
                float x = 14;
                auto button = [&] (const char* s, bool on = false)
                {
                    const float bw = pillWidth (s, bf, 10.0f);
                    const auto area = juce::Rectangle<float> (x, y, bw, 28);
                    if (g)
                    {
                        g->setColour (on ? t.colour (C::sel) : t.colour (C::well));
                        g->fillRoundedRectangle (area, 6);
                        g->setColour (on ? t.colour (C::sel) : t.colour (C::ink3));
                        g->drawRoundedRectangle (area.reduced (0.5f), 6, 1);
                        g->setColour (on ? t.colour (C::selInk) : t.colour (C::ink));
                        g->setFont (bf);
                        g->drawText (s, area, juce::Justification::centred);
                    }
                    hits.push_back ({ area, s, c.sampleId });
                    x += bw + 8;
                };
                button (c.chosen ? keptText : keepText, c.chosen);
                if (c.available) button (listenText);
                button (showText);
                if (c.available) button (editText);
                button (revealText);
                y = top + height + 10;
            }
            return y;
        }
        void paint (juce::Graphics& g) override { draw (&g); }
        const Hit* at (juce::Point<float> p) const { for (const auto& h : hits) if (h.area.contains (p)) return &h; return nullptr; }
        void mouseMove (const juce::MouseEvent& e) override { setMouseCursor (at (e.position) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); }
        void mouseUp (const juce::MouseEvent& e) override { if (const auto* h = at (e.position)) { const auto hit = *h; owner.press (hit.button, hit.sample); } }
        Content& owner;
        std::vector<Hit> hits;
    };

    DuplicateReviewWindow& window;
    AppModel& model;
    svc::DuplicateReview data;
    std::string error;
    bool pending = false;
    int serial = 0, loads = 0;
    juce::TextEditor search;
    juce::ComboBox which;
    juce::ListBox list;
    Copies copies;
    juce::Viewport viewport;
    juce::TextButton refreshButton { "Refresh" };
};

DuplicateReviewWindow::DuplicateReviewWindow (AppModel& m)
    : juce::DocumentWindow ("Review Duplicates", theme().colour (C::panel), juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
{
    content = std::make_unique<Content> (*this, m);
    setUsingNativeTitleBar (true);
    setContentNonOwned (content.get(), true);
    setResizable (true, true);
    setResizeLimits (960, 520, 10000, 10000);
    centreWithSize (1160, 740);
}

DuplicateReviewWindow::~DuplicateReviewWindow() { clearContentComponent(); }

void DuplicateReviewWindow::refresh (std::optional<std::int64_t> showSample)
{
    if (showSample) { content->search.setText ({}, false); content->which.setSelectedId (1, juce::dontSendNotification); }   // so its group is in the list
    content->load (showSample);
}
void DuplicateReviewWindow::refreshNow (std::optional<std::int64_t> showSample) { content->loadNow (showSample); }
const svc::DuplicateReview& DuplicateReviewWindow::review() const { return content->data; }
const svc::ReviewGroup* DuplicateReviewWindow::chosenGroup() const { return content->group(); }
void DuplicateReviewWindow::setClassFilter (std::optional<Classification> kind)
{
    content->which.setSelectedId (! kind ? 1 : *kind == Classification::identicalFile ? 2 : 3, juce::dontSendNotification);
    content->load ({});
}
bool DuplicateReviewWindow::loading() const { return content->pending; }
int DuplicateReviewWindow::loadsMade() const { return content->loads; }
std::optional<std::string> DuplicateReviewWindow::keep (std::int64_t sampleId, bool on) { return content->keep (sampleId, on); }
juce::StringArray DuplicateReviewWindow::buttonsShown() const
{
    content->copies.draw (nullptr);
    juce::StringArray out;
    for (const auto& h : content->copies.hits) out.addIfNotAlreadyThere (h.button);
    return out;
}
void DuplicateReviewWindow::press (const juce::String& button, std::int64_t sampleId) { content->press (button, sampleId); }

} // namespace sv::gui
