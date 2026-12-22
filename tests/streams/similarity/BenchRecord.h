#pragma once
// What every sv_similarity_bench result must record (the lead's instruction, 14 December 2026; CLAUDE.md
// rule 5: missing data is ERROR, never PASS):
// - the data set: its format or generator and version, its size and its seed (data.generator, data.n,
//   data.seed), read from the data directory, never typed in by hand;
// - the float16 kernel path the run used (environment.f16c, true or false) and the commit and machine
//   (environment.git_commit, environment.machine).
// datasetRecord() builds the "data" object; missingProvenance() names the first required field a result
// lacks, and the bench refuses to write such a result. Header-only: shared by the bench and its test.
#include "sv/core/Json.h"
#include "sv/core/Result.h"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace svbench {

inline std::string jsonQuoted (std::string_view s)
{
    std::string out = "\"";
    for (char c : s)
    {
        if (c == '"' || c == '\\')
        {
            out += '\\';
            out += c;
        }
        else if ((unsigned char) c < 0x20)
        {
            char b[8];
            std::snprintf (b, sizeof b, "\\u%04x", (unsigned) (unsigned char) c);
            out += b;
        }
        else
            out += c;
    }
    return out + "\"";
}

inline std::string jsonNumber (double v)
{
    char b[40];
    std::snprintf (b, sizeof b, "%.17g", v);
    return b;
}

namespace detail {
inline std::optional<sv::json::Value> readJsonFile (const std::filesystem::path& p)
{
    std::ifstream in (p, std::ios::binary);
    if (! in)
        return std::nullopt;
    std::stringstream ss;
    ss << in.rdbuf();
    return sv::json::parse (ss.str());
}
} // namespace detail

/** The "data" object for a data directory:
    - a vector set (meta.json): written by `sv_similarity_bench generate` (generator, n, dim, queries, seed,
      distinct_rows) or by prototypes/similarity/export_vectors.py (format, n, dim, queries, space.seed);
    - a pitch pool (pool.json, export_pitch_pool.py): format, seed, per_family, items.
    Errors: missing_data (no meta.json or pool.json, or no generator or format, size or seed in it);
    defective_data (sv-e-cpp-space/1, whose chunks repeated each other's rows: RESULTS.md section 3.9). */
inline sv::Result<std::string> datasetRecord (const std::filesystem::path& dir)
{
    using R = sv::Result<std::string>;
    if (const auto meta = detail::readJsonFile (dir / "meta.json"))
    {
        const auto& m = *meta;
        std::string generator = m["generator"].asString();
        if (generator.empty() && m["environment"]["script"].asString() == "export_vectors.py")
            generator = "python:vectors.py";
        const double seed = m["seed"].isNumber() ? m["seed"].asNumber() : m["space"]["seed"].asNumber (-1);
        const double n = m["n"].asNumber (-1);
        if (generator.empty() || m["format"].asString().empty())
            return R::failure ("missing_data", "meta.json names no generator or format: " + (dir / "meta.json").filename().string());
        if (n <= 0 || seed < 0)
            return R::failure ("missing_data", "meta.json gives no size or no seed");
        if (generator == "sv-e-cpp-space/1")
            return R::failure ("defective_data", "sv-e-cpp-space/1 repeated its rows across chunks; regenerate with sv-e-cpp-space/2");
        std::string r = "{\"source\":\"meta.json\",\"format\":" + jsonQuoted (m["format"].asString()) + ",\"generator\":" + jsonQuoted (generator)
                      + ",\"n\":" + jsonNumber (n) + ",\"dim\":" + jsonNumber (m["dim"].asNumber (-1)) + ",\"queries\":" + jsonNumber (m["queries"].asNumber (-1))
                      + ",\"seed\":" + jsonNumber (seed);
        if (m["distinct_rows"].isNumber())
            r += ",\"distinct_rows\":" + jsonNumber (m["distinct_rows"].asNumber());
        return r + "}";
    }
    if (const auto pool = detail::readJsonFile (dir / "pool.json"))
    {
        const auto& p = *pool;
        const double seed = p["seed"].asNumber (-1);
        const double n = (double) p["items"].items().size();
        if (p["format"].asString().empty() || seed < 0 || n <= 0)
            return R::failure ("missing_data", "pool.json gives no format, seed or items");
        return R ("{\"source\":\"pool.json\",\"format\":" + jsonQuoted (p["format"].asString()) + ",\"generator\":\"python:export_pitch_pool.py\",\"n\":"
                  + jsonNumber (n) + ",\"seed\":" + jsonNumber (seed) + ",\"per_family\":" + jsonNumber (p["per_family"].asNumber (-1)) + "}");
    }
    return R::failure ("missing_data", "no meta.json or pool.json in the data directory");
}

/** The "data" object for material a mode generates itself (fingerprint signals, random ids). */
inline std::string internalRecord (std::string_view generator, std::uint64_t n, std::uint64_t seed)
{
    return "{\"source\":\"internal\",\"generator\":" + jsonQuoted (generator) + ",\"n\":" + std::to_string (n) + ",\"seed\":" + std::to_string (seed) + "}";
}

/** `{"data":<record>,` + the rest of a result object. */
inline std::string withData (const std::string& resultObject, const std::string& record)
{
    if (resultObject.size() < 2 || resultObject.front() != '{')
        return resultObject;
    return "{\"data\":" + record + (resultObject[1] == '}' ? "" : ",") + resultObject.substr (1);
}

/** The first required field a result lacks, or nothing when it records them all. */
inline std::optional<std::string> missingProvenance (std::string_view resultJson)
{
    const auto v = sv::json::parse (resultJson);
    if (! v || ! v->isObject())
        return std::string ("the result is not a JSON object");
    const auto& env = (*v)["environment"];
    const auto& data = (*v)["data"];
    if (env["git_commit"].asString().empty() || env["git_commit"].asString() == "unknown")
        return std::string ("environment.git_commit");
    if (env["machine"].asString().empty())
        return std::string ("environment.machine");
    if (! env["f16c"].isBool())
        return std::string ("environment.f16c");
    if (data["generator"].asString().empty())
        return std::string ("data.generator");
    if (! data["n"].isNumber() || data["n"].asNumber() <= 0)
        return std::string ("data.n");
    if (! data["seed"].isNumber() || data["seed"].asNumber() < 0)
        return std::string ("data.seed");
    return std::nullopt;
}

/** Writes a result only if it records everything above; otherwise prints ERROR, writes nothing and returns 3. */
inline int writeResult (const std::string& path, const std::string& resultJson)
{
    if (const auto missing = missingProvenance (resultJson))
    {
        std::fprintf (stderr, "ERROR: result not written: it does not record %s (missing data is ERROR)\n", missing->c_str());
        return 3;
    }
    std::ofstream (path) << resultJson << "\n";
    return 0;
}

} // namespace svbench
