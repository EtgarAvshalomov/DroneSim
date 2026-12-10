#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "check.h"
#include "dronesim/fault_injector.hpp"
#include "dronesim/packet.hpp"
#include "dronesim/sequence_tracker.hpp"

using namespace dronesim;

static const std::uint32_t kSeed = 12345;

static PacketBytes make_packet(std::uint16_t seq) {
    Message m{};
    m.seq = seq;
    m.time_ms = 20u * seq;
    m.battery_pct = 90;
    return pack(m);
}

static std::uint16_t seq_of(const PacketBytes& p) { return read_u16_le(&p[4]); }

static int differing_bits(const PacketBytes& a, const PacketBytes& b) {
    int count = 0;
    for (std::size_t i = 0; i < kPacketSize; ++i) {
        unsigned x = static_cast<unsigned>(a[i] ^ b[i]);
        while (x != 0) {
            count += static_cast<int>(x & 1u);
            x >>= 1;
        }
    }
    return count;
}

// ---- configuration ----

static void test_rejects_percentages_above_100() {
    bool threw = false;
    try {
        FaultInjector f(FaultConfig{30, 30, 30, 11}, kSeed);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);
}

static void test_accepts_percentages_of_exactly_100() {
    bool threw = false;
    try {
        FaultInjector f(FaultConfig{25, 25, 25, 25}, kSeed);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(!threw);
}

// ---- one fault at a time ----

static void test_no_faults_passes_every_packet_unchanged() {
    FaultInjector f(FaultConfig{}, kSeed);
    for (std::uint16_t seq = 0; seq < 1000; ++seq) {
        const PacketBytes p = make_packet(seq);
        const FaultOutput out = f.process(p);
        CHECK(out.count == 1);
        CHECK(out.packets[0] == p);
    }
    CHECK(!f.flush().has_value());
    const FaultStats s = f.stats();
    CHECK(s.packets_in == 1000);
    CHECK(s.packets_out == 1000);
    CHECK(s.dropped == 0 && s.duplicated == 0 && s.reordered == 0 && s.corrupted == 0);
}

static void test_drop_all() {
    FaultInjector f(FaultConfig{100, 0, 0, 0}, kSeed);
    for (std::uint16_t seq = 0; seq < 1000; ++seq) {
        CHECK(f.process(make_packet(seq)).count == 0);
    }
    const FaultStats s = f.stats();
    CHECK(s.packets_in == 1000);
    CHECK(s.packets_out == 0);
    CHECK(s.dropped == 1000);
}

static void test_duplicate_all() {
    FaultInjector f(FaultConfig{0, 100, 0, 0}, kSeed);
    for (std::uint16_t seq = 0; seq < 1000; ++seq) {
        const PacketBytes p = make_packet(seq);
        const FaultOutput out = f.process(p);
        CHECK(out.count == 2);
        CHECK(out.packets[0] == p);
        CHECK(out.packets[1] == p);
    }
    const FaultStats s = f.stats();
    CHECK(s.packets_out == 2000);
    CHECK(s.duplicated == 1000);
}

static void test_corrupt_all_flips_exactly_one_bit() {
    FaultInjector f(FaultConfig{0, 0, 0, 100}, kSeed);
    for (std::uint16_t seq = 0; seq < 1000; ++seq) {
        const PacketBytes p = make_packet(seq);
        const FaultOutput out = f.process(p);
        CHECK(out.count == 1);
        CHECK(differing_bits(out.packets[0], p) == 1);
    }
    CHECK(f.stats().corrupted == 1000);
}

static void test_corruption_reaches_every_bit_and_is_always_rejected() {
    FaultInjector f(FaultConfig{0, 0, 0, 100}, kSeed);
    std::vector<bool> hit(kPacketSize * 8, false);
    for (int i = 0; i < 10000; ++i) {
        const PacketBytes p = make_packet(static_cast<std::uint16_t>(i));
        const FaultOutput out = f.process(p);
        CHECK(out.count == 1);
        for (std::size_t bit = 0; bit < kPacketSize * 8; ++bit) {
            if (((out.packets[0][bit / 8] ^ p[bit / 8]) >> (bit % 8)) & 1u) hit[bit] = true;
        }
        CHECK(unpack(out.packets[0].data(), kPacketSize).status != UnpackStatus::Ok);
    }
    for (std::size_t bit = 0; bit < kPacketSize * 8; ++bit) CHECK(hit[bit]);  // sync and CRC bytes too
}

// ---- reorder ----

static void test_reorder_all_swaps_pairs() {
    FaultInjector f(FaultConfig{0, 0, 100, 0}, kSeed);

    CHECK(f.process(make_packet(0)).count == 0);  // held

    // A reorder drawn while 0 is held: 1 is sent normally, then 0 is released.
    FaultOutput out = f.process(make_packet(1));
    CHECK(out.count == 2);
    CHECK(seq_of(out.packets[0]) == 1);
    CHECK(seq_of(out.packets[1]) == 0);

    CHECK(f.process(make_packet(2)).count == 0);  // nothing held any more, so 2 is held
    out = f.process(make_packet(3));
    CHECK(out.count == 2);
    CHECK(seq_of(out.packets[0]) == 3);
    CHECK(seq_of(out.packets[1]) == 2);

    const FaultStats s = f.stats();
    CHECK(s.reordered == 2);  // only 0 and 2 were held
    CHECK(s.packets_in == 4);
    CHECK(s.packets_out == 4);
}

static void test_flush_releases_the_held_packet_once() {
    FaultInjector f(FaultConfig{0, 0, 100, 0}, kSeed);
    CHECK(!f.flush().has_value());  // nothing held yet

    CHECK(f.process(make_packet(7)).count == 0);
    const std::optional<PacketBytes> held = f.flush();
    CHECK(held.has_value());
    CHECK(held.has_value() && seq_of(*held) == 7);
    CHECK(!f.flush().has_value());
    CHECK(f.stats().packets_out == 1);
}

static void test_dropped_packet_does_not_release_the_held_one() {
    // Only drop and reorder: every output is either empty, or the current
    // packet followed by an older held one.
    FaultInjector f(FaultConfig{50, 0, 50, 0}, kSeed);
    std::uint64_t releases = 0;
    for (std::uint16_t seq = 0; seq < 5000; ++seq) {
        const FaultOutput out = f.process(make_packet(seq));
        CHECK(out.count <= 2);
        if (out.count == 2) {
            CHECK(seq_of(out.packets[0]) == seq);
            CHECK(seq_of(out.packets[1]) < seq);
            ++releases;
        }
        if (out.count == 1) CHECK(seq_of(out.packets[0]) == seq);
    }
    if (f.flush().has_value()) ++releases;
    const FaultStats s = f.stats();
    CHECK(releases == s.reordered);
    CHECK(s.dropped + s.reordered <= s.packets_in);
    CHECK(s.packets_out == s.packets_in - s.dropped);
}

// ---- everything together ----

static void test_same_seed_gives_the_same_run() {
    const FaultConfig config{10, 10, 10, 10};
    FaultInjector a(config, kSeed);
    FaultInjector b(config, kSeed);
    for (std::uint16_t seq = 0; seq < 2000; ++seq) {
        const PacketBytes p = make_packet(seq);
        const FaultOutput oa = a.process(p);
        const FaultOutput ob = b.process(p);
        CHECK(oa.count == ob.count);
        for (std::size_t i = 0; i < oa.count && i < ob.count; ++i) CHECK(oa.packets[i] == ob.packets[i]);
    }
}

static void test_counts_add_up() {
    FaultInjector f(FaultConfig{10, 10, 10, 10}, kSeed);
    std::uint64_t returned = 0;
    for (int i = 0; i < 20000; ++i) {
        const FaultOutput out = f.process(make_packet(static_cast<std::uint16_t>(i)));
        CHECK(out.count <= 3);
        returned += out.count;
    }
    if (f.flush().has_value()) ++returned;
    const FaultStats s = f.stats();
    CHECK(s.packets_in == 20000);
    CHECK(s.packets_out == returned);
    CHECK(s.packets_out == s.packets_in - s.dropped + s.duplicated);
}

static void test_rates_match_the_configuration() {
    FaultInjector f(FaultConfig{10, 10, 10, 10}, kSeed);
    for (int i = 0; i < 20000; ++i) f.process(make_packet(static_cast<std::uint16_t>(i)));
    const FaultStats s = f.stats();
    // 10% of 20000 is 2000. Reorder is a little lower: a reorder drawn while a
    // packet is already held is sent normally.
    CHECK(s.dropped >= 1800 && s.dropped <= 2200);
    CHECK(s.duplicated >= 1800 && s.duplicated <= 2200);
    CHECK(s.corrupted >= 1800 && s.corrupted <= 2200);
    CHECK(s.reordered >= 1600 && s.reordered <= 2200);
}

static void test_receiver_detects_what_was_injected() {
    FaultInjector f(FaultConfig{5, 5, 5, 5}, kSeed);
    SequenceTracker tracker;
    std::uint64_t rejected = 0;

    auto receive = [&](const PacketBytes& p) {
        const UnpackResult r = unpack(p.data(), kPacketSize);
        if (r.status != UnpackStatus::Ok) {
            ++rejected;
            return;
        }
        tracker.on_packet(r.message.seq);
    };

    for (int i = 0; i < 10000; ++i) {
        const FaultOutput out = f.process(make_packet(static_cast<std::uint16_t>(i)));
        for (std::size_t k = 0; k < out.count; ++k) receive(out.packets[k]);
    }
    if (const std::optional<PacketBytes> held = f.flush()) receive(*held);

    const FaultStats s = f.stats();
    const SequenceStats t = tracker.stats();
    CHECK(rejected == s.corrupted);
    CHECK(t.duplicates == s.duplicated);
    CHECK(t.stale == 0);
    // A held packet released right behind a corrupted one arrives in order as
    // far as the receiver can tell, so it is not always seen as late.
    CHECK(t.late <= s.reordered);
    CHECK(t.late > 0);
}

int main() {
    RUN(test_rejects_percentages_above_100);
    RUN(test_accepts_percentages_of_exactly_100);
    RUN(test_no_faults_passes_every_packet_unchanged);
    RUN(test_drop_all);
    RUN(test_duplicate_all);
    RUN(test_corrupt_all_flips_exactly_one_bit);
    RUN(test_corruption_reaches_every_bit_and_is_always_rejected);
    RUN(test_reorder_all_swaps_pairs);
    RUN(test_flush_releases_the_held_packet_once);
    RUN(test_dropped_packet_does_not_release_the_held_one);
    RUN(test_same_seed_gives_the_same_run);
    RUN(test_counts_add_up);
    RUN(test_rates_match_the_configuration);
    RUN(test_receiver_detects_what_was_injected);
    return finish();
}
