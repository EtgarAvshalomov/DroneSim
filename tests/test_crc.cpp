#include <cstdint>
#include <cstring>

#include "check.h"
#include "dronesim/crc.hpp"

using namespace dronesim;

static std::uint16_t crc_of(const char* text) {
    return crc16_ccitt(reinterpret_cast<const std::uint8_t*>(text), std::strlen(text));
}

// ---- known values of CRC-16/CCITT-FALSE ----

static void test_standard_check_value() {
    // Every CRC variant is identified by its result on the ASCII string "123456789".
    CHECK(crc_of("123456789") == 0x29B1);
}

static void test_empty_input_returns_initial_value() {
    CHECK(crc16_ccitt(nullptr, 0) == kCrcInit);
}

static void test_single_bytes() {
    CHECK(crc_of("A") == 0xB915);
    const std::uint8_t zero = 0x00;
    CHECK(crc16_ccitt(&zero, 1) == 0xE1F0);
}

static void test_byte_order_matters() {
    // A plain sum of the bytes would give the same result for both.
    CHECK(crc_of("AB") == 0x4B74);
    CHECK(crc_of("BA") == 0x2E44);
}

static void test_reads_only_size_bytes() {
    const std::uint8_t data[4] = {'1', '2', '3', 0xEE};
    CHECK(crc16_ccitt(data, 3) == crc_of("123"));
}

// ---- detection guarantees, on a buffer the size of a packet's covered part ----

static void fill_sample(std::uint8_t* buf, std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) {
        buf[i] = static_cast<std::uint8_t>(i * 37 + 11);
    }
}

static void test_detects_every_single_bit_flip() {
    constexpr std::size_t kSize = 15;
    std::uint8_t buf[kSize];
    fill_sample(buf, kSize);
    const std::uint16_t good = crc16_ccitt(buf, kSize);

    int undetected = 0;
    for (std::size_t bit = 0; bit < kSize * 8; ++bit) {
        buf[bit / 8] ^= static_cast<std::uint8_t>(1u << (bit % 8));
        if (crc16_ccitt(buf, kSize) == good) ++undetected;
        buf[bit / 8] ^= static_cast<std::uint8_t>(1u << (bit % 8));
    }
    CHECK(undetected == 0);
}

static void test_detects_every_double_bit_flip() {
    constexpr std::size_t kSize = 15;
    std::uint8_t buf[kSize];
    fill_sample(buf, kSize);
    const std::uint16_t good = crc16_ccitt(buf, kSize);

    int undetected = 0;
    for (std::size_t a = 0; a < kSize * 8; ++a) {
        for (std::size_t b = a + 1; b < kSize * 8; ++b) {
            buf[a / 8] ^= static_cast<std::uint8_t>(1u << (a % 8));
            buf[b / 8] ^= static_cast<std::uint8_t>(1u << (b % 8));
            if (crc16_ccitt(buf, kSize) == good) ++undetected;
            buf[a / 8] ^= static_cast<std::uint8_t>(1u << (a % 8));
            buf[b / 8] ^= static_cast<std::uint8_t>(1u << (b % 8));
        }
    }
    CHECK(undetected == 0);
}

int main() {
    RUN(test_standard_check_value);
    RUN(test_empty_input_returns_initial_value);
    RUN(test_single_bytes);
    RUN(test_byte_order_matters);
    RUN(test_reads_only_size_bytes);
    RUN(test_detects_every_single_bit_flip);
    RUN(test_detects_every_double_bit_flip);
    return finish();
}
