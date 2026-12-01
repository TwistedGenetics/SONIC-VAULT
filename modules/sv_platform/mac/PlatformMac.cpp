// macOS platform layer: volume identity via Core Foundation URL resource keys, data folders, FSEvents.
#if defined(__APPLE__)
#include "sv/platform/Platform.h"
#include "sv/core/Util.h"
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <dispatch/dispatch.h>
#include <cstdlib>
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

VolumeInfo volumeForPath (const fs::path& path)
{
    VolumeInfo v;
    const std::string p = pathToUtf8 (path);
    struct statfs st {};
    if (statfs (p.c_str(), &st) == 0)
    {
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
