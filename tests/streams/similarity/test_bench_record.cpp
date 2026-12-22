// What every sv_similarity_bench result must record (BenchRecord.h; the lead's instruction of 14 December
// 2026): the data set (generator or format, size, seed) and the float16 kernel path (environment.f16c).
// A result without them is refused, never written (missing data is ERROR). Generated metadata only.
#include <catch2/catch_test_macros.hpp>
#include "BenchRecord.h"
#include "Support.h"

#include <fstream>
#include <string>

namespace {
void write (const std::filesystem::path& p, const std::string& text) { std::ofstream (p) << text; }
const char* envOk = "\"environment\":{\"machine\":\"Linux cloud workspace, 2 vCPU (NOT the reference Mac)\",\"f16c\":true,\"git_commit\":\"abc1234\"}";
} // namespace

TEST_CASE ("bench records: the data set is read from the data directory, never assumed", "[similarity][bench-record]")
{
    svtest::TempDir tmp;
    const auto dir = tmp.path ("v2");
    std::filesystem::create_directories (dir);
    // A set written by `generate` (sv-e-cpp-space/2).
    write (dir / "meta.json", "{\"format\":\"sv-e-bench-vectors/1\",\"generator\":\"sv-e-cpp-space/2\",\"n\":100000,\"dim\":512,"
                              "\"queries\":1000,\"seed\":20261202,\"distinct_rows\":100000}");
    auto r = svbench::datasetRecord (dir);
    REQUIRE (r.ok());
    const auto v = sv::json::parse (r.value());
    REQUIRE (v);
    CHECK ((*v)["generator"].asString() == "sv-e-cpp-space/2");
    CHECK ((*v)["n"].asNumber() == 100000);
    CHECK ((*v)["seed"].asNumber() == 20261202);
    CHECK ((*v)["distinct_rows"].asNumber() == 100000);
    // A set written by export_vectors.py: the seed is the space's.
    write (dir / "meta.json", "{\"format\":\"sv-e-bench-vectors/1\",\"environment\":{\"script\":\"export_vectors.py\"},\"space\":{\"seed\":20261201},"
                              "\"n\":100000,\"dim\":512,\"queries\":1000}");
    r = svbench::datasetRecord (dir);
    REQUIRE (r.ok());
    CHECK ((*sv::json::parse (r.value()))["generator"].asString() == "python:vectors.py");
    CHECK ((*sv::json::parse (r.value()))["seed"].asNumber() == 20261201);
    // Missing size, seed or generator: ERROR. The defective /1 generator: refused.
    write (dir / "meta.json", "{\"format\":\"sv-e-bench-vectors/1\",\"generator\":\"sv-e-cpp-space/2\",\"n\":100000}");
    CHECK (svbench::datasetRecord (dir).error().code == "missing_data");
    write (dir / "meta.json", "{\"format\":\"sv-e-bench-vectors/1\",\"seed\":1,\"n\":100000}");
    CHECK (svbench::datasetRecord (dir).error().code == "missing_data");
    write (dir / "meta.json", "{\"format\":\"sv-e-bench-vectors/1\",\"generator\":\"sv-e-cpp-space/1\",\"n\":100000,\"seed\":1}");
    CHECK (svbench::datasetRecord (dir).error().code == "defective_data");
    // A pitch pool (pool.json).
    std::filesystem::remove (dir / "meta.json");
    CHECK (svbench::datasetRecord (dir).error().code == "missing_data");
    write (dir / "pool.json", "{\"format\":\"sv-e-pitch-pool/2\",\"seed\":501,\"per_family\":8,\"items\":[{},{},{}]}");
    r = svbench::datasetRecord (dir);
    REQUIRE (r.ok());
    CHECK ((*sv::json::parse (r.value()))["n"].asNumber() == 3);
    CHECK ((*sv::json::parse (r.value()))["seed"].asNumber() == 501);
}

TEST_CASE ("bench records: a result without its data set or kernel path is refused and not written", "[similarity][bench-record]")
{
    svtest::TempDir tmp;
    const std::string data = svbench::internalRecord ("internal:random-ids/1 (mt19937_64)", 1000, 7);
    const std::string complete = svbench::withData (std::string ("{") + envOk + ",\"recall\":0.9}", data);
    CHECK_FALSE (svbench::missingProvenance (complete).has_value());
    CHECK (svbench::writeResult (tmp.path ("ok.json").string(), complete) == 0);
    CHECK (std::filesystem::exists (tmp.path ("ok.json")));

    auto refused = [&] (const std::string& result, const std::string& field)
    {
        CHECK (svbench::missingProvenance (result) == field);
        const auto path = tmp.path ("refused.json");
        CHECK (svbench::writeResult (path.string(), result) == 3);
        CHECK_FALSE (std::filesystem::exists (path));
    };
    refused (std::string ("{") + envOk + ",\"recall\":0.9}", "data.generator");                       // no data set at all
    refused (svbench::withData (std::string ("{") + envOk + "}", "{\"generator\":\"g\",\"n\":10}"), "data.seed");
    refused (svbench::withData (std::string ("{") + envOk + "}", "{\"generator\":\"g\",\"seed\":1}"), "data.n");
    refused (svbench::withData ("{\"environment\":{\"machine\":\"m\",\"git_commit\":\"abc\"}}", data), "environment.f16c");
    refused (svbench::withData ("{\"environment\":{\"machine\":\"m\",\"f16c\":false,\"git_commit\":\"unknown\"}}", data), "environment.git_commit");
    refused (svbench::withData ("{\"environment\":{\"f16c\":false,\"git_commit\":\"abc\"}}", data), "environment.machine");
    refused ("{\"truncated\":", "the result is not a JSON object");
    // withData keeps the rest of the object as it was.
    CHECK (svbench::withData ("{\"a\":1}", "{}") == "{\"data\":{},\"a\":1}");
    CHECK (svbench::withData ("{}", "{}") == "{\"data\":{}}");
}
