#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

#include "check.h"
#include "dronesim/bounded_queue.hpp"

using dronesim::BoundedQueue;
using namespace std::chrono_literals;

static void test_fifo_order() {
    BoundedQueue<int> q(4);
    CHECK(q.push(1));
    CHECK(q.push(2));
    CHECK(q.push(3));
    CHECK(q.size() == 3);
    CHECK(q.pop() == 1);
    CHECK(q.pop() == 2);
    CHECK(q.pop() == 3);
    CHECK(q.size() == 0);
}

static void test_try_push_full_and_try_pop_empty() {
    BoundedQueue<int> q(2);
    CHECK(!q.try_pop().has_value());
    CHECK(q.try_push(10));
    CHECK(q.try_push(20));
    CHECK(!q.try_push(30));  // full: must not block and must not insert
    CHECK(q.size() == 2);
    CHECK(q.try_pop() == 10);
    CHECK(q.try_push(30));   // space again
    CHECK(q.try_pop() == 20);
    CHECK(q.try_pop() == 30);
}

static void test_pop_blocks_until_push() {
    BoundedQueue<int> q(2);
    std::atomic<bool> got{false};
    std::thread consumer([&] {
        auto v = q.pop();  // must wait: queue is empty
        got = (v == 42);
    });
    std::this_thread::sleep_for(100ms);
    CHECK(!got);  // still waiting
    q.push(42);
    consumer.join();
    CHECK(got);
}

static void test_push_blocks_when_full() {
    BoundedQueue<int> q(1);
    q.push(1);
    std::atomic<bool> pushed{false};
    std::thread producer([&] {
        q.push(2);  // must wait: queue is full
        pushed = true;
    });
    std::this_thread::sleep_for(100ms);
    CHECK(!pushed);
    CHECK(q.pop() == 1);  // frees a slot
    producer.join();
    CHECK(pushed);
    CHECK(q.pop() == 2);
}

static void test_close_wakes_blocked_pop() {
    BoundedQueue<int> q(2);
    std::atomic<bool> returned_empty{false};
    std::thread consumer([&] {
        auto v = q.pop();
        returned_empty = !v.has_value();
    });
    std::this_thread::sleep_for(100ms);
    q.close();
    consumer.join();
    CHECK(returned_empty);
}

static void test_close_wakes_blocked_push() {
    BoundedQueue<int> q(1);
    q.push(1);
    std::atomic<bool> push_result{true};
    std::thread producer([&] { push_result = q.push(2); });
    std::this_thread::sleep_for(100ms);
    q.close();
    producer.join();
    CHECK(!push_result);  // push failed because the queue was closed
}

static void test_close_drains_remaining_items() {
    BoundedQueue<int> q(4);
    q.push(1);
    q.push(2);
    q.close();
    CHECK(!q.push(3));      // closed: rejected
    CHECK(!q.try_push(4));  // closed: rejected
    CHECK(q.pop() == 1);    // but old items are still delivered
    CHECK(q.pop() == 2);
    CHECK(!q.pop().has_value());  // drained and closed -> nullopt, no blocking
}

static void test_multi_producer_single_consumer_no_loss() {
    constexpr int kProducers = 4;
    constexpr int kPerProducer = 5000;
    BoundedQueue<int> q(8);  // small capacity forces real contention

    std::vector<std::thread> producers;
    for (int p = 0; p < kProducers; ++p) {
        producers.emplace_back([&q] {
            for (int i = 1; i <= kPerProducer; ++i) q.push(i);
        });
    }

    std::uint64_t sum = 0;
    int count = 0;
    std::thread consumer([&] {
        while (auto v = q.pop()) {
            sum += static_cast<std::uint64_t>(*v);
            ++count;
        }
    });

    for (auto& t : producers) t.join();
    q.close();  // all producers are done; lets the consumer finish
    consumer.join();

    const std::uint64_t expected_per_producer =
        static_cast<std::uint64_t>(kPerProducer) * (kPerProducer + 1) / 2;
    CHECK(count == kProducers * kPerProducer);
    CHECK(sum == expected_per_producer * kProducers);
}

static void test_move_only_items() {
    BoundedQueue<std::unique_ptr<int>> q(2);
    CHECK(q.push(std::make_unique<int>(7)));
    auto v = q.pop();
    CHECK(v.has_value() && **v == 7);
}

// ---- pop_for (step 2) ----

static void test_pop_for_returns_available_item_immediately() {
    BoundedQueue<int> q(2);
    q.push(5);
    const auto start = std::chrono::steady_clock::now();
    CHECK(q.pop_for(1000ms) == 5);
    CHECK(std::chrono::steady_clock::now() - start < 100ms);  // did not wait
}

static void test_pop_for_times_out_when_empty() {
    BoundedQueue<int> q(2);
    const auto start = std::chrono::steady_clock::now();
    auto v = q.pop_for(100ms);
    const auto waited = std::chrono::steady_clock::now() - start;
    CHECK(!v.has_value());
    CHECK(waited >= 90ms);   // really waited (small slack for timer resolution)
    CHECK(waited < 1000ms);  // but did not hang
}

static void test_pop_for_wakes_early_on_push() {
    BoundedQueue<int> q(2);
    std::thread producer([&] {
        std::this_thread::sleep_for(50ms);
        q.push(9);
    });
    const auto start = std::chrono::steady_clock::now();
    auto v = q.pop_for(2000ms);
    const auto waited = std::chrono::steady_clock::now() - start;
    producer.join();
    CHECK(v == 9);
    CHECK(waited < 1000ms);  // returned when the item arrived, not at the timeout
}

static void test_pop_for_closed_and_empty_returns_immediately() {
    BoundedQueue<int> q(2);
    q.close();
    const auto start = std::chrono::steady_clock::now();
    CHECK(!q.pop_for(2000ms).has_value());
    CHECK(std::chrono::steady_clock::now() - start < 100ms);
}

int main() {
    RUN(test_fifo_order);
    RUN(test_try_push_full_and_try_pop_empty);
    RUN(test_pop_blocks_until_push);
    RUN(test_push_blocks_when_full);
    RUN(test_close_wakes_blocked_pop);
    RUN(test_close_wakes_blocked_push);
    RUN(test_close_drains_remaining_items);
    RUN(test_multi_producer_single_consumer_no_loss);
    RUN(test_move_only_items);
    RUN(test_pop_for_returns_available_item_immediately);
    RUN(test_pop_for_times_out_when_empty);
    RUN(test_pop_for_wakes_early_on_push);
    RUN(test_pop_for_closed_and_empty_returns_immediately);
    return finish();
}
