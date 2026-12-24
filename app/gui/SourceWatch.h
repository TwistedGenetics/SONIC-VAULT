#pragma once
// D-63 (Review 06, finding 7): what is known of the original file while the sample editor is open, and nothing that is not.
//   - Opening reads the whole file; its audio is compared with what the edit was made from, or what the library measured: "verified at opening".
//   - Before the editor renders a sound, and when its window becomes active: is the file there, with the size and date it had? (On a worker; at most every two
//     seconds.) Only when these differ is it read again, and its audio compared with what was read at opening.
//   - For an exported or dragged file the whole original is read again, whatever its size and date say.
// What the editor plays and exports is always made from the audio read at opening, so a change of the file never gets into an edit unseen; it is said.
// The file is only read (rule 1).
#include "AppModel.h"
#include "EditorWindowA.h"
#include "sv/editor/EditorDocument.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace sv::gui {

class SourceWatch
{
public:
    enum class Found { same, changed, notFound, offline, unreadable };
    /** The audio of the file with this size and date was read last, and was this. */
    struct Read { std::uintmax_t bytes = 0; std::filesystem::file_time_type modified {}; Found was = Found::same; };
    struct Answer { Found found = Found::same; std::optional<Read> read; };        // read: the audio was compared, not only size and date
    /** note: the Source stage's words. All on the message thread. */
    SourceWatch (AppModel&, editor::gui::EditorWindowA&, const editor::EditorDocument&, std::function<void (std::string note)> note);
    /** Size and date, on a worker; the audio when these differ. */
    void look();
    /** For an export: the whole file, read by the worker that calls it. Give the answer to take() on the message thread. */
    std::function<Answer()> reading();
    void take (const Answer&);
    Found last() const { return found; }
    int looks() const { return looked; }             // for tests: answers taken so far
    static constexpr int rhythmMs = 2000;
private:
    struct Asked { editor::SourceInfo source; std::filesystem::path libraryRoot; bool offline = false; std::string openedHash; Read known; };
    Asked asked();
    static Answer find (const Asked&, bool wholeFile);
    void show();
    void say (const std::string& note);
    AppModel& model;
    editor::gui::EditorWindowA& window;
    const editor::EditorDocument& doc;
    std::function<void (std::string)> onNote;
    Found found = Found::same;
    Read known;
    std::string said;                                 // the note given last
    std::string readAgain;                            // when and how the file was looked at again, for the tooltip
    bool looking = false;
    int looked = 0;
    juce::uint32 lookedAt = 0;
    std::shared_ptr<int> life = std::make_shared<int> (0);
};

} // namespace sv::gui
