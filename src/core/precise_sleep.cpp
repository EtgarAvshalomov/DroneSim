#include "dronesim/precise_sleep.hpp"

#include <thread>

#ifdef _WIN32
#include <windows.h>
#endif

namespace dronesim {

#ifdef _WIN32

namespace {

// One timer per thread, closed when the thread ends.
class HighResolutionTimer {
public:
    HighResolutionTimer()
        : handle_(CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                         TIMER_ALL_ACCESS)) {}
    ~HighResolutionTimer() {
        if (handle_ != nullptr) CloseHandle(handle_);
    }
    HighResolutionTimer(const HighResolutionTimer&) = delete;
    HighResolutionTimer& operator=(const HighResolutionTimer&) = delete;

    HANDLE handle() const { return handle_; }

private:
    HANDLE handle_;
};

}  // namespace

void sleep_until_precise(std::chrono::steady_clock::time_point deadline) {
    thread_local HighResolutionTimer timer;
    if (timer.handle() == nullptr) {
        std::this_thread::sleep_until(deadline);
        return;
    }
    const auto left = deadline - std::chrono::steady_clock::now();
    if (left <= std::chrono::steady_clock::duration::zero()) return;

    // Negative means "relative to now", in units of 100 ns.
    LARGE_INTEGER due;
    due.QuadPart = -(std::chrono::duration_cast<std::chrono::nanoseconds>(left).count() / 100);
    if (due.QuadPart == 0) return;
    if (!SetWaitableTimer(timer.handle(), &due, 0, nullptr, nullptr, FALSE)) {
        std::this_thread::sleep_until(deadline);
        return;
    }
    WaitForSingleObject(timer.handle(), INFINITE);
}

#else

void sleep_until_precise(std::chrono::steady_clock::time_point deadline) {
    std::this_thread::sleep_until(deadline);
}

#endif

}  // namespace dronesim
