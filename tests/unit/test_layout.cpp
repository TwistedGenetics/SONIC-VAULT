// SV-R17: the inspector's result row with long category names never overlaps the figure on the right.
#include <catch2/catch_test_macros.hpp>
#include "LayoutMath.h"
#include "Selection.h"

TEST_CASE ("Evidence result text never runs under the confidence figure (SV-R17)", "[gui][layout]")
{
    namespace L = sv::gui::layout;
    // Widths in points at the result font: from a short name to the longest category names in the
    // taxonomy ("Instrument > Electric piano", "Loops > Construction kit") and longer user names.
    for (float inspector : { 240.0f, 300.0f, 330.0f, 420.0f, 600.0f })
        for (float resultW : { 40.0f, 180.0f, 230.0f, 320.0f, 900.0f })
            for (float figureW : { 0.0f, 34.0f, 48.0f, 120.0f })
            {
                const float width = inspector - 24;             // box padding
                const auto r = L::resultRow (12, width, 62, resultW, figureW);
                INFO ("inspector " << inspector << ", result " << resultW << ", figure " << figureW);
                CHECK (r.result.x >= r.label.right());
                if (figureW > 0) CHECK (r.result.right() <= r.right.x - 10.0f + 0.01f);   // never under the figure
                CHECK (r.right.right() <= 12 + width + 0.01f);
                CHECK (r.scale >= 0.8f);
                CHECK (r.scale <= 1.0f);
                if (resultW * r.scale > r.result.w + 0.5f) CHECK (r.shortened);          // then the text is cut with an ellipsis
            }
    // The case from the owner's screenshot: "Instrument > Electric piano" with "49 %" at the
    // approved inspector width fits by narrowing, not by overlapping.
    const auto owner = L::resultRow (12, 306, 62, 236, 40);
    CHECK (owner.result.right() <= owner.right.x - 10.0f);
    CHECK_FALSE (owner.shortened);
}

// ---- The interface model's exit rule, checked in the source (Stream A, 22 December 2026) -----------------------------
// Worker callbacks in the app capture `this` and are safe only because AppModel::~AppModel waits for every background
// job before it stops or destroys anything they could reach (docs/streams/A-core-stability.md, "Worker callbacks and what
// they outlive"). This test reads the source: the destructor's steps in their order, every thread and future member waited
// for, and the teardown check as the last member (so the first destroyed). Moving a step, or adding a thread or future
// member without a wait, fails here on every system; the self-tests stop the process if a job is still running then.
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace {
std::string readSource (const char* relative)
{
    std::ifstream in (std::string (SV_SOURCE_DIR) + "/" + relative, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}
/** The text between the braces of the function that starts at `signature`. */
std::string bodyOf (const std::string& source, const std::string& signature)
{
    const auto at = source.find (signature);
    if (at == std::string::npos) return {};
    const auto open = source.find ('{', at);
    int depth = 0;
    for (auto i = open; i < source.size(); ++i)
    {
        if (source[i] == '{') ++depth;
        else if (source[i] == '}' && --depth == 0) return source.substr (open + 1, i - open - 1);
    }
    return {};
}
} // namespace

TEST_CASE ("AppModel's exit rule: the destructor waits for every background job before anything is stopped or destroyed", "[app][lifetime]")
{
    const auto cpp = readSource ("app/gui/AppModel.cpp"), h = readSource ("app/gui/AppModel.h");
    REQUIRE_FALSE (cpp.empty());
    REQUIRE_FALSE (h.empty());

    // 1. The destructor's steps, in this order.
    const auto dtor = bodyOf (cpp, "AppModel::~AppModel()");
    REQUIRE_FALSE (dtor.empty());
    const std::vector<std::string> steps {
        "alive->store (false)",            // callbacks posted to the message thread do nothing from here on
        "scanner->cancel()",               // the scan is asked to stop, so it does not hold up a job that writes
        "smartEvaluator.reset()",          // waited for in its destructor
        "worker.reset()",                  // the organisation worker: asked to stop, waited for
        "waitForBackgroundJobs()",         // every job of the model
        "teardownViolation (",             // the guard: none may still run
        "similar.reset()",                 // only now the members the jobs could use
        "waveforms.reset()",
        "scanner->wait()",
        "watcher.reset()",
        "simulatedOutput.join()" };
    std::size_t from = 0;
    for (const auto& s : steps)
    {
        INFO ("the destructor's step \"" << s << "\" is missing, or is before an earlier step of the exit rule");
        const auto at = dtor.find (s, from);
        REQUIRE (at != std::string::npos);
        from = at + s.size();
    }

    // 2. Every thread and future member of the model is waited for (waitForBackgroundJobs or the destructor) and counted
    //    by the guard (backgroundJobsRunning), except the simulated audio output, which the destructor joins last.
    const auto wait = bodyOf (cpp, "void AppModel::waitForBackgroundJobs()"), running = bodyOf (cpp, "int AppModel::backgroundJobsRunning() const");
    REQUIRE_FALSE (wait.empty());
    REQUIRE_FALSE (running.empty());
    const std::regex member (R"((?:^|\n)\s*std::(?:thread|future<[^;\n]*>|vector<std::future<[^;\n]*>>)\s+(\w+)\s*;)");
    int members = 0;
    for (std::sregex_iterator it (h.begin(), h.end(), member), end; it != end; ++it)
    {
        const std::string name = (*it)[1];
        ++members;
        INFO ("AppModel's member \"" << name << "\" is a thread or future: the exit rule must wait for it and the guard must count it");
        if (name == "simulatedOutput") { CHECK (dtor.find ("simulatedOutput.join()") != std::string::npos); continue; }
        CHECK (wait.find (name) != std::string::npos);
        CHECK (running.find (name) != std::string::npos);
    }
    CHECK (members >= 5);   // perfThread, background, changeCheck, volumeCheck, simulatedOutput (more may be added, with their waits)

    // 3. The teardown check is the model's last data member: destroyed first, before any other member has gone.
    const auto check = h.rfind ("TeardownCheck teardownCheck { *this };");
    REQUIRE (check != std::string::npos);
    const auto rest = h.substr (check + std::string ("TeardownCheck teardownCheck { *this };").size());
    const auto closing = rest.find ("};");
    REQUIRE (closing != std::string::npos);
    const auto tail = rest.substr (0, closing);
    INFO ("after teardownCheck and before the class ends: \"" << tail << "\"");
    CHECK (tail.find (';') == std::string::npos);   // no declaration follows it
}

// SV-BETA-022 (D-57): the rules of the browser's selection, alone (the app's selection self-test drives them with clicks).
TEST_CASE ("Selection: click, Command-click and Shift-click choose rows by identity, and the anchor and the shown row follow (SV-BETA-022)", "[gui][selection]")
{
    using sv::gui::RowIdentity;
    using sv::gui::RowKind;
    using Rows = std::vector<RowIdentity>;
    auto r = [] (std::int64_t id) { return RowIdentity { id, RowKind::original }; };
    sv::gui::SelectionSet s;
    CHECK (s.empty());
    CHECK_FALSE (s.primary().has_value());
    s.setOnly (r (5));
    CHECK (s.items() == Rows { r (5) });
    CHECK (s.toggle (r (9)));
    CHECK (s.toggle (r (2)));
    CHECK (s.items() == Rows { r (5), r (9), r (2) });       // the order chosen, not the ids'
    CHECK (s.primary() == r (2));
    CHECK (s.anchor() == r (2));
    CHECK_FALSE (s.toggle (r (2)));                          // out again: the last one still chosen is shown
    CHECK (s.primary() == r (9));
    CHECK (s.anchor() == r (2));                             // a range starts from the row clicked last, chosen or not
    s.setOnly (r (4));
    s.setRange ({ r (4), r (7), r (1) }, r (1));
    CHECK (s.items() == Rows { r (4), r (7), r (1) });
    CHECK (s.anchor() == r (4));
    CHECK (s.primary() == r (1));
    s.setRange ({ r (3), r (4) }, r (3));                    // Shift-click the other way, from the same anchor
    CHECK (s.items() == Rows { r (3), r (4) });
    CHECK (s.anchor() == r (4));
    s.setAll ({ r (1), r (2), r (3), r (4) });
    CHECK (s.size() == 4);
    CHECK (s.primary() == r (3));                            // the shown row stays when it is among them
    s.setAll ({ r (8), r (8), r (9) });
    CHECK (s.items() == Rows { r (8), r (9) });              // a row is chosen once
    CHECK (s.primary() == r (8));
    s.clear();
    CHECK (s.empty());
    CHECK_FALSE (s.anchor().has_value());
}

TEST_CASE ("Selection: a virtual sample and a reference not found with the same row id are two rows; rows that are gone leave the selection (SV-BETA-022)", "[gui][selection]")
{
    using sv::gui::RowIdentity;
    using sv::gui::RowKind;
    const RowIdentity made { -3, RowKind::virtualSample }, waiting { -3, RowKind::pending }, file { 3, RowKind::original };
    sv::gui::SelectionSet s;
    s.setOnly (made);
    CHECK (s.contains (made));
    CHECK_FALSE (s.contains (waiting));
    s.toggle (waiting);
    s.toggle (file);
    CHECK (s.size() == 3);
    CHECK (s.keepOnly ([&] (const RowIdentity& x) { return ! (x == file); }) == 1);
    CHECK (s.primary() == waiting);
    s.remove ({ made, waiting });
    CHECK (s.empty());
    CHECK_FALSE (s.primary().has_value());
}

TEST_CASE ("Selection: a chosen row is the sample it was, not the one that has its id now (SV-ENG-005)", "[gui][selection]")
{
    using sv::gui::RowIdentity;
    using sv::gui::RowKind;
    const RowIdentity old { 5, RowKind::original, "removed" }, now { 5, RowKind::original, "added since" }, listed { 5, RowKind::original }, other { 4, RowKind::original, "kept" };
    CHECK_FALSE (old == now);
    CHECK (old == listed);                                   // a listed row has no uuid: the id decides
    sv::gui::SelectionSet s;
    s.setRange ({ other, old }, old);
    s.toggle (old); s.toggle (old);                          // the range starts at it
    REQUIRE (s.anchor());
    s.forget ([] (const RowIdentity& r) { return r.uuid == "kept"; });
    CHECK (s.items() == std::vector<RowIdentity> { other });
    CHECK (s.primary() == other);
    CHECK_FALSE (s.anchor().has_value());
    CHECK_FALSE (s.contains (listed));
}
