// sv_similarity_service's invariants, by a scan of its own sources (Stream E, as test_kinds.cpp scans
// sv_similarity): it never deletes, moves, renames or writes a library file, never deletes or changes a sample
// row, never deletes or edits your pair decisions (it only ends them: 'replaced' or 'withdrawn'), and the only
// rows it deletes are the derived near-duplicate groups it rebuilds. A later change that adds any of these fails
// here and is reviewed.
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

TEST_CASE ("similarity service invariants: no file or sample is changed, decisions are only ended", "[similarity][service][invariant]")
{
    const auto root = std::filesystem::path (SV_SOURCE_DIR) / "modules" / "sv_similarity_service";
    REQUIRE (std::filesystem::exists (root));
    const char* forbidden[] = { "filesystem::remove", "remove_all", "unlink", "rename", "sv_files", "UPDATE sample_files", "DELETE FROM sample_files",
                                "DELETE FROM near_duplicate_decisions", "DELETE FROM decision_keep", "INSERT INTO sample_files", "DELETE FROM collection",
                                "std::ofstream", "fopen", "\"wb\"", "embeddings (" };
    int files = 0, deletes = 0, updates = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator (root))
    {
        if (! entry.is_regular_file())
            continue;
        std::ifstream in (entry.path(), std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        const auto text = ss.str();
        ++files;
        for (const char* token : forbidden)
        {
            INFO (entry.path().string() << " contains " << token);
            CHECK (text.find (token) == std::string::npos);
        }
        // every DELETE removes derived near groups only; every UPDATE ends a decision (never edits one)
        const std::regex del ("DELETE FROM ([a-z_]+)([^\"]*)"), upd ("UPDATE ([a-z_]+) SET ([^\"]*)");
        for (std::sregex_iterator it (text.begin(), text.end(), del), end; it != end; ++it, ++deletes)
        {
            INFO ((*it)[0].str());
            CHECK ((*it)[1].str() == "duplicate_groups");
            CHECK ((*it)[2].str() == " WHERE kind = 'near'");
        }
        for (std::sregex_iterator it (text.begin(), text.end(), upd), end; it != end; ++it, ++updates)
        {
            INFO ((*it)[0].str());
            CHECK ((*it)[1].str() == "near_duplicate_decisions");
            CHECK ((*it)[2].str().rfind ("ended_at = ?, end_reason = '", 0) == 0);
        }
    }
    CHECK (files >= 2);
    CHECK (deletes == 1);
    CHECK (updates == 2);
}
