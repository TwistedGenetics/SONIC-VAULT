#include "LibraryDrop.h"
#include "MainComponent.h"
#include "StallMonitor.h"
#include "Theme.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include <algorithm>

namespace sv::gui {

namespace {
juce::String u8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
std::string counted (std::int64_t n, const char* one, const char* many)
{
    std::string s = std::to_string (n);
    for (int i = (int) s.size() - 3; i > 0; i -= 3) s.insert ((std::size_t) i, ",");
    return s + " " + (n == 1 ? one : many);
}
std::string leaf (const std::filesystem::path& p)
{
    auto q = p.has_filename() ? p : p.parent_path();
    return pathToUtf8 (q.has_filename() ? q.filename() : q);
}
float wrapped (juce::Graphics* g, const juce::String& s, float x, float y, float w, const juce::Font& f, juce::Colour c)
{
    juce::AttributedString a;
    a.append (s, f, c);
    a.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout t;
    t.createLayout (a, w);
    if (g != nullptr) t.draw (*g, { x, y, w, t.getHeight() });
    return t.getHeight();
}
} // namespace

/** "Folders you dropped": the lines, which scroll when they are many, the progress and the two buttons. */
class LibraryDrop::Results final : public juce::Component
{
public:
    explicit Results (LibraryDrop& d) : owner (d)
    {
        setTitle ("Folders you dropped");
        view.setViewedComponent (&list, false);
        view.setScrollBarsShown (true, false);
        addAndMakeVisible (view);
        addChildComponent (stop);
        addAndMakeVisible (close);
        list.owner = &d;
        stop.onClick = [this] { owner.model.cancelScan(); owner.poll(); };
        close.onClick = [this] { owner.rows.clear(); owner.stopTimer(); owner.changed(); };
    }
    int wantedHeight (int width) const { return 44 + (int) std::ceil (list.draw (nullptr, (float) width - 24)) + (reading() ? 18 : 0) + 54; }
    bool reading() const { return std::any_of (owner.rows.begin(), owner.rows.end(), [] (const Row& r) { return r.reading; }); }
    void resized() override
    {
        const bool on = reading();
        auto r = getLocalBounds().reduced (12, 0);
        r.removeFromTop (44);
        auto foot = r.removeFromBottom (50);
        if (on) r.removeFromBottom (18);
        view.setBounds (r);
        const int w = r.getWidth();
        const int h = (int) std::ceil (list.draw (nullptr, (float) w));
        list.setSize (h > r.getHeight() ? w - 10 : w, h);
        close.setBounds (foot.removeFromRight (std::max (72, close.idealWidth())).withSizeKeepingCentre (std::max (72, close.idealWidth()), 34));
        stop.setVisible (on);
        stop.setBounds (foot.removeFromLeft (stop.idealWidth() + 8).withSizeKeepingCentre (stop.idealWidth() + 8, 34));
    }
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (col (C::panel));
        g.fillRect (b);
        g.setColour (col (C::well));
        g.fillRoundedRectangle (b.reduced (6), 8);
        g.setColour (col (C::line));
        g.drawRoundedRectangle (b.reduced (6.5f), 8, 1);
        g.setColour (col (C::ink));
        g.setFont (theme().fontPx (16, Weight::bold));
        g.drawText ("Folders you dropped", juce::Rectangle<float> (18, 6, b.getWidth() - 36, 38), juce::Justification::centredLeft, true);
        if (reading())
        {
            std::int64_t found = 0, read = 0;
            for (const auto& r : owner.rows) if (r.reading) { found += r.found; read += r.read; }
            const juce::Rectangle<float> bar (18, b.getHeight() - 64, b.getWidth() - 36, 8);
            g.setColour (col (C::raised));
            g.fillRoundedRectangle (bar, 4);
            g.setColour (col (C::sel));
            g.fillRoundedRectangle (bar.withWidth (std::max (8.0f, bar.getWidth() * (found > 0 ? (float) ((double) read / (double) found) : 0.0f))), 4);
        }
    }
    struct List final : juce::Component
    {
        const LibraryDrop* owner = nullptr;
        float draw (juce::Graphics* g, float w) const
        {
            float y = 0;
            for (const auto& l : owner->lines())
            {
                y += wrapped (g, u8 (l.folder), 6, y, w - 12, theme().fontPx (15.5f, Weight::bold), col (C::ink)) + 2;
                y += wrapped (g, u8 (l.text), 6, y, w - 12, theme().fontPx (15), l.bad ? col (C::dangerInk) : col (C::ink2)) + 10;
            }
            return y;
        }
        void paint (juce::Graphics& g) override { draw (&g, (float) getWidth()); }
    } list;
    juce::Viewport view;
    OrgButton stop { "Stop scan" }, close { "Done" };
    LibraryDrop& owner;
};

LibraryDrop::LibraryDrop (AppModel& m) : model (m)
{
    setInterceptsMouseClicks (false, true);
    results = std::make_unique<Results> (*this);
    addChildComponent (*results);
}
LibraryDrop::~LibraryDrop() { stopTimer(); }

juce::Button& LibraryDrop::stopButton() { return results->stop; }
juce::Button& LibraryDrop::doneButton() { return results->close; }
bool LibraryDrop::busy() const { return checkRunning || std::any_of (rows.begin(), rows.end(), [] (const Row& r) { return r.checking || r.reading; }); }

// ---- while folders are held over it ----------------------------------------------------------------------------------

void LibraryDrop::classify (const juce::StringArray& files)
{
    if (files == seen && ! files.isEmpty()) return;         // asked for every movement of the mouse
    seen = files;
    folders = others = 0;
    bool known = false;
    for (const auto& f : files)
    {
        if (juce::File (f).isDirectory()) ++folders;
        else { ++others; known = known || model.sampleIdForPath (f.toStdString()).has_value(); }
    }
    wanted = folders > 0 || (others > 0 && ! known);
}

bool LibraryDrop::wants (const juce::StringArray& files) { classify (files); return wanted; }

void LibraryDrop::dragOver (const juce::StringArray& files)
{
    classify (files);
    juce::String s;
    if (folders == 0) s = "Drop a folder here. A file alone is not added.";
    else
    {
        s = folders == 1 ? "Add 1 folder to Libraries, with its subfolders" : "Add " + juce::String (folders) + " folders to Libraries, with their subfolders";
        if (others > 0) s << (others == 1 ? ". 1 file is left out" : ". " + juce::String (others) + " files are left out");
    }
    if (s == over) return;
    over = s;
    repaint();
}

void LibraryDrop::dragEnded()
{
    seen.clear();
    if (over.isEmpty()) return;
    over.clear();
    repaint();
}

void LibraryDrop::paint (juce::Graphics& g)
{
    if (over.isEmpty()) return;
    const auto b = getLocalBounds().toFloat();
    const auto mark = folders > 0 ? col (C::sel) : col (C::coral);
    g.setColour (mark.withAlpha (0.12f));
    g.fillRect (b);
    g.setColour (mark);
    g.drawRect (b, 3.0f);
    const float w = b.getWidth() - 32;
    const auto font = theme().fontPx (16, Weight::bold);
    const float h = wrapped (nullptr, over, 0, 0, w - 24, font, col (C::ink)) + 22;
    const juce::Rectangle<float> box (16, std::max (12.0f, std::min (b.getHeight() * 0.3f, b.getHeight() - h - 12)), w, h);
    g.setColour (col (C::raised));
    g.fillRoundedRectangle (box, 8);
    g.setColour (mark);
    g.drawRoundedRectangle (box.reduced (0.5f), 8, 1);
    wrapped (&g, over, box.getX() + 12, box.getY() + 11, w - 24, font, col (C::ink));
}

// ---- the drop --------------------------------------------------------------------------------------------------------

void LibraryDrop::drop (const juce::StringArray& files)
{
    dragEnded();
    std::vector<std::filesystem::path> paths;
    for (const auto& f : files) paths.push_back (utf8ToPath (f.toStdString()));
    if (paths.empty()) return;
    if (checkRunning) { next.insert (next.end(), paths.begin(), paths.end()); return; }
    checkRunning = true;
    // The lines of an earlier drop go, except those whose folders are still being read.
    rows.erase (std::remove_if (rows.begin(), rows.end(), [] (const Row& r) { return ! r.reading; }), rows.end());
    for (const auto& p : paths) { Row r; r.result.given = p; rows.push_back (std::move (r)); }
    changed();
    juce::Component::SafePointer<LibraryDrop> safe (this);
    model.startWorker ([safe, paths, alive = model.aliveFlag(), file = model.databaseFile()]
    {
        std::vector<library::FolderResult> r;
        try
        {
            auto db = db::Database::open (file, db::Database::Mode::readOnly);
            r = library::checkFolders (*db, paths);              // the disk is asked here: a sleeping drive can take seconds
        }
        catch (const std::exception& e)
        {
            r.assign (paths.size(), {});
            for (std::size_t i = 0; i < paths.size(); ++i) { r[i].given = paths[i]; r[i].reason = e.what(); }
        }
        juce::MessageManager::callAsync ([safe, alive, r] { if (alive->load() && safe != nullptr) safe->checked (r); });
    });
}

void LibraryDrop::checked (std::vector<library::FolderResult> found)
{
    checkRunning = false;
    std::vector<std::filesystem::path> add;
    for (const auto& r : found) if (r.outcome == library::FolderOutcome::added) add.push_back (r.given);
    if (! add.empty())
    {
        std::vector<library::FolderResult> made;
        StallScope scope ("add dropped folders");
        try { made = model.addLibraries (add); }
        catch (const std::exception& e)
        {
            made.assign (add.size(), {});
            for (auto& m : made) m.reason = e.what();
        }
        std::size_t k = 0;
        for (auto& r : found) if (r.outcome == library::FolderOutcome::added && k < made.size()) { auto given = r.given; r = made[k++]; r.given = given; }
    }
    rows.erase (std::remove_if (rows.begin(), rows.end(), [] (const Row& r) { return r.checking; }), rows.end());
    std::vector<Row> fresh;
    for (auto& f : found)
    {
        Row r;
        r.checking = false;
        r.reading = r.waiting = f.outcome == library::FolderOutcome::added;
        r.result = std::move (f);
        fresh.push_back (std::move (r));
    }
    std::stable_partition (fresh.begin(), fresh.end(), [] (const Row& r) { return r.reading; });   // what was added first
    rows.insert (rows.begin(), std::make_move_iterator (fresh.begin()), std::make_move_iterator (fresh.end()));
    if (! add.empty()) if (auto* main = findParentComponentOfClass<MainComponent>()) main->refreshAll();
    changed();
    if (busy()) startTimer (400);
    if (! next.empty())
    {
        juce::StringArray more;
        for (const auto& p : std::exchange (next, {})) more.add (u8 (pathToUtf8 (p)));
        drop (more);
    }
}

/** Reads, on a worker, how far the scan is with each folder that was added. */
void LibraryDrop::poll()
{
    if (pollRunning) return;
    std::vector<std::int64_t> ids;
    for (const auto& r : rows) if (r.reading && r.result.libraryId != 0) ids.push_back (r.result.libraryId);
    if (ids.empty()) { stopTimer(); return; }
    pollRunning = true;
    struct State { std::int64_t id = 0, found = 0, read = 0; std::string job; };
    juce::Component::SafePointer<LibraryDrop> safe (this);
    model.startWorker ([safe, ids, scanning = model.scanRunning(), alive = model.aliveFlag(), file = model.databaseFile()]
    {
        std::vector<State> states;
        try
        {
            auto db = db::Database::open (file, db::Database::Mode::readOnly);
            for (const auto id : ids)
            {
                State s;
                s.id = id;
                auto n = db->prepare ("SELECT count(*), COALESCE(sum(status <> 'discovered'), 0) FROM sample_files WHERE library_id = ?1");
                n.bind (1, id);
                if (n.step()) { s.found = n.int64 (0); s.read = n.int64 (1); }
                auto j = db->prepare ("SELECT state FROM scan_jobs WHERE library_id = ?1 ORDER BY id DESC LIMIT 1");
                j.bind (1, id);
                if (j.step()) s.job = j.text (0);
                states.push_back (std::move (s));
            }
        }
        catch (const std::exception&) { states.clear(); }        // busy: asked again at the next tick
        juce::MessageManager::callAsync ([safe, alive, states, scanning]
        {
            if (! alive->load() || safe == nullptr) return;
            safe->pollRunning = false;
            for (const auto& s : states)
                for (auto& r : safe->rows)
                {
                    if (! r.reading || r.result.libraryId != s.id) continue;
                    r.found = s.found;
                    r.read = s.read;
                    r.waiting = s.job.empty();
                    // No scan runs and none is recorded as going on: it was stopped before it came to this folder.
                    const bool goesOn = s.job.empty() || s.job == "running" || s.job == "paused" || s.job == "queued";
                    r.quietPolls = goesOn && ! scanning ? r.quietPolls + 1 : 0;
                    if (s.job == "completed") r.reading = false;
                    else if (s.job == "failed") { r.reading = false; r.failed = true; }
                    else if (s.job == "cancelled" || r.quietPolls > 2) { r.reading = false; r.stopped = true; }
                }
            safe->changed();
        });
    });
}

LibraryDrop::Line LibraryDrop::lineOf (const Row& r)
{
    using O = library::FolderOutcome;
    const auto& f = r.result;
    Line l;
    l.folder = leaf (f.given);
    const std::string lib = "\xE2\x80\x9C" + f.library + "\xE2\x80\x9D";
    if (r.checking) { l.text = "Checking\xE2\x80\xA6"; return l; }
    switch (f.outcome)
    {
        case O::added:
            if (r.reading) l.text = r.waiting ? "Added. Its files are read after the scan that runs now."
                                  : r.found == 0 ? std::string ("Added. Reading subfolders too.")
                                  : r.read == 0 ? "Reading: " + counted (r.found, "file", "files") + " found"
                                                : "Reading: " + counted (r.read, "", "").substr (0, counted (r.read, "", "").size() - 1) + " of " + counted (r.found, "file", "files");
            else if (r.stopped) l.text = "Scan stopped after " + counted (r.read, "file", "files") + ". The folder is registered; scan it again when you like.";
            else if (r.failed) { l.text = "The folder is registered, but its scan ended with a problem. Library Health says which."; l.bad = true; }
            else l.text = r.found == 0 ? std::string ("Added. No audio files were found in it.") : "Added, " + counted (r.found, "file", "files") + ".";
            if (! f.reason.empty()) l.text += " " + f.reason;
            return l;
        case O::alreadyThere:
            l.text = f.libraryId == 0 ? f.reason : f.reason.find ("not available") != std::string::npos ? f.reason : "Already registered as " + lib + ".";
            return l;
        case O::insideLibrary:
            l.text = f.reason.find ("link") != std::string::npos || f.libraryId == 0 ? f.reason : "Already part of " + lib + ". Nothing is indexed twice.";
            return l;
        case O::containsLibrary:
        case O::refused:
            l.text = "Not added. " + f.reason;
            l.bad = true;
            return l;
    }
    return l;
}

std::vector<LibraryDrop::Line> LibraryDrop::lines() const
{
    std::vector<Line> v;
    for (const auto& r : rows) v.push_back (lineOf (r));
    return v;
}

int LibraryDrop::resultsHeight() const
{
    if (rows.empty() || getWidth() < 40) return 0;
    return std::min (results->wantedHeight (getWidth()), std::max (std::min (getHeight(), 250), getHeight() * 3 / 5));
}

void LibraryDrop::changed()
{
    const int before = results->isVisible() ? results->getHeight() : 0;
    resized();
    results->repaint();
    if ((results->isVisible() ? results->getHeight() : 0) != before && onResultsChanged) onResultsChanged();
}

void LibraryDrop::resized()
{
    const int h = resultsHeight();
    results->setVisible (h > 0);
    results->setBounds (0, getHeight() - h, getWidth(), h);
    results->resized();
    results->list.repaint();
}

} // namespace sv::gui
