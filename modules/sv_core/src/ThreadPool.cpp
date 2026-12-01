#include "sv/core/ThreadPool.h"
#include <algorithm>
#if defined(__APPLE__)
 #include <pthread/qos.h>
#elif defined(__linux__)
 #include <sys/resource.h>
 #include <sys/syscall.h>
 #include <unistd.h>
#endif

namespace sv {

std::size_t ThreadPool::defaultThreadCount()
{
    // SV-R26: leave two cores for the interface, audio and the database writer, and never more
    // than 10 workers (memory and drive bandwidth, not cores, limit decoding beyond that).
    const unsigned hw = std::max (2u, std::thread::hardware_concurrency());
    return std::clamp<std::size_t> ((std::size_t) hw - 2, 1, 10);
}

ThreadPool::ThreadPool (std::size_t n)
{
    n = std::max<std::size_t> (1, n);
    for (std::size_t i = 0; i < n; ++i)
        workers.emplace_back ([this]
        {
            // Background work (SV-R26): the scheduler serves the interface and audio threads first.
#if defined(__APPLE__)
            pthread_set_qos_class_self_np (QOS_CLASS_UTILITY, 0);
#elif defined(__linux__)
            setpriority (PRIO_PROCESS, (id_t) syscall (SYS_gettid), 10);   // this thread only
#endif
            run();
        });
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
