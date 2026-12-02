#pragma once
// Model registry (decision D-17; docs/research/ai-dsp/ARCHITECTURE.md section 4). Stream D, phase-4/ai-dsp.
//
// - Models are folders <models root>/<name>/<version>/ holding the model's files and its manifest.json. The
//   models root is in the user's data folder (ADR-0007): never in the app bundle, never in a registered
//   library. The registry writes only under the models root.
// - Installation is a user action from a folder the user chose (manual offline install). There is no download
//   code: a user-initiated download (D-17) would be a separate component that ends by calling install() on
//   the folder it fetched, and nothing here updates or replaces a model by itself.
// - Every file is SHA-256 checked against the manifest at install, again after copying, and before every
//   session (verify()). Symbolic links, paths leaving the model folder and unlisted files are refused.
// - Licence gate: code and weights licences must be on the allow-list (permissive SPDX identifiers, from the
//   licence register). Anything else, including unknown, NC, GPL and AGPL terms, is refused unless the owner
//   approved that exact model as personal-only (ADR-0007), in which case it is marked personal-only.
// Disk access: run from the analysis worker or the model manager's background task, never on the audio or
// message thread.
#include "sv/ml/Result.h"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace sv::ml {

inline constexpr int manifestFormatVersion = 1;

/** Success with no value. */
using Status = Result<std::monostate>;

struct ManifestFile { std::string path; std::string sha256; std::int64_t bytes = 0; };

struct ModelManifest
{
    int manifestVersion = 0;
    std::string name, version, role;      // role: embedding, text_embedding, head, personal_head, tagger, beats, pitch
    std::vector<ManifestFile> files;
    struct Licence { std::string code, weights, trainingDataNote, source, checked; } licence;
    struct Input { double sampleRate = 0; int channels = 0; double windowSeconds = 0, hopSeconds = 0; std::string normalisation; } input;
    struct Output { int dims = 0; bool l2Normalised = false; std::string pooling; } output;
    std::string preprocessingVersion;
    struct Runtime { std::string format, precision, coremlEp; int opset = 0; } runtime;
    bool hasSignature = false;            // signed manifests are not verified yet (D-17 "where available")
    std::string canonicalJson;            // the manifest as parsed, canonical form (stored in ml_models.manifest_json)
};

/** Parses and validates a manifest. Errors: manifest_invalid (with the first problem in the detail). */
Result<ModelManifest> parseManifest (std::string_view json);

struct LicenceDecision
{
    bool allowed = false;
    bool personalOnly = false;
    std::string reason;                   // why refused, or what allowed it
};

class LicencePolicy
{
public:
    /** The default allow-list: permissive identifiers recorded as acceptable in the licence register
        (CC0-1.0, MIT, Apache-2.0, BSD-2-Clause, BSD-3-Clause, ISC, Zlib, Unlicense, CC-BY-4.0, MS-PL). */
    static LicencePolicy registerDefault();
    LicencePolicy (std::set<std::string> allowed) : allowed_ (std::move (allowed)) {}
    /** The owner's approval of one model (name, version) for personal use only (ADR-0007). */
    void approvePersonalOnly (std::string name, std::string version) { personal_.insert ({ std::move (name), std::move (version) }); }
    /** An SPDX-style expression: single identifiers, "A OR B" (any branch allowed), "A AND B" (all allowed). */
    bool expressionAllowed (std::string_view expression) const;
    LicenceDecision decide (const ModelManifest& m) const;
private:
    std::set<std::string> allowed_;
    std::set<std::pair<std::string, std::string>> personal_;
};

/** A model whose files were all hashed and matched the manifest just now. Only the registry creates one. */
class VerifiedModel
{
public:
    const ModelManifest& manifest() const { return manifest_; }
    const std::filesystem::path& folder() const { return folder_; }
    /** Absolute path of a file listed in the manifest. */
    std::filesystem::path file (const std::string& manifestPath) const { return folder_ / manifestPath; }
    bool personalOnly() const { return personalOnly_; }
    /** The "weightsSha256" of contract C2's ModelId: the file's SHA-256 for a one-file model; otherwise the
        SHA-256 of the lines "<path>\t<sha256>\n" in manifest order. */
    const std::string& weightsSha256() const { return weightsSha256_; }
private:
    friend class ModelRegistry;
    ModelManifest manifest_;
    std::filesystem::path folder_;
    bool personalOnly_ = false;
    std::string weightsSha256_;
};

struct InstalledModel { std::string name, version, role; std::filesystem::path folder; };

class ModelRegistry
{
public:
    ModelRegistry (std::filesystem::path modelsRoot, LicencePolicy policy);

    /** Installs from a folder the user chose: manifest.json plus the listed files. Errors: manifest_missing,
        manifest_invalid, licence_refused, file_missing, file_rejected (symlink, not a regular file, path
        outside the folder), size_mismatch, checksum_mismatch, already_installed (with other contents),
        io_error. Installing the same model again with identical files is a no-op success. */
    Result<VerifiedModel> install (const std::filesystem::path& sourceFolder);
    /** Re-hashes an installed model. Errors: not_installed, manifest_invalid, licence_refused, file_missing,
        file_rejected, size_mismatch, checksum_mismatch, unexpected_file. */
    Result<VerifiedModel> verify (const std::string& name, const std::string& version) const;
    /** Installed models (manifest parsed, files not hashed). */
    std::vector<InstalledModel> list() const;
    /** Deletes the model's own folder under the models root, nothing else. Errors: not_installed, io_error. */
    Status remove (const std::string& name, const std::string& version);

    const std::filesystem::path& root() const { return root_; }

private:
    Result<VerifiedModel> verifyFolder (const std::filesystem::path& folder, const ModelManifest* expected, bool onlyListedFiles) const;
    std::filesystem::path root_;
    LicencePolicy policy_;
};

/** Streaming SHA-256 of a file, lower-case hex; empty optional when it cannot be read. */
std::optional<std::string> sha256OfFile (const std::filesystem::path& file);

} // namespace sv::ml
