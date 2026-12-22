#pragma once
// File-system port for exports (architecture §7). Every write an export makes goes through this
// interface, under a destination the library guard has checked; tests wrap it to inject failures (disk
// full, permission denied, failed rename or sync). Sources are only ever opened for reading.
#include "sv/export/Errors.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace sv::exp {

class OutputFile
{
public:
    virtual ~OutputFile() = default;
    virtual Result<void> write (const void* data, std::size_t size) = 0;
    virtual Result<std::uint64_t> position() = 0;
    virtual Result<void> seek (std::uint64_t offset) = 0;
    virtual Result<void> sync() = 0;    // flush and fsync
    virtual Result<void> close() = 0;
};

class InputFile
{
public:
    virtual ~InputFile() = default;
    /** Reads up to `size` bytes; 0 at the end of the file. */
    virtual Result<std::size_t> read (void* data, std::size_t size) = 0;
};

struct DirEntry
{
    std::string relativePath;   // '/'-separated UTF-8
    bool isDirectory = false;
    std::uint64_t size = 0;
};

class ExportFs
{
public:
    virtual ~ExportFs() = default;
    /** Whether this system refuses Windows device names (CON, NUL, COM1 ...) as file and folder names: true on
     *  Windows. A rule, never probed (creating such a name opens the device). */
    virtual bool refusesDeviceNames() const
    {
#if defined(_WIN32)
        return true;
#else
        return false;
#endif
    }
    virtual bool exists (const std::filesystem::path&) = 0;
    virtual bool isDirectory (const std::filesystem::path&) = 0;
    /** Creates one directory; fails if it exists. */
    virtual Result<void> createDirectory (const std::filesystem::path&) = 0;
    /** Creates a new file for writing; fails if it exists (exclusive create). */
    virtual Result<std::unique_ptr<OutputFile>> createFile (const std::filesystem::path&) = 0;
    virtual Result<std::unique_ptr<InputFile>> openRead (const std::filesystem::path&) = 0;
    /** Renames; fails if `to` exists (atomic where the platform offers it; architecture §7.2). */
    virtual Result<void> renameNoReplace (const std::filesystem::path& from, const std::filesystem::path& to) = 0;
    virtual Result<void> removeFile (const std::filesystem::path&) = 0;
    /** Removes a directory tree. Exporters call it only on their own staging or replaced folders. */
    virtual Result<void> removeTree (const std::filesystem::path&) = 0;
    virtual Result<void> resizeFile (const std::filesystem::path&, std::uint64_t size) = 0;
    virtual Result<void> syncDirectory (const std::filesystem::path&) = 0;
    virtual Result<std::uint64_t> freeSpace (const std::filesystem::path&) = 0;
    /** Everything under a folder (recursively), sorted by path; a file lists itself as "". */
    virtual Result<std::vector<DirEntry>> list (const std::filesystem::path&) = 0;
    /** Absolute path with symbolic links of its existing part resolved. */
    virtual Result<std::filesystem::path> resolve (const std::filesystem::path&) = 0;
};

/** The real file system (std::filesystem and C stdio; fsync on POSIX). */
std::unique_ptr<ExportFs> makeRealExportFs();

/** errno → std::string: ENOSPC/EDQUOT → diskFull, EACCES/EPERM/EROFS → permissionDenied, else ioError. */
std::string errcFromErrno (int);

} // namespace sv::exp
