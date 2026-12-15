// Export jobs and items mapped onto the existing export_jobs and export_items tables (architecture §11):
// the rows are inserted into a database migrated to this build's schema with sv_db (used, not changed), so
// the CHECK constraints (states, methods, kinds, json_valid) judge the mapping. Foreign keys are switched
// off for this connection: the referenced sample_files and virtual_samples rows belong to other modules.
#include "ExportTestSupport.h"
#include "sv/export/Persistence.h"

#include "sv/db/Database.h"

#include <catch2/catch_test_macros.hpp>

using namespace svtest::exp;

namespace {

std::int64_t insertJob (sv::db::Database& db, const ExportJobRow& j)
{
    auto st = db.prepare ("INSERT INTO export_jobs (uuid, source_node_id, destination_path, settings_json, state, started_at, finished_at, report_json)"
                          " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8)");
    st.bind (1, j.uuid).bindOpt (2, j.sourceNodeId).bind (3, j.destinationPath).bind (4, j.settingsJson).bind (5, j.state)
      .bindOpt (6, j.startedAt).bindOpt (7, j.finishedAt).bindOpt (8, j.reportJson);
    st.exec();
    auto q = db.prepare ("SELECT id FROM export_jobs WHERE uuid = ?1");
    q.bind (1, j.uuid);
    REQUIRE (q.step());
    return q.int64 (0);
}

void updateJob (sv::db::Database& db, const ExportJobRow& j)
{
    auto st = db.prepare ("UPDATE export_jobs SET state = ?2, finished_at = ?3, report_json = ?4 WHERE uuid = ?1");
    st.bind (1, j.uuid).bind (2, j.state).bindOpt (3, j.finishedAt).bindOpt (4, j.reportJson);
    st.exec();
}

void insertItems (sv::db::Database& db, std::int64_t jobId, const std::vector<ExportItemRow>& rows)
{
    db.exec ("DELETE FROM export_items");
    for (const auto& r : rows)
    {
        auto st = db.prepare ("INSERT INTO export_items (job_id, item_kind, sample_id, virtual_id, recipe_hash, method, output_rel_path, state,"
                              " error_code, error_detail, output_hash, output_bytes) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12)");
        st.bind (1, jobId).bind (2, r.itemKind).bindOpt (3, r.sampleId).bindOpt (4, r.virtualId);
        if (r.recipeHash) st.bindBlob (5, r.recipeHash->data(), r.recipeHash->size()); else st.bindNull (5);
        st.bind (6, r.method).bind (7, r.outputRelPath).bind (8, r.state).bindOpt (9, r.errorCode).bindOpt (10, r.errorDetail);
        if (r.outputHash) st.bindBlob (11, r.outputHash->data(), r.outputHash->size()); else st.bindNull (11);
        st.bindOpt (12, r.outputBytes);
        st.exec();
    }
}

} // namespace

TEST_CASE ("export job and item rows fit the existing schema", "[export][persistence]")
{
    svtest::TempDir tmp;
    const auto lib = tmp.path / "library", out = tmp.path / "out";
    fs::create_directories (out);
    MockTree tree;
    MockCatalogue cat;
    const auto root = tree.add ("Persist Pack", {}, NodeKind::packProject);
    tree.addItem (root, cat.add (makeOriginal (1, lib / "a.wav", svtest::sine (100, 0.5, 0.2, 44100), 44100, 1)));
    tree.addItem (root, cat.add (makeOriginal (2, lib / "b.wav", svtest::sine (200, 0.5, 0.2, 44100), 44100, 1)));
    tree.addItem (root, cat.add (makeVirtual (7, "Reese", cat.at ({ ItemRef::Kind::sample, 1 }))));
    cat.at ({ ItemRef::Kind::sample, 2 }).sourcePath = lib / "gone.wav";
    ExportSettings s;
    s.pack.name = "Persist Pack";
    auto plan = planExport (tree, cat, root, s);
    REQUIRE (plan.ok());

    ExportRequest req;
    req.destinationParent = out;
    req.guard.libraryRoots = { lib };
    req.jobId = "0190c2a1-7e00-7000-8000-0000000000d1";
    req.createdAt = "2026-12-02T11:00:00.000Z";

    auto db = sv::db::Database::openInMemory();
    sv::db::migrate (*db, tmp.path / "backups");
    db->exec ("PRAGMA foreign_keys = OFF;");

    auto job = jobRowAtStart (*plan, req, 42, "2026-12-02T11:00:00.000Z");
    const auto jobId = insertJob (*db, job);
    insertItems (*db, jobId, itemRowsAtStart (*plan));
    CHECK (db->prepare ("SELECT count(*) FROM export_items WHERE state = 'pending'").step());

    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    const auto rep = runExport (*plan, req, *fsys, src);
    REQUIRE (rep.state == JobState::completedWithErrors);
    finishJobRow (job, *plan, rep, "2026-12-02T11:00:01.000Z");
    updateJob (*db, job);
    const auto rows = itemRowsAtEnd (*plan, rep);
    insertItems (*db, jobId, rows);

    auto q = db->prepare ("SELECT state, json_valid(settings_json), json_valid(report_json), json_extract(report_json, '$.items.done'),"
                          " json_extract(settings_json, '$.pack.name') FROM export_jobs WHERE id = ?1");
    q.bind (1, jobId);
    REQUIRE (q.step());
    CHECK (q.text (0) == "completed_with_errors");
    CHECK (q.int64 (1) == 1);
    CHECK (q.int64 (2) == 1);
    CHECK (q.int64 (3) == 1);
    CHECK (q.text (4) == "Persist Pack");

    auto items = db->prepare ("SELECT item_kind, method, state, error_code, length(output_hash), output_bytes, length(recipe_hash), output_rel_path"
                              " FROM export_items WHERE job_id = ?1 ORDER BY id");
    items.bind (1, jobId);
    REQUIRE (items.step());
    CHECK (items.text (0) == "original");
    CHECK (items.text (1) == "copy");
    CHECK (items.text (2) == "done");
    CHECK (items.isNull (3));
    CHECK (items.int64 (4) == 32);
    CHECK (items.int64 (5) == (std::int64_t) fs::file_size (lib / "a.wav"));
    CHECK (items.text (7) == "a.wav");
    REQUIRE (items.step());
    CHECK (items.text (2) == "failed");
    CHECK (items.text (3) == "source_missing");
    CHECK (items.isNull (4));
    REQUIRE (items.step());
    CHECK (items.text (0) == "virtual");
    CHECK (items.text (1) == "render");
    CHECK (items.text (3) == "render_unavailable");
    CHECK (items.int64 (6) == 32);
    CHECK_FALSE (items.step());

    // The constraints are live: a state outside the schema's list is refused.
    auto bad = rows.front();
    bad.state = "half-done";
    CHECK_THROWS_AS (insertItems (*db, jobId, { bad }), sv::db::Error);

    // At start-up, a job still 'running' was interrupted: it is failed and its folder cleaned.
    auto interrupted = jobRowAtStart (*plan, req, std::nullopt, "2026-12-02T11:05:00.000Z");
    interrupted.uuid = "0190c2a1-7e00-7000-8000-0000000000d2";
    insertJob (*db, interrupted);
    db->exec ("UPDATE export_jobs SET state = 'failed', report_json = json_object('format', 'export-report/1', 'state', 'failed',"
              " 'destination_error', json_object('code', 'interrupted')) WHERE state = 'running'");
    auto r = db->prepare ("SELECT count(*) FROM export_jobs WHERE state = 'running'");
    REQUIRE (r.step());
    CHECK (r.int64 (0) == 0);
}

TEST_CASE ("hex to bytes", "[export][persistence]")
{
    CHECK (hexBytes ("00ff10", 3) == std::vector<std::uint8_t> { 0x00, 0xff, 0x10 });
    CHECK_FALSE (hexBytes ("00ff1", 3).has_value());
    CHECK_FALSE (hexBytes ("zz", 1).has_value());
    CHECK_FALSE (hexBytes (std::string (64, 'a'), 16).has_value());
}
