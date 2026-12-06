#pragma once

#include <cstddef>
#include <cstdint>

namespace dronesim {

// CRC-16/CCITT-FALSE
//   polynomial 0x1021 (x^16 + x^12 + x^5 + 1)
//   initial value 0xFFFF, bits not reflected, no final XOR
//   check value: crc16_ccitt("123456789") == 0x29B1
//
// Detects every single-bit error, every error with an odd number of flipped
// bits, and every burst of up to 16 bits. It protects against noise, not
// against deliberate tampering.
constexpr std::uint16_t kCrcPolynomial = 0x1021;
constexpr std::uint16_t kCrcInit = 0xFFFF;

std::uint16_t crc16_ccitt(const std::uint8_t* data, std::size_t size);

}  // namespace dronesim
