#include "sv/platform/Platform.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <mutex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sys/types.h>
#include <sys/stat.h>          // deviceOf (every system)
#if defined(_WIN32)
  #include <windows.h>
  #include <shlobj.h>
#elif ! defined(__APPLE__)
  #include <fstream>
  #include <sstream>
  #include <sys/statvfs.h>
#endif

#ifndef SV_DATA_FOLDER_NAME
  #define SV_DATA_FOLDER_NAME "SONIC-VAULT"
#endif

namespace sv::platform {
namespace fs = std::filesystem;

StorageClass classifyStorage (const StorageFacts& f)
{
    std::string facts;
    auto note = [&] (const std::string& s) { facts += (facts.empty() ? "" : "; ") + s; };
    auto yn = [] (bool b) { return b ? std::string ("yes") : std::string ("no"); };
    if (f.local) note (std::string ("local file system: ") + yn (*f.local));
    if (f.onStartupDevice) note (std::string ("startup device: ") + yn (*f.onStartupDevice));
    if (f.reportedInternal) note (std::string ("reported internal: ") + yn (*f.reportedInternal));
    if (f.removable) note (std::string ("removable: ") + yn (*f.removable));
    if (f.ejectable) note (std::string ("ejectable: ") + yn (*f.ejectable));
    if (! f.protocol.empty()) note ("bus: " + f.protocol);
    if (! f.container.empty()) note ("APFS container: " + f.container);
    if (! f.physicalDisk.empty()) note ("physical disk: " + f.physicalDisk);
    if (facts.empty()) facts = "nothing reported";
    auto out = [&] (const char* kind, const std::string& why) { return StorageClass { kind, why + " (" + facts + ")" }; };

    if (f.local && ! *f.local) return out ("network", "network file system");
    // Apple Fabric is the built-in storage of an Apple silicon Mac, whatever container or volume.
    if (f.protocol == "Apple Fabric") return out ("internal", "the Mac's built-in storage");
    static const char* externalBus[] = { "USB", "Thunderbolt", "FireWire", "Secure Digital", "SD" };
    bool busExternal = false;
    for (auto* b : externalBus) busExternal = busExternal || f.protocol == b;
    const bool startup = f.onStartupDevice && *f.onStartupDevice;
    if ((f.removable && *f.removable) || (f.ejectable && *f.ejectable))
        return out ("external", startup ? "removable or ejectable device (the Mac was started from it)" : "removable or ejectable device");
    if (f.reportedInternal && ! *f.reportedInternal)
        return out ("external", startup ? "device reported as external (the Mac was started from it)" : "device reported as external");
    if (busExternal) return out ("external", startup ? "external bus (the Mac was started from it)" : "external bus");
    if (startup) return out ("internal", "on the startup disk");
    if (f.protocol == "Virtual Interface") return out ("unknown", "disk image or virtual device");
    if (f.reportedInternal && *f.reportedInternal)
        return out ("unknown", "reported internal, but not the startup disk; some Thunderbolt enclosures report themselves as internal");
    return out ("unknown", "not established");
}

/** Bookmark data (what a modern Finder alias holds) starts with "book" and, at byte 8, "mark". */
[[maybe_unused]] static bool hasBookmarkHeader (const fs::path& file)
{
    std::ifstream in (file, std::ios::binary);
    char h[12] {};
    in.read (h, sizeof h);
    return in.gcount() == (std::streamsize) sizeof h && std::memcmp (h, "book", 4) == 0 && std::memcmp (h + 8, "mark", 4) == 0;
}

// ---- Finder aliases (SV-R42, SV-R44): the system's handling, replaceable by tests -------------------
namespace detail {
#if defined(__APPLE__)
// PlatformMac.cpp
bool systemIsFinderAlias (const fs::path& file);
std::optional<std::vector<std::uint8_t>> systemFinderAliasBookmark (const fs::path& file, std::string* error);
std::optional<fs::path> systemResolveBookmark (const std::vector<std::uint8_t>& bookmark, std::string* error);
std::string systemMountedVolumesSignature();
#else
bool systemIsFinderAlias (const fs::path& file) { return hasBookmarkHeader (file); }
std::optional<std::vector<std::uint8_t>> systemFinderAliasBookmark (const fs::path&, std::string* error)
{
    if (error) *error = "Finder aliases can be resolved only on macOS";
    return std::nullopt;
}
std::optional<fs::path> systemResolveBookmark (const std::vector<std::uint8_t>&, std::string* error)
{
    if (error) *error = "Finder aliases can be resolved only on macOS";
    return std::nullopt;
}
std::string systemMountedVolumesSignature()
{
  #if defined(_WIN32)
    return std::to_string ((unsigned long) GetLogicalDrives());
  #else
    std::ifstream in ("/proc/self/mounts");
    std::vector<std::string> lines;
    for (std::string line; std::getline (in, line);) lines.push_back (line);
    std::sort (lines.begin(), lines.end());
    std::string out;
    for (auto& l : lines) out += l + "\n";
    return out;
  #endif
}
#endif
} // namespace detail

namespace {
std::mutex aliasHookMutex;
std::shared_ptr<const FinderAliasHooks> aliasHooks;
std::shared_ptr<const FinderAliasHooks> currentAliasHooks() { std::lock_guard<std::mutex> l (aliasHookMutex); return aliasHooks; }
} // namespace

void setFinderAliasHooksForTests (std::shared_ptr<const FinderAliasHooks> hooks)
{
    std::lock_guard<std::mutex> l (aliasHookMutex);
    aliasHooks = std::move (hooks);
}

bool isFinderAlias (const fs::path& file)
{
    if (auto h = currentAliasHooks(); h && h->isAlias) return h->isAlias (file);
    return detail::systemIsFinderAlias (file);
}

std::optional<std::vector<std::uint8_t>> finderAliasBookmark (const fs::path& file, std::string* error)
{
    if (auto h = currentAliasHooks(); h && h->bookmark) return h->bookmark (file, error);
    return detail::systemFinderAliasBookmark (file, error);
}

std::optional<fs::path> resolveBookmark (const std::vector<std::uint8_t>& bookmark, std::string* error)
{
    if (auto h = currentAliasHooks(); h && h->resolve) return h->resolve (bookmark, error);
    return detail::systemResolveBookmark (bookmark, error);
}

std::optional<fs::path> resolveFinderAlias (const fs::path& file, std::string* error)
{
    const auto bookmark = finderAliasBookmark (file, error);
    if (! bookmark) return std::nullopt;
    return resolveBookmark (*bookmark, error);
}

std::string mountedVolumesSignature() { return detail::systemMountedVolumesSignature(); }

#if ! defined(__APPLE__)
bool makeFinderAliasForTests (const fs::path&, const fs::path&) { return false; }

static fs::path homeFolder()
{
#if defined(_WIN32)
    if (const wchar_t* p = _wgetenv (L"USERPROFILE")) return fs::path (p);
#else
    if (const char* p = std::getenv ("HOME")) return fs::path (p);
#endif
    return fs::temp_directory_path();
}

fs::path appDataFolder()
{
#if defined(_WIN32)
    if (const wchar_t* p = _wgetenv (L"APPDATA")) return fs::path (p) / SV_DATA_FOLDER_NAME;
    return homeFolder() / "AppData" / "Roaming" / SV_DATA_FOLDER_NAME;
#else
    if (const char* x = std::getenv ("XDG_DATA_HOME"); x && *x) return fs::path (x) / SV_DATA_FOLDER_NAME;
    return homeFolder() / ".local" / "share" / SV_DATA_FOLDER_NAME;
#endif
}

fs::path cacheFolder()
{
#if defined(_WIN32)
    if (const wchar_t* p = _wgetenv (L"LOCALAPPDATA")) return fs::path (p) / SV_DATA_FOLDER_NAME / "Cache";
    return appDataFolder() / "Cache";
#else
    if (const char* x = std::getenv ("XDG_CACHE_HOME"); x && *x) return fs::path (x) / SV_DATA_FOLDER_NAME;
    return homeFolder() / ".cache" / SV_DATA_FOLDER_NAME;
#endif
}

VolumeInfo volumeForPath (const fs::path& path)
{
    VolumeInfo v;
    std::error_code ec;
    const fs::path abs = fs::weakly_canonical (path, ec);
#if defined(_WIN32)
    wchar_t root[MAX_PATH] = {};
    if (GetVolumePathNameW (abs.c_str(), root, MAX_PATH))
    {
        v.mountPath = fs::path (root);
        wchar_t label[MAX_PATH] = {}, fsName[64] = {};
        DWORD serial = 0;
        if (GetVolumeInformationW (root, label, MAX_PATH, &serial, nullptr, nullptr, fsName, 64))
        {
            char buf[16]; std::snprintf (buf, sizeof buf, "%08lx", (unsigned long) serial);
            v.uuid = std::string ("win-serial-") + buf;
            v.name = pathToUtf8 (fs::path (label));
            v.fsType = pathToUtf8 (fs::path (fsName));
        }
        const UINT type = GetDriveTypeW (root);
        v.removable = type == DRIVE_REMOVABLE;
        v.network = type == DRIVE_REMOTE;
        StorageFacts facts;
        facts.local = type != DRIVE_REMOTE;
        if (type == DRIVE_REMOVABLE) facts.removable = true;
        wchar_t sysDir[MAX_PATH] = {}, sysRoot[MAX_PATH] = {};
        if (GetSystemDirectoryW (sysDir, MAX_PATH) && GetVolumePathNameW (sysDir, sysRoot, MAX_PATH))
            facts.onStartupDevice = _wcsicmp (sysRoot, root) == 0;
        const auto c = classifyStorage (facts);
        v.storageKind = c.kind; v.storageEvidence = c.evidence;
        ULARGE_INTEGER total;
        if (GetDiskFreeSpaceExW (root, nullptr, &total, nullptr)) v.capacityBytes = total.QuadPart;
    }
    if (v.name.empty()) v.name = pathToUtf8 (v.mountPath);
#else
    // Linux: the longest mount point in /proc/mounts that prefixes the path.
    std::ifstream mounts ("/proc/mounts");
    std::string line, bestMount = "/", bestType;
    const std::string p = pathToUtf8 (abs);
    while (std::getline (mounts, line))
    {
        std::istringstream in (line);
        std::string dev, mnt, type;
        in >> dev >> mnt >> type;
        const bool prefix = p == mnt || (startsWith (p, mnt) && (mnt == "/" || p[mnt.size()] == '/'));
        if (prefix && mnt.size() >= bestMount.size()) { bestMount = mnt; bestType = type; }
    }
    v.mountPath = bestMount;
    v.fsType = bestType;
    v.network = bestType == "nfs" || bestType == "nfs4" || bestType == "cifs" || bestType == "smbfs" || bestType == "sshfs";
    v.name = bestMount == "/" ? "System" : pathToUtf8 (fs::path (bestMount).filename());
    struct statvfs st {};
    if (statvfs (p.c_str(), &st) == 0) v.capacityBytes = (std::uint64_t) st.f_blocks * st.f_frsize;
    {
        // Linux (tests and CI only): the startup device is the root file system's device.
        StorageFacts facts;
        facts.local = ! v.network;
        struct stat a {}, root {};
        if (::stat (p.c_str(), &a) == 0 && ::stat ("/", &root) == 0 && ! v.network && bestType != "tmpfs" && bestType != "overlay")
            facts.onStartupDevice = a.st_dev == root.st_dev;
        const auto c = classifyStorage (facts);
        v.storageKind = c.kind; v.storageEvidence = c.evidence;
    }
#endif
    return v;
}

std::unique_ptr<FileWatcher> FileWatcher::create (const std::vector<fs::path>&, Callback, double)
{
    return nullptr;   // not implemented off macOS yet; libraries are rescanned on request
}
#endif

std::optional<std::uint64_t> deviceOf (const fs::path& path)
{
#if defined(_WIN32)
    struct _stat64 st {};
    if (_wstat64 (path.c_str(), &st) != 0) return std::nullopt;
#else
    struct stat st {};
    if (::stat (path.c_str(), &st) != 0) return std::nullopt;
#endif
    return (std::uint64_t) st.st_dev;
}

} // namespace sv::platform
