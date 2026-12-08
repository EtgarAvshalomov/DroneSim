#include "dronesim/sequence_tracker.hpp"

namespace dronesim {

SeqEvent SequenceTracker::on_packet(std::uint16_t seq) {
    stats_.received++;
    if (!started_) {
        started_ = true;
        highest_ = seq;
        window_ = 1;
        covered_ = 0;
        return SeqEvent::First;
    }
    const std::uint16_t diff = static_cast<std::uint16_t>(seq - highest_);
    if(diff == 0) {
        stats_.duplicates++;
        return SeqEvent::Duplicate;
    }
    if(diff < 0x8000) {
        highest_ = seq;
        if(diff < kWindowSize) window_ <<= diff;
        else window_ = 0;
        window_ |= 1;
        if(covered_ + diff <= kWindowSize-1) covered_ += diff;
        else covered_ = kWindowSize-1;
        if(diff == 1) return SeqEvent::InOrder;
        stats_.lost += diff - 1;
        return SeqEvent::Gap;
    }
    const int age = 0x10000 - diff;
    if(age > covered_) {
        stats_.stale++;
        return SeqEvent::Stale;
    }
    const std::uint64_t bit = std::uint64_t{1} << age;
    if (window_ & bit) {
        stats_.duplicates++;
        return SeqEvent::Duplicate;
    }
    stats_.lost--;
    stats_.late++;
    window_ |= bit;
    return SeqEvent::Late;
}

}  // namespace dronesim
