#pragma once
// Integration branch only (INTEGRATION-TESTS.md rows "Export" and "Contracts"; D-48). A real library for
// the integration tests: synthetic WAV sources written to a folder, registered and scanned by Phase 1's
// own scanner (sv_library), in a database that is either fresh (created at the newest schema) or a
// released library (tests/fixtures/legacy, schema 7) migrated by sv_db through every built-in migration.
// Nothing here writes inside the library folder after the sources are written.
#include "TestSupport.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"

#include <catch2/catch_test_macros.hpp>
#include <exception>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>

namespace svtest::integration {

enum class LibraryOrigin { fresh, migratedSchema7 };

inline const char* originName (LibraryOrigin o) { return o == LibraryOrigin::fresh ? "fresh library" : "schema 7 library migrated"; }

/** Every file and folder under `root`: folders as "<dir>", files as their SHA-256. */
inline std::map<std::string, std::string> hashTree (const fs::path& root)
{
    std::map<std::string, std::string> out;
    for (auto& e : fs::recursive_directory_iterator (root))
    {
        const auto rel = sv::relativeUtf8 (e.path(), root);
        if (e.is_directory()) { out[rel] = "<dir>"; continue; }
        std::ifstream f (e.path(), std::ios::binary);
        const std::string bytes ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
        out[rel] = sv::sha256Hex (bytes);
    }
    return out;
}

/** A source written into the library before it is scanned. */
struct SourceSpec
{
    const char* rel;
    std::vector<float> interleaved;
    int rate, channels;
    WavOptions wav;
    std::string chunk = {};   // a whole RIFF chunk (even length) put after the audio
};

struct IntegrationLibrary
{
    TempDir tmp;
    fs::path root, dbFile;
    std::unique_ptr<sv::db::Database> db;
    std::int64_t libraryId = 0;
    std::map<std::string, std::string> sourcesBefore;   // hashTree (root) after the sources were written
    int schemaVersion = 0;                              // schema_migrations: the newest version applied
    int migrationsApplied = 0;
    int initialSchema = 0;                              // the released fixture's, before sv_db migrated it (0: fresh)

    /** Rule 1 in every test that uses this library (D-52): every source file is hashed again when the library goes. */
    ~IntegrationLibrary()
    {
        if (std::uncaught_exceptions() != 0 || sourcesBefore.empty()) return;
        INFO ("source files under " << sv::pathToUtf8 (root) << " (rule 1: only read, never changed)");
        CHECK (hashTree (root) == sourcesBefore);
    }
    IntegrationLibrary (LibraryOrigin origin, const std::vector<SourceSpec>& sources)
    {
        root = tmp.path / "Library";
        for (const auto& s : sources) 
        {
            const auto file = root / sv::utf8ToPath (s.rel);
            writeWav (file, s.interleaved, s.rate, s.channels, s.wav);
            if (s.chunk.empty()) continue;
            std::ofstream (file, std::ios::binary | std::ios::app).write (s.chunk.data(), (std::streamsize) s.chunk.size());
            std::string size;
            put32 (size, (std::uint32_t) (fs::file_size (file) - 8));
            std::fstream f (file, std::ios::binary | std::ios::in | std::ios::out);
            f.seekp (4);
            f.write (size.data(), 4);
        }
        sourcesBefore = hashTree (root);
        dbFile = tmp.path / "library.sqlite";
        if (origin == LibraryOrigin::migratedSchema7)
        {
            fs::copy_file (sourceDir() / "tests" / "fixtures" / "legacy" / "library-532f7f9-schema7.sqlite", dbFile);
            auto raw = sv::db::Database::open (dbFile);   // as released: no migration applied yet
            initialSchema = (int) raw->scalarInt ("SELECT max(version) FROM schema_migrations");
        }
        {
            auto d = sv::db::openLibraryDatabase (dbFile);   // fresh: created at the newest schema; legacy: migrated
            libraryId = sv::library::registerLibrary (*d, root, "Integration Samples");
        }
        sv::library::ScanOptions opts;
        opts.threads = 1;
        opts.peaksDatabase = tmp.path / "cache" / "peaks.sqlite";
        sv::library::Scanner scanner (dbFile, opts);
        scanner.start();
        scanner.wait();
        INFO ("scanner: " << scanner.lastError());
        db = sv::db::openLibraryDatabase (dbFile);
        schemaVersion = (int) db->scalarInt ("SELECT max(version) FROM schema_migrations");
        migrationsApplied = (int) db->scalarInt ("SELECT count(*) FROM schema_migrations");
        auto st = db->prepare ("SELECT count(*) FROM sample_files WHERE library_id = ?1 AND status = 'analysed'");
        st.bind (1, libraryId);
        REQUIRE (st.step());
        REQUIRE (st.int64 (0) == (std::int64_t) sources.size());
    }

    std::int64_t sampleId (const std::string& rel)
    {
        auto st = db->prepare ("SELECT id FROM sample_files WHERE library_id = ?1 AND rel_path = ?2");
        st.bind (1, libraryId).bind (2, rel);
        return st.step() ? st.int64 (0) : 0;
    }
};

} // namespace svtest::integration
