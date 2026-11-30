#include "sv/core/ThreadPool.h"
#include <algorithm>

namespace sv {

std::size_t ThreadPool::defaultThreadCount()
{
    const unsigned hw = std::max (2u, std::thread::hardware_concurrency());
    return std::max<std::size_t> (1, (std::size_t) hw - 1);   // leave a core for the UI and audio
}

ThreadPool::ThreadPool (std::size_t n)
{
    n = std::max<std::size_t> (1, n);
    for (std::size_t i = 0; i < n; ++i) workers.emplace_back ([this] { run(); });
}

ThreadPool::~ThreadPool()
{
    { std::lock_guard<std::mutex> l (m); stopping = true; }
    hasWork.notify_all(); hasSpace.notify_all();
    for (auto& t : workers) t.join();
}

void ThreadPool::submit (std::function<void()> job, std::size_t maxQueued)
{
    std::unique_lock<std::mutex> l (m);
    hasSpace.wait (l, [&] { return stopping || queue.size() < maxQueued; });
    if (stopping) return;
    queue.push_back (std::move (job));
    hasWork.notify_one();
}

void ThreadPool::waitIdle()
{
    std::unique_lock<std::mutex> l (m);
    idle.wait (l, [&] { return queue.empty() && running == 0; });
}

void ThreadPool::run()
{
    for (;;)
    {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> l (m);
            hasWork.wait (l, [&] { return stopping || ! queue.empty(); });
            if (stopping && queue.empty()) return;
            job = std::move (queue.front()); queue.pop_front(); ++running;
            hasSpace.notify_one();
        }
        job();
        {
            std::lock_guard<std::mutex> l (m);
            --running;
            if (queue.empty() && running == 0) idle.notify_all();
        }
    }
}

} // namespace sv
