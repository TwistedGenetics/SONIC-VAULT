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

#if defined(__linux__)
// Linux test builds also intercept locks, waits, sleeps and file I/O (ELF symbol interposition), so
// "the audio thread never blocks" is measured rather than inferred from allocation counts (SV-R06).
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <semaphore.h>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <unistd.h>
template <typename F> static F realFn (const char* name) { return reinterpret_cast<F> (dlsym (RTLD_NEXT, name)); }
extern "C" {
int pthread_mutex_lock (pthread_mutex_t* m)
{ static auto f = realFn<int (*) (pthread_mutex_t*)> ("pthread_mutex_lock"); sv::rt::noteLock(); return f (m); }
int pthread_cond_wait (pthread_cond_t* c, pthread_mutex_t* m)
{ static auto f = realFn<int (*) (pthread_cond_t*, pthread_mutex_t*)> ("pthread_cond_wait"); sv::rt::noteBlocking(); return f (c, m); }
int pthread_cond_timedwait (pthread_cond_t* c, pthread_mutex_t* m, const struct timespec* t)
{ static auto f = realFn<int (*) (pthread_cond_t*, pthread_mutex_t*, const struct timespec*)> ("pthread_cond_timedwait"); sv::rt::noteBlocking(); return f (c, m, t); }
int pthread_cond_clockwait (pthread_cond_t* c, pthread_mutex_t* m, clockid_t k, const struct timespec* t)
{ static auto f = realFn<int (*) (pthread_cond_t*, pthread_mutex_t*, clockid_t, const struct timespec*)> ("pthread_cond_clockwait"); sv::rt::noteBlocking(); return f (c, m, k, t); }
int clock_nanosleep (clockid_t k, int fl, const struct timespec* a, struct timespec* b)
{ static auto f = realFn<int (*) (clockid_t, int, const struct timespec*, struct timespec*)> ("clock_nanosleep"); sv::rt::noteBlocking(); return f (k, fl, a, b); }
int sem_wait (sem_t* s) { static auto f = realFn<int (*) (sem_t*)> ("sem_wait"); sv::rt::noteBlocking(); return f (s); }
int nanosleep (const struct timespec* a, struct timespec* b)
{ static auto f = realFn<int (*) (const struct timespec*, struct timespec*)> ("nanosleep"); sv::rt::noteBlocking(); return f (a, b); }
ssize_t read (int fd, void* b, size_t n) { static auto f = realFn<ssize_t (*) (int, void*, size_t)> ("read"); sv::rt::noteIo(); return f (fd, b, n); }
ssize_t write (int fd, const void* b, size_t n) { static auto f = realFn<ssize_t (*) (int, const void*, size_t)> ("write"); sv::rt::noteIo(); return f (fd, b, n); }
FILE* fopen (const char* p, const char* m) { static auto f = realFn<FILE* (*) (const char*, const char*)> ("fopen"); sv::rt::noteIo(); return f (p, m); }
int open (const char* p, int flags, ...)
{
    static auto f = realFn<int (*) (const char*, int, ...)> ("open");
    mode_t mode = 0;
    if (flags & O_CREAT) { va_list ap; va_start (ap, flags); mode = (mode_t) va_arg (ap, int); va_end (ap); }
    sv::rt::noteIo();
    return f (p, flags, mode);
}
}
#endif

int main (int argc, char* argv[])
{
#if defined(__linux__)
    sv::rt::setBlockingInstrumented (true);
#endif
    return Catch::Session().run (argc, argv);
}
