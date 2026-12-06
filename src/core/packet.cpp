#include "dronesim/packet.hpp"
#include "dronesim/crc.hpp"

namespace dronesim {

void write_u16_le(std::uint8_t* dst, std::uint16_t value) {
    dst[0] = static_cast<std::uint8_t>(value);
    dst[1] = static_cast<std::uint8_t>(value >> 8);
}

void write_u32_le(std::uint8_t* dst, std::uint32_t value) {
    dst[0] = static_cast<std::uint8_t>(value);
    dst[1] = static_cast<std::uint8_t>(value >> 8);
    dst[2] = static_cast<std::uint8_t>(value >> 16);
    dst[3] = static_cast<std::uint8_t>(value >> 24);
}

std::uint16_t read_u16_le(const std::uint8_t* src) {
    std::uint16_t val = 0;
    val |= static_cast<std::uint16_t>(src[0]);
    val |= static_cast<std::uint16_t>(src[1]) << 8;
    return val;
}

std::uint32_t read_u32_le(const std::uint8_t* src) {
    std::uint32_t val = 0;
    val |= static_cast<std::uint32_t>(src[0]);
    val |= static_cast<std::uint32_t>(src[1]) << 8;
    val |= static_cast<std::uint32_t>(src[2]) << 16;
    val |= static_cast<std::uint32_t>(src[3]) << 24;
    return val;
}

std::uint8_t encode_flags(const Message& msg) {
    std::uint8_t flags = 0;
    if(msg.armed) flags |= kFlagArmed;
    if(msg.gps_fix) flags |= kFlagGpsFix;
    if(msg.camera_on) flags |= kFlagCameraOn;
    return flags;
}

void decode_flags(std::uint8_t flags, Message& msg) {
    msg.armed = (flags & kFlagArmed) != 0;
    msg.gps_fix = (flags & kFlagGpsFix) != 0;
    msg.camera_on = (flags & kFlagCameraOn) != 0;
}

PacketBytes pack(const Message& msg) {
    PacketBytes packet{};
    packet[0] = kSync0;
    packet[1] = kSync1;
    packet[2] = kProtocolVersion;
    packet[3] = encode_flags(msg);
    write_u16_le(&packet[4], msg.seq);
    write_u32_le(&packet[6], msg.time_ms);
    packet[10] = msg.battery_pct;
    write_u16_le(&packet[11], msg.altitude_dm);
    write_u16_le(&packet[13], msg.speed_cms);
    std::uint16_t crc = crc16_ccitt(packet.data(), kCrcOffset);
    write_u16_le(&packet[kCrcOffset], crc);
    return packet;
}

UnpackResult unpack(const std::uint8_t* data, std::size_t size) {
    UnpackResult result{};
    if(size != kPacketSize){
        result.status = UnpackStatus::BadLength;
        return result;
    }
    if(data[0] != kSync0 || data[1] != kSync1){
        result.status = UnpackStatus::BadSync;
        return result;
    }
    if(data[2] != kProtocolVersion){
        result.status = UnpackStatus::BadVersion;
        return result;
    }
    if(read_u16_le(&data[kCrcOffset]) != crc16_ccitt(data, kCrcOffset)){
        result.status = UnpackStatus::BadCrc;
        return result;
    }
    decode_flags(data[3], result.message);
    result.message.seq = read_u16_le(&data[4]);
    result.message.time_ms = read_u32_le(&data[6]);
    result.message.battery_pct = data[10];
    result.message.altitude_dm = read_u16_le(&data[11]);
    result.message.speed_cms = read_u16_le(&data[13]);
    result.status = UnpackStatus::Ok;
    return result;
}

}  // namespace dronesim
