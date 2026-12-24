#include "StorageInfo.h"
#include "Theme.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/platform/Platform.h"

namespace sv::gui {
namespace fs = std::filesystem;
namespace {
juce::String text8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
juce::String pathText (const fs::path& p) { return text8 (pathToUtf8 (p)); }
juce::String sizeText (std::uintmax_t bytes) { return juce::File::descriptionOfSizeInBytes ((juce::int64) bytes); }
constexpr int margin = 22, buttonW = 150, buttonH = 32;
} // namespace

fs::path draggedAudioFolder() { return platform::appDataFolder() / "Dragged Audio"; }

StorageFigures measureStorage (fs::path database, fs::path dragged)
{
    StorageFigures f;
    std::error_code ec;
    for (const char* beside : { "", "-wal", "-shm" })
    {
        const auto n = fs::file_size (utf8ToPath (pathToUtf8 (database) + beside), ec);
        if (! ec) f.databaseBytes += n;
    }
    if (fs::exists (dragged, ec))
    {
        fs::recursive_directory_iterator at (dragged, ec), end;
        for (; ! ec && at != end; at.increment (ec))
        {
            std::error_code one;
            if (! at->is_regular_file (one)) continue;
            const auto name = pathToUtf8 (at->path().filename());
            if (name.empty() || name[0] == '.') continue;                 // the Finder's own
            const auto n = at->file_size (one);
            if (! one) { ++f.draggedFiles; f.draggedBytes += n; }
        }
        if (ec) f.draggedProblem = ec.message();
    }
    f.database = std::move (database);
    f.dragged = std::move (dragged);
    return f;
}

StoragePanel::StoragePanel (AppModel& m, fs::path d) : model (m), database (m.databaseFile()), dragged (std::move (d))
{
    edits = model.database().scalarInt ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NULL");
    showDatabase.onClick = [this] { revealFile (juce::File (pathText (database))); };
    showDragged.onClick = [this] { revealFile (juce::File (pathText (dragged))); };
    showDragged.setEnabled (false);                                       // until it is known that there is such a folder
    addAndMakeVisible (showDatabase);
    addAndMakeVisible (showDragged);
    setSize (680, 540);
    model.startWorker ([safe = juce::Component::SafePointer<StoragePanel> (this), alive = model.aliveFlag(), db = database, folder = dragged]
    {
        auto f = std::make_shared<StorageFigures> (measureStorage (db, folder));
        std::error_code ec;
        const bool there = fs::is_directory (folder, ec);
        juce::MessageManager::callAsync ([safe, alive, f, there]
        {
            if (! alive->load() || safe == nullptr) return;
            f->editedSamples = safe->edits;
            safe->known = std::move (*f);
            safe->showDragged.setEnabled (there);
            safe->repaint();
        });
    });
}

std::vector<StoragePanel::Part> StoragePanel::parts() const
{
    const juce::String waiting = juce::String::fromUTF8 ("measuring\xe2\x80\xa6");
    std::vector<Part> p;
    p.push_back ({ "Edited samples",
                   "What you save in the sample editor is a list of settings, not a copy of the audio. It is kept in the app's library file, with your folders, "
                   "tags and ratings. The original file is only read.\n"
                   + juce::String (edits) + (edits == 1 ? " edited sample; " : " edited samples; ") + "the library file takes " + (known ? sizeText (known->databaseBytes) : waiting) + ".",
                   pathText (database) });
    const juce::String count = ! known ? waiting : known->draggedFiles == 0 ? juce::String ("There are none yet") : juce::String ((int) known->draggedFiles) + (known->draggedFiles == 1 ? " file, " : " files, ") + sizeText (known->draggedBytes);
    p.push_back ({ "Audio dragged out of the editor",
                   "Dragging an edit into Ableton or the Finder makes a WAV file, and it stays here. An Ableton project may go on playing it from this folder: "
                   "if you delete it, that project may lose its sound. SONIC-VAULT never deletes or moves these files.\n"
                   + count + "." + (known && ! known->draggedProblem.empty() ? " Not all could be read: " + text8 (known->draggedProblem) + "." : juce::String()),
                   pathText (dragged) });
    p.push_back ({ "Exports", "Files you export are your own. They are in the folder you chose, and nothing in SONIC-VAULT depends on them.", {} });
    return p;
}

juce::String StoragePanel::text() const
{
    juce::String t;
    for (const auto& p : parts()) t << p.title << "\n" << p.body << "\n" << p.path << "\n";
    return t;
}

void StoragePanel::resized()
{
    auto r = getLocalBounds().reduced (margin, 16);
    areas = { r.removeFromTop (200), r.removeFromTop (210), r };
    showDatabase.setBounds (areas[0].getRight() - buttonW, areas[0].getY(), buttonW, buttonH);
    showDragged.setBounds (areas[1].getRight() - buttonW, areas[1].getY(), buttonW, buttonH);
}

void StoragePanel::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::panel));
    const auto all = parts();
    for (std::size_t i = 0; i < all.size() && i < areas.size(); ++i)
    {
        auto r = areas[i];
        g.setColour (t.colour (C::ink));
        g.setFont (t.font (F::heading, Weight::bold));
        g.drawText (all[i].title, r.removeFromTop (buttonH).withTrimmedRight (buttonW + 10), juce::Justification::centredLeft, true);
        r.removeFromTop (6);
        juce::AttributedString s;
        s.setWordWrap (juce::AttributedString::byWord);
        s.append (all[i].body, t.font (F::body), t.colour (C::ink));
        if (all[i].path.isNotEmpty()) s.append ("\n" + all[i].path, t.font (F::secondary), t.colour (C::ink2));
        s.setLineSpacing (3);
        s.draw (g, r.toFloat());
    }
}

StoragePanel* showStorage (AppModel& model, fs::path dragged)
{
    juce::DialogWindow::LaunchOptions o;
    auto* panel = new StoragePanel (model, std::move (dragged));
    o.content.setOwned (panel);
    o.dialogTitle = "Storage";
    o.dialogBackgroundColour = theme().colour (C::panel);
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
    return panel;
}

} // namespace sv::gui
