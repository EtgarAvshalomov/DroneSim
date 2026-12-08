#include "dronesim/link_state.hpp"

namespace dronesim {

LinkMonitor::LinkMonitor(LinkConfig config) : config_(config) {}

void LinkMonitor::on_packet(Clock::time_point now, std::uint32_t lost_before) {
    if(state_ == LinkState::Waiting) {
        period_start_ = now;
        state_ = LinkState::Connected;
    }
    else if(state_ == LinkState::Lost) {
        period_start_ = now;
        received_in_period_ = 0;
        lost_in_period_ = 0;
        state_ = LinkState::Degraded;
    }
    last_packet_ = now;
    received_in_period_++;
    lost_in_period_ += lost_before;
}

LinkState LinkMonitor::update(Clock::time_point now) {
    if(state_ == LinkState::Waiting || state_ == LinkState::Lost) return state_;
    if((now - last_packet_) >= config_.lost_timeout) {
        state_ = LinkState::Lost;
        return state_;
    }
    if (now - period_start_ >= config_.eval_period) {
        const std::uint64_t total = received_in_period_ + lost_in_period_;
        if(state_ == LinkState::Connected && total > 0 && lost_in_period_ * 100 >= config_.degrade_loss_pct * total) state_ = LinkState::Degraded;
        else if (state_ == LinkState::Degraded && total > 0 && lost_in_period_ * 100 <= config_.recover_loss_pct * total) state_ = LinkState::Connected;
        period_start_ = now;
        received_in_period_ = 0;
        lost_in_period_ = 0;
    }
    return state_;
}

}  // namespace dronesim
