// Test entry point. Replaces global operator new/delete so allocations made inside a
// sv::rt::RealtimeScope (audio-thread code) are counted and can be asserted to be zero.
#include <catch2/catch_session.hpp>
#include "sv/core/Realtime.h"
#include <cstdlib>
#include <new>

void* operator new (std::size_t n)
{
    sv::rt::noteAllocation();
    if (void* p = std::malloc (n ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t n) { return operator new (n); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept { sv::rt::noteAllocation(); return std::malloc (n ? n : 1); }
void* operator new[] (std::size_t n, const std::nothrow_t&) noexcept { sv::rt::noteAllocation(); return std::malloc (n ? n : 1); }
void operator delete (void* p) noexcept { if (p) sv::rt::noteFree(); std::free (p); }
void operator delete[] (void* p) noexcept { if (p) sv::rt::noteFree(); std::free (p); }
void operator delete (void* p, std::size_t) noexcept { if (p) sv::rt::noteFree(); std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { if (p) sv::rt::noteFree(); std::free (p); }

int main (int argc, char* argv[])
{
    return Catch::Session().run (argc, argv);
}
