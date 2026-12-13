#include "BotSenseTaskPool.h"
#include "Database/DatabaseEnv.h"
#include "Log/Log.h"

#include <algorithm>
#include <exception>

namespace ai
{
    struct BotSenseTaskPool::SenseBatch
    {
        size_t totalItems = 0;
        size_t chunkSize = 1;
        ItemFn itemFn = nullptr;
        void* itemCtx = nullptr;

        std::atomic<size_t> nextIndex{ 0 };
        uint32 activeWorkers = 0;       // guarded by m_poolMutex
        bool callerWaiting = false;     // guarded by m_poolMutex
        std::condition_variable doneCv; // waited on with m_poolMutex
    };

    BotSenseTaskPool& BotSenseTaskPool::Instance()
    {
        static BotSenseTaskPool instance;
        return instance;
    }

    BotSenseTaskPool::~BotSenseTaskPool()
    {
        Shutdown();
    }

    void BotSenseTaskPool::Start(uint32 numThreads)
    {
        if (numThreads == 0)
            return;

        std::lock_guard<std::mutex> lifecycleLock(m_lifecycleMutex);
        if (m_running.load(std::memory_order_acquire))
            return;

        {
            std::lock_guard<std::mutex> poolLock(m_poolMutex);
            m_activeBatches.reserve(8);
            m_stopping.store(false, std::memory_order_release);
            m_threadCount.store(numThreads, std::memory_order_release);
            m_running.store(true, std::memory_order_release);
        }

        m_workers.reserve(numThreads);
        for (uint32 i = 0; i < numThreads; ++i)
        {
            m_workers.emplace_back(&BotSenseTaskPool::WorkerLoop, this);
        }

        sLog.outString("PlayerBots: Started BotSenseTaskPool with %u worker threads.", numThreads);
    }

    void BotSenseTaskPool::Shutdown()
    {
        std::lock_guard<std::mutex> lifecycleLock(m_lifecycleMutex);
        if (!m_running.load(std::memory_order_acquire) && m_workers.empty())
            return;

        {
            std::lock_guard<std::mutex> poolLock(m_poolMutex);
            m_stopping.store(true, std::memory_order_release);
            m_running.store(false, std::memory_order_release);
        }
        m_poolCv.notify_all();

        for (std::thread& worker : m_workers)
        {
            if (worker.joinable())
                worker.join();
        }
        m_workers.clear();
        m_threadCount.store(0, std::memory_order_release);

        {
            std::lock_guard<std::mutex> poolLock(m_poolMutex);
            m_activeBatches.clear();
        }

        sLog.outString("PlayerBots: BotSenseTaskPool shut down cleanly.");
    }

    void BotSenseTaskPool::RunBatchImpl(size_t totalItems, size_t chunkSize, ItemFn fn, void* ctx)
    {
        SenseBatch batch;
        batch.totalItems = totalItems;
        batch.chunkSize = chunkSize;
        batch.itemFn = fn;
        batch.itemCtx = ctx;

        bool published = false;
        {
            std::lock_guard<std::mutex> lock(m_poolMutex);
            if (m_running.load(std::memory_order_relaxed) && !m_stopping.load(std::memory_order_relaxed))
            {
                m_activeBatches.push_back(&batch);
                published = true;
            }
        }

        if (published)
            m_poolCv.notify_all();

        // Caller cooperates immediately so progress is guaranteed even if all workers are busy on another continent.
        DrainBatch(batch);

        if (!published)
            return;

        {
            std::unique_lock<std::mutex> lock(m_poolMutex);
            auto it = std::find(m_activeBatches.begin(), m_activeBatches.end(), &batch);
            if (it != m_activeBatches.end())
                m_activeBatches.erase(it);

            if (batch.activeWorkers > 0)
            {
                batch.callerWaiting = true;
                batch.doneCv.wait(lock, [&batch]() { return batch.activeWorkers == 0; });
            }
        }
    }

    void BotSenseTaskPool::DrainBatch(SenseBatch& batch) noexcept
    {
        const size_t total = batch.totalItems;
        const size_t chunk = batch.chunkSize;
        ItemFn const fn = batch.itemFn;
        void* const ctx = batch.itemCtx;

        while (true)
        {
            const size_t start = batch.nextIndex.fetch_add(chunk, std::memory_order_relaxed);
            if (start >= total)
                break;

            const size_t end = std::min(start + chunk, total);
            for (size_t i = start; i < end; ++i)
            {
                try
                {
                    fn(ctx, i);
                }
                catch (std::exception const& ex)
                {
                    sLog.outError("BotSenseTaskPool: unexpected exception on batch item %zu: %s", i, ex.what());
                }
                catch (...)
                {
                    sLog.outError("BotSenseTaskPool: unknown exception on batch item %zu", i);
                }
            }
        }
    }

    void BotSenseTaskPool::WorkerLoop()
    {
        struct ScopedDbThread
        {
            ScopedDbThread() { CharacterDatabase.ThreadStart(); }
            ~ScopedDbThread() { CharacterDatabase.ThreadEnd(); }
        } dbThreadGuard;

        std::unique_lock<std::mutex> lock(m_poolMutex);
        while (true)
        {
            m_poolCv.wait(lock, [this]()
            {
                if (m_stopping.load(std::memory_order_acquire))
                    return true;

                for (SenseBatch* batch : m_activeBatches)
                {
                    if (batch->nextIndex.load(std::memory_order_relaxed) < batch->totalItems)
                        return true;
                }
                return false;
            });

            if (m_stopping.load(std::memory_order_acquire))
                return;

            // Load-balance across concurrent continents by picking the batch maximizing remaining work per executor.
            SenseBatch* picked = nullptr;
            double bestScore = -1.0;

            for (SenseBatch* batch : m_activeBatches)
            {
                const size_t claimed = batch->nextIndex.load(std::memory_order_relaxed);
                if (claimed >= batch->totalItems)
                    continue;

                const size_t remaining = batch->totalItems - claimed;
                // +1 for the continent caller thread already draining its own batch, +1 for this worker joining
                const double score = static_cast<double>(remaining) / static_cast<double>(batch->activeWorkers + 2);
                if (score > bestScore)
                {
                    bestScore = score;
                    picked = batch;
                }
            }

            if (!picked)
                continue;

            ++picked->activeWorkers;
            lock.unlock();

            DrainBatch(*picked);

            lock.lock();
            --picked->activeWorkers;
            // Notify while still holding m_poolMutex so caller cannot return and destroy stack SenseBatch prematurely.
            if (picked->activeWorkers == 0 && picked->callerWaiting)
                picked->doneCv.notify_one();
        }
    }
}
