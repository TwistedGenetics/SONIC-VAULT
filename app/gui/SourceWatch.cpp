#include "SourceWatch.h"

namespace sv::gui {
namespace fs = std::filesystem;

SourceWatch::SourceWatch (AppModel& m, editor::gui::EditorWindowA& w, const editor::EditorDocument& d, std::function<void (std::string)> note)
    : model (m), window (w), doc (d), onNote (std::move (note)), known { d.opened().bytes, d.opened().modified, Found::same }, lookedAt (juce::Time::getMillisecondCounter()) { show(); }

SourceWatch::Asked SourceWatch::asked()
{
    const auto place = model.samplePath (doc.source().sampleId);
    return { doc.source(), place.libraryRoot, place.access == library::FileAccess::libraryOffline || place.access == library::FileAccess::targetUnavailable, doc.opened().pcmHash, known };
}

SourceWatch::Answer SourceWatch::find (const Asked& a, bool wholeFile)
{
    const auto& file = a.source.file;
    auto notReadable = [&]() -> Answer
    {
        std::error_code ec;
        if (fs::exists (file, ec)) return { Found::unreadable, {} };
        return { a.offline || ! fs::exists (a.libraryRoot, ec) ? Found::offline : Found::notFound, {} };
    };
    std::error_code noSize, noDate;
    Read now { fs::file_size (file, noSize), fs::last_write_time (file, noDate), Found::same };
    if (noSize || noDate) return notReadable();
    if (! wholeFile && now.bytes == a.known.bytes && now.modified == a.known.modified) return { a.known.was, {} };
    const auto hash = editor::EditorDocument::audioHash (a.source);
    if (! hash) return notReadable();
    now.was = *hash == a.openedHash ? Found::same : Found::changed;
    return { now.was, now };
}

void SourceWatch::look()
{
    const auto now = juce::Time::getMillisecondCounter();
    if (looking || (now - lookedAt < (juce::uint32) rhythmMs && looked > 0)) return;
    looking = true;
    lookedAt = now;
    model.startWorker ([this, a = asked(), alive = model.aliveFlag(), here = std::weak_ptr<int> (life)]
    {
        const auto answer = find (a, false);
        juce::MessageManager::callAsync ([this, answer, alive, here]
        {
            if (! alive->load() || here.expired()) return;      // the editor was closed
            looking = false;
            take (answer);
        });
    });
}

std::function<SourceWatch::Answer()> SourceWatch::reading() { return [a = asked()] { return find (a, true); }; }

void SourceWatch::take (const Answer& a)
{
    const auto f = a.found;
    if (a.read) known = *a.read;
    ++looked;
    const auto time = juce::Time::getCurrentTime().formatted ("%H:%M").toStdString();
    readAgain = a.read ? " Read again at " + time + ": the same audio." : " Looked at again at " + time + ": the same size and date.";
    const bool news = f != found;
    found = f;
    show();
    if (! news || f == Found::same) return;
    const std::string made = " What you hear and export here is made from the audio read when the editor opened.";
    window.showHint (f == Found::changed     ? "The original file has changed since the editor opened." + made + " Open Original starts from the file as it is now."
                     : f == Found::offline   ? "The original file cannot be reached: its drive or library folder is not connected." + made
                     : f == Found::notFound  ? "The original file is no longer where the library expects it." + made
                                             : "The original file can no longer be read." + made);
}

void SourceWatch::say (const std::string& note)
{
    if (note == said) return;
    said = note;
    onNote (note);
}

void SourceWatch::show()
{
    using Check = editor::EditorDocument::SourceCheck;
    const std::string head = "Source read-only", dot = " \xc2\xb7 ", never = " SONIC-VAULT never writes to it.", made = " Playback and exports use the audio read when the editor opened.";
    if (found != Found::same)
    {
        const std::string what = found == Found::changed ? "changed since opening" : found == Found::offline ? "not connected" : found == Found::notFound ? "file not found" : "cannot be read";
        const std::string why = found == Found::changed    ? "The file is not the audio that was read when the editor opened."
                                : found == Found::offline  ? "Its drive or library folder is not connected, so the file cannot be compared."
                                : found == Found::notFound ? "It is not where the library expects it, so it cannot be compared."
                                                           : "It is there but could not be read, so it cannot be compared.";
        window.setSourceState (head + dot + what, why + made + never);
        say (what);
        return;
    }
    const std::string of = doc.virtualSample().has_value() ? "the audio this edit was made from" : "the audio the library measured";
    switch (doc.sourceCheck())
    {
        case Check::same:
            window.setSourceState (head + dot + "verified at opening", "The file was read when the editor opened, and was " + of + "." + readAgain + never);
            say ("verified at opening");
            break;
        case Check::differs:
            window.setSourceState (head + dot + "has changed", "The file was read when the editor opened, and was not " + of + "." + never);
            say ("changed since it was measured");
            break;
        case Check::notKnown:
            window.setSourceState (head, "SONIC-VAULT never writes to it. The library has not measured this file yet, so there was nothing to compare it with." + readAgain);
            say ("read-only");
            break;
    }
}

} // namespace sv::gui
