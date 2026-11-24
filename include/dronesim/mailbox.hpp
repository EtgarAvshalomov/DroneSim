#pragma once

#include <optional>
#include <stdexcept>
#include <utility>
#include <mutex>

namespace dronesim {

// Holds only the most recent value. A writer overwrites it, a reader gets a
// copy of whatever is newest.
//
// Used between the process thread (writes statistics after every packet) and
// the display thread (reads them once a second). Unlike a queue, old values
// are simply replaced: the display only cares about the latest state, and the
// writer never has to wait for a slow reader.
template <typename T>
class Mailbox {
public:
    Mailbox() = default;

    Mailbox(const Mailbox&) = delete;
    Mailbox& operator=(const Mailbox&) = delete;

    // Replaces the stored value. Never blocks for long and never fails.
    void put(T value) {
        std::lock_guard<std::mutex> lock(mutex_);
        value_ = std::move(value);
    }

    // Returns a copy of the latest value, or std::nullopt if nothing was put yet.
    // Reading does not remove the value.
    std::optional<T> latest() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return value_;
    }

private:
    mutable std::mutex mutex_;
    std::optional<T> value_;

};

}  // namespace dronesim
