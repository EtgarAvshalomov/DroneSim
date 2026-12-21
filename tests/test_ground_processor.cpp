#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "check.h"
#include "dronesim/ground_processor.hpp"
#include "dronesim/packet.hpp"

using namespace dronesim;
using Clock = GroundProcessor::Clock;
using std::chrono::milliseconds;

static const Clock::time_point t0 = Clock::time_point{} + std::chrono::hours(1);

static Clock::time_point at(int ms) { return t0 + milliseconds(ms); }

static PacketBytes make_packet(std::uint16_t seq, std::uint8_t battery = 90) {
    Message m{};
    m.seq = seq;
    m.time_ms = 20u * seq;
    m.battery_pct = battery;
    m.altitude_dm = 1200;
    m.speed_cms = 1500;
    m.armed = true;
    return pack(m);
}

static void feed(GroundProcessor& gp, const PacketBytes& p, int ms, std::vector<Event>& events) {
    gp.on_datagram(p.data(), p.size(), at(ms), events);
}

static int count_kind(const std::vector<Event>& events, EventKind kind) {
    int n = 0;
    for (const Event& e : events) {
        if (e.kind == kind) ++n;
    }
    return n;
}

static void test_starts_empty() {
    GroundProcessor gp;
    const GroundStats s = gp.stats();
    CHECK(s.datagrams == 0);
    CHECK(s.valid == 0);
    CHECK(s.sequence.received == 0);
    CHECK(s.link == LinkState::Waiting);
    CHECK(!s.last_message.has_value());
}

static void test_valid_packet() {
    GroundProcessor gp;
    std::vector<Event> events;
    feed(gp, make_packet(7, 55), 0, events);

    const GroundStats s = gp.stats();
    CHECK(s.datagrams == 1);
    CHECK(s.valid == 1);
    CHECK(s.bad_crc == 0);
    CHECK(s.sequence.received == 1);
    CHECK(s.link == LinkState::Connected);
    CHECK(s.last_message.has_value());
    if (s.last_message) {
        CHECK(s.last_message->seq == 7);
        CHECK(s.last_message->battery_pct == 55);
        CHECK(s.last_message->altitude_dm == 1200);
        CHECK(s.last_message->armed);
    }

    CHECK(events.size() == 1);
    if (events.size() == 1) {
        CHECK(events[0].kind == EventKind::LinkChanged);
        CHECK(events[0].link == LinkState::Connected);
        CHECK(events[0].time == at(0));
    }
}

static void test_rejected_packets_are_counted_by_reason() {
    GroundProcessor gp;
    std::vector<Event> events;

    const PacketBytes good = make_packet(1);
    gp.on_datagram(good.data(), kPacketSize - 1, at(0), events);  // too short

    std::uint8_t too_long[kPacketSize + 1] = {};
    for (std::size_t i = 0; i < kPacketSize; ++i) too_long[i] = good[i];
    gp.on_datagram(too_long, sizeof(too_long), at(1), events);

    PacketBytes bad_sync = good;
    bad_sync[0] = 0x00;
    feed(gp, bad_sync, 2, events);

    PacketBytes bad_version = good;
    bad_version[2] = kProtocolVersion + 1;
    feed(gp, bad_version, 3, events);

    PacketBytes bad_crc = good;
    bad_crc[10] ^= 0x04;
    feed(gp, bad_crc, 4, events);
    feed(gp, bad_crc, 5, events);

    const GroundStats s = gp.stats();
    CHECK(s.datagrams == 6);
    CHECK(s.bad_length == 2);
    CHECK(s.bad_sync == 1);
    CHECK(s.bad_version == 1);
    CHECK(s.bad_crc == 2);
    CHECK(s.valid == 0);
    // Nothing that failed unpack reaches the tracker, the link or the display.
    CHECK(s.sequence.received == 0);
    CHECK(s.link == LinkState::Waiting);
    CHECK(!s.last_message.has_value());
    CHECK(events.empty());
}

static void test_corrupted_packet_shows_up_as_lost() {
    GroundProcessor gp;
    std::vector<Event> events;
    feed(gp, make_packet(0), 0, events);
    PacketBytes corrupted = make_packet(1);
    corrupted[4] ^= 0x01;  // even the sequence number is wrong now
    feed(gp, corrupted, 20, events);
    feed(gp, make_packet(2), 40, events);

    const GroundStats s = gp.stats();
    CHECK(s.valid == 2);
    CHECK(s.bad_crc == 1);
    CHECK(s.sequence.received == 2);
    CHECK(s.sequence.lost == 1);
}

static void test_old_packets_do_not_replace_the_last_message() {
    GroundProcessor gp;
    std::vector<Event> events;
    feed(gp, make_packet(0, 70), 0, events);
    feed(gp, make_packet(2, 50), 40, events);
    feed(gp, make_packet(1, 60), 60, events);  // late
    feed(gp, make_packet(0, 70), 80, events);  // duplicate

    const GroundStats s = gp.stats();
    CHECK(s.sequence.late == 1);
    CHECK(s.sequence.duplicates == 1);
    CHECK(s.last_message.has_value());
    if (s.last_message) {
        CHECK(s.last_message->seq == 2);
        CHECK(s.last_message->battery_pct == 50);
    }

    feed(gp, make_packet(3, 45), 100, events);
    CHECK(gp.stats().last_message && gp.stats().last_message->seq == 3);
}

static void test_stale_packet_does_not_replace_the_last_message() {
    GroundProcessor gp;
    std::vector<Event> events;
    feed(gp, make_packet(100), 0, events);
    feed(gp, make_packet(200), 20, events);
    feed(gp, make_packet(50), 40, events);  // older than the first packet: stale

    const GroundStats s = gp.stats();
    CHECK(s.sequence.stale == 1);
    CHECK(s.last_message && s.last_message->seq == 200);
}

static void test_gap_feeds_the_link_loss() {
    GroundProcessor gp;  // default LinkConfig: 1 s periods, degrade at 20%, recover at 5%
    std::vector<Event> events;
    feed(gp, make_packet(0), 0, events);
    feed(gp, make_packet(10), 100, events);  // 9 lost: 9 of 11 in this period

    gp.update(at(1000), events);
    CHECK(gp.stats().link == LinkState::Degraded);
    CHECK(events.size() == 2);
    if (events.size() == 2) {
        CHECK(events[1].kind == EventKind::LinkChanged);
        CHECK(events[1].link == LinkState::Degraded);
        CHECK(events[1].time == at(1000));
    }

    // 1 lost of 31 is below 5%: the period recovers. Only the packets lost in
    // this gap count, not the running total of the tracker (which is 10 by now).
    for (int i = 1; i <= 31; ++i) {
        if (i == 15) continue;
        feed(gp, make_packet(static_cast<std::uint16_t>(10 + i)), 1000 + 20 * i, events);
    }
    CHECK(gp.stats().sequence.lost == 10);
    gp.update(at(2000), events);
    CHECK(gp.stats().link == LinkState::Connected);
    CHECK(events.size() == 3);
}

static void test_late_packet_does_not_add_loss() {
    GroundProcessor gp;
    std::vector<Event> events;
    feed(gp, make_packet(0), 0, events);
    feed(gp, make_packet(2), 40, events);  // 1 lost
    feed(gp, make_packet(1), 60, events);  // late: no longer lost
    for (std::uint16_t s = 3; s < 10; ++s) feed(gp, make_packet(s), 20 * s, events);

    CHECK(gp.stats().sequence.lost == 0);
    gp.update(at(1000), events);  // at most 1 of 11 lost: below 20%
    CHECK(gp.stats().link == LinkState::Connected);
    CHECK(events.size() == 1);
}

static void test_watchdog_raises_lost_once() {
    GroundProcessor gp;
    std::vector<Event> events;
    feed(gp, make_packet(0), 0, events);

    gp.update(at(999), events);
    CHECK(events.size() == 1);
    CHECK(gp.stats().link == LinkState::Connected);

    gp.update(at(1000), events);
    CHECK(gp.stats().link == LinkState::Lost);
    CHECK(events.size() == 2);
    if (events.size() == 2) {
        CHECK(events[1].kind == EventKind::LinkChanged);
        CHECK(events[1].link == LinkState::Lost);
        CHECK(events[1].time == at(1000));
    }

    gp.update(at(1500), events);
    gp.update(at(3000), events);
    CHECK(events.size() == 2);  // still lost: no new event

    feed(gp, make_packet(1), 3100, events);
    CHECK(gp.stats().link == LinkState::Degraded);
    CHECK(events.size() == 3);
    if (events.size() == 3) {
        CHECK(events[2].link == LinkState::Degraded);
        CHECK(events[2].time == at(3100));
    }
}

static void test_update_before_the_first_packet_does_nothing() {
    GroundProcessor gp;
    std::vector<Event> events;
    gp.update(at(5000), events);
    CHECK(events.empty());
    CHECK(gp.stats().link == LinkState::Waiting);
}

static void test_battery_alert_once_below_the_threshold() {
    GroundProcessor gp;
    std::vector<Event> events;
    feed(gp, make_packet(0, 25), 0, events);
    feed(gp, make_packet(1, kLowBatteryPct), 20, events);
    CHECK(count_kind(events, EventKind::BatteryLow) == 0);

    feed(gp, make_packet(2, kLowBatteryPct - 1), 40, events);
    CHECK(count_kind(events, EventKind::BatteryLow) == 1);
    if (!events.empty()) {
        CHECK(events.back().kind == EventKind::BatteryLow);
        CHECK(events.back().battery_pct == kLowBatteryPct - 1);
        CHECK(events.back().time == at(40));
    }

    feed(gp, make_packet(3, kLowBatteryPct - 2), 60, events);
    feed(gp, make_packet(4, 0), 80, events);
    CHECK(count_kind(events, EventKind::BatteryLow) == 1);  // once, not on every packet

    feed(gp, make_packet(5, kLowBatteryPct), 100, events);  // back up: armed again
    feed(gp, make_packet(6, kLowBatteryPct - 1), 120, events);
    CHECK(count_kind(events, EventKind::BatteryLow) == 2);
}

static void test_battery_alert_ignores_old_and_invalid_packets() {
    GroundProcessor gp;
    std::vector<Event> events;
    feed(gp, make_packet(0, 50), 0, events);
    feed(gp, make_packet(2, 50), 40, events);
    feed(gp, make_packet(1, 10), 60, events);  // late: old data

    PacketBytes corrupted = make_packet(3, 5);
    corrupted[12] ^= 0x80;
    feed(gp, corrupted, 80, events);
    CHECK(count_kind(events, EventKind::BatteryLow) == 0);

    feed(gp, make_packet(5, 19), 120, events);
    CHECK(count_kind(events, EventKind::BatteryLow) == 1);
    feed(gp, make_packet(4, 30), 140, events);  // late: does not arm the alert again
    feed(gp, make_packet(6, 18), 160, events);
    CHECK(count_kind(events, EventKind::BatteryLow) == 1);
}

static void test_events_are_appended() {
    GroundProcessor gp;
    std::vector<Event> events(1);
    events[0].kind = EventKind::BatteryLow;
    events[0].battery_pct = 42;

    feed(gp, make_packet(0), 0, events);
    CHECK(events.size() == 2);
    CHECK(events[0].kind == EventKind::BatteryLow);
    CHECK(events[0].battery_pct == 42);
}

int main() {
    RUN(test_starts_empty);
    RUN(test_valid_packet);
    RUN(test_rejected_packets_are_counted_by_reason);
    RUN(test_corrupted_packet_shows_up_as_lost);
    RUN(test_old_packets_do_not_replace_the_last_message);
    RUN(test_stale_packet_does_not_replace_the_last_message);
    RUN(test_gap_feeds_the_link_loss);
    RUN(test_late_packet_does_not_add_loss);
    RUN(test_watchdog_raises_lost_once);
    RUN(test_update_before_the_first_packet_does_nothing);
    RUN(test_battery_alert_once_below_the_threshold);
    RUN(test_battery_alert_ignores_old_and_invalid_packets);
    RUN(test_events_are_appended);
    return finish();
}
