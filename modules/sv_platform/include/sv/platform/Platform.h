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
};

/** The volume containing `path` (which must exist). */
VolumeInfo volumeForPath (const std::filesystem::path& path);

/** Per-user application data folder (database, icons, preferences), outside the app bundle (AP-07). */
std::filesystem::path appDataFolder();
/** Rebuildable caches (peaks). */
std::filesystem::path cacheFolder();

/** Change notifications for library folders (§4 automatic detection of new samples). */
class FileWatcher
{
public:
    using Callback = std::function<void (const std::vector<std::string>& changedPathsUtf8)>;
    virtual ~FileWatcher() = default;
    /** Returns nullptr where the platform has no implementation yet (then rescans are manual). */
    static std::unique_ptr<FileWatcher> create (const std::vector<std::filesystem::path>& roots, Callback cb, double latencySeconds = 1.0);
};

} // namespace sv::platform
