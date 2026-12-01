#pragma once
// File-system port for exports (architecture §7). Every write an export makes goes through this
// interface, under a destination the library guard has checked; tests wrap it to inject failures (disk
// full, permission denied, failed rename or sync). Sources are only ever opened for reading.
#include "sv/export/Result.h"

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
    virtual Status write (const void* data, std::size_t size) = 0;
    virtual Result<std::uint64_t> position() = 0;
    virtual Status seek (std::uint64_t offset) = 0;
    virtual Status sync() = 0;    // flush and fsync
    virtual Status close() = 0;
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
    virtual bool exists (const std::filesystem::path&) = 0;
    virtual bool isDirectory (const std::filesystem::path&) = 0;
    /** Creates one directory; fails if it exists. */
    virtual Status createDirectory (const std::filesystem::path&) = 0;
    /** Creates a new file for writing; fails if it exists (exclusive create). */
    virtual Result<std::unique_ptr<OutputFile>> createFile (const std::filesystem::path&) = 0;
    virtual Result<std::unique_ptr<InputFile>> openRead (const std::filesystem::path&) = 0;
    /** Renames; fails if `to` exists (atomic where the platform offers it; architecture §7.2). */
    virtual Status renameNoReplace (const std::filesystem::path& from, const std::filesystem::path& to) = 0;
    virtual Status removeFile (const std::filesystem::path&) = 0;
    /** Removes a directory tree. Exporters call it only on their own staging or replaced folders. */
    virtual Status removeTree (const std::filesystem::path&) = 0;
    virtual Status resizeFile (const std::filesystem::path&, std::uint64_t size) = 0;
    virtual Status syncDirectory (const std::filesystem::path&) = 0;
    virtual Result<std::uint64_t> freeSpace (const std::filesystem::path&) = 0;
    /** Everything under a folder (recursively), sorted by path; a file lists itself as "". */
    virtual Result<std::vector<DirEntry>> list (const std::filesystem::path&) = 0;
    /** Absolute path with symbolic links of its existing part resolved. */
    virtual Result<std::filesystem::path> resolve (const std::filesystem::path&) = 0;
};

/** The real file system (std::filesystem and C stdio; fsync on POSIX). */
std::unique_ptr<ExportFs> makeRealExportFs();

/** errno → Errc: ENOSPC/EDQUOT → diskFull, EACCES/EPERM/EROFS → permissionDenied, else ioError. */
Errc errcFromErrno (int);

} // namespace sv::exp
