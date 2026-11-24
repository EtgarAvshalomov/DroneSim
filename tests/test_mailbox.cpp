#include <atomic>
#include <chrono>
#include <string>
#include <thread>

#include "check.h"
#include "dronesim/mailbox.hpp"

using dronesim::Mailbox;
using namespace std::chrono_literals;

static void test_empty_until_first_put() {
    Mailbox<int> box;
    CHECK(!box.latest().has_value());
    box.put(1);
    CHECK(box.latest().has_value());
}

static void test_latest_returns_last_put() {
    Mailbox<int> box;
    box.put(1);
    box.put(2);
    box.put(3);
    CHECK(box.latest() == 3);  // older values are replaced, not queued
}

static void test_reading_does_not_consume() {
    Mailbox<std::string> box;
    box.put("hello");
    CHECK(box.latest() == std::string("hello"));
    CHECK(box.latest() == std::string("hello"));  // still there
}

static void test_put_never_waits_for_reader() {
    Mailbox<int> box;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 100000; ++i) box.put(i);  // nobody reads: must not block
    CHECK(std::chrono::steady_clock::now() - start < 2000ms);
    CHECK(box.latest() == 99999);
}

// Two fields that are always written together. If a reader ever sees a != b,
// it read half of an old value and half of a new one (a "torn read").
struct Pair {
    long a{0};
    long b{0};
};

static void test_no_torn_reads_between_threads() {
    constexpr long kWrites = 200000;
    Mailbox<Pair> box;
    std::atomic<bool> done{false};
    std::atomic<long> torn{0};
    std::atomic<long> went_backwards{0};
    std::atomic<long> reads{0};

    std::thread writer([&] {
        for (long i = 1; i <= kWrites; ++i) box.put(Pair{i, i});
        done = true;
    });

    std::thread reader([&] {
        long last = 0;
        while (!done) {
            if (auto p = box.latest()) {
                if (p->a != p->b) ++torn;
                if (p->a < last) ++went_backwards;  // values only ever grow
                last = p->a;
                ++reads;
            }
        }
    });

    writer.join();
    reader.join();

    CHECK(torn == 0);
    CHECK(went_backwards == 0);
    CHECK(reads > 0);
    CHECK(box.latest().has_value() && box.latest()->a == kWrites);
}

int main() {
    RUN(test_empty_until_first_put);
    RUN(test_latest_returns_last_put);
    RUN(test_reading_does_not_consume);
    RUN(test_put_never_waits_for_reader);
    RUN(test_no_torn_reads_between_threads);
    return finish();
}
