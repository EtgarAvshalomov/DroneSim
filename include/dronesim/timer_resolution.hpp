#pragma once

#ifdef _WIN32
#include <windows.h>
#include <timeapi.h>
#endif

namespace dronesim {

// By default Windows wakes sleeping threads in steps of about 15.6 ms, so
// sleep_for(5ms) really sleeps ~15 ms and a 50 Hz loop cannot keep its rate.
// While an object of this class exists, the timer runs at 1 ms resolution.
// RAII: the constructor raises the resolution, the destructor restores it.
// On other systems it does nothing (Linux timers are already fine-grained).
class TimerResolution {
public:
    TimerResolution() {
#ifdef _WIN32
        // Windows 11 ignores the request for processes without a visible
        // window (for example tests run by ctest) unless the process opts out.
        PROCESS_POWER_THROTTLING_STATE state{};
        state.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
        state.ControlMask = kIgnoreTimerResolution;
        state.StateMask = 0;  // 0 = do NOT ignore our timer resolution
        SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &state,
                              sizeof(state));
        timeBeginPeriod(1);
#endif
    }
    ~TimerResolution() {
#ifdef _WIN32
        timeEndPeriod(1);
#endif
    }

    TimerResolution(const TimerResolution&) = delete;
    TimerResolution& operator=(const TimerResolution&) = delete;

private:
#ifdef _WIN32
    // PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION (not in older SDK headers).
    static constexpr ULONG kIgnoreTimerResolution = 0x4;
#endif
};

}  // namespace dronesim
