#pragma once
// Wait-free single-producer / single-consumer ring buffer. Capacity is fixed at construction (which
// allocates); push/pop never allocate, lock or block, so either end may be the audio thread.
#include <atomic>
#include <cstddef>
#include <memory>
#include <new>
#include <optional>
#include <type_traits>

namespace sv {

template <typename T>
class SpscQueue
{
    static_assert (std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_assignable_v<T>);
public:
    explicit SpscQueue (std::size_t capacity)
    {
        std::size_t n = 2;
        while (n < capacity + 1) n <<= 1;
        mask = n - 1;
        slots = std::make_unique<T[]> (n);
    }
    bool push (T&& v) noexcept
    {
        const auto w = write.load (std::memory_order_relaxed);
        const auto next = (w + 1) & mask;
        if (next == read.load (std::memory_order_acquire)) return false;  // full
        slots[w] = std::move (v);
        write.store (next, std::memory_order_release);
        return true;
    }
    bool pop (T& out) noexcept
    {
        const auto r = read.load (std::memory_order_relaxed);
        if (r == write.load (std::memory_order_acquire)) return false;    // empty
        out = std::move (slots[r]);
        read.store ((r + 1) & mask, std::memory_order_release);
        return true;
    }
    bool empty() const noexcept { return read.load (std::memory_order_acquire) == write.load (std::memory_order_acquire); }
    std::size_t capacity() const noexcept { return mask; }
private:
    std::size_t mask = 0;
    std::unique_ptr<T[]> slots;
    alignas (64) std::atomic<std::size_t> write { 0 };
    alignas (64) std::atomic<std::size_t> read { 0 };
};

} // namespace sv
