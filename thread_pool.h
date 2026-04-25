#pragma once

#include <thread>
#include <vector>
#include <queue>
#include <functional>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <future>
#include <stdexcept>

// ─────────────────────────────────────────────
//  ThreadPool
//  A fixed-size pool that accepts any callable.
//  Usage:
//    ThreadPool pool(4);
//    auto fut = pool.enqueue([]{ return 42; });
//    int val = fut.get();
// ─────────────────────────────────────────────

class ThreadPool {
public:
    explicit ThreadPool(size_t num_threads)
        : m_stop(false)
    {
        for (size_t i = 0; i < num_threads; ++i) {
            m_workers.emplace_back([this] {
                for (;;) {
                    std::function<void()> task;
                    {
                        std::unique_lock<std::mutex> lock(m_queue_mutex);
                        m_condition.wait(lock, [this] {
                            return m_stop || !m_tasks.empty();
                        });
                        if (m_stop && m_tasks.empty()) return;
                        task = std::move(m_tasks.front());
                        m_tasks.pop();
                    }
                    --m_pending;
                    task();
                    // Notify if all done
                    {
                        std::unique_lock<std::mutex> lock(m_queue_mutex);
                        if (m_pending == 0 && m_tasks.empty())
                            m_all_done.notify_all();
                    }
                }
            });
        }
    }

    // Enqueue a task — returns std::future<ReturnType>
    template<class F, class... Args>
    auto enqueue(F&& f, Args&&... args)
        -> std::future<typename std::invoke_result<F, Args...>::type>
    {
        using ReturnType = typename std::invoke_result<F, Args...>::type;

        auto task = std::make_shared<std::packaged_task<ReturnType()>>(
            std::bind(std::forward<F>(f), std::forward<Args>(args)...)
        );

        std::future<ReturnType> fut = task->get_future();
        {
            std::unique_lock<std::mutex> lock(m_queue_mutex);
            if (m_stop)
                throw std::runtime_error("ThreadPool: enqueue on stopped pool");
            ++m_pending;
            m_tasks.emplace([task]() { (*task)(); });
        }
        m_condition.notify_one();
        return fut;
    }

    // Wait for all currently queued tasks to finish
    void wait_all() {
        std::unique_lock<std::mutex> lock(m_queue_mutex);
        m_all_done.wait(lock, [this] {
            return m_tasks.empty() && m_pending == 0;
        });
    }

    size_t thread_count() const { return m_workers.size(); }

    ~ThreadPool() {
        {
            std::unique_lock<std::mutex> lock(m_queue_mutex);
            m_stop = true;
        }
        m_condition.notify_all();
        for (auto& w : m_workers) w.join();
    }

private:
    std::vector<std::thread>          m_workers;
    std::queue<std::function<void()>> m_tasks;
    std::mutex                        m_queue_mutex;
    std::condition_variable           m_condition;
    std::condition_variable           m_all_done;
    std::atomic<size_t>               m_pending{0};
    bool                              m_stop;
};
