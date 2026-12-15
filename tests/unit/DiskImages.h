#pragma once
// Disk images for the macOS volume tests (SV-R38, SV-R42, SV-R44), made and attached with hdiutil.
//
// KI-72: "hdiutil detach -force" failed once with exit 16 (resource busy) in an SV-R44 test (Stream C's
// PR #5 run 46805947452). Before each detach, who has files open on the image is listed (lsof) and
// printed. This test process must hold nothing there: a file left open by a reader, the scanner, the
// waveform service or a bookmark resolution would be a product defect, and fails the test. A failed
// detach is tried again (at most five attempts, one second apart) only while every holder seen is a
// system process; otherwise it is not retried.
//
// KI-72, second occurrence (Stream C's run 49394402849, 14 December): "hdiutil create" exited 1 in the SV-R44 remount
// test while two other disk-image tests were attaching and detaching theirs in parallel (ctest --parallel), and
// "-quiet" hid hdiutil's message. Since 15 December: the hdiutil calls of all test processes are made one at a time
// (a lock file, held for one hdiutil call only); hdiutil's own message is printed whenever a call fails; and a create
// or attach is tried again (at most five attempts, one second apart) only when that message is a transient system
// error ("Resource temporarily unavailable", "resource busy"), as tools/package/make_dmg.sh does for the release
// image. Any other failure fails the test with hdiutil's message. What the tests check is unchanged.
//
// Compiled on every non-Windows system (only macOS has hdiutil; the tests that attach images are macOS
// only), so the parsing and the retry rules are also tested on Linux.
#if ! defined(_WIN32)
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include <chrono>
#include <cstdio>
#include <fcntl.h>          // open
#include <sys/file.h>       // flock
#include <cstdlib>
#include <set>
#include <stdio.h>          // popen, pclose
#include <string>
#include <sys/wait.h>       // WIFEXITED, WEXITSTATUS
#include <thread>
#include <unistd.h>         // getpid
#include <vector>

namespace svtest {

struct VolumeHolder { long pid = 0; std::string command, fd, name; };

/** Parses `lsof -F pcfn` output: a "p" line starts a process, "c" names it, each "f" starts a file, "n" names it. */
inline std::vector<VolumeHolder> parseLsofFields (const std::string& out)
{
    std::vector<VolumeHolder> holders;
    long pid = 0;
    std::string command;
    std::size_t at = 0;
    while (at < out.size())
    {
        auto end = out.find ('\n', at);
        if (end == std::string::npos) end = out.size();
        const std::string line = out.substr (at, end - at);
        at = end + 1;
        if (line.empty()) continue;
        const std::string value = line.substr (1);
        switch (line[0])
        {
            case 'p': pid = std::strtol (value.c_str(), nullptr, 10); command.clear(); break;
            case 'c': command = value; break;
            case 'f': holders.push_back ({ pid, command, value, {} }); break;
            case 'n': if (! holders.empty()) holders.back().name = value; break;
            default: break;
        }
    }
    return holders;
}

/** System processes that may hold a freshly attached volume for a moment: Spotlight (mds, its stores,
    importers and sync), fseventsd, document revisions, and the disk image driver. */
inline bool systemVolumeProcess (const std::string& command)
{
    static const std::set<std::string> system { "mds", "mds_stores", "mdworker", "mdworker_shared", "mdsync", "corespotlightd", "Spotlight",
                                                "fseventsd", "revisiond", "diskimagesiod", "diskimages-helper", "diskarbitrationd" };
    return system.count (command) > 0;
}

enum class DetachVerdict { retry, ourProcess, otherProcess, nothingVisible };
/** Whether a failed detach may be tried again: only when something is seen holding the volume and every
    holder is a system process; never when this process holds anything there. */
inline DetachVerdict detachVerdict (const std::vector<VolumeHolder>& holders, long ourPid)
{
    if (holders.empty()) return DetachVerdict::nothingVisible;
    for (const auto& h : holders) if (h.pid == ourPid) return DetachVerdict::ourProcess;
    for (const auto& h : holders) if (! systemVolumeProcess (h.command)) return DetachVerdict::otherProcess;
    return DetachVerdict::retry;
}

inline const char* verdictText (DetachVerdict v)
{
    switch (v)
    {
        case DetachVerdict::retry: return "only system processes hold it: tried again";
        case DetachVerdict::ourProcess: return "THIS TEST PROCESS holds files there (a product defect): not tried again";
        case DetachVerdict::otherProcess: return "a process that is not a system process holds it: not tried again";
        case DetachVerdict::nothingVisible: return "no process is seen holding it: not tried again";
    }
    return "";
}

inline std::string holderText (const VolumeHolder& h) { return h.command + " (pid " + std::to_string (h.pid) + ", fd " + h.fd + "): " + h.name; }

/** KI-72: one hdiutil call at a time across the test processes ctest runs in parallel (held for one call). */
class HdiutilLock
{
public:
    HdiutilLock() : fd (::open ((fs::temp_directory_path() / "sonic-vault-tests-hdiutil.lock").string().c_str(), O_CREAT | O_RDWR, 0666))
    {
        if (fd >= 0) ::flock (fd, LOCK_EX);
    }
    ~HdiutilLock() { if (fd >= 0) { ::flock (fd, LOCK_UN); ::close (fd); } }
    HdiutilLock (const HdiutilLock&) = delete;
    HdiutilLock& operator= (const HdiutilLock&) = delete;
private:
    int fd;
};

/** Runs "hdiutil <args>" under HdiutilLock and returns its exit code (-1 when it did not exit); `output` gets what
    it wrote to stdout and stderr. */
inline int runHdiutil (const std::string& args, std::string& output)
{
    HdiutilLock lock;
    output.clear();
    int status = -1;
    if (FILE* f = popen (("hdiutil " + args + " 2>&1").c_str(), "r"))
    {
        char buf[4096];
        std::size_t n;
        while ((n = std::fread (buf, 1, sizeof buf, f)) > 0) output.append (buf, n);
        status = pclose (f);
    }
    return status != -1 && WIFEXITED (status) ? WEXITSTATUS (status) : -1;
}

/** Whether a failed hdiutil create or attach may be tried again: only for a transient system error in its own
    message. Anything else (no space, a bad argument, an unknown file system) is not retried. */
inline bool transientHdiutilError (const std::string& output)
{
    return output.find ("Resource temporarily unavailable") != std::string::npos || output.find ("resource busy") != std::string::npos;
}

/** "hdiutil <args>" with the KI-72 rule: at most five attempts, one second apart, only while the failure is transient;
    every failed attempt is printed with hdiutil's message. Returns the last exit code; `output` its message. */
inline int hdiutilWithRetry (const std::string& what, const std::string& args, std::string& output)
{
    int code = -1;
    for (int attempt = 1; attempt <= 5; ++attempt)
    {
        code = runHdiutil (args, output);
        if (code == 0) return 0;
        std::printf ("[KI-72] hdiutil %s, attempt %d of 5: exit %d: %s\n", what.c_str(), attempt, code, output.c_str());
        if (! transientHdiutilError (output))
        {
            std::printf ("[KI-72]   not a transient system error: not tried again\n");
            return code;
        }
        std::printf ("[KI-72]   a transient system error: tried again\n");
        std::this_thread::sleep_for (std::chrono::seconds (1));
    }
    return code;
}

struct DetachOutcome { bool detached = false; std::vector<VolumeHolder> ours; };

/** Detaches the image mounted at `mount`, printing who holds it before each attempt (lsof, as root
    through `sudo -n` where that works, since without root only this user's processes are seen) and
    hdiutil's result. At most five attempts, one second apart, and only while every holder seen is a
    system process. `ours` lists what this process held there. Makes no assertion. */
inline DetachOutcome detachImage (const fs::path& mount)
{
    static const bool root = std::system ("sudo -n true >/dev/null 2>&1") == 0;
    const long self = (long) getpid();
    auto holders = [&]
    {
        std::string out;
        const std::string cmd = std::string (root ? "sudo -n " : "") + "lsof -n -P +c 0 -F pcfn +f -- \"" + mount.string() + "\" 2>/dev/null";
        if (FILE* f = popen (cmd.c_str(), "r"))
        {
            char buf[4096];
            std::size_t n;
            while ((n = std::fread (buf, 1, sizeof buf, f)) > 0) out.append (buf, n);
            pclose (f);
        }
        return parseLsofFields (out);
    };
    auto show = [&] (const std::string& when, const std::vector<VolumeHolder>& hs)
    {
        std::printf ("[KI-72] %s %s (lsof as %s): %zu open file(s)\n", when.c_str(), mount.filename().string().c_str(), root ? "root" : "this user", hs.size());
        for (const auto& h : hs) std::printf ("[KI-72]   %s%s\n", holderText (h).c_str(), h.pid == self ? "  <- this test process" : "");
    };
    DetachOutcome r;
    for (int attempt = 1; attempt <= 5; ++attempt)
    {
        const auto before = holders();
        show ("before detach attempt " + std::to_string (attempt) + " of", before);
        for (const auto& h : before) if (h.pid == self) r.ours.push_back (h);
        std::string said;
        const int code = runHdiutil ("detach -force \"" + mount.string() + "\"", said);
        std::printf ("[KI-72]   hdiutil detach: %s\n", code == 0 ? "detached" : ("exit " + std::to_string (code) + (code == 16 ? " (resource busy)" : "") + ": " + said).c_str());
        if (code == 0) { r.detached = true; return r; }
        const auto after = holders();
        show ("after the failed attempt,", after);
        for (const auto& h : after) if (h.pid == self) r.ours.push_back (h);
        const auto verdict = detachVerdict (after, self);
        std::printf ("[KI-72]   %s\n", verdictText (verdict));
        if (verdict != DetachVerdict::retry || ! r.ours.empty()) return r;
        std::this_thread::sleep_for (std::chrono::seconds (1));
    }
    std::printf ("[KI-72]   still attached after 5 attempts\n");
    return r;
}

/** A disk image of `fsType` named `name`, made in `dir` (the test fails if hdiutil cannot make or attach
    it, so a green run means the volume was really tested). */
class DiskImage
{
public:
    DiskImage (const fs::path& dir, const char* fsType, const char* name) : image (dir / (std::string (name) + ".dmg"))
    {
        std::string said;   // -ov: an attempt after a transient failure replaces what the failed one left
        const int code = hdiutilWithRetry ("create", "create -ov -size 20m -fs " + std::string (fsType) + " -volname " + name + " -type UDIF \"" + image.string() + "\"", said);
        INFO ("hdiutil create: exit " << code << ": " << said);
        REQUIRE (code == 0);
    }
    DiskImage (const DiskImage&) = delete;
    DiskImage& operator= (const DiskImage&) = delete;

    void attach (const fs::path& at)
    {
        mount = at;
        fs::create_directories (mount);
        std::string said;
        const int code = hdiutilWithRetry ("attach", "attach -nobrowse -mountpoint \"" + mount.string() + "\" \"" + image.string() + "\"", said);
        INFO ("hdiutil attach: exit " << code << ": " << said);
        REQUIRE (code == 0);
        attached = true;
    }

    /** Ejects the image as a step of a test (the drive going away): this process must hold nothing
        there, and it must detach. */
    void detach()
    {
        const auto r = detachImage (mount);
        attached = ! r.detached;
        INFO ("files this test process held on the image:\n" << ours (r));
        CHECK (r.ours.empty());
        REQUIRE (r.detached);
    }

    /** Cleanup at the end of a test. This process must hold nothing there (a product defect otherwise,
        whenever it is seen). A detach that still fails after the attempts allowed is reported (printed,
        and a warning in the test's output) but does not fail a test whose checks passed: what the test
        is about was checked, and the holders are printed for KI-72. */
    void release()
    {
        if (! attached) return;
        const auto r = detachImage (mount);
        attached = false;
        released = true;
        INFO ("files this test process held on the image:\n" << ours (r));
        CHECK (r.ours.empty());
        if (! r.detached)
        {
            std::printf ("[KI-72] cleanup: %s is still attached (reported; not a failure of this test)\n", mount.string().c_str());
            WARN ("KI-72: the image at " << mount.string() << " could not be detached at the end of the test (holders printed above)");
        }
    }

    /** A test that stopped early (a failed REQUIRE) is cleaned up here: printed only, no assertion. */
    ~DiskImage()
    {
        if (attached && ! released)
            if (! detachImage (mount).detached) std::printf ("[KI-72] cleanup after a stopped test: %s is still attached\n", mount.string().c_str());
    }

    fs::path image, mount;
private:
    static std::string ours (const DetachOutcome& r)
    {
        std::string t;
        for (const auto& h : r.ours) t += "  " + holderText (h) + "\n";
        return t.empty() ? std::string ("  none\n") : t;
    }
    bool attached = false, released = false;
};

} // namespace svtest
#endif
