#pragma once

#include "Common.h"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <thread>
#include <vector>

namespace ai
{
    class BotSenseTaskPool
    {
    public:
        static constexpr size_t kMinParallelItems = 16;

        static BotSenseTaskPool& Instance();

        void Start(uint32 numThreads);
        void Shutdown();

        bool IsRunning() const noexcept { return m_running.load(std::memory_order_acquire); }
        uint32 GetThreadCount() const noexcept { return m_threadCount.load(std::memory_order_acquire); }

        template <typename Fn>
        void RunBatch(size_t totalItems, size_t chunkSize, Fn&& fn)
        {
            if (totalItems == 0)
                return;

            if (!IsRunning() || totalItems < kMinParallelItems)
            {
                for (size_t i = 0; i < totalItems; ++i)
                    fn(i);
                return;
            }

            if (chunkSize == 0)
                chunkSize = 1;

            auto fnRef = [&fn](size_t idx) { fn(idx); };
            using RefType = decltype(fnRef);
            auto invoker = [](void* ctx, size_t idx)
            {
                (*static_cast<RefType*>(ctx))(idx);
            };
            RunBatchImpl(totalItems, chunkSize, invoker, static_cast<void*>(&fnRef));
        }

    private:
        using ItemFn = void(*)(void* ctx, size_t index);

        struct SenseBatch;

        BotSenseTaskPool() = default;
        ~BotSenseTaskPool();

        BotSenseTaskPool(const BotSenseTaskPool&) = delete;
        BotSenseTaskPool& operator=(const BotSenseTaskPool&) = delete;

        void RunBatchImpl(size_t totalItems, size_t chunkSize, ItemFn fn, void* ctx);
        static void DrainBatch(SenseBatch& batch) noexcept;
        void WorkerLoop();

        std::atomic<bool> m_running{ false };
        std::atomic<bool> m_stopping{ false };
        std::atomic<uint32> m_threadCount{ 0 };
        std::mutex m_lifecycleMutex;
        std::mutex m_poolMutex;
        std::condition_variable m_poolCv;
        std::vector<SenseBatch*> m_activeBatches;
        std::vector<std::thread> m_workers;
    };
}

#define sBotSensePool ai::BotSenseTaskPool::Instance()
