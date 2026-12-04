#pragma once
// Little-endian binary writing and bounds-checked reading for sv_similarity's cache files (private).
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace sv::similarity::io {

class Writer
{
public:
    template <typename T>
    void put (const T& v) { buf.append (reinterpret_cast<const char*> (&v), sizeof (T)); }
    template <typename T>
    void putArray (const std::vector<T>& v) { buf.append (reinterpret_cast<const char*> (v.data()), v.size() * sizeof (T)); }
    void putBytes (const void* p, std::size_t n) { buf.append (static_cast<const char*> (p), n); }
    std::string buf;
};

class Reader
{
public:
    Reader (const std::string& b, std::size_t end) : buf (b), limit (end) {}
    template <typename T>
    bool get (T& v)
    {
        if (limit - at < sizeof (T)) return false;
        std::memcpy (&v, buf.data() + at, sizeof (T));
        at += sizeof (T);
        return true;
    }
    template <typename T>
    bool getArray (std::vector<T>& v, std::uint64_t n)
    {
        if (n > (limit - at) / sizeof (T)) return false;
        v.resize ((std::size_t) n);
        std::memcpy (v.data(), buf.data() + at, (std::size_t) n * sizeof (T));
        at += (std::size_t) n * sizeof (T);
        return true;
    }
    bool getBytes (void* p, std::size_t n)
    {
        if (limit - at < n) return false;
        std::memcpy (p, buf.data() + at, n);
        at += n;
        return true;
    }
    bool atEnd() const { return at == limit; }
private:
    const std::string& buf;
    std::size_t limit, at = 0;
};

} // namespace sv::similarity::io
