#include "sv/core/Realtime.h"

namespace sv::rt {
namespace { thread_local int depth = 0; Violations v; }
bool inRealtimeScope() noexcept { return depth > 0; }
void enterScope() noexcept { ++depth; }
void exitScope() noexcept { --depth; }
Violations& violations() noexcept { return v; }
void resetViolations() noexcept { v.allocations = 0; v.frees = 0; v.locks = 0; }
void noteAllocation() noexcept { if (depth > 0) v.allocations.fetch_add (1, std::memory_order_relaxed); }
void noteFree() noexcept { if (depth > 0) v.frees.fetch_add (1, std::memory_order_relaxed); }
void noteLock() noexcept { if (depth > 0) v.locks.fetch_add (1, std::memory_order_relaxed); }
}
