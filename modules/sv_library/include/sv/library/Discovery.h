#pragma once
// Library discovery (SV-R42): the walk that finds a library's audio files, with an account of
// everything it saw. Every directory is read on its own: a directory that cannot be read is recorded
// with the system's error and the walk continues with the rest (it never stops the walk, and it is
// never skipped silently). Every file that is not taken is counted under a reason, with examples.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace sv::library {

inline constexpr const char* discoveryVersion = "discovery/2";

struct DiscoveredFile
{
    std::filesystem::path path;      // as reached from the library root (through any followed link)
    std::string rel;                 // library-relative, '/' separators, UTF-8
    std::string extension;           // lower case, as written; empty when the name has none
    std::string decodeAs;            // the extension to decode by: `extension`, or the container the content shows
    std::int64_t size = 0, mtime = 0;
    std::string via;                 // "", "folder link" or "Finder alias": how its folder was reached
    bool recognisedByContent = false;   // no audio extension, but audio content (old Mac files, renamed files)
};

struct DiscoveryReport
{
    std::string version = discoveryVersion;
    std::int64_t directoriesVisited = 0, directoriesUnreadable = 0, entriesSeen = 0, files = 0, audioCandidates = 0;
    std::int64_t recognisedByContent = 0, linksFollowed = 0, aliasesFollowed = 0;
    std::map<std::string, std::int64_t> excluded;              // reason -> count
    std::map<std::string, std::int64_t> excludedExtensions;    // extension -> count, for "not an audio extension"
    struct Example { std::string reason, rel, detail; };
    std::vector<Example> examples;                             // at most 10 per reason
    struct AccessError { std::string rel, code, message; };
    std::vector<AccessError> accessErrors;                     // every directory that could not be read (at most 1,000 listed)
    bool rootReadable = true, cancelled = false;
    /** True when every directory was read to the end (so files not seen are really gone). */
    bool complete() const { return rootReadable && ! cancelled && directoriesUnreadable == 0; }
    /** True when `rel` lies under a directory that could not be read completely, or is (or lies under)
        an entry that exists but could not be checked: a file there may still exist, so it is never
        called missing. */
    bool underUnreadable (const std::string& rel) const;
    std::vector<std::string> unreadablePrefixes;               // library-relative directories not read completely
    /** Entries that exist but whose files could not be checked: links whose target is not reachable
        (a drive not mounted), Finder aliases that could not be resolved, entries the system would not
        describe, online-only files of unknown type, folders too deep to walk. */
    std::vector<std::string> uncheckedPaths;
    std::string toJson() const;
};

struct DiscoveryOptions
{
    bool followDirectoryLinks = true;     // symbolic links to folders (outside this library, no loops)
    bool resolveAliases = true;           // Finder aliases to folders and files (macOS)
    std::function<bool()> cancelled;
    /** Test hook: called before each directory is opened; a non-empty result is reported as that
        directory's error (simulates EPERM, EIO, a drive removed mid-walk). */
    std::function<std::string (const std::string& rel)> directoryErrorForTests;
};

/** Walks `root`. Calls `onFile` for each audio candidate (supported extension, or audio content with
    no or an unknown extension). Reasons used in `excluded`:
    hidden, not_audio_extension, not_audio_content, empty_file, cloud_placeholder_unknown_type,
    broken_link, link_loop, link_inside_library, alias_unresolved, special_file, unreadable_entry,
    too_deep. */
void discover (const std::filesystem::path& root, const DiscoveryOptions& options,
               const std::function<void (DiscoveredFile&&)>& onFile, DiscoveryReport& report);

/** Plain-language description of a reason code, for reports. */
std::string exclusionReasonText (const std::string& reason);

} // namespace sv::library
