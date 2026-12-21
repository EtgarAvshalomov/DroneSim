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

## Run

Start the receiver first, then the sender in a second terminal. Both use port 5000 on 127.0.0.1.

```
build/ground_station
build/drone_sim --count 10000 --drop 5 --dup 5 --reorder 5 --corrupt 5 --seed 42
```

`drone_sim` prints its options on any bad one. Without `--count` it sends until Ctrl+C;
`ground_station` runs until Ctrl+C (or Ctrl+Break) and then prints its totals. Link changes and
battery alerts are also written to `events.csv`.

## Results

Measured on Windows 11, both programs on the same machine.

### Injected vs detected (10,000 packets, 5% of each fault, seed 42)

| Fault | Injected by `drone_sim` | Detected by `ground_station` |
|---|---:|---:|
| Packets on the wire | 10,006 | 10,006 datagrams |
| Corrupted (one bit flipped) | 475 | 475 rejected: 396 bad CRC, 47 bad sync, 32 bad version |
| Dropped + corrupted | 515 + 475 = 990 | 990 lost |
| Duplicated | 521 | 521 duplicates |
| Reordered | 478 | 456 late |

Every fault is accounted for:

- A flipped bit is not always caught by the CRC check, because `unpack` stops at the first bad
  field: a flip in the sync bytes or the version byte is reported as such. All 475 were rejected.
- A corrupted packet counts as lost, since its sequence number cannot be trusted.
- The 22 reordered packets that did not arrive late were each held back behind a packet that was
  then corrupted. With that packet rejected, the held one is the next valid number, in order.

### Arrival jitter (time between consecutive packets, nominal 20 ms)

| Run | Gaps | Min | Mean | Max | Within 20 ± 1 ms |
|---|---:|---:|---:|---:|---:|
| `std::this_thread::sleep_until` (500 packets) | 499 | 5.048 ms | 20.020 ms | 35.538 ms | 4.6% |
| High-resolution waitable timer (10,000 packets) | 9,999 | 18.792 ms | 19.999 ms | 21.339 ms | 99.8% |

The first measurement found a real problem. The average rate was exact, because `FixedRateLoop`
schedules every deadline from the previous one, so the total never drifted and the rate tests passed.
But single gaps jumped between ~15.6 and ~31.2 ms: with this MinGW toolchain, `sleep_until` wakes
up on the 15.6 ms Windows tick even after `timeBeginPeriod(1)`. A small benchmark showed 6 of 99
sleeps on time with `sleep_until`, and 99 of 99 with a high-resolution waitable timer.
`FixedRateLoop` now sleeps with that timer (`precise_sleep.cpp`), and a new test checks every
single period, not only the total.

With faults on, only 80.7% of the gaps are within tolerance, as expected: a dropped packet leaves a
40 ms gap and a duplicate arrives right after the original.

### Status board

Printed once a second during the run with faults (last lines):

```
LINK degraded
[degraded] valid 9531, lost 990, duplicates 521, late 456, rejected 475 | battery 34%, altitude 120.0 m, speed 15.00 m/s, armed, gps, camera
LINK lost
[lost] valid 9531, lost 990, duplicates 521, late 456, rejected 475 | battery 34%, altitude 120.0 m, speed 15.00 m/s, armed, gps, camera
```

`events.csv` from the same run:

```
time_ms,event,value
1008,link,connected
2028,link,degraded
17187,link,connected
24227,link,degraded
121447,link,connected
124487,link,degraded
202090,link,lost
```

With 10% of the packets lost (dropped or corrupted), single one-second periods often reach the 20%
that degrades the link, and only a period at 5% or less brings it back: the hysteresis keeps the
state from flipping every second. `lost` comes one second after the sender stops (the watchdog).

### Known limitation

The process thread prints link changes and alerts with `printf`. If standard output blocks (a full
pipe, or text selected in a Windows console), that thread stops and the receive queue overflows;
`queue drops` counts it. Moving all printing to the display thread would remove the risk.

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
- [x] UDP socket wrapper (Winsock on Windows)
- [x] `drone_sim`: generator thread and transmit thread
- [x] `ground_station`: receive, process and display threads, alerts, `events.csv`
- [x] Results in this README: injected vs detected for 10,000 packets, arrival jitter, status board

## Layout

```
include/dronesim/   headers (the library)
src/                the two programs
tests/              one executable per test file, run by ctest
```
