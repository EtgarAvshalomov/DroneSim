#include "dronesim/crc.hpp"

namespace dronesim {

std::uint16_t crc16_ccitt(const std::uint8_t* data, std::size_t size) {
    std::uint16_t crc = kCrcInit;
    for(std::size_t i=0; i<size; i++){
        crc ^= static_cast<std::uint16_t>(data[i] << 8);
        for(int j=0; j<8; j++){
            if(crc & 0x8000) crc = static_cast<std::uint16_t>((crc << 1) ^ kCrcPolynomial);
            else crc = static_cast<std::uint16_t>(crc << 1);
        }
    }
    return crc;
}

}  // namespace dronesim
