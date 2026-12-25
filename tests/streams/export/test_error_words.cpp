// D-59: every error code a file of an export can end with has plain words (Errors.h, errorInWords). The codes are not
// listed here: they are read from the sources that make them, so a new code without words fails this test.
#include "TestSupport.h"
#include "sv/export/Errors.h"

#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <set>

namespace fs = std::filesystem;
using namespace sv::exp;

namespace {
std::string textOf (const fs::path& p)
{
    std::ifstream f (p, std::ios::binary);
    return std::string ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
}
} // namespace

TEST_CASE ("error words: no code that a reader, the renderer, a recipe or the export can give is without plain words", "[export][words]")
{
    const auto modules = svtest::sourceDir() / "modules";
    std::map<std::string, std::string> codes;      // code -> where it was found
    const std::string code = "\"([a-z]+(?:_[a-z]+)*)\"";
    const std::regex made ("(?:Error|fail|refuse|setFirst)\\s*[({]+\\s*" + code + "|out\\.push_back \\(\\{ " + code + "|return \\{ " + code + ", ");
    const std::regex constant ("constexpr const char\\* (?:pcmError)?[A-Za-z]+ = " + code);
    auto take = [&] (const fs::path& file, const std::regex& what)
    {
        const auto t = textOf (file);
        for (std::sregex_iterator it (t.begin(), t.end(), what), end; it != end; ++it)
            for (std::size_t g = 1; g < it->size(); ++g)
                if ((*it)[g].matched) codes.emplace ((*it)[g].str(), sv::pathToUtf8 (file.filename()));
    };
    std::size_t files = 0;
    for (const char* m : { "sv_audio_io", "sv_render", "sv_export" })
        for (const auto& e : fs::recursive_directory_iterator (modules / m))
            if (const auto x = e.path().extension(); x == ".cpp" || x == ".h" || x == ".mm") { take (e.path(), made); ++files; }
    take (modules / "sv_editor" / "src" / "RecipeStore.cpp", made);
    take (modules / "sv_export" / "include" / "sv" / "export" / "Errors.h", constant);
    take (modules / "sv_contracts" / "include" / "sv" / "contracts" / "PcmAccess.h", constant);
    REQUIRE (files > 20);
    // The search itself works: one code of each kind of place.
    for (const char* known : { "source_missing", "read_range", "bad_header", "cloud_placeholder", "unsupported_stage", "fade_too_long", "source_mismatch" })
    {
        INFO (known);
        REQUIRE (codes.count (known) == 1);
    }
    REQUIRE (codes.size() > 60);
    for (const auto& [c, where] : codes)
    {
        INFO (c << " (" << where << ")");
        const auto words = errorInWords (c);
        CHECK_FALSE (words.empty());
        CHECK (words.find ('_') == std::string::npos);
        CHECK (words.find (c) == (c == "empty" ? words.size() - 5 : std::string::npos));    // words, not the code again
    }
}

TEST_CASE ("error words: the words come first, then the path or the detail; an unknown code still says something", "[export][words]")
{
    CHECK (errorText ("source_missing", "missing: /Volumes/Samples/Kick.wav") == "the source file is missing: /Volumes/Samples/Kick.wav");
    CHECK (errorText ("disk_full", "") == "the disk is full");
    CHECK (errorText ("fade_too_long", "fade_out.frames (249135) is longer than the output (124582 frames)") == "a fade is longer than the sound");
    CHECK (errorText ("something_new", "why it failed") == "why it failed");
    CHECK (errorText ("something_new", "") == "something_new");
    for (const auto& c : codesWithWords()) CHECK_FALSE (errorText (c, "x").empty());
}
