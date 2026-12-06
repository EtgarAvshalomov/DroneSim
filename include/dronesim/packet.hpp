#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "dronesim/message.hpp"

namespace dronesim {

// The packet on the wire: 17 bytes, multi-byte fields little-endian
// (least significant byte first).
//
//  offset  size  field
//   0       1    sync byte 0xAA
//   1       1    sync byte 0x55
//   2       1    protocol version (1)
//   3       1    flags: bit0 armed, bit1 gps_fix, bit2 camera_on, bits 3-7 zero
//   4       2    seq
//   6       4    time_ms
//  10       1    battery_pct
//  11       2    altitude_dm
//  13       2    speed_cms
//  15       2    CRC-16 over bytes 0..14
//
// The layout is written byte by byte on purpose. Copying the Message struct
// with memcpy would also copy its padding (sizeof(Message) is 20, not 17) and
// would depend on the byte order of the machine.

constexpr std::uint8_t kSync0 = 0xAA;
constexpr std::uint8_t kSync1 = 0x55;
constexpr std::uint8_t kProtocolVersion = 1;

constexpr std::size_t kPacketSize = 17;
constexpr std::size_t kCrcOffset = 15;  // the CRC covers bytes [0, kCrcOffset)

constexpr std::uint8_t kFlagArmed = 1u << 0;
constexpr std::uint8_t kFlagGpsFix = 1u << 1;
constexpr std::uint8_t kFlagCameraOn = 1u << 2;

using PacketBytes = std::array<std::uint8_t, kPacketSize>;

// Little-endian helpers: write `value` into dst[0..], read it back from src[0..].
void write_u16_le(std::uint8_t* dst, std::uint16_t value);
void write_u32_le(std::uint8_t* dst, std::uint32_t value);
std::uint16_t read_u16_le(const std::uint8_t* src);
std::uint32_t read_u32_le(const std::uint8_t* src);

// The three bools of a Message packed into one byte, and back.
std::uint8_t encode_flags(const Message& msg);
void decode_flags(std::uint8_t flags, Message& msg);

// Message -> 17 bytes. Bytes 15-16 hold crc16_ccitt over bytes 0..14,
// little-endian like the other fields.
PacketBytes pack(const Message& msg);

enum class UnpackStatus {
    Ok,
    BadLength,   // not exactly kPacketSize bytes
    BadSync,     // bytes 0, 1 are not 0xAA 0x55
    BadVersion,  // byte 2 is not kProtocolVersion
    BadCrc,      // bytes 15-16 do not match the CRC of bytes 0..14
};

struct UnpackResult {
    UnpackStatus status{UnpackStatus::BadLength};
    Message message{};  // meaningful only when status == UnpackStatus::Ok
};

// Bytes received from the network -> Message. Checks run in the order of the
// enum above and the first failure is reported.
// Takes a pointer and a length because a datagram can have any size.
UnpackResult unpack(const std::uint8_t* data, std::size_t size);

}  // namespace dronesim
