#include "sv/breaks/BreakOutQuestion.h"
#include "sv/core/Util.h"
#include "sv/virtual/Slices.h"
#include <algorithm>
#include <cstdio>

namespace sv::breaks {

namespace fs = std::filesystem;

namespace {
const exp::ExportSettings& folderSettings()
{
    static const auto s = []
    {
        auto r = exp::settingsForProfile ("generic-folder", {});
        return r ? *r : exp::ExportSettings {};
    }();
    return s;
}
constexpr int maxTries = 1000;
} // namespace

BreakOutQuestion::Look BreakOutQuestion::lookOnDisk (std::vector<fs::path> roots)
{
    return [roots = std::move (roots)] (const fs::path& folder, const std::string& name)
    {
        Found f;
        auto disk = exp::makeRealExportFs();
        auto real = disk->resolve (folder);
        f.folderThere = ! folder.empty() && real && disk->isDirectory (*real);
        if (! f.folderThere) return f;
        auto rules = exp::NameRules::forFs (exp::TargetFs::apfs);
        rules.caseInsensitive = true;
        for (const auto& root : roots)
        {
            const auto r = disk->resolve (root);
            if (exp::pathWithin (*real, r ? *r : root, rules)) f.insideLibrary = true;
        }
        if (name.empty()) return f;
        std::error_code ec;
        const auto target = *real / utf8ToPath (name);
        const auto there = fs::symlink_status (target, ec);
        f.nameTaken = fs::exists (there);
        f.isFolder = fs::is_directory (there);
        if (f.isFolder)
            for (fs::directory_iterator it (target, ec), end; ! ec && it != end && f.files < 100000; it.increment (ec)) ++f.files;
        return f;
    };
}

BreakOutQuestion::BreakOutQuestion (Facts f, Look l) : facts (std::move (f)), look (std::move (l))
{
    typed = facts.breakName + " Kit";
    lookAgain();
}

std::string BreakOutQuestion::outputName (const std::string& n) const
{
    const auto c = exp::checkPackName (n, folderSettings().rules, exp::TargetKind::folder);
    return c.ok() ? c.outputName : std::string();
}

void BreakOutQuestion::setFolder (fs::path p) { place = std::move (p); lookAgain(); }
void BreakOutQuestion::setName (std::string n) { typed = std::move (n); lookAgain(); }

void BreakOutQuestion::lookAgain()
{
    free.clear();
    problem.clear();
    output = outputName (typed);
    found = place.empty() ? Found {} : look (place, output);
    if (output.empty())
    {
        now = State::badName;
        problem = typed.find_first_not_of (" \t\r\n") == std::string::npos ? "Type a name for the new folder." : "This name has no characters a folder name can use.";
    }
    else if (place.empty()) now = State::noFolder;
    else if (! found.folderThere) now = State::folderMissing;
    else if (found.insideLibrary) now = State::insideLibrary;
    else if (found.nameTaken)
    {
        now = State::taken;
        std::string base = typed;
        while (! base.empty() && base.back() == ' ') base.pop_back();
        for (int i = 2; i <= maxTries && free.empty(); ++i)
        {
            const auto next = base + " " + std::to_string (i);
            const auto out = outputName (next);
            if (! out.empty() && out != output && ! look (place, out).nameTaken) free = next;
        }
    }
    else now = State::ready;
}

std::string BreakOutQuestion::heading() const
{
    std::string s = facts.breakName + ", ";
    if (facts.tempo.bars > 0) s += std::to_string (facts.tempo.bars) + (facts.tempo.bars == 1 ? " bar at " : " bars at ");
    return s + bpmText (facts.tempo.bpm) + " BPM, " + std::to_string (facts.slices) + (facts.slices == 1 ? " slice" : " slices");
}

std::string BreakOutQuestion::folderText() const
{
    if (place.empty()) return "No folder chosen yet";
    std::vector<std::string> parts;
    for (const auto& p : place.lexically_normal()) if (auto s = pathToUtf8 (p); ! s.empty() && s != "/" && s != "\\") parts.push_back (std::move (s));
    std::string out;
    for (std::size_t i = parts.size() > 3 ? parts.size() - 3 : 0; i < parts.size(); ++i) out += (out.empty() ? "" : " \u203A ") + parts[i];
    return out.empty() ? pathToUtf8 (place) : out;
}

std::string BreakOutQuestion::messageLead() const
{
    switch (now)
    {
        case State::ready: case State::noFolder: return {};
        case State::folderMissing: return "This place is not there.";
        case State::insideLibrary: return "This place is inside your library.";
        case State::badName: return problem;
        case State::taken: return found.isFolder ? "This folder is already there." : "Something with this name is already there.";
    }
    return {};
}

std::string BreakOutQuestion::message() const
{
    switch (now)
    {
        case State::ready: return output == typed ? "Nothing with this name is there yet." : "The folder will be called \u201C" + output + "\u201D. Nothing with this name is there yet.";
        case State::noFolder: return "Choose the place for the new folder.";
        case State::folderMissing: return "Choose another place.";
        case State::insideLibrary: return "Sonic Vault never writes there. Choose another place.";
        case State::badName: return {};
        case State::taken:
            return (! found.isFolder ? std::string() : found.files == 0 ? std::string ("It is empty. ") : "It has " + std::to_string (found.files) + (found.files == 1 ? " file. " : " files. "))
                   + (found.isFolder ? "Nothing in it is changed. " : "It is not changed. ") + "Choose another name.";
    }
    return {};
}

std::string BreakOutQuestion::soundText() const
{
    char khz[32];
    std::snprintf (khz, sizeof khz, "%g kHz", facts.sampleRate / 1000.0);
    return std::string ("WAV, ") + khz + ", " + std::to_string (facts.bitDepth) + "-bit" + (facts.isFloat ? " float" : "")
           + (facts.channels == 1 ? " mono" : facts.channels == 2 ? " stereo" : ", " + std::to_string (facts.channels) + " channels")
           + (facts.likeSource ? ", like the source" : ", with your edits") + (facts.soundNote.empty() ? "" : ". " + facts.soundNote);
}

std::string BreakOutQuestion::tempoText() const { return "The break\u2019s own: " + bpmText (facts.tempo.bpm) + " BPM. The target tempo is not used here."; }

std::vector<BreakOutQuestion::Line> BreakOutQuestion::lines() const
{
    const auto root = output.empty() ? std::string ("\u2013") : output;
    const int last = facts.baseNote + (int) facts.slices - 1;
    const auto wav = [&] (std::size_t i) { return exp::fitComponent (exp::sanitiseComponent (breakSliceName (facts.breakName, (std::int64_t) i), folderSettings().rules).text, "", ".wav", folderSettings().rules); };
    const auto count = std::to_string (facts.slices);
    return { { root, "folder" },
             { facts.slices == 1 ? wav (0) : wav (0) + " to " + wav (facts.slices - 1), count + (facts.slices == 1 ? " slice" : " slices"),
               facts.slices == 1 ? std::string() : wav (0) + " to " + wav (facts.slices - 1).substr (wav (facts.slices - 1).rfind (' ') + 1) },
             { root + ".sfz", "kit, " + midiNoteName (facts.baseNote) + (last > facts.baseNote ? " to " + midiNoteName (last) : "") },
             { root + ".mid", "MIDI, " + count + (facts.slices == 1 ? " note" : " notes") },
             { "sonic-vault-manifest.json", "list of the files" } };
}

std::vector<std::string> BreakOutQuestion::abletonSteps() const
{
    return { "1. Put a Drum Rack on a MIDI track.",
             (facts.slices == 1 ? "2. Drop the WAV file on its pad " : "2. Drop the " + std::to_string (facts.slices) + " WAV files on its pad ") + midiNoteName (facts.baseNote) + ".",
             "3. Drop the MIDI file on the same track." };
}

std::string BreakOutQuestion::primaryText() const { return now == State::taken && ! free.empty() ? "Use \u201C" + free + "\u201D" : "Write " + std::to_string (files()) + " files"; }

bool BreakOutQuestion::press()
{
    lookAgain();                                                // the disk may have changed since it was shown
    if (now == State::taken && ! free.empty()) setName (std::string (free));
    else return now == State::ready;
    return false;
}

const std::vector<BreakOutQuestion::Part>& BreakOutQuestion::order()
{
    static const std::vector<Part> all { Part::choose, Part::name, Part::cancel, Part::primary };
    return all;
}

BreakOutQuestion::Part BreakOutQuestion::next (Part p, bool back)
{
    const auto& all = order();
    const auto at = (std::size_t) (std::find (all.begin(), all.end(), p) - all.begin());
    return all[(at + (back ? all.size() - 1 : 1)) % all.size()];
}

BreakOutQuestion::Action BreakOutQuestion::key (Part p, Key k)
{
    if (k == Key::escape || p == Part::cancel) return Action::cancel;
    if (p == Part::choose) return Action::choose;
    const auto before = typed;
    if (press()) return Action::write;                          // Return in the name does what the button says
    return typed != before ? Action::done : Action::none;
}

BreakOutResult resultOf (const Result<exp::ExportOutcome>& r)
{
    static const std::string meanwhile = "A folder with this name was made in the meantime. It is not changed. Choose another name.";      // never replaced here, so the export service's words do not fit
    if (! r) return { false, false, "Nothing was written.", r.error().code == exp::errc::destinationExists ? meanwhile : r.error().message };
    const auto& rep = r->report;
    if (rep.state == exp::JobState::cancelled) return { false, true, "Stopped.", "Nothing was written." };
    if (rep.state != exp::JobState::completed && rep.leftover.empty() && rep.destinationError.code == exp::errc::destinationExists) return { false, false, "Nothing was written.", meanwhile };
    if (rep.state != exp::JobState::completed)
        return { false, false, rep.leftover.empty() ? "Nothing was written." : "It was not finished.",
                 rep.destinationError.message + (rep.leftover.empty() ? "" : " This folder could not be removed: " + pathToUtf8 (rep.leftover)) };
    const auto folder = pathToUtf8 (rep.target.filename());
    if (! r->verify.passed()) return { false, false, "Read back with a fault.", "\u201C" + folder + "\u201D was written, but not every file is as it should be: " + r->verify.summary() };
    return { true, false, "Written.", std::to_string (rep.items.size() + rep.extraFiles.size() + 1) + " files are in \u201C" + folder + "\u201D. Each was read back." };
}

} // namespace sv::breaks
