#include "BotAsyncTaskPool.h"
#include "Log/Log.h"

#include <sstream>
#include <iomanip>

namespace ai
{
    BotAsyncTaskPool& BotAsyncTaskPool::Instance()
    {
        static BotAsyncTaskPool instance;
        return instance;
    }

    BotAsyncTaskPool::~BotAsyncTaskPool()
    {
        Shutdown();
    }

    void BotAsyncTaskPool::Start(uint32 numThreads)
    {
        if (numThreads == 0)
            return;

        std::lock_guard<std::mutex> lifecycleLock(m_lifecycleMutex);
        if (m_running.load(std::memory_order_acquire))
            return;

        m_stopping.store(false, std::memory_order_release);
        m_running.store(true, std::memory_order_release);

        m_workers.reserve(numThreads);
        for (uint32 i = 0; i < numThreads; ++i)
        {
            m_workers.emplace_back(&BotAsyncTaskPool::WorkerLoop, this);
        }

        sLog.outString("PlayerBots: Started BotAsyncTaskPool with %u worker threads (max queue=%zu).", numThreads, kMaxQueueSize);
    }

    void BotAsyncTaskPool::Shutdown()
    {
        std::lock_guard<std::mutex> lifecycleLock(m_lifecycleMutex);
        if (!m_running.load(std::memory_order_acquire) && m_workers.empty())
            return;

        m_stopping.store(true, std::memory_order_release);
        m_running.store(false, std::memory_order_release);
        m_cv.notify_all();

        for (std::thread& worker : m_workers)
        {
            if (worker.joinable())
                worker.join();
        }
        m_workers.clear();

        {
            std::lock_guard<std::mutex> queueLock(m_queueMutex);
            m_queue.clear();
            m_stats.queueDepth.store(0, std::memory_order_relaxed);
        }

        sLog.outString("PlayerBots: BotAsyncTaskPool shut down cleanly.");
    }

    void BotAsyncTaskPool::WorkerLoop()
    {
        while (true)
        {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lock(m_queueMutex);
                m_cv.wait(lock, [this]()
                {
                    return m_stopping.load(std::memory_order_acquire) || !m_queue.empty();
                });

                if (m_queue.empty())
                {
                    if (m_stopping.load(std::memory_order_acquire))
                        return;
                    continue;
                }

                task = std::move(m_queue.front());
                m_queue.pop_front();
                m_stats.queueDepth.store(static_cast<uint32_t>(m_queue.size()), std::memory_order_relaxed);
            }

            if (task)
                task();
        }
    }

    std::string BotAsyncTaskPool::FormatDiagSummary() const
    {
        const uint64_t sub = m_stats.submitted.load(std::memory_order_relaxed);
        const uint64_t comp = m_stats.completed.load(std::memory_order_relaxed);
        const uint64_t drop = m_stats.droppedFull.load(std::memory_order_relaxed);
        const uint64_t us = m_stats.totalUs.load(std::memory_order_relaxed);
        const uint64_t maxUs = m_stats.maxUs.load(std::memory_order_relaxed);
        const uint32_t inflight = m_stats.inFlight.load(std::memory_order_relaxed);
        const uint32_t qdepth = m_stats.queueDepth.load(std::memory_order_relaxed);
        const double avgMs = comp ? (static_cast<double>(us) / static_cast<double>(comp) / 1000.0) : 0.0;
        const double maxMs = static_cast<double>(maxUs) / 1000.0;

        std::ostringstream oss;
        oss << std::fixed << std::setprecision(2)
            << "asyncSub=" << sub
            << " asyncDone=" << comp
            << " asyncDrop=" << drop
            << " asyncQ=" << qdepth
            << " asyncRun=" << inflight
            << " asyncAvg=" << avgMs << "ms"
            << " asyncMax=" << maxMs << "ms";
        return oss.str();
    }
}
