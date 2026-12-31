// The Break Out screen without drawing: every state, its words and its keys (D-74; pictures 3 and 4).
#include "BreaksTestSupport.h"
#include "sv/breaks/BreakOutQuestion.h"

using namespace svtest::breaks_;
using Q = br::BreakOutQuestion;

namespace {
br::Tempo own() { return *br::tempoFromBars ({ 0, 124518, 200000, 44100 }, 2); }
Q::Facts facts (std::size_t n = 16) { return { "Amen", own(), n, 36, "", 44100, 16, 2, false, true }; }
} // namespace

TEST_CASE ("Break Out screen: the words of the drawing", "[breaks][question]")
{
    Q q (facts(), [] (const fs::path&, const std::string&) { return Q::Found { true }; });
    CHECK (q.state() == Q::State::noFolder);
    CHECK_FALSE (q.primaryEnabled());
    CHECK_FALSE (q.isError());
    CHECK_FALSE (q.press());
    q.setFolder ("/Users/x/Music/Ableton/Breaks");
    q.setName ("Amen 170 Kit");
    CHECK (q.state() == Q::State::ready);
    CHECK (q.heading() == "Amen, 2 bars at 170.00 BPM, 16 slices");
    CHECK (q.folderText() == "Music \u203A Ableton \u203A Breaks");
    CHECK (q.message() == "Nothing with this name is there yet.");
    CHECK (q.soundText() == "WAV, 44.1 kHz, 16-bit stereo, like the source");
    CHECK (q.tempoText() == "The break\u2019s own: 170.00 BPM. The target tempo is not used here.");
    const auto l = q.lines();
    REQUIRE (l.size() == 5);
    CHECK (l[0].name == "Amen 170 Kit");
    CHECK (l[1].name == "Amen S01.wav to Amen S16.wav");
    CHECK (l[1].what == "16 slices");
    CHECK (l[2].name == "Amen 170 Kit.sfz");
    CHECK (l[2].what == "kit, C1 to D#2");
    CHECK (l[3].what == "MIDI, 16 notes");
    CHECK (q.abletonSteps()[1] == "2. Drop the 16 WAV files on its pad C1.");
    CHECK (q.primaryText() == "Write 19 files");
}

TEST_CASE ("Break Out screen: places and names that cannot be used", "[breaks][question]")
{
    Q::Found found { true };
    std::set<std::string> taken { "Kit", "Kit 2", "Kit 3" };
    Q q (facts(), [&] (const fs::path&, const std::string& n) { auto f = found; if (taken.count (n)) { f.nameTaken = f.isFolder = true; f.files = 12; } return f; });
    q.setFolder ("/x");
    q.setName ("Kit");
    CHECK (q.state() == Q::State::taken);
    CHECK (q.isError());
    CHECK (q.messageLead() == "This folder is already there.");
    CHECK (q.message() == "It has 12 files. Nothing in it is changed. Choose another name.");
    CHECK (q.primaryText() == "Use \u201CKit 4\u201D");
    CHECK (q.key (Q::Part::name, Q::Key::press) == Q::Action::done);              // takes the name first
    CHECK (q.name() == "Kit 4");
    CHECK (q.key (Q::Part::primary, Q::Key::press) == Q::Action::write);
    taken.insert ("Kit 4");                                                       // somebody makes it while the screen is open
    CHECK (q.key (Q::Part::primary, Q::Key::press) == Q::Action::done);
    CHECK (q.name() == "Kit 4 2");
    for (const char* bad : { "", "   ", "///" })
    {
        q.setName (bad);
        CHECK (q.state() == Q::State::badName);
        CHECK_FALSE (q.primaryEnabled());
        CHECK_FALSE (q.messageLead().empty());
        CHECK (q.key (Q::Part::primary, Q::Key::press) == Q::Action::none);
    }
    q.setName ("a/b");                                                            // never a path
    CHECK (q.state() == Q::State::ready);
    CHECK (q.lines()[0].name.find ('/') == std::string::npos);
    CHECK (q.message().find ("will be called") != std::string::npos);
    q.setName ("../up");
    CHECK (q.lines()[0].name.find ('/') == std::string::npos);
    found.insideLibrary = true;
    q.setName ("New");
    CHECK (q.state() == Q::State::insideLibrary);
    CHECK_FALSE (q.primaryEnabled());
    found = {};
    q.lookAgain();
    CHECK (q.state() == Q::State::folderMissing);
}

TEST_CASE ("Break Out screen: the real look: folder, empty folder, file, link, library", "[breaks][question]")
{
    svtest::TempDir tmp;
    fs::create_directories (tmp.path / "Lib" / "in");
    fs::create_directories (tmp.path / "out" / "Empty");
    std::ofstream (tmp.path / "out" / "File") << "x";
    std::error_code ec;
    fs::create_symlink (tmp.path / "gone", tmp.path / "out" / "Link", ec);
    const auto look = Q::lookOnDisk ({ tmp.path / "Lib" });
    CHECK (look (tmp.path / "Lib" / "in", "A").insideLibrary);
    CHECK_FALSE (look (tmp.path / "none", "A").folderThere);
    CHECK_FALSE (look (tmp.path / "out" / "File", "A").folderThere);
    CHECK (look (tmp.path / "out", "Empty").nameTaken);
    CHECK (look (tmp.path / "out", "File").nameTaken);
    CHECK_FALSE (look (tmp.path / "out", "File").isFolder);
    if (! ec) CHECK (look (tmp.path / "out", "Link").nameTaken);                  // also a link to nothing
    CHECK_FALSE (look (tmp.path / "out", "New").nameTaken);
    CHECK (look (tmp.path / "out", "").folderThere);
}

TEST_CASE ("Break Out screen: keys", "[breaks][question]")
{
    Q q (facts(), [] (const fs::path&, const std::string&) { return Q::Found { true }; });
    auto at = Q::Part::choose;
    std::set<int> seen;
    for (std::size_t i = 0; i < Q::order().size(); ++i) { seen.insert ((int) at); CHECK (Q::next (Q::next (at, false), true) == at); at = Q::next (at, false); }
    CHECK (at == Q::Part::choose);
    CHECK (seen.size() == 4);
    for (auto p : Q::order()) CHECK (q.key (p, Q::Key::escape) == Q::Action::cancel);
    CHECK (q.key (Q::Part::choose, Q::Key::press) == Q::Action::choose);
    CHECK (q.key (Q::Part::cancel, Q::Key::press) == Q::Action::cancel);
    CHECK (q.key (Q::Part::primary, Q::Key::press) == Q::Action::none);           // no folder yet
}
