// Model registry: manifest validation, licence gate, SHA-256 verification, install and removal. Stream D.
// No network code: installation copies from a folder the user chose.
#include "sv/ml/Registry.h"
#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <system_error>
#include <tuple>

namespace fs = std::filesystem;

namespace sv::ml {

namespace {

constexpr std::uintmax_t maxManifestBytes = 1 << 20;
const std::set<std::string> roles { "embedding", "text_embedding", "head", "personal_head", "tagger", "beats", "pitch" };
const std::set<std::string> topLevelKeys { "manifest_version", "name", "version", "role", "files", "licence", "input",
                                           "output", "preprocessing_version", "runtime", "signature" };

bool safeName (const std::string& s)
{
    if (s.empty() || s.size() > 128 || s == "." || s == "..") return false;
    return std::all_of (s.begin(), s.end(), [] (char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-'; });
}

bool safeRelativePath (const std::string& p)
{
    if (p.empty() || p.size() > 512 || p.front() == '/' || p.find ('\\') != std::string::npos || p.find (':') != std::string::npos) return false;
    for (const auto& seg : sv::split (p, '/'))
        if (seg.empty() || seg == "." || seg == ".." || ! safeName (seg)) return false;
    return p != "manifest.json";
}

bool lowerHex64 (const std::string& s)
{
    return s.size() == 64 && std::all_of (s.begin(), s.end(), [] (char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

bool integral (const json::Value& v) { return v.isNumber() && std::floor (v.asNumber()) == v.asNumber() && std::isfinite (v.asNumber()); }

Result<ModelManifest> invalid (const std::string& why) { return Result<ModelManifest>::failure ("manifest_invalid", why); }

std::optional<std::string> readSmallFile (const fs::path& p, std::uintmax_t limit)
{
    std::error_code ec;
    const auto size = fs::file_size (p, ec);
    if (ec || size > limit) return std::nullopt;
    std::ifstream in (p, std::ios::binary);
    if (! in) return std::nullopt;
    std::string s ((std::size_t) size, '\0');
    in.read (s.data(), (std::streamsize) size);
    if (! in && ! in.eof()) return std::nullopt;
    return s;
}

/** True when p, without following a final symlink, is a regular file. */
bool regularNotLink (const fs::path& p)
{
    std::error_code ec;
    const auto st = fs::symlink_status (p, ec);
    return ! ec && fs::is_regular_file (st);
}

/** True when every component from base down to p is not a symlink and p stays inside base. */
bool insideWithoutLinks (const fs::path& base, const std::string& rel)
{
    fs::path cur = base;
    for (const auto& seg : sv::split (rel, '/'))
    {
        cur /= sv::utf8ToPath (seg);
        std::error_code ec;
        if (fs::is_symlink (fs::symlink_status (cur, ec)) || ec) return false;
    }
    return true;
}

std::string trim (std::string_view s) { return sv::trim (s); }

std::vector<std::string> splitWord (const std::string& s, const std::string& word)
{
    std::vector<std::string> out;
    std::size_t start = 0, pos;
    while ((pos = s.find (word, start)) != std::string::npos) { out.push_back (trim (s.substr (start, pos - start))); start = pos + word.size(); }
    out.push_back (trim (s.substr (start)));
    return out;
}

} // namespace

// ---- manifest ----------------------------------------------------------------------------------------------

Result<ModelManifest> parseManifest (std::string_view text)
{
    json::ParseError pe;
    const auto parsed = json::parse (text, &pe);
    if (! parsed) return invalid ("not JSON: " + pe.message);
    const json::Value& v = *parsed;
    if (! v.isObject()) return invalid ("the manifest is not a JSON object");
    for (const auto& [k, _] : v.members())
        if (! topLevelKeys.count (k)) return invalid ("unknown field '" + k + "'");

    ModelManifest m;
    if (! integral (v["manifest_version"]) || (int) v["manifest_version"].asNumber() != manifestFormatVersion)
        return invalid ("manifest_version must be " + std::to_string (manifestFormatVersion));
    m.manifestVersion = manifestFormatVersion;
    m.name = v["name"].asString();
    m.version = v["version"].asString();
    m.role = v["role"].asString();
    if (! safeName (m.name)) return invalid ("name must be 1-128 characters of A-Z a-z 0-9 . _ -");
    if (! safeName (m.version)) return invalid ("version must be 1-128 characters of A-Z a-z 0-9 . _ -");
    if (! roles.count (m.role)) return invalid ("unknown role '" + m.role + "'");

    if (! v["files"].isArray() || v["files"].items().empty()) return invalid ("files must be a non-empty array");
    std::set<std::string> seen;
    for (const auto& f : v["files"].items())
    {
        ManifestFile mf { f["path"].asString(), f["sha256"].asString(), 0 };
        if (! safeRelativePath (mf.path)) return invalid ("unsafe file path '" + mf.path + "'");
        if (! seen.insert (mf.path).second) return invalid ("file listed twice: " + mf.path);
        if (! lowerHex64 (mf.sha256)) return invalid ("sha256 of " + mf.path + " must be 64 lower-case hex digits");
        if (! integral (f["bytes"]) || f["bytes"].asNumber() < 0) return invalid ("bytes of " + mf.path + " must be a non-negative integer");
        mf.bytes = (std::int64_t) f["bytes"].asNumber();
        m.files.push_back (mf);
    }

    const auto& lic = v["licence"];
    if (! lic.isObject()) return invalid ("licence must be an object");
    m.licence = { lic["code"].asString(), lic["weights"].asString(), lic["training_data_note"].asString(), lic["source"].asString(), lic["checked"].asString() };
    if (m.licence.code.empty() || m.licence.weights.empty()) return invalid ("licence.code and licence.weights are required (SPDX identifiers)");

    const auto& in = v["input"];
    if (! in.isObject()) return invalid ("input must be an object");
    m.input.sampleRate = in["sample_rate"].asNumber();
    m.input.channels = (int) in["channels"].asNumber();
    m.input.windowSeconds = in["window_s"].asNumber();
    m.input.hopSeconds = in["hop_s"].asNumber();
    m.input.normalisation = in["normalisation"].asString();
    if (! (m.input.sampleRate > 0) || ! integral (in["channels"]) || m.input.channels < 1 || m.input.windowSeconds < 0 || m.input.hopSeconds < 0)
        return invalid ("input needs sample_rate > 0, an integer channels >= 1 and non-negative window_s and hop_s");

    const auto& out = v["output"];
    if (! out.isObject()) return invalid ("output must be an object");
    m.output.dims = integral (out["dims"]) ? (int) out["dims"].asNumber() : 0;
    m.output.l2Normalised = out["l2_normalised"].asBool (false);
    m.output.pooling = out["pooling"].asString();
    if ((m.role == "embedding" || m.role == "text_embedding") && m.output.dims <= 0) return invalid ("an embedding model needs output.dims > 0");
    if (m.output.dims < 0) return invalid ("output.dims must not be negative");

    m.preprocessingVersion = v["preprocessing_version"].asString();
    if (m.preprocessingVersion.empty()) return invalid ("preprocessing_version is required (it is part of every embedding's inputHash)");

    const auto& rt = v["runtime"];
    if (! rt.isObject() || rt["format"].asString().empty()) return invalid ("runtime.format is required");
    m.runtime = { rt["format"].asString(), rt["precision"].asString(), rt["coreml_ep"].asString(), integral (rt["opset"]) ? (int) rt["opset"].asNumber() : 0 };

    m.hasSignature = ! v["signature"].isNull();
    m.canonicalJson = json::write (v, true);
    return m;
}

// ---- licence policy ----------------------------------------------------------------------------------------

LicencePolicy LicencePolicy::registerDefault()
{
    return LicencePolicy ({ "CC0-1.0", "MIT", "Apache-2.0", "BSD-2-Clause", "BSD-3-Clause", "ISC", "Zlib", "Unlicense", "CC-BY-4.0", "MS-PL" });
}

bool LicencePolicy::expressionAllowed (std::string_view expression) const
{
    const std::string e = trim (expression);
    if (e.empty()) return false;
    for (const auto& branch : splitWord (e, " OR "))
    {
        bool all = ! branch.empty();
        for (const auto& id : splitWord (branch, " AND "))
            if (! allowed_.count (id)) { all = false; break; }
        if (all) return true;
    }
    return false;
}

LicenceDecision LicencePolicy::decide (const ModelManifest& m) const
{
    const bool code = expressionAllowed (m.licence.code), weights = expressionAllowed (m.licence.weights);
    if (code && weights) return { true, false, "code '" + m.licence.code + "' and weights '" + m.licence.weights + "' are on the allow-list" };
    if (personal_.count ({ m.name, m.version }))
        return { true, true, "owner-approved for personal use only (ADR-0007); code '" + m.licence.code + "', weights '" + m.licence.weights + "'" };
    std::string why;
    if (! code) why += "code licence '" + m.licence.code + "' is not on the allow-list";
    if (! weights) why += std::string (why.empty() ? "" : "; ") + "weights licence '" + m.licence.weights + "' is not on the allow-list";
    return { false, false, why };
}

// ---- files -------------------------------------------------------------------------------------------------

std::optional<std::string> sha256OfFile (const fs::path& file)
{
    std::ifstream in (file, std::ios::binary);
    if (! in) return std::nullopt;
    Sha256 h;
    std::vector<char> buf (1 << 20);
    while (in)
    {
        in.read (buf.data(), (std::streamsize) buf.size());
        const auto got = in.gcount();
        if (got > 0) h.update (buf.data(), (std::size_t) got);
    }
    if (in.bad()) return std::nullopt;
    const auto d = h.digest();
    return toHex (d.data(), d.size());
}

// ---- registry ----------------------------------------------------------------------------------------------

ModelRegistry::ModelRegistry (fs::path modelsRoot, LicencePolicy policy) : root_ (std::move (modelsRoot)), policy_ (std::move (policy)) {}

Result<VerifiedModel> ModelRegistry::verifyFolder (const fs::path& folder, const ModelManifest* expected, bool onlyListedFiles) const
{
    using R = Result<VerifiedModel>;
    const fs::path manifestPath = folder / "manifest.json";
    if (! regularNotLink (manifestPath)) return R::failure ("manifest_missing", "no regular manifest.json in " + pathToUtf8 (folder));
    const auto text = readSmallFile (manifestPath, maxManifestBytes);
    if (! text) return R::failure ("manifest_invalid", "manifest.json cannot be read or exceeds 1 MiB");
    auto parsed = parseManifest (*text);
    if (! parsed) return R::failure (parsed.error().code, parsed.error().message);
    const ModelManifest& m = parsed.value();
    if (expected && expected->canonicalJson != m.canonicalJson) return R::failure ("manifest_invalid", "the manifest differs from the one installed");
    const auto lic = policy_.decide (m);
    if (! lic.allowed) return R::failure ("licence_refused", lic.reason);

    std::set<fs::path> listed { fs::path ("manifest.json") };
    std::set<fs::path> parents;
    std::string joined;
    for (const auto& f : m.files)
    {
        const fs::path p = folder / sv::utf8ToPath (f.path);
        std::error_code ec;
        if (! fs::exists (fs::symlink_status (p, ec))) return R::failure ("file_missing", f.path + " is missing");
        if (! insideWithoutLinks (folder, f.path) || ! regularNotLink (p)) return R::failure ("file_rejected", f.path + " is a link or not a regular file");
        const auto size = fs::file_size (p, ec);
        if (ec || (std::int64_t) size != f.bytes) return R::failure ("size_mismatch", f.path + ": " + std::to_string (ec ? 0 : size) + " bytes, manifest says " + std::to_string (f.bytes));
        const auto h = sha256OfFile (p);
        if (! h) return R::failure ("file_missing", f.path + " cannot be read");
        if (*h != f.sha256) return R::failure ("checksum_mismatch", f.path + ": SHA-256 " + *h + ", manifest says " + f.sha256);
        listed.insert (sv::utf8ToPath (f.path));
        for (fs::path q = sv::utf8ToPath (f.path).parent_path(); ! q.empty(); q = q.parent_path()) parents.insert (q);
        joined += f.path + "\t" + f.sha256 + "\n";
    }
    // Nothing else may be in an installed model's folder.
    if (onlyListedFiles)
    {
        std::error_code ec;
        for (fs::recursive_directory_iterator it (folder, fs::directory_options::none, ec), end; ! ec && it != end; it.increment (ec))
        {
            const fs::path rel = fs::relative (it->path(), folder, ec);
            if (ec) break;
            const auto st = it->symlink_status (ec);
            if (fs::is_directory (st) && ! fs::is_symlink (st) && parents.count (rel)) continue;
            if (! listed.count (rel) || fs::is_symlink (st)) return R::failure ("unexpected_file", pathToUtf8 (rel) + " is not listed in the manifest");
        }
        if (ec) return R::failure ("io_error", "cannot list " + pathToUtf8 (folder) + ": " + ec.message());
    }

    VerifiedModel vm;
    vm.manifest_ = m;
    vm.folder_ = folder;
    vm.personalOnly_ = lic.personalOnly;
    vm.weightsSha256_ = m.files.size() == 1 ? m.files.front().sha256 : sha256Hex (joined);
    return vm;
}

Result<VerifiedModel> ModelRegistry::install (const fs::path& source)
{
    using R = Result<VerifiedModel>;
    // 1. The source must hold a valid manifest and exactly the listed bytes (other files there are ignored).
    auto src = verifyFolder (source, nullptr, false);
    if (! src) return src;
    const ModelManifest m = src.value().manifest();
    const fs::path dest = root_ / sv::utf8ToPath (m.name) / sv::utf8ToPath (m.version);
    std::error_code ec;

    // 2. Already installed: identical is a no-op; anything else is refused (remove it first).
    if (fs::exists (fs::symlink_status (dest, ec)))
    {
        auto existing = verifyFolder (dest, &m, true);
        if (existing) return existing;
        return R::failure ("already_installed", m.name + " " + m.version + " is installed with other contents (" + existing.error().code + ": "
                                                    + existing.error().message + "); remove it first");
    }

    // 3. Copy into a temporary folder under the models root, verify the copy, then rename it into place.
    const fs::path temp = root_ / (".installing-" + sv::newUuid());
    auto fail = [&] (std::string code, std::string message) { std::error_code e2; fs::remove_all (temp, e2); return R::failure (std::move (code), std::move (message)); };
    fs::create_directories (temp, ec);
    if (ec) return fail ("io_error", "cannot create " + pathToUtf8 (temp) + ": " + ec.message());
    for (const auto& f : m.files)
    {
        const fs::path to = temp / sv::utf8ToPath (f.path);
        fs::create_directories (to.parent_path(), ec);
        if (! ec) fs::copy_file (source / sv::utf8ToPath (f.path), to, fs::copy_options::none, ec);
        if (ec) return fail ("io_error", "cannot copy " + f.path + ": " + ec.message());
    }
    fs::copy_file (source / "manifest.json", temp / "manifest.json", fs::copy_options::none, ec);
    if (ec) return fail ("io_error", "cannot copy manifest.json: " + ec.message());
    auto copied = verifyFolder (temp, &m, true);
    if (! copied) return fail (copied.error().code, "the copy does not verify: " + copied.error().message);
    fs::create_directories (dest.parent_path(), ec);
    if (! ec) fs::rename (temp, dest, ec);
    if (ec) return fail ("io_error", "cannot move the model into place: " + ec.message());
    return verifyFolder (dest, &m, true);
}

Result<VerifiedModel> ModelRegistry::verify (const std::string& name, const std::string& version) const
{
    if (! safeName (name) || ! safeName (version)) return Result<VerifiedModel>::failure ("not_installed", "invalid name or version");
    const fs::path folder = root_ / sv::utf8ToPath (name) / sv::utf8ToPath (version);
    std::error_code ec;
    const auto st = fs::symlink_status (folder, ec);
    if (ec || ! fs::is_directory (st) || fs::is_symlink (st)) return Result<VerifiedModel>::failure ("not_installed", name + " " + version + " is not installed");
    return verifyFolder (folder, nullptr, true);
}

std::vector<InstalledModel> ModelRegistry::list() const
{
    std::vector<InstalledModel> out;
    std::error_code ec;
    for (fs::directory_iterator n (root_, ec), end; ! ec && n != end; n.increment (ec))
    {
        const std::string name = pathToUtf8 (n->path().filename());
        if (! safeName (name) || name.front() == '.' || ! n->is_directory (ec) || n->is_symlink (ec)) continue;
        std::error_code ec2;
        for (fs::directory_iterator v (n->path(), ec2), end2; ! ec2 && v != end2; v.increment (ec2))
        {
            const auto text = readSmallFile (v->path() / "manifest.json", maxManifestBytes);
            if (! text) continue;
            auto m = parseManifest (*text);
            if (m && m.value().name == name && m.value().version == pathToUtf8 (v->path().filename()))
                out.push_back ({ m.value().name, m.value().version, m.value().role, v->path() });
        }
    }
    std::sort (out.begin(), out.end(), [] (const InstalledModel& a, const InstalledModel& b) { return std::tie (a.name, a.version) < std::tie (b.name, b.version); });
    return out;
}

Status ModelRegistry::remove (const std::string& name, const std::string& version)
{
    if (! safeName (name) || ! safeName (version)) return Status::failure ("not_installed", "invalid name or version");
    const fs::path folder = root_ / sv::utf8ToPath (name) / sv::utf8ToPath (version);
    std::error_code ec;
    const auto st = fs::symlink_status (folder, ec);
    if (ec || ! fs::is_directory (st) || fs::is_symlink (st)) return Status::failure ("not_installed", name + " " + version + " is not installed");
    fs::remove_all (folder, ec);
    if (ec) return Status::failure ("io_error", "cannot remove " + pathToUtf8 (folder) + ": " + ec.message());
    if (fs::is_empty (folder.parent_path(), ec) && ! ec) fs::remove (folder.parent_path(), ec);
    return Status::success();
}

} // namespace sv::ml
