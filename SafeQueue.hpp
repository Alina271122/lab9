#pragma once
#include <condition_variable>
#include <mutex>
#include <queue>
#include <utility>

template <typename T>
class SafeQueue {
public:
    bool push(T item) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopped_) return false;
            queue_.push(std::move(item));
        }
        cv_.notify_one();
        return true;
    }

    bool pop(T& item) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return stopped_ || !queue_.empty(); });
        if (queue_.empty()) return false;
        item = std::move(queue_.front());
        queue_.pop();
        return true;
    }

    void stop() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopped_ = true;
        }
        cv_.notify_all();
    }

private:
    std::queue<T> queue_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool stopped_ = false;
};
