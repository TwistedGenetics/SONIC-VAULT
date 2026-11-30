#pragma once
// Real-time safety instrumentation (rule 3). Audio-thread code opens a RealtimeScope; test builds
// replace global operator new/delete and the lock hooks with versions that count calls made inside a
// scope, so "the audio thread never allocates or locks" is checked by tests, not by inspection.
#include <atomic>
#include <cstdint>

namespace sv::rt {

bool inRealtimeScope() noexcept;
void enterScope() noexcept;
void exitScope() noexcept;

struct Violations { std::atomic<std::uint64_t> allocations { 0 }, frees { 0 }, locks { 0 }; };
Violations& violations() noexcept;
void resetViolations() noexcept;
/** Called by instrumented lock wrappers (sv::rt::CheckedMutex) and by the test allocator. */
void noteAllocation() noexcept;
void noteFree() noexcept;
void noteLock() noexcept;

class RealtimeScope
{
public:
    RealtimeScope() noexcept { enterScope(); }
    ~RealtimeScope() { exitScope(); }
    RealtimeScope (const RealtimeScope&) = delete;
    RealtimeScope& operator= (const RealtimeScope&) = delete;
};

} // namespace sv::rt
