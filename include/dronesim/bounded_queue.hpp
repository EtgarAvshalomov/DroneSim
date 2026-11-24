#pragma once

#include <chrono>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <utility>
#include <deque>
#include <mutex>
#include <condition_variable>

namespace dronesim {

// A thread-safe FIFO queue with a fixed capacity.
//
// This is the link between threads: in the sender, the generator thread pushes
// messages and the transmit thread pops them; in the receiver, the receive
// thread pushes raw packets and the process thread pops them. When the queue
// is full, push() waits (back-pressure) instead of growing without limit.
template <typename T>
class BoundedQueue {
public:
    explicit BoundedQueue(std::size_t capacity) : capacity_(capacity) {
        if (capacity == 0) {
            throw std::invalid_argument("BoundedQueue capacity must be > 0");
        }
    }

    BoundedQueue(const BoundedQueue&) = delete;
    BoundedQueue& operator=(const BoundedQueue&) = delete;

    // Blocks while the queue is full. Returns false if the queue was closed
    // (the item is NOT inserted in that case).
    bool push(T item) {
        std::unique_lock<std::mutex> lock(mutex_);
        not_full_.wait(lock, [this] { return (items_.size() < capacity_ || closed_); });
        if(closed_) return false;
        items_.push_back(std::move(item));
        not_empty_.notify_one();
        return true;
    }

    // Never blocks. Returns false if the queue is full or closed.
    bool try_push(T item) {
        std::lock_guard<std::mutex> lock(mutex_);
        if(items_.size() >= capacity_ || closed_) return false;
        items_.push_back(std::move(item));
        not_empty_.notify_one();
        return true;
    }

    // Blocks while the queue is empty. Returns std::nullopt only when the queue
    // is closed AND empty (items pushed before close() are still delivered).
    std::optional<T> pop() {
        std::unique_lock<std::mutex> lock(mutex_);
        not_empty_.wait(lock, [this] { return (items_.size() > 0 || closed_); });
        if(items_.size() <= 0) return std::nullopt;
        T item = std::move(items_.front());
        items_.pop_front(); 
        not_full_.notify_one();
        return item;
    }

    // Never blocks. Returns std::nullopt if there is nothing to pop right now.
    std::optional<T> try_pop() {
        std::lock_guard<std::mutex> lock(mutex_);
        if(items_.size() <= 0) return std::nullopt;
        T item = std::move(items_.front());
        items_.pop_front();
        not_full_.notify_one();
        return item;
    }

    // Like pop(), but waits at most `timeout`. Returns std::nullopt if nothing
    // arrived in time, or if the queue is closed and empty.
    // The receiver's watchdog uses this: "no packet for 100 ms" is information too.
    std::optional<T> pop_for(std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex_);
        not_empty_.wait_for(lock, timeout, [this] { return (items_.size() > 0 || closed_); });
        if(items_.size() <= 0) return std::nullopt;
        T item = std::move(items_.front());
        items_.pop_front();
        not_full_.notify_one();
        return item;
    }

    // After close(): push/try_push fail, blocked threads wake up, and pop()
    // keeps returning the remaining items until the queue is drained.
    void close() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            closed_ = true;
        }
        not_empty_.notify_all();
        not_full_.notify_all();
    }

    std::size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return items_.size();
    }

    std::size_t capacity() const { return capacity_; }

private:
    const std::size_t capacity_;
    std::deque<T> items_;
    mutable std::mutex mutex_;
    std::condition_variable not_empty_;
    std::condition_variable not_full_;
    bool closed_ = false;
};

}  // namespace dronesim
