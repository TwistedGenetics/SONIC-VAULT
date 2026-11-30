#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace sv {

/** 128-bit identity hash (xxh3-128). Stored as 16 big-endian bytes, printed as 32 hex digits. */
struct Hash128
{
    std::array<std::uint8_t, 16> bytes {};
    std::string hex() const;
    bool operator== (const Hash128&) const = default;
};

Hash128 xxh3_128 (const void* data, std::size_t size);

/** Streaming xxh3-128 (for file contents and canonical PCM). */
class Xxh3Stream
{
public:
    Xxh3Stream();
    ~Xxh3Stream();
    Xxh3Stream (const Xxh3Stream&) = delete;
    Xxh3Stream& operator= (const Xxh3Stream&) = delete;
    void reset();
    void update (const void* data, std::size_t size);
    Hash128 digest() const;
private:
    struct State;
    std::unique_ptr<State> state;
};

/** SHA-256 (FIPS 180-4). Used for recipe hashes, migration checksums and icon file names. */
class Sha256
{
public:
    Sha256() { reset(); }
    void reset();
    void update (const void* data, std::size_t size);
    std::array<std::uint8_t, 32> digest();
private:
    void block (const std::uint8_t* p);
    std::uint32_t h[8];
    std::uint64_t total = 0;
    std::uint8_t buf[64];
    std::size_t used = 0;
};

std::string sha256Hex (std::string_view data);
std::string toHex (const std::uint8_t* data, std::size_t size);

} // namespace sv
