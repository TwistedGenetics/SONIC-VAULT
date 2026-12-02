#pragma once
// Fixed-size worker pool for background work (scanning, analysis). Never used on the audio thread.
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

} // namespace sv
