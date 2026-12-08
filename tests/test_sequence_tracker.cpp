#include <cstdint>
#include <initializer_list>

#include "check.h"
#include "dronesim/sequence_tracker.hpp"

using namespace dronesim;

// Feeds every number in `seqs` and returns the event of the last one.
static SeqEvent feed(SequenceTracker& t, std::initializer_list<int> seqs) {
    SeqEvent last = SeqEvent::First;
    for (int s : seqs) last = t.on_packet(static_cast<std::uint16_t>(s));
    return last;
}

// ---- basic ordering ----

static void test_first_packet() {
    SequenceTracker t;
    CHECK(t.on_packet(500) == SeqEvent::First);
    CHECK(t.stats().received == 1);
    CHECK(t.stats().lost == 0);
}

static void test_in_order_stream() {
    SequenceTracker t;
    t.on_packet(0);
    int in_order = 0;
    for (int s = 1; s < 1000; ++s) {
        if (t.on_packet(static_cast<std::uint16_t>(s)) == SeqEvent::InOrder) ++in_order;
    }
    CHECK(in_order == 999);
    const SequenceStats st = t.stats();
    CHECK(st.received == 1000);
    CHECK(st.lost == 0 && st.duplicates == 0 && st.late == 0 && st.stale == 0);
}

static void test_gap_counts_the_missing_numbers() {
    SequenceTracker t;
    CHECK(feed(t, {0, 1, 5}) == SeqEvent::Gap);
    CHECK(t.stats().lost == 3);  // 2, 3, 4
    CHECK(t.on_packet(6) == SeqEvent::InOrder);
}

// ---- duplicates and late packets ----

static void test_duplicate_of_the_highest() {
    SequenceTracker t;
    CHECK(feed(t, {0, 1, 1}) == SeqEvent::Duplicate);
    CHECK(t.stats().duplicates == 1);
    CHECK(t.stats().lost == 0);
}

static void test_duplicate_of_an_older_packet() {
    SequenceTracker t;
    CHECK(feed(t, {0, 1, 2, 3, 1}) == SeqEvent::Duplicate);
    CHECK(t.stats().duplicates == 1);
}

static void test_late_packet_is_no_longer_lost() {
    SequenceTracker t;
    CHECK(feed(t, {0, 1, 3}) == SeqEvent::Gap);
    CHECK(t.stats().lost == 1);
    CHECK(t.on_packet(2) == SeqEvent::Late);
    CHECK(t.stats().late == 1);
    CHECK(t.stats().lost == 0);
}

static void test_late_packet_arriving_twice() {
    SequenceTracker t;
    feed(t, {0, 2});
    CHECK(t.on_packet(1) == SeqEvent::Late);
    CHECK(t.on_packet(1) == SeqEvent::Duplicate);
    const SequenceStats st = t.stats();
    CHECK(st.late == 1 && st.duplicates == 1 && st.lost == 0);
}

static void test_does_not_move_backwards() {
    // After a late packet, the next expected number is still highest + 1.
    SequenceTracker t;
    feed(t, {0, 1, 3, 2});
    CHECK(t.on_packet(4) == SeqEvent::InOrder);
}

// ---- 16-bit wraparound ----

static void test_wraparound_in_order() {
    SequenceTracker t;
    CHECK(feed(t, {65534, 65535}) == SeqEvent::InOrder);
    CHECK(t.on_packet(0) == SeqEvent::InOrder);
    CHECK(t.on_packet(1) == SeqEvent::InOrder);
    CHECK(t.stats().lost == 0);
}

static void test_gap_across_wraparound() {
    SequenceTracker t;
    CHECK(feed(t, {65534, 1}) == SeqEvent::Gap);
    CHECK(t.stats().lost == 2);  // 65535, 0
}

static void test_late_across_wraparound() {
    SequenceTracker t;
    feed(t, {65535, 1});
    CHECK(t.on_packet(0) == SeqEvent::Late);
    CHECK(t.stats().lost == 0);
}

static void test_duplicate_across_wraparound() {
    SequenceTracker t;
    CHECK(feed(t, {65535, 0, 65535}) == SeqEvent::Duplicate);
}

static void test_behind_by_wraparound_is_not_a_huge_gap() {
    // 65535 right after 0 is one step behind, not 65535 steps ahead.
    SequenceTracker t;
    feed(t, {65534, 0});  // 65535 lost
    CHECK(t.on_packet(65535) == SeqEvent::Late);
    CHECK(t.stats().lost == 0);
}

static void test_older_than_the_first_packet_is_stale() {
    // 99 was never counted lost, so it must not be "recovered" from `lost`.
    SequenceTracker t;
    CHECK(feed(t, {100, 99}) == SeqEvent::Stale);
    const SequenceStats st = t.stats();
    CHECK(st.stale == 1 && st.lost == 0 && st.late == 0);
    CHECK(t.on_packet(101) == SeqEvent::InOrder);
}

// ---- the window edge ----

static void test_oldest_number_inside_the_window_is_late() {
    SequenceTracker t;
    feed(t, {0, 100});  // 1..99 lost
    CHECK(t.stats().lost == 99);
    CHECK(t.on_packet(100 - 63) == SeqEvent::Late);
    CHECK(t.stats().lost == 98);
}

static void test_first_number_outside_the_window_is_stale() {
    SequenceTracker t;
    feed(t, {0, 100});
    CHECK(t.on_packet(100 - 64) == SeqEvent::Stale);
    const SequenceStats st = t.stats();
    CHECK(st.stale == 1);
    CHECK(st.lost == 99);  // unchanged
}

static void test_big_jump_clears_the_window() {
    // Shifting a 64-bit value by 64 or more is undefined behavior; on x86 the
    // shift count wraps, and old bits would survive the jump.
    SequenceTracker t;
    for (int s = 0; s < 64; ++s) t.on_packet(static_cast<std::uint16_t>(s));
    CHECK(t.on_packet(1000) == SeqEvent::Gap);
    CHECK(t.on_packet(999) == SeqEvent::Late);
    CHECK(t.on_packet(1000 - 41) == SeqEvent::Late);
}

static void test_jump_of_exactly_the_window_size() {
    SequenceTracker t;
    feed(t, {0, 64});
    CHECK(t.on_packet(1) == SeqEvent::Late);  // inside the window, never received
    CHECK(t.on_packet(0) == SeqEvent::Stale);
}

static void test_received_counts_every_call() {
    SequenceTracker t;
    feed(t, {0, 1, 1, 3, 2, 0, 5000});
    CHECK(t.stats().received == 7);
}

int main() {
    RUN(test_first_packet);
    RUN(test_in_order_stream);
    RUN(test_gap_counts_the_missing_numbers);
    RUN(test_duplicate_of_the_highest);
    RUN(test_duplicate_of_an_older_packet);
    RUN(test_late_packet_is_no_longer_lost);
    RUN(test_late_packet_arriving_twice);
    RUN(test_does_not_move_backwards);
    RUN(test_wraparound_in_order);
    RUN(test_gap_across_wraparound);
    RUN(test_late_across_wraparound);
    RUN(test_duplicate_across_wraparound);
    RUN(test_behind_by_wraparound_is_not_a_huge_gap);
    RUN(test_older_than_the_first_packet_is_stale);
    RUN(test_oldest_number_inside_the_window_is_late);
    RUN(test_first_number_outside_the_window_is_stale);
    RUN(test_big_jump_clears_the_window);
    RUN(test_jump_of_exactly_the_window_size);
    RUN(test_received_counts_every_call);
    return finish();
}
