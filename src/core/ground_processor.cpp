#include "dronesim/ground_processor.hpp"

#include "dronesim/packet.hpp"

namespace dronesim {

GroundProcessor::GroundProcessor(LinkConfig link_config) : link_(link_config) {}

void GroundProcessor::on_datagram(const std::uint8_t* data, std::size_t size, Clock::time_point now, std::vector<Event>& events) {
    stats_.datagrams++;
    const UnpackResult res = unpack(data, size);
    switch (res.status) {
        case UnpackStatus::Ok: break;
        case UnpackStatus::BadLength: ++stats_.bad_length; return;
        case UnpackStatus::BadSync: ++stats_.bad_sync; return;
        case UnpackStatus::BadVersion: ++stats_.bad_version; return;
        case UnpackStatus::BadCrc: ++stats_.bad_crc; return;
    }
    stats_.valid++;

    const std::uint64_t total_before = tracker_.stats().lost;
    const SeqEvent seq_event = tracker_.on_packet(res.message.seq);
    std::uint32_t lost_before = 0;
    if (seq_event == SeqEvent::Gap) lost_before = static_cast<std::uint32_t>(tracker_.stats().lost - total_before);

    const LinkState state_before = link_.state();
    link_.on_packet(now, lost_before);
    if(state_before != link_.state()) events.push_back({now, EventKind::LinkChanged, link_.state(), 0});
    if(seq_event == SeqEvent::First || seq_event == SeqEvent::InOrder || seq_event == SeqEvent::Gap){
        stats_.last_message = res.message;
        if (res.message.battery_pct < kLowBatteryPct) {
            if (!battery_alerted_) {
                events.push_back({now, EventKind::BatteryLow, link_.state(), res.message.battery_pct});
                battery_alerted_ = true;
            }
        } else {
            battery_alerted_ = false;
        }
    }
}

void GroundProcessor::update(Clock::time_point now, std::vector<Event>& events) {
    const LinkState state_before = link_.state();
    link_.update(now);
    if(state_before != link_.state()) events.push_back({now, EventKind::LinkChanged, link_.state(), 0});
}

GroundStats GroundProcessor::stats() const {
    GroundStats s = stats_;
    s.sequence = tracker_.stats();
    s.link = link_.state();
    return s;
}

}  // namespace dronesim
