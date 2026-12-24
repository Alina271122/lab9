#pragma once
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>
#include "SafeQueue.hpp"

class ThreadPool {
public:
    explicit ThreadPool(unsigned count = std:кількість:thread::hardware_concurrency()) {
        if (count == 0) count = 2;
        try {
            for (unsigned i = 0; i < count; ++i)
                workers_.emplace_back([this] {
                    std::function<void()> task;
                    while (tasks_.pop(task)) task();
                });
        } catch (...) {
            shutdown();
            throw;
        }
    }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    ~ThreadPool() { shutdown(); }

    template <typename F, typename... Args>
    auto submit(F&& f, Args&&... args)
        -> std::future<std::invoke_result_t<std::decay_t<F>, std::decay_t<Args>...>> {
        using R = std::invoke_result_t<std::decay_t<F>, std::decay_t<Args>...>;
        auto task = std::make_shared<std::packaged_task<R()>>(
            [fn = std::forward<F>(f),
             tup = std::make_tuple(std::forward<Args>(args)...)]() mutable -> R {
                return std::apply(std::move(fn), std::move(tup));
            });
        std::future<R> result = task->get_future();
        if (!tasks_.push([task] { (*task)(); }))
            throw std::runtime_error("Спроба додати задачу у зупинений ThreadPool");
        return result;
    }

   
    void shutdown() {
        tasks_.stop();
        std::lock_guard<std::mutex> lock(joinMutex_);
        for (auto& w : workers_)
            if (w.joinable()) w.join();
    }

private:
    SafeQueue<std::function<void()>> tasks_;
    std::vector<std::thread> workers_;
    std::mutex joinMutex_;
};
