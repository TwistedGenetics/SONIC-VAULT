#include "sv/export/ExportFs.h"
#include "sv/core/Util.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <system_error>

#if defined(_WIN32)
  #include <io.h>
#else
  #include <fcntl.h>
  #include <unistd.h>
#endif
#if defined(__linux__)
  #include <sys/syscall.h>
#endif

namespace sv::exp {

namespace fs = std::filesystem;

Errc errcFromErrno (int e)
{
    switch (e)
    {
        case ENOSPC:
#ifdef EDQUOT
        case EDQUOT:
#endif
            return Errc::diskFull;
        case EACCES:
        case EPERM:
        case EROFS:
            return Errc::permissionDenied;
        default:
            return Errc::ioError;
    }
}

namespace {

Status fromErrno (int e, const std::string& what)
{
    return Status::failure (errcFromErrno (e), what + ": " + std::strerror (e));
}

Status fromEc (const std::error_code& ec, const std::string& what)
{
    if (ec.category() == std::generic_category() || ec.category() == std::system_category())
        return Status::failure (errcFromErrno (ec.value()), what + ": " + ec.message());
    return Status::failure (Errc::ioError, what + ": " + ec.message());
}

std::FILE* openFile (const fs::path& p, const char* mode)
{
#if defined(_WIN32)
    std::wstring m (mode, mode + std::strlen (mode));
    return _wfopen (p.c_str(), m.c_str());
#else
    return std::fopen (p.c_str(), mode);
#endif
}

class RealOutput final : public OutputFile
{
public:
    RealOutput (std::FILE* f, fs::path p) : f_ (f), path_ (std::move (p)) {}
    ~RealOutput() override { if (f_) std::fclose (f_); }
    Status write (const void* data, std::size_t size) override
    {
        if (! f_) return Status::failure (Errc::ioError, "write after close");
        errno = 0;
        if (size && std::fwrite (data, 1, size, f_) != size) return fromErrno (errno ? errno : EIO, "write " + pathToUtf8 (path_));
        return {};
    }
    Result<std::uint64_t> position() override
    {
#if defined(_WIN32)
        const auto p = _ftelli64 (f_);
#else
        const auto p = ftello (f_);
#endif
        if (p < 0) return Error { Errc::ioError, "tell " + pathToUtf8 (path_) };
        return (std::uint64_t) p;
    }
    Status seek (std::uint64_t offset) override
    {
#if defined(_WIN32)
        const int r = _fseeki64 (f_, (long long) offset, SEEK_SET);
#else
        const int r = fseeko (f_, (off_t) offset, SEEK_SET);
#endif
        if (r != 0) return fromErrno (errno ? errno : EIO, "seek " + pathToUtf8 (path_));
        return {};
    }
    Status sync() override
    {
        if (std::fflush (f_) != 0) return fromErrno (errno ? errno : EIO, "flush " + pathToUtf8 (path_));
#if defined(_WIN32)
        if (_commit (_fileno (f_)) != 0) return fromErrno (errno ? errno : EIO, "sync " + pathToUtf8 (path_));
#else
        if (::fsync (fileno (f_)) != 0) return fromErrno (errno ? errno : EIO, "sync " + pathToUtf8 (path_));
#endif
        return {};
    }
    Status close() override
    {
        if (! f_) return {};
        const int r = std::fclose (f_);
        f_ = nullptr;
        if (r != 0) return fromErrno (errno ? errno : EIO, "close " + pathToUtf8 (path_));
        return {};
    }
private:
    std::FILE* f_;
    fs::path path_;
};

class RealInput final : public InputFile
{
public:
    RealInput (std::FILE* f, fs::path p) : f_ (f), path_ (std::move (p)) {}
    ~RealInput() override { if (f_) std::fclose (f_); }
    Result<std::size_t> read (void* data, std::size_t size) override
    {
        const auto n = std::fread (data, 1, size, f_);
        if (n < size && std::ferror (f_)) return Error { Errc::ioError, "read " + pathToUtf8 (path_) };
        return n;
    }
private:
    std::FILE* f_;
    fs::path path_;
};

class RealFs final : public ExportFs
{
public:
    bool exists (const fs::path& p) override { std::error_code ec; return fs::exists (fs::symlink_status (p, ec)); }
    bool isDirectory (const fs::path& p) override { std::error_code ec; return fs::is_directory (p, ec); }

    Status createDirectory (const fs::path& p) override
    {
        std::error_code ec;
        if (exists (p)) return Status::failure (Errc::destinationExists, "exists: " + pathToUtf8 (p));
        if (! fs::create_directory (p, ec))
            return ec ? fromEc (ec, "create folder " + pathToUtf8 (p)) : Status::failure (Errc::ioError, "create folder " + pathToUtf8 (p));
        return {};
    }

    Result<std::unique_ptr<OutputFile>> createFile (const fs::path& p) override
    {
        errno = 0;
        std::FILE* f = openFile (p, "wbx");
        if (! f)
        {
            if (errno == EEXIST) return Error { Errc::destinationExists, "exists: " + pathToUtf8 (p) };
            return fromErrno (errno ? errno : EIO, "create " + pathToUtf8 (p));
        }
        return std::unique_ptr<OutputFile> (new RealOutput (f, p));
    }

    Result<std::unique_ptr<InputFile>> openRead (const fs::path& p) override
    {
        errno = 0;
        std::FILE* f = openFile (p, "rb");
        if (! f)
        {
            if (errno == ENOENT) return Error { Errc::sourceMissing, "missing: " + pathToUtf8 (p) };
            return Error { Errc::sourceMissing, "cannot open " + pathToUtf8 (p) + ": " + std::strerror (errno ? errno : EIO) };
        }
        return std::unique_ptr<InputFile> (new RealInput (f, p));
    }

    Status renameNoReplace (const fs::path& from, const fs::path& to) override
    {
#if defined(__APPLE__)
        if (::renamex_np (from.c_str(), to.c_str(), RENAME_EXCL) == 0) return {};
        if (errno == EEXIST) return Status::failure (Errc::destinationExists, "exists: " + pathToUtf8 (to));
        if (errno != ENOTSUP && errno != EINVAL) return fromErrno (errno, "rename to " + pathToUtf8 (to));
#elif defined(__linux__) && defined(SYS_renameat2)
        if (::syscall (SYS_renameat2, AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), 1u /* RENAME_NOREPLACE */) == 0) return {};
        if (errno == EEXIST) return Status::failure (Errc::destinationExists, "exists: " + pathToUtf8 (to));
        if (errno != EINVAL && errno != ENOSYS) return fromErrno (errno, "rename to " + pathToUtf8 (to));
#endif
        // Fallback where the file system or platform has no exclusive rename: check, then rename (not
        // atomic against other writers; documented in the architecture, §7.2).
        if (exists (to)) return Status::failure (Errc::destinationExists, "exists: " + pathToUtf8 (to));
        std::error_code ec;
        fs::rename (from, to, ec);
        if (ec) return fromEc (ec, "rename to " + pathToUtf8 (to));
        return {};
    }

    Status removeFile (const fs::path& p) override
    {
        std::error_code ec;
        fs::remove (p, ec);
        if (ec) return fromEc (ec, "remove " + pathToUtf8 (p));
        return {};
    }

    Status removeTree (const fs::path& p) override
    {
        std::error_code ec;
        fs::remove_all (p, ec);
        if (ec) return fromEc (ec, "remove " + pathToUtf8 (p));
        return {};
    }

    Status resizeFile (const fs::path& p, std::uint64_t size) override
    {
        std::error_code ec;
        fs::resize_file (p, size, ec);
        if (ec) return fromEc (ec, "resize " + pathToUtf8 (p));
        return {};
    }

    Status syncDirectory (const fs::path& p) override
    {
#if defined(_WIN32)
        (void) p;
        return {};   // Windows has no directory fsync; NTFS journals metadata
#else
        const int fd = ::open (p.c_str(), O_RDONLY);
        if (fd < 0) return fromErrno (errno, "open folder " + pathToUtf8 (p));
        const int r = ::fsync (fd);
        const int e = errno;
        ::close (fd);
        if (r != 0 && e != EINVAL) return fromErrno (e, "sync folder " + pathToUtf8 (p));
        return {};
#endif
    }

    Result<std::uint64_t> freeSpace (const fs::path& p) override
    {
        std::error_code ec;
        const auto info = fs::space (p, ec);
        if (ec) return fromEc (ec, "free space of " + pathToUtf8 (p));
        return (std::uint64_t) info.available;
    }

    Result<std::vector<DirEntry>> list (const fs::path& p) override
    {
        std::vector<DirEntry> out;
        std::error_code ec;
        if (fs::is_regular_file (p, ec))
        {
            out.push_back ({ "", false, (std::uint64_t) fs::file_size (p, ec) });
            return out;
        }
        for (fs::recursive_directory_iterator it (p, fs::directory_options::none, ec), end; ! ec && it != end; it.increment (ec))
        {
            DirEntry e;
            e.relativePath = relativeUtf8 (it->path(), p);
            e.isDirectory = it->is_directory (ec);
            if (! e.isDirectory) e.size = (std::uint64_t) it->file_size (ec);
            out.push_back (std::move (e));
        }
        if (ec) return fromEc (ec, "list " + pathToUtf8 (p));
        std::sort (out.begin(), out.end(), [] (const DirEntry& a, const DirEntry& b) { return a.relativePath < b.relativePath; });
        return out;
    }

    Result<fs::path> resolve (const fs::path& p) override
    {
        std::error_code ec;
        auto r = fs::weakly_canonical (fs::absolute (p, ec), ec);
        if (ec) return fromEc (ec, "resolve " + pathToUtf8 (p));
        return r;
    }
};

} // namespace

std::unique_ptr<ExportFs> makeRealExportFs() { return std::make_unique<RealFs>(); }

} // namespace sv::exp
