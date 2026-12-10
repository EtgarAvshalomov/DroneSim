# DroneSim

Two programs that talk over UDP, written in modern C++17.

- **`drone_sim`** simulates a drone that sends a 17-byte binary status packet 50 times a second
  (battery, altitude, speed, flags). A built-in fault injector deliberately drops, duplicates,
  reorders and corrupts a configurable share of the packets.
- **`ground_station`** receives the packets, validates them (sync bytes, CRC-16), detects lost,
  duplicated and out-of-order packets from the sequence numbers (including 16-bit wraparound),
  tracks the link state (waiting, connected, degraded, lost) with a watchdog, raises alerts,
  and shows a live status board.

Because the sender knows exactly what it broke, the receiver's detection can be checked against it.

The goal is to practice what real-time and embedded code is made of: threads and synchronization,
fixed-rate loops, binary protocols, bit manipulation, error detection and state machines.

## Build and test

Requires a C++17 compiler and CMake 3.16+.

```
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

## Roadmap

- [x] `BoundedQueue<T>`: thread-safe queue between threads (mutex + condition variables)
- [x] `BoundedQueue::pop_for(timeout)`: lets the receiver notice that packets stopped
- [x] `Mailbox<T>`: holds only the latest value (statistics for the status board)
- [x] `FixedRateLoop`: sends at exactly 50 Hz
- [x] Packet: byte-by-byte layout, flag bits, little-endian fields
- [x] CRC-16/CCITT, with a test that flips every bit of a packet
- [x] `SequenceTracker`: lost / duplicate / out-of-order counting, 16-bit wraparound
- [x] `LinkState`: WAITING, CONNECTED, DEGRADED, LOST (with hysteresis and a watchdog)
- [x] Fault injector: drop, duplicate, reorder, corrupt
- [ ] UDP socket wrapper (Winsock on Windows)
- [ ] `drone_sim`: generator thread and transmit thread
- [ ] `ground_station`: receive, process and display threads, alerts, `events.csv`
- [ ] Results in this README: injected vs detected for 10,000 packets, arrival jitter, status board screenshot

## Layout

```
include/dronesim/   headers (the library)
src/                the two programs
tests/              one executable per test file, run by ctest
```
