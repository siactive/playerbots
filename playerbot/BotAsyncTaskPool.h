#pragma once

#include "Common.h"
#include "Maps/GridMap.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

namespace ai
{
    struct AsyncPoolDiagStats
    {
        std::atomic<uint64_t> submitted{ 0 };
        std::atomic<uint64_t> completed{ 0 };
        std::atomic<uint64_t> droppedFull{ 0 };
        std::atomic<uint64_t> totalUs{ 0 };
        std::atomic<uint64_t> maxUs{ 0 };
        std::atomic<uint32_t> inFlight{ 0 };
        std::atomic<uint32_t> queueDepth{ 0 };
    };

    class BotAsyncTaskPool
    {
    public:
        static constexpr size_t kMaxQueueSize = 1024;

        static BotAsyncTaskPool& Instance();

        void Start(uint32 numThreads);
        void Shutdown();

        bool IsRunning() const { return m_running.load(std::memory_order_acquire); }
        bool IsStopping() const { return m_stopping.load(std::memory_order_acquire); }

        AsyncPoolDiagStats const& GetStats() const { return m_stats; }
        std::string FormatDiagSummary() const;

        template <typename Fn>
        auto TrySubmit(Fn&& fn) -> std::optional<std::shared_future<std::invoke_result_t<std::decay_t<Fn>>>>
        {
            using FnType = std::decay_t<Fn>;
            using RetType = std::invoke_result_t<FnType>;

            if (!m_running.load(std::memory_order_acquire) || m_stopping.load(std::memory_order_acquire))
                return std::nullopt;

            auto task = std::make_shared<std::packaged_task<RetType()>>(
                [this, func = FnType(std::forward<Fn>(fn))]() mutable -> RetType
                {
                    if (m_stopping.load(std::memory_order_acquire))
                        return RetType{};

                    const auto start = std::chrono::steady_clock::now();
                    m_stats.inFlight.fetch_add(1, std::memory_order_relaxed);
                    RetType result{};
                    try
                    {
                        std::shared_lock<std::shared_mutex> terrainGuard(sTerrainMgr.GetCleanupLock());
                        if (!m_stopping.load(std::memory_order_acquire))
                            result = func();
                    }
                    catch (...)
                    {
                    }
                    m_stats.inFlight.fetch_sub(1, std::memory_order_relaxed);

                    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now() - start).count();
                    const uint64_t u = us > 0 ? static_cast<uint64_t>(us) : 0ULL;
                    m_stats.completed.fetch_add(1, std::memory_order_relaxed);
                    m_stats.totalUs.fetch_add(u, std::memory_order_relaxed);
                    uint64_t prevMax = m_stats.maxUs.load(std::memory_order_relaxed);
                    while (u > prevMax && !m_stats.maxUs.compare_exchange_weak(prevMax, u, std::memory_order_relaxed))
                    {
                    }
                    return result;
                });

            std::shared_future<RetType> fut = task->get_future().share();

            {
                std::lock_guard<std::mutex> lock(m_queueMutex);
                if (!m_running.load(std::memory_order_relaxed) || m_stopping.load(std::memory_order_relaxed))
                    return std::nullopt;

                if (m_queue.size() >= kMaxQueueSize)
                {
                    m_stats.droppedFull.fetch_add(1, std::memory_order_relaxed);
                    return std::nullopt;
                }

                m_queue.emplace_back([task]() { (*task)(); });
                m_stats.queueDepth.store(static_cast<uint32_t>(m_queue.size()), std::memory_order_relaxed);
                m_stats.submitted.fetch_add(1, std::memory_order_relaxed);
            }

            m_cv.notify_one();
            return fut;
        }

    private:
        BotAsyncTaskPool() = default;
        ~BotAsyncTaskPool();

        BotAsyncTaskPool(const BotAsyncTaskPool&) = delete;
        BotAsyncTaskPool& operator=(const BotAsyncTaskPool&) = delete;

        void WorkerLoop();

        std::atomic<bool> m_running{ false };
        std::atomic<bool> m_stopping{ false };
        std::mutex m_lifecycleMutex;
        std::mutex m_queueMutex;
        std::condition_variable m_cv;
        std::deque<std::function<void()>> m_queue;
        std::vector<std::thread> m_workers;
        AsyncPoolDiagStats m_stats;
    };
}

#define sBotAsyncPool ai::BotAsyncTaskPool::Instance()
