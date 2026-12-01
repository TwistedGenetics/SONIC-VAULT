// macOS platform layer: volume identity via Core Foundation URL resource keys, data folders, FSEvents.
#if defined(__APPLE__)
#include "sv/platform/Platform.h"
#include "sv/core/Util.h"
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <DiskArbitration/DiskArbitration.h>
#include <dispatch/dispatch.h>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <pwd.h>
#include <sys/mount.h>
#include <unistd.h>

#ifndef SV_DATA_FOLDER_NAME
  #define SV_DATA_FOLDER_NAME "SONIC-VAULT"
#endif

namespace sv::platform {
namespace fs = std::filesystem;

static fs::path home()
{
    if (const char* h = std::getenv ("HOME")) return h;
    if (const passwd* pw = getpwuid (getuid())) return pw->pw_dir;
    return "/tmp";
}

fs::path appDataFolder() { return home() / "Library" / "Application Support" / SV_DATA_FOLDER_NAME; }
fs::path cacheFolder()   { return home() / "Library" / "Caches" / SV_DATA_FOLDER_NAME; }

static std::string cfString (CFStringRef s)
{
    if (! s) return {};
    char buf[1024];
    return CFStringGetCString (s, buf, sizeof buf, kCFStringEncodingUTF8) ? std::string (buf) : std::string();
}

/** "disk3" for "/dev/disk3s1s1": the whole disk, or for APFS the container, a volume is on. */
static std::string wholeDisk (const char* mountedFrom)
{
    std::string s (mountedFrom);
    if (s.rfind ("/dev/", 0) == 0) s = s.substr (5);
    if (s.rfind ("disk", 0) != 0) return {};
    std::size_t i = 4;
    while (i < s.size() && std::isdigit ((unsigned char) s[i])) ++i;
    return i > 4 ? s.substr (0, i) : std::string();
}

static std::optional<bool> cfBool (CFDictionaryRef d, CFStringRef key)
{
    const void* v = d ? CFDictionaryGetValue (d, key) : nullptr;
    if (! v || CFGetTypeID (v) != CFBooleanGetTypeID()) return std::nullopt;
    return CFBooleanGetValue ((CFBooleanRef) v) != 0;
}

/** SV-R38: what DiskArbitration reports about the device under a BSD disk ("disk5s1"). */
static void deviceFacts (const char* mountedFrom, StorageFacts& f)
{
    std::string bsd (mountedFrom);
    if (bsd.rfind ("/dev/", 0) == 0) bsd = bsd.substr (5);
    if (bsd.rfind ("disk", 0) != 0) return;
    DASessionRef session = DASessionCreate (kCFAllocatorDefault);
    if (! session) return;
    if (DADiskRef disk = DADiskCreateFromBSDName (kCFAllocatorDefault, session, bsd.c_str()))
    {
        if (CFDictionaryRef d = DADiskCopyDescription (disk))
        {
            f.reportedInternal = cfBool (d, kDADiskDescriptionDeviceInternalKey);
            if (auto r = cfBool (d, kDADiskDescriptionMediaRemovableKey)) f.removable = *r;
            if (auto e = cfBool (d, kDADiskDescriptionMediaEjectableKey)) f.ejectable = *e;
            const void* proto = CFDictionaryGetValue (d, kDADiskDescriptionDeviceProtocolKey);
            if (proto && CFGetTypeID (proto) == CFStringGetTypeID()) f.protocol = cfString ((CFStringRef) proto);
            CFRelease (d);
        }
        CFRelease (disk);
    }
    CFRelease (session);
}

VolumeInfo volumeForPath (const fs::path& path)
{
    VolumeInfo v;
    StorageFacts facts;
    const std::string p = pathToUtf8 (path);
    struct statfs st {};
    if (statfs (p.c_str(), &st) == 0)
    {
        facts.local = (st.f_flags & MNT_LOCAL) != 0;
        struct statfs rootSt {};
        const std::string here = wholeDisk (st.f_mntfromname);
        if (! here.empty() && statfs ("/", &rootSt) == 0 && ! wholeDisk (rootSt.f_mntfromname).empty())
            facts.onStartupDevice = here == wholeDisk (rootSt.f_mntfromname);
        if (facts.local.value_or (false)) deviceFacts (st.f_mntfromname, facts);
        v.mountPath = st.f_mntonname;
        v.fsType = st.f_fstypename;
        v.network = (st.f_flags & MNT_LOCAL) == 0;
        v.capacityBytes = (std::uint64_t) st.f_blocks * st.f_bsize;
    }
    CFURLRef url = CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) p.data(), (CFIndex) p.size(), true);
    if (url)
    {
        CFTypeRef value = nullptr;
        if (CFURLCopyResourcePropertyForKey (url, kCFURLVolumeUUIDStringKey, &value, nullptr) && value)
        { v.uuid = cfString ((CFStringRef) value); CFRelease (value); value = nullptr; }
        if (CFURLCopyResourcePropertyForKey (url, kCFURLVolumeNameKey, &value, nullptr) && value)
        { v.name = cfString ((CFStringRef) value); CFRelease (value); value = nullptr; }
        if (CFURLCopyResourcePropertyForKey (url, kCFURLVolumeIsRemovableKey, &value, nullptr) && value)
        { v.removable = CFBooleanGetValue ((CFBooleanRef) value); CFRelease (value); value = nullptr; }
        if (CFURLCopyResourcePropertyForKey (url, kCFURLVolumeIsEjectableKey, &value, nullptr) && value)
        { v.removable = v.removable || CFBooleanGetValue ((CFBooleanRef) value); CFRelease (value); value = nullptr; }
        // Where DiskArbitration gave nothing (it has no disk for some file systems), the URL keys.
        if (! facts.reportedInternal && CFURLCopyResourcePropertyForKey (url, kCFURLVolumeIsInternalKey, &value, nullptr) && value)
        { facts.reportedInternal = CFBooleanGetValue ((CFBooleanRef) value) != 0; CFRelease (value); value = nullptr; }
        if (! facts.removable && ! facts.ejectable && v.removable) facts.removable = true;
        if (CFURLCopyResourcePropertyForKey (url, kCFURLVolumeIsLocalKey, &value, nullptr) && value)
        { if (! CFBooleanGetValue ((CFBooleanRef) value)) facts.local = false; CFRelease (value); value = nullptr; }
        // The volume's URL in the path namespace the user sees: "/" for the boot volume group, where
        // statfs reports the firmlinked data volume ("/System/Volumes/Data") instead.
        if (CFURLCopyResourcePropertyForKey (url, kCFURLVolumeURLKey, &value, nullptr) && value)
        {
            char buf[4096];
            if (CFURLGetFileSystemRepresentation ((CFURLRef) value, true, (UInt8*) buf, sizeof buf)) v.mountPath = buf;
            CFRelease (value); value = nullptr;
        }
        CFRelease (url);
    }
    if (v.name.empty()) v.name = pathToUtf8 (v.mountPath.filename());
    const auto c = classifyStorage (facts);
    v.storageKind = c.kind;
    v.storageEvidence = c.evidence;
    v.network = v.network || c.kind == "network";
    return v;
}

namespace {
class FsEventsWatcher final : public FileWatcher
{
public:
    FsEventsWatcher (const std::vector<fs::path>& roots, Callback c, double latency) : cb (std::move (c))
    {
        queue = dispatch_queue_create ("sv.fsevents", DISPATCH_QUEUE_SERIAL);
        CFMutableArrayRef paths = CFArrayCreateMutable (nullptr, 0, &kCFTypeArrayCallBacks);
        for (auto& r : roots)
        {
            CFStringRef s = CFStringCreateWithCString (nullptr, pathToUtf8 (r).c_str(), kCFStringEncodingUTF8);
            CFArrayAppendValue (paths, s);
            CFRelease (s);
        }
        FSEventStreamContext ctx { 0, this, nullptr, nullptr, nullptr };
        stream = FSEventStreamCreate (nullptr, &FsEventsWatcher::callback, &ctx, paths, kFSEventStreamEventIdSinceNow,
                                      latency, kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagWatchRoot);
        CFRelease (paths);
        if (stream)
        {
            FSEventStreamSetDispatchQueue (stream, queue);
            FSEventStreamStart (stream);
        }
    }
    ~FsEventsWatcher() override
    {
        if (stream) { FSEventStreamStop (stream); FSEventStreamInvalidate (stream); FSEventStreamRelease (stream); }
        if (queue) dispatch_release (queue);
    }
    bool ok() const { return stream != nullptr; }
private:
    static void callback (ConstFSEventStreamRef, void* info, size_t n, void* eventPaths, const FSEventStreamEventFlags* flags, const FSEventStreamEventId*)
    {
        auto* self = static_cast<FsEventsWatcher*> (info);
        auto** paths = static_cast<char**> (eventPaths);
        std::vector<FileEvent> events;
        events.reserve (n);
        for (size_t i = 0; i < n; ++i)
        {
            const FSEventStreamEventFlags f = flags ? flags[i] : 0;
            std::uint32_t e = 0;
            if (f & kFSEventStreamEventFlagItemCreated) e |= FileEvent::created;
            if (f & kFSEventStreamEventFlagItemRemoved) e |= FileEvent::removed;
            if (f & kFSEventStreamEventFlagItemRenamed) e |= FileEvent::renamed;
            if (f & kFSEventStreamEventFlagItemModified) e |= FileEvent::contentModified;
            if (f & (kFSEventStreamEventFlagItemInodeMetaMod | kFSEventStreamEventFlagItemChangeOwner)) e |= FileEvent::metadataModified;
            if (f & (kFSEventStreamEventFlagItemXattrMod | kFSEventStreamEventFlagItemFinderInfoMod)) e |= FileEvent::attributesModified;
            if (f & kFSEventStreamEventFlagItemIsFile) e |= FileEvent::isFile;
            if (f & kFSEventStreamEventFlagItemIsDir) e |= FileEvent::isDirectory;
            if (f & (kFSEventStreamEventFlagMustScanSubDirs | kFSEventStreamEventFlagUserDropped | kFSEventStreamEventFlagKernelDropped
                     | kFSEventStreamEventFlagRootChanged | kFSEventStreamEventFlagMount | kFSEventStreamEventFlagUnmount))
                e |= FileEvent::rescanRequired;
            events.push_back ({ paths[i], e });
        }
        if (self->cb) self->cb (events);
    }
    Callback cb;
    dispatch_queue_t queue = nullptr;
    FSEventStreamRef stream = nullptr;
};
} // namespace

std::unique_ptr<FileWatcher> FileWatcher::create (const std::vector<fs::path>& roots, Callback cb, double latency)
{
    auto w = std::make_unique<FsEventsWatcher> (roots, std::move (cb), latency);
    if (! w->ok()) return nullptr;
    return w;
}

} // namespace sv::platform
#endif
