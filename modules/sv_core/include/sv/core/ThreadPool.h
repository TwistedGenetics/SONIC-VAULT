#pragma once
// Fixed-size worker pool for background work (scanning, analysis). Never used on the audio thread.
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace sv {

class ThreadPool
{
public:
    explicit ThreadPool (std::size_t threads);
    ~ThreadPool();
    ThreadPool (const ThreadPool&) = delete;
    ThreadPool& operator= (const ThreadPool&) = delete;

    /** Blocks while more than maxQueued jobs are waiting (bounded queue, back-pressure). */
    void submit (std::function<void()> job, std::size_t maxQueued = 256);
    /** Waits until the queue is empty and no job is running. */
    void waitIdle();
    std::size_t size() const { return workers.size(); }
    static std::size_t defaultThreadCount();

private:
    void run();
    std::vector<std::thread> workers;
    std::deque<std::function<void()>> queue;
    std::mutex m;
    std::condition_variable hasWork, hasSpace, idle;
    std::size_t running = 0;
    bool stopping = false;
};

/** SV-ENG-012: for a scope that owns a pool and a thread feeding it, declared after both. However the scope is left, by an
    exception too, the feeder is joined and no job of the pool runs any more before anything they use goes away. (A joinable
    std::thread that is destroyed ends the whole program.) On an exception `stop` is set first; the feeder and the jobs must
    look at it wherever they wait. */
class FeederGuard
{
public:
    FeederGuard (std::thread& feederThread, ThreadPool& threadPool, std::atomic<bool>& stopFlag) : feeder (feederThread), pool (threadPool), stop (stopFlag) {}
    ~FeederGuard()
    {
        if (feeder.joinable()) { stop = true; feeder.join(); }
        pool.waitIdle();
    }
    FeederGuard (const FeederGuard&) = delete;
    FeederGuard& operator= (const FeederGuard&) = delete;
private:
    std::thread& feeder;
    ThreadPool& pool;
    std::atomic<bool>& stop;
};

} // namespace sv
