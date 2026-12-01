#include "HealthWindow.h"
#include "sv/db/Database.h"
#include "Theme.h"
#include "sv/core/Util.h"

namespace sv::gui {

namespace {

/** Markdown pipe tables become aligned columns, so the Performance section reads like the report. */
juce::String alignTables (const std::string& text)
{
    juce::StringArray lines;
    lines.addLines (juce::String::fromUTF8 (text.c_str()));
    juce::String out;
    for (int i = 0; i < lines.size();)
    {
        if (! lines[i].trimStart().startsWithChar ('|'))
        {
            out << (lines[i].startsWith ("## ") ? lines[i].substring (3).toUpperCase() : lines[i]) << "\n";
            ++i;
            continue;
        }
        std::vector<juce::StringArray> rows;
        while (i < lines.size() && lines[i].trimStart().startsWithChar ('|'))
        {
            auto cells = juce::StringArray::fromTokens (lines[i].trim().substring (1).dropLastCharacters (1), "|", "");
            for (auto& c : cells) c = c.trim();
            const bool rule = cells.size() > 0 && cells[0].containsOnly ("-: ");
            if (! rule) rows.push_back (cells);
            ++i;
        }
        std::vector<int> widths;
        for (auto& r : rows)
            for (int c = 0; c < r.size(); ++c)
            {
                if ((int) widths.size() <= c) widths.push_back (0);
                widths[(size_t) c] = std::max (widths[(size_t) c], r[c].length());
            }
        for (auto& r : rows)
        {
            juce::String line;
            for (int c = 0; c < r.size(); ++c) line << r[c].paddedRight (' ', widths[(size_t) c] + 2);
            out << line.trimEnd() << "\n";
        }
    }
    return out;
}

void styleEditor (juce::TextEditor& e, bool mono)
{
    const auto& t = theme();
    e.setMultiLine (true);
    e.setReadOnly (true);
    e.setScrollbarsShown (true);
    e.setCaretVisible (false);
    e.setFont (mono ? juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), t.font (F::body).getHeight(), juce::Font::plain))
                    : t.font (F::body));
    e.setColour (juce::TextEditor::backgroundColourId, t.colour (C::well));
    e.setColour (juce::TextEditor::textColourId, t.colour (C::ink));
    e.setColour (juce::TextEditor::outlineColourId, t.colour (C::line));
    e.setColour (juce::TextEditor::highlightColourId, t.colour (C::sel));
}

} // namespace

class HealthWindow::Content final : public juce::Component, private juce::TableListBoxModel, private juce::Timer
{
public:
    explicit Content (AppModel& m) : model (m), sectionModel (*this)
    {
        const auto& t = theme();
        sections.setModel (&sectionModel);
        sections.setRowHeight (34);
        sections.setColour (juce::ListBox::backgroundColourId, t.colour (C::panel));
        addAndMakeVisible (sections);

        title.setFont (t.font (F::heading, Weight::bold));
        title.setColour (juce::Label::textColourId, t.colour (C::ink));
        addAndMakeVisible (title);

        styleEditor (summary, false);
        addAndMakeVisible (summary);
        styleEditor (details, false);
        addAndMakeVisible (details);

        search.setTextToShowWhenEmpty ("Search file, folder, library or reason", t.colour (C::ink3));
        search.setFont (t.font (F::body));
        search.setColour (juce::TextEditor::backgroundColourId, t.colour (C::well));
        search.setColour (juce::TextEditor::textColourId, t.colour (C::ink));
        search.setColour (juce::TextEditor::outlineColourId, t.colour (C::line));
        search.setColour (juce::TextEditor::focusedOutlineColourId, t.colour (C::focus));
        search.onTextChange = [this] { startTimer (250); };
        addAndMakeVisible (search);

        auto& h = table.getHeader();
        h.addColumn ("File", 1, 260, 80);
        h.addColumn ("Folder", 2, 220, 60);
        h.addColumn ("Library", 3, 130, 60);
        h.addColumn ("Reason", 4, 240, 80);
        h.addColumn ("Detail", 5, 360, 80);
        h.setStretchToFitActive (true);
        h.setColour (juce::TableHeaderComponent::backgroundColourId, t.colour (C::raised));
        h.setColour (juce::TableHeaderComponent::textColourId, t.colour (C::ink));
        h.setColour (juce::TableHeaderComponent::outlineColourId, t.colour (C::line));
        table.setModel (this);
        table.setRowHeight (26);
        table.setHeaderHeight (28);
        table.setMultipleSelectionEnabled (true);
        table.setColour (juce::ListBox::backgroundColourId, t.colour (C::well));
        table.setColour (juce::ListBox::outlineColourId, t.colour (C::line));
        table.setOutlineThickness (1);
        addAndMakeVisible (table);

        for (auto* b : { &reveal, &retry, &retryAll, &refreshButton, &exportButton, &acknowledge, &withdraw }) addAndMakeVisible (*b);
        // SV-R29: acknowledging suspected clipping keeps the measurements; the filter shows either side.
        acknowledge.onClick = [this] { acknowledgeSelected(); };
        withdraw.onClick = [this] { withdrawSelected(); };
        ackFilter.addItem ("Not acknowledged", 1);
        ackFilter.addItem ("Acknowledged by you", 2);
        ackFilter.addItem ("All warnings", 3);
        ackFilter.addItem ("Acknowledged, needs review", 4);
        ackFilter.setSelectedId (1, juce::dontSendNotification);
        ackFilter.onChange = [this] { loadEntries(); };
        ackFilter.setColour (juce::ComboBox::backgroundColourId, t.colour (C::well));
        ackFilter.setColour (juce::ComboBox::outlineColourId, t.colour (C::line));
        ackFilter.setColour (juce::ComboBox::textColourId, t.colour (C::ink));
        addAndMakeVisible (ackFilter);
        retryAll.onClick = [this] { retryAllFailed(); };
        reveal.onClick = [this] { revealSelected(); };
        retry.onClick = [this] { retrySelected(); };
        refreshButton.onClick = [this] { refresh(); };
        exportButton.onClick = [this] { exportReport(); };
        includeNames.setToggleState (false, juce::dontSendNotification);
        includeNames.setTooltip ("Off: the export has counts and reasons only. On: it also lists file names and library-relative paths.");
        addAndMakeVisible (includeNames);

        setSize (1200, 760);
        refresh();
        sections.selectRow (0);
    }

    void select (HealthSection s) { sections.selectRow ((int) s); showSection (s); }

    void selectForRendering (HealthSection s)
    {
        select (s);
        ++requests;                                  // the asynchronous result is no longer wanted
        HealthResult r;
        r.section = s;
        r.counts = model.healthCounts();
        r.hasCounts = true;
        r.summary = model.healthSummary (s);
        if (isList()) r.entries = model.healthEntries (s, {}, limit);
        show (std::move (r));
    }

    // SV-R26: the queries run on a worker thread (AppModel::healthAsync); the window shows the
    // result when it arrives and ignores results it no longer needs.
    void refresh()
    {
        request (true);
    }

    void request (bool withCounts)
    {
        const int generation = ++requests;
        if (isList() && entries.empty()) details.setText ("Loading...", false);
        if (summary.isEmpty()) summary.setText ("Loading...", false);
        juce::Component::SafePointer<Content> safe (this);
        model.healthAsync (current, search.getText().toStdString(), limit, withCounts, [safe, generation] (HealthResult r)
        {
            if (safe == nullptr || generation != safe->requests || r.section != safe->current) return;
            safe->show (std::move (r));
        }, ackFilter.getSelectedId() - 1);
    }

    void show (HealthResult r)
    {
        if (r.hasCounts)
        {
            counts = r.counts;
            sections.updateContent();
            sections.repaint();
        }
        const auto s = current;
        summary.setText (! r.error.empty() ? juce::String ("Could not read the library database: ") + juce::String (r.error)
                         : s == HealthSection::performance ? alignTables (r.summary) : juce::String::fromUTF8 (r.summary.c_str()), false);
        entries = std::move (r.entries);
        showEntries();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        sections.setBounds (r.removeFromLeft (290));
        r.removeFromLeft (10);
        title.setBounds (r.removeFromTop (30));
        r.removeFromTop (4);
        auto buttons = r.removeFromBottom (34);
        exportButton.setBounds (buttons.removeFromRight (150));
        buttons.removeFromRight (8);
        for (auto* b : { &reveal, &retry, &retryAll, &acknowledge, &withdraw, &refreshButton })
        {
            if (! b->isVisible()) continue;
            b->setBounds (buttons.removeFromLeft (b == &refreshButton ? 110 : b == &retryAll ? 170 : b == &withdraw ? 200 : 150));
            buttons.removeFromLeft (8);
        }
        // The option keeps a readable size: when the buttons leave too little room beside them, it
        // goes on its own row above Export (it was squeezed to tiny text in the quality section).
        constexpr int optionWidth = 260;
        if (buttons.getWidth() >= optionWidth) includeNames.setBounds (buttons.removeFromRight (optionWidth));
        else
        {
            r.removeFromBottom (4);
            includeNames.setBounds (r.removeFromBottom (28).removeFromRight (optionWidth));
        }
        r.removeFromBottom (8);
        if (! isList())
        {
            summary.setBounds (r);
            return;
        }
        summary.setBounds (r.removeFromTop (juce::jlimit (90, 190, r.getHeight() / 4)));
        r.removeFromTop (8);
        {
            auto row = r.removeFromTop (32);
            if (ackFilter.isVisible()) { ackFilter.setBounds (row.removeFromRight (220)); row.removeFromRight (8); }
            search.setBounds (row);
        }
        r.removeFromTop (8);
        details.setBounds (r.removeFromBottom (juce::jlimit (70, 120, r.getHeight() / 5)));
        r.removeFromBottom (8);
        table.setBounds (r);
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme().colour (C::panel)); }

private:
    bool isList() const { return current != HealthSection::overview && current != HealthSection::performance; }

    void showSection (HealthSection s)
    {
        current = s;
        const bool list = isList();
        for (juce::Component* c : { (juce::Component*) &search, (juce::Component*) &table, (juce::Component*) &details })
            c->setVisible (list);
        reveal.setVisible (list);
        retry.setVisible (list);
        retryAll.setVisible (s == HealthSection::decode || s == HealthSection::unsupported);
        const bool quality = s == HealthSection::quality;
        retry.setVisible (list && ! quality);
        acknowledge.setVisible (quality);
        withdraw.setVisible (quality);
        ackFilter.setVisible (quality);
        title.setText (AppModel::healthSectionName (s), juce::dontSendNotification);
        styleEditor (summary, s == HealthSection::performance);
        summary.setText ("Loading...", false);
        entries.clear();
        showEntries();
        request (false);
        resized();
    }

    void loadEntries() { request (false); }

    void showEntries()
    {
        table.deselectAllRows();
        table.updateContent();
        table.repaint();
        updateButtons();
        juce::String d;
        if (isList())
        {
            if (entries.empty()) d = search.isEmpty() ? "Nothing to show in this section." : "No entries match the search.";
            else if (entries.size() >= limit) d << "Showing the first " << (int) limit << " entries. Use the search box to narrow the list.";
            else d << (int) entries.size() << (entries.size() == 1 ? " entry." : " entries.") << " Select one for its details.";
        }
        details.setText (d, false);
    }

    void updateButtons()
    {
        const auto rows = table.getSelectedRows();
        bool anyRetry = false, any = rows.size() > 0;
        for (int i = 0; i < rows.size(); ++i)
            if (rows[i] < (int) entries.size() && entries[(size_t) rows[i]].canRetry) anyRetry = true;
        reveal.setEnabled (any);
        retry.setEnabled (anyRetry);
        bool anyAcked = false, anyNot = false;
        for (int i = 0; i < rows.size(); ++i)
            if (rows[i] < (int) entries.size()) (entries[(size_t) rows[i]].acknowledged ? anyAcked : anyNot) = true;
        acknowledge.setEnabled (anyNot);
        withdraw.setEnabled (anyAcked);
    }

    std::vector<std::int64_t> selectedIds (bool acknowledgedOnes)
    {
        std::vector<std::int64_t> ids;
        const auto rows = table.getSelectedRows();
        for (int i = 0; i < rows.size(); ++i)
            if (rows[i] < (int) entries.size() && entries[(size_t) rows[i]].sampleId > 0 && entries[(size_t) rows[i]].acknowledged == acknowledgedOnes)
                ids.push_back (entries[(size_t) rows[i]].sampleId);
        return ids;
    }

    /** SV-R29: you listened and accept the suspected clipping (or float overs) of the selected files.
        Batch safeguard: the count is stated and you choose the verdict; nothing in the files changes. */
    void acknowledgeSelected()
    {
        const auto ids = selectedIds (false);
        if (ids.empty()) return;
        juce::String msg;
        msg << "Mark the suspected clipping in " << (int) ids.size() << (ids.size() == 1 ? " file" : " files") << " as acknowledged? "
            << "The measurements stay as they are, nothing in the files changes, and you can withdraw it later from this window.";
        if (ids.size() > 20) msg << "\n\nThis is a batch of " << (int) ids.size() << " files. If you have not listened to them all, listen to a few first.";
        juce::Component::SafePointer<Content> safe (this);
        juce::AlertWindow::showYesNoCancelBox (juce::MessageBoxIconType::QuestionIcon, "Acknowledge suspected clipping", msg,
            "Intentional processing", "Sounds acceptable", "Cancel", this,
            juce::ModalCallbackFunction::create ([safe, ids] (int choice)
            {
                if (safe == nullptr || choice == 0) return;
                safe->ackWarnings (ids, choice == 1 ? "intentional" : "acceptable");
            }));
    }

    void ackWarnings (const std::vector<std::int64_t>& ids, const std::string& verdict)
    {
        // Clipping and float overs are acknowledged as the warning each file has.
        std::vector<std::int64_t> clip, flt;
        for (auto id : ids)
            (model.database().scalarText ("SELECT COALESCE(clip_status, '') FROM sample_features WHERE sample_id = " + std::to_string (id)) == "over_full_scale_float" ? flt : clip).push_back (id);
        if (! clip.empty()) model.acknowledgeWarnings (clip, "clipping", verdict);
        if (! flt.empty()) model.acknowledgeWarnings (flt, "float_over", verdict);
        refresh();
    }

    void withdrawSelected()
    {
        const auto ids = selectedIds (true);
        if (ids.empty()) return;
        model.removeAcknowledgements (ids, "clipping");
        model.removeAcknowledgements (ids, "float_over");
        refresh();
    }

    void timerCallback() override { stopTimer(); loadEntries(); }

    // ---- section list ----
    struct SectionModel final : juce::ListBoxModel
    {
        explicit SectionModel (Content& c) : owner (c) {}
        int getNumRows() override { return (int) HealthSection::count; }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            const auto& t = theme();
            if (selected) { g.setColour (t.colour (C::sel)); g.fillRoundedRectangle (4.0f, 2.0f, (float) w - 8, (float) h - 4, 6); }
            g.setColour (selected ? t.colour (C::selInk) : t.colour (C::ink));
            g.setFont (t.font (F::body, selected ? Weight::semibold : Weight::regular));
            g.drawText (AppModel::healthSectionName ((HealthSection) row), 14, 0, w - 90, h, juce::Justification::centredLeft, true);
            const auto n = owner.counts[(size_t) row];
            if (n >= 0)
            {
                const bool problem = n > 0 && row != (int) HealthSection::overview;
                g.setColour (selected ? t.colour (C::selInk) : problem ? t.colour (C::amber) : t.colour (C::ink2));
                g.drawText (juce::String (n), w - 86, 0, 72, h, juce::Justification::centredRight, false);
            }
        }
        void selectedRowsChanged (int row) override { if (row >= 0) owner.showSection ((HealthSection) row); }
        Content& owner;
    };

    // ---- entry table ----
    int getNumRows() override { return (int) entries.size(); }
    void paintRowBackground (juce::Graphics& g, int, int, int, bool selected) override
    {
        if (selected) g.fillAll (theme().colour (C::sel));
    }
    void paintCell (juce::Graphics& g, int row, int col, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) entries.size()) return;
        const auto& e = entries[(size_t) row];
        const std::string* s = col == 1 ? &e.file : col == 2 ? &e.folder : col == 3 ? &e.library : col == 4 ? &e.reason : &e.detail;
        const auto& t = theme();
        g.setColour (selected ? t.colour (C::selInk) : col >= 4 ? t.colour (C::ink2) : t.colour (C::ink));
        g.setFont (t.font (F::body));
        g.drawText (juce::String::fromUTF8 (s->c_str()), 6, 0, w - 10, h, juce::Justification::centredLeft, true);
    }
    juce::String getCellTooltip (int row, int col) override
    {
        if (row < 0 || row >= (int) entries.size()) return {};
        const auto& e = entries[(size_t) row];
        const std::string& s = col == 1 ? e.file : col == 2 ? e.folder : col == 3 ? e.library : col == 4 ? e.reason : e.detail;
        return juce::String::fromUTF8 (s.c_str());
    }
    void selectedRowsChanged (int) override { showDetails(); }

    void showDetails()
    {
        const auto rows = table.getSelectedRows();
        updateButtons();
        if (rows.size() != 1 || rows[0] >= (int) entries.size()) { if (rows.size() > 1) details.setText (juce::String (rows.size()) + " entries selected.", false); return; }
        const auto& e = entries[(size_t) rows[0]];
        juce::String d;
        d << juce::String::fromUTF8 (e.reason.c_str()) << "\n" << juce::String::fromUTF8 (e.detail.c_str()) << "\n"
          << juce::String::fromUTF8 (pathToUtf8 (e.path).c_str());
        if (! e.code.empty()) d << "\nCode: " << juce::String (e.code) << (e.extension.empty() ? "" : ", extension ." + juce::String (e.extension));
        details.setText (d, false);
    }

    void revealSelected()
    {
        const auto rows = table.getSelectedRows();
        int shown = 0;
        for (int i = 0; i < rows.size() && shown < 10; ++i)
        {
            if (rows[i] >= (int) entries.size()) continue;
            juce::File f (juce::String::fromUTF8 (pathToUtf8 (entries[(size_t) rows[i]].path).c_str()));
            while (! f.exists() && f.getParentDirectory() != f) f = f.getParentDirectory();   // missing file or offline drive: nearest existing folder
            f.revealToUser();
            ++shown;
        }
    }

    void retrySelected()
    {
        std::vector<std::int64_t> ids;
        const auto rows = table.getSelectedRows();
        for (int i = 0; i < rows.size(); ++i)
            if (rows[i] < (int) entries.size() && entries[(size_t) rows[i]].canRetry && entries[(size_t) rows[i]].sampleId > 0)
                ids.push_back (entries[(size_t) rows[i]].sampleId);
        if (ids.empty()) return;
        const bool wasScanning = model.scanRunning();
        model.retryAnalysis (ids);
        juce::String msg;
        msg << (int) ids.size() << (ids.size() == 1 ? " file is" : " files are") << " marked for analysis. ";
        msg << (wasScanning ? "A scan is already running; if it has passed these files, they are analysed by the next scan (Library > Rescan New and Changed Files)."
                            : "A scan has started; Refresh shows the result when it finishes.");
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Retry analysis", msg);
        refresh();
    }

    void retryAllFailed()
    {
        const bool wasScanning = model.scanRunning();
        const auto n = model.retryAllFailed();
        juce::String msg;
        msg << (int) n << (n == 1 ? " file is" : " files are") << " queued to be tried again with this version's decoders (Core Audio included on macOS). ";
        msg << (wasScanning ? "A scan is running; they are tried when it finishes." : "A scan has started; Refresh shows the result.");
        msg << " Nothing is changed in the files themselves.";
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Retry all failed files", msg);
        refresh();
    }

    void exportReport()
    {
        const bool names = includeNames.getToggleState();
        juce::Component::SafePointer<Content> safe (this);
        auto write = [safe, names]
        {
            if (safe == nullptr) return;
            safe->model.healthExportAsync (names, [safe, names] (std::string text, std::string error)
            {
                if (safe != nullptr) safe->writeExport (names, text, error);
            });
        };
        if (! names) { write(); return; }
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Include file names?",
            "The export will list file names and their folders inside each library. Only do this for your own records, "
            "or if you are happy to share those names.", "Export with names", "Cancel", this,
            juce::ModalCallbackFunction::create ([write] (int ok) { if (ok) write(); }));
    }

    void writeExport (bool names, const std::string& text, const std::string& error)
    {
        {
            try
            {
                if (! error.empty()) throw std::runtime_error (error);
                const auto folder = model.evidenceFolder();
                std::filesystem::create_directories (folder);
                const juce::File dir (juce::String::fromUTF8 (pathToUtf8 (folder).c_str()));
                const auto f = dir.getChildFile ("SONIC-VAULT library health " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S")
                                                 + (names ? " (with file names)" : "") + ".md");
                if (! f.replaceWithText (juce::String::fromUTF8 (text.c_str())))
                    throw std::runtime_error ("could not write to " + pathToUtf8 (folder));
                f.revealToUser();
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Library health exported",
                    f.getFileName() + " was saved in " + dir.getFullPathName() + ".\n\n"
                    + (names ? "It lists file names and library-relative paths. Check it before sharing."
                             : "It contains counts and reasons only: no file names, folder names, library names or paths."));
            }
            catch (const std::exception& e)
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not export", e.what());
            }
        }
    }

    AppModel& model;
    SectionModel sectionModel;
    HealthSection current = HealthSection::overview;
    std::array<std::int64_t, (std::size_t) HealthSection::count> counts {};
    int requests = 0;
    std::vector<HealthEntry> entries;
    static constexpr std::size_t limit = 5000;
    juce::ListBox sections;
    juce::Label title;
    juce::TextEditor summary, search, details;
    juce::TableListBox table;
    juce::TextButton acknowledge { juce::String::fromUTF8 ("Acknowledge\xE2\x80\xA6") }, withdraw { "Withdraw Acknowledgement" };
    juce::ComboBox ackFilter;
    juce::TextButton reveal { "Reveal in Finder" }, retry { "Retry Analysis" }, retryAll { "Retry All Failed" }, refreshButton { "Refresh" },
                     exportButton { juce::String::fromUTF8 ("Export Report\xE2\x80\xA6") };
    juce::ToggleButton includeNames { "Include file names and paths" };
    juce::TooltipWindow tooltips { this, 600 };
};

HealthWindow::HealthWindow (AppModel& m)
    : juce::DocumentWindow ("Library Health", theme().colour (C::panel), juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
{
    content = std::make_unique<Content> (m);
    setUsingNativeTitleBar (true);
    setContentNonOwned (content.get(), true);
    setResizable (true, true);
    setResizeLimits (900, 540, 10000, 10000);
    centreWithSize (1200, 760);
}

HealthWindow::~HealthWindow() { clearContentComponent(); }

void HealthWindow::refresh() { content->refresh(); }
void HealthWindow::selectSection (HealthSection s) { content->select (s); }
void HealthWindow::selectSectionForRendering (HealthSection s) { content->selectForRendering (s); }

} // namespace sv::gui
