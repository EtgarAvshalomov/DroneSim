#include <cstdint>
#include <vector>

#include "check.h"
#include "dronesim/crc.hpp"
#include "dronesim/packet.hpp"

using namespace dronesim;

static Message sample_message() {
    Message m;
    m.seq = 0x1234;
    m.time_ms = 0xA1B2C3D4;
    m.battery_pct = 87;
    m.altitude_dm = 1234;  // 123.4 m = 0x04D2
    m.speed_cms = 0xBEEF;
    m.armed = true;
    m.gps_fix = false;
    m.camera_on = true;
    return m;
}

static bool same(const Message& a, const Message& b) {
    return a.seq == b.seq && a.time_ms == b.time_ms && a.battery_pct == b.battery_pct &&
           a.altitude_dm == b.altitude_dm && a.speed_cms == b.speed_cms &&
           a.armed == b.armed && a.gps_fix == b.gps_fix && a.camera_on == b.camera_on;
}

// ---- little-endian helpers ----

static void test_write_u16_puts_low_byte_first() {
    std::uint8_t buf[2] = {0, 0};
    write_u16_le(buf, 0x1234);
    CHECK(buf[0] == 0x34);
    CHECK(buf[1] == 0x12);
}

static void test_write_u32_puts_low_byte_first() {
    std::uint8_t buf[4] = {0, 0, 0, 0};
    write_u32_le(buf, 0xA1B2C3D4);
    CHECK(buf[0] == 0xD4);
    CHECK(buf[1] == 0xC3);
    CHECK(buf[2] == 0xB2);
    CHECK(buf[3] == 0xA1);
}

static void test_read_is_the_inverse_of_write() {
    std::uint8_t buf[4];
    for (std::uint32_t v : {0u, 1u, 0xFFu, 0x100u, 0xFFFFu}) {
        write_u16_le(buf, static_cast<std::uint16_t>(v));
        CHECK(read_u16_le(buf) == v);
    }
    for (std::uint32_t v : {0u, 1u, 0x80000000u, 0xFFFFFFFFu, 0x01020304u}) {
        write_u32_le(buf, v);
        CHECK(read_u32_le(buf) == v);
    }
}

static void test_read_high_bytes_are_not_sign_extended() {
    // A classic bug: building the value from signed chars turns 0xFF into -1.
    const std::uint8_t buf[4] = {0xFF, 0xFF, 0xFF, 0xFF};
    CHECK(read_u16_le(buf) == 0xFFFF);
    CHECK(read_u32_le(buf) == 0xFFFFFFFFu);
}

// ---- flags ----

static void test_flags_each_bit() {
    Message m;
    CHECK(encode_flags(m) == 0);
    m.armed = true;
    CHECK(encode_flags(m) == 0x01);
    m.armed = false;
    m.gps_fix = true;
    CHECK(encode_flags(m) == 0x02);
    m.gps_fix = false;
    m.camera_on = true;
    CHECK(encode_flags(m) == 0x04);
    m.armed = m.gps_fix = true;
    CHECK(encode_flags(m) == 0x07);
}

static void test_decode_flags_ignores_reserved_bits() {
    Message m;
    decode_flags(0xF8 | kFlagGpsFix, m);  // bits 3-7 set, plus gps
    CHECK(!m.armed);
    CHECK(m.gps_fix);
    CHECK(!m.camera_on);
}

static void test_flags_round_trip_all_combinations() {
    for (int bits = 0; bits < 8; ++bits) {
        Message m;
        decode_flags(static_cast<std::uint8_t>(bits), m);
        CHECK(encode_flags(m) == bits);
    }
}

// ---- pack ----

static void test_pack_layout_byte_by_byte() {
    const PacketBytes p = pack(sample_message());
    CHECK(p.size() == 17);
    CHECK(p[0] == 0xAA);
    CHECK(p[1] == 0x55);
    CHECK(p[2] == 1);                       // version
    CHECK(p[3] == 0x05);                    // armed + camera
    CHECK(p[4] == 0x34 && p[5] == 0x12);    // seq
    CHECK(p[6] == 0xD4 && p[7] == 0xC3 && p[8] == 0xB2 && p[9] == 0xA1);  // time_ms
    CHECK(p[10] == 87);                     // battery
    CHECK(p[11] == 0xD2 && p[12] == 0x04);  // altitude 1234
    CHECK(p[13] == 0xEF && p[14] == 0xBE);  // speed
}

// ---- unpack ----

static void test_round_trip() {
    const Message original = sample_message();
    const PacketBytes p = pack(original);
    const UnpackResult r = unpack(p.data(), p.size());
    CHECK(r.status == UnpackStatus::Ok);
    CHECK(same(r.message, original));
}

static void test_round_trip_extremes() {
    Message lo;  // all zero / false
    Message hi;
    hi.seq = 0xFFFF;
    hi.time_ms = 0xFFFFFFFF;
    hi.battery_pct = 0xFF;
    hi.altitude_dm = 0xFFFF;
    hi.speed_cms = 0xFFFF;
    hi.armed = hi.gps_fix = hi.camera_on = true;
    for (const Message& m : {lo, hi}) {
        const PacketBytes p = pack(m);
        const UnpackResult r = unpack(p.data(), p.size());
        CHECK(r.status == UnpackStatus::Ok);
        CHECK(same(r.message, m));
    }
}

static void test_unpack_rejects_wrong_length() {
    const PacketBytes p = pack(sample_message());
    CHECK(unpack(p.data(), 16).status == UnpackStatus::BadLength);
    CHECK(unpack(p.data(), 0).status == UnpackStatus::BadLength);
    std::vector<std::uint8_t> longer(p.begin(), p.end());
    longer.push_back(0);
    CHECK(unpack(longer.data(), longer.size()).status == UnpackStatus::BadLength);
}

static void test_unpack_rejects_bad_sync() {
    PacketBytes p = pack(sample_message());
    p[0] = 0xAB;
    CHECK(unpack(p.data(), p.size()).status == UnpackStatus::BadSync);
    p = pack(sample_message());
    p[1] = 0x00;
    CHECK(unpack(p.data(), p.size()).status == UnpackStatus::BadSync);
}

static void test_unpack_rejects_bad_version() {
    PacketBytes p = pack(sample_message());
    p[2] = 2;
    CHECK(unpack(p.data(), p.size()).status == UnpackStatus::BadVersion);
}

static void test_unpack_checks_length_before_reading() {
    // Must not read past the end: a 1-byte datagram is a length error,
    // even though its single byte is a valid sync byte.
    const std::uint8_t one[1] = {0xAA};
    CHECK(unpack(one, 1).status == UnpackStatus::BadLength);
}

// ---- CRC ----

static void test_pack_writes_crc_little_endian() {
    const PacketBytes p = pack(sample_message());
    const std::uint16_t crc = crc16_ccitt(p.data(), kCrcOffset);
    CHECK(p[15] == static_cast<std::uint8_t>(crc));
    CHECK(p[16] == static_cast<std::uint8_t>(crc >> 8));
}

static void test_unpack_rejects_corrupted_payload() {
    PacketBytes p = pack(sample_message());
    p[10] ^= 0x01;  // battery 87 -> 86, a believable value
    CHECK(unpack(p.data(), p.size()).status == UnpackStatus::BadCrc);
}

static void test_unpack_rejects_corrupted_crc() {
    PacketBytes p = pack(sample_message());
    p[16] ^= 0x80;
    CHECK(unpack(p.data(), p.size()).status == UnpackStatus::BadCrc);
}

static void test_every_single_bit_flip_is_rejected() {
    // Flip each of the 136 bits in turn. Bits in the sync and version bytes
    // are caught by those checks first; every other bit must be caught by the CRC.
    const PacketBytes good = pack(sample_message());
    int accepted = 0;
    int wrong_status = 0;
    for (std::size_t bit = 0; bit < kPacketSize * 8; ++bit) {
        PacketBytes p = good;
        p[bit / 8] ^= static_cast<std::uint8_t>(1u << (bit % 8));
        const UnpackStatus s = unpack(p.data(), p.size()).status;
        if (s == UnpackStatus::Ok) ++accepted;
        const std::size_t byte = bit / 8;
        const UnpackStatus expected = byte <= 1   ? UnpackStatus::BadSync
                                      : byte == 2 ? UnpackStatus::BadVersion
                                                  : UnpackStatus::BadCrc;
        if (s != expected) ++wrong_status;
    }
    CHECK(accepted == 0);
    CHECK(wrong_status == 0);
}

int main() {
    RUN(test_write_u16_puts_low_byte_first);
    RUN(test_write_u32_puts_low_byte_first);
    RUN(test_read_is_the_inverse_of_write);
    RUN(test_read_high_bytes_are_not_sign_extended);
    RUN(test_flags_each_bit);
    RUN(test_decode_flags_ignores_reserved_bits);
    RUN(test_flags_round_trip_all_combinations);
    RUN(test_pack_layout_byte_by_byte);
    RUN(test_round_trip);
    RUN(test_round_trip_extremes);
    RUN(test_unpack_rejects_wrong_length);
    RUN(test_unpack_rejects_bad_sync);
    RUN(test_unpack_rejects_bad_version);
    RUN(test_unpack_checks_length_before_reading);
    RUN(test_pack_writes_crc_little_endian);
    RUN(test_unpack_rejects_corrupted_payload);
    RUN(test_unpack_rejects_corrupted_crc);
    RUN(test_every_single_bit_flip_is_rejected);
    return finish();
}
