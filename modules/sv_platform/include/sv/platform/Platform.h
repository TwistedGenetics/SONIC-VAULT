#pragma once
// Platform abstraction (D-08: platform-specific code isolated behind interfaces).
// macOS implementations live in mac/, portable fallbacks in src/.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sv::platform {

struct VolumeInfo
{
    std::optional<std::string> uuid;      // stable identity when the OS provides one
    std::string name;
    std::filesystem::path mountPath;
    std::string fsType;
    bool removable = false;
    bool network = false;
    std::optional<std::uint64_t> capacityBytes;
    // SV-R38: internal | external | network | unknown, from what the operating system reports about
    // the device (classifyStorage). Never assumed: anything not established is "unknown".
    std::string storageKind = "unknown";
    std::string storageEvidence;          // what the system reported, in words, for the evidence report
};

/** What the operating system reported about a volume's device; unset = not reported. */
struct StorageFacts
{
    std::optional<bool> local;            // false: a network file system
    std::optional<bool> onStartupDevice;  // on the same physical disk as "/" (for APFS: the container's physical store)
    std::optional<bool> reportedInternal; // the device's own "internal" property (macOS DiskArbitration or URL key)
    std::optional<bool> removable, ejectable;
    std::string protocol;                 // bus: "USB", "Thunderbolt", "PCI-Express", "Apple Fabric", "SATA", "Virtual Interface", ...
    std::string physicalDisk;             // evidence: the physical disk(s) under the volume ("disk0"; for APFS, the container's store)
    std::string container;                // evidence: the APFS container ("disk3"), when the volume is APFS
};
struct StorageClass { std::string kind, evidence; };
/** SV-R38: the storage kind from reported facts, in this order:
    - network when the file system is not local;
    - internal when the bus is "Apple Fabric" (the built-in storage of an Apple silicon Mac; no
      external device uses it);
    - external when the device is removable, ejectable, reported as not internal or on an external
      bus (USB, Thunderbolt, FireWire, SD): this wins over being the startup disk, so a Mac started
      from an external drive does not call that drive internal;
    - internal when it is on the same physical disk as the startup volume (for APFS, any volume of
      any container whose physical store is that disk);
    - otherwise unknown. A device that reports itself as internal but is not the startup disk is
      unknown: Thunderbolt enclosures can report themselves as internal. Unknown is never shown as
      internal. */
StorageClass classifyStorage (const StorageFacts& f);

/** The volume containing `path` (which must exist). */
VolumeInfo volumeForPath (const std::filesystem::path& path);
/** The device (file system) number of an existing path, following links: two paths are on the same
    volume when their numbers are equal. One system call, no device queries; nullopt if it fails. */
std::optional<std::uint64_t> deviceOf (const std::filesystem::path& path);

/** SV-R42: true when `file` is a Finder alias (a bookmark file, not a symbolic link). macOS asks the
    file system; elsewhere the file's first bytes are checked for bookmark data. */
bool isFinderAlias (const std::filesystem::path& file);
/** The target of a Finder alias, resolved without showing anything and without mounting volumes;
    nullopt (with the reason) when it cannot be resolved. Other systems: always nullopt.
    The same as resolveBookmark (finderAliasBookmark (file)). */
std::optional<std::filesystem::path> resolveFinderAlias (const std::filesystem::path& file, std::string* error = nullptr);
/** SV-R44: the bookmark data a Finder alias file holds: what the system uses to find the target
    again, by its identity on its volume, so a target that was moved or renamed on its volume is
    still found. Reads the alias file only. macOS; nullopt with the reason elsewhere. */
std::optional<std::vector<std::uint8_t>> finderAliasBookmark (const std::filesystem::path& aliasFile, std::string* error = nullptr);
/** SV-R44: the current path of a bookmark's target (bookmark data from finderAliasBookmark), found
    without showing anything and without mounting volumes: a target on a drive that is not connected
    is not found. macOS; nullopt with the reason elsewhere. */
std::optional<std::filesystem::path> resolveBookmark (const std::vector<std::uint8_t>& bookmark, std::string* error = nullptr);
/** Tests only: writes a Finder alias at `alias` pointing to `target` (macOS; false elsewhere). */
bool makeFinderAliasForTests (const std::filesystem::path& target, const std::filesystem::path& alias);
/** Tests only (SV-R44): while set, these replace the system's Finder alias handling on every
    platform (isFinderAlias, finderAliasBookmark, resolveBookmark and resolveFinderAlias), so the
    alias logic is tested where aliases cannot be made (Linux, Windows). nullptr restores the system's.
    A member left empty keeps the system's behaviour for that call. */
struct FinderAliasHooks
{
    std::function<bool (const std::filesystem::path& file)> isAlias;
    std::function<std::optional<std::vector<std::uint8_t>> (const std::filesystem::path& file, std::string* error)> bookmark;
    std::function<std::optional<std::filesystem::path> (const std::vector<std::uint8_t>& bookmark, std::string* error)> resolve;
};
void setFinderAliasHooksForTests (std::shared_ptr<const FinderAliasHooks> hooks);

/** SV-R44: a description of the mounted volumes (mount points and file-system identities as the
    system lists them; no device is asked), compared from one call to the next to notice a drive
    connected, ejected or remounted. Cheap: macOS getfsstat without waiting, Linux /proc/self/mounts,
    Windows the drive-letter mask. */
std::string mountedVolumesSignature();

/** Per-user application data folder (database, icons, preferences), outside the app bundle (AP-07). */
std::filesystem::path appDataFolder();
/** Rebuildable caches (peaks). */
std::filesystem::path cacheFolder();

/** One filesystem notification: the path and what happened to it (SV-R25: the app decides from
    the kind of change whether a rescan can be needed). */
struct FileEvent
{
    enum Flags : std::uint32_t
    {
        created = 1, removed = 2, renamed = 4, contentModified = 8,
        metadataModified = 16,      // inode metadata: permissions, owner, timestamps
        attributesModified = 32,    // extended attributes or Finder info only
        isFile = 64, isDirectory = 128,
        rescanRequired = 256        // the system dropped events or a root moved: the folder must be rescanned
    };
    std::string pathUtf8;
    std::uint32_t flags = 0;
};

/** Change notifications for library folders (§4 automatic detection of new samples). */
class FileWatcher
{
public:
    using Callback = std::function<void (const std::vector<FileEvent>& events)>;
    virtual ~FileWatcher() = default;
    /** Returns nullptr where the platform has no implementation yet (then rescans are manual). */
    static std::unique_ptr<FileWatcher> create (const std::vector<std::filesystem::path>& roots, Callback cb, double latencySeconds = 1.0);
};

} // namespace sv::platform
