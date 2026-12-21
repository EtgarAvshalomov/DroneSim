#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <thread>
#include <vector>
#include <fstream>

#include "dronesim/arrival_jitter.hpp"
#include "dronesim/bounded_queue.hpp"
#include "dronesim/fixed_rate_loop.hpp"
#include "dronesim/flight_script.hpp"
#include "dronesim/ground_processor.hpp"
#include "dronesim/mailbox.hpp"
#include "dronesim/sender_options.hpp"
#include "dronesim/udp_socket.hpp"

using namespace dronesim;

namespace {

const char* link_name(LinkState state) {
    switch (state) {
        case LinkState::Waiting: return "waiting";
        case LinkState::Connected: return "connected";
        case LinkState::Degraded: return "degraded";
        case LinkState::Lost: return "lost";
    }
    return "?";
}

std::atomic<bool> g_running{true};

void on_ctrl_c(int) { g_running = false; }

struct Datagram {
    std::array<std::uint8_t, 64> bytes{};
    std::size_t size{0};
    GroundProcessor::Clock::time_point arrived{};
};

}

int main() {
    std::signal(SIGINT, on_ctrl_c);
#ifdef SIGBREAK
    std::signal(SIGBREAK, on_ctrl_c);  // Ctrl+Break on Windows
#endif
    try {
        UdpSocket socket(kDefaultPort);
        BoundedQueue<Datagram> queue(256);
        std::atomic<std::uint64_t> queue_drops{0};
        GroundStats final_stats{};
        JitterStats final_jitter{};
        Mailbox<GroundStats> board;

        std::thread receiver([&] {
            while (g_running) {
                Datagram d;
                if (auto n = socket.receive(d.bytes.data(), d.bytes.size(), std::chrono::milliseconds{100})) {
                    d.size = *n;
                    d.arrived = GroundProcessor::Clock::now();
                    if (!queue.try_push(d)) ++queue_drops;
                }
            }
            queue.close();
        });

        std::thread processor_thread([&] {
            std::ofstream csv("events.csv");
            csv << "time_ms,event,value\n";
            const auto start = GroundProcessor::Clock::now();
            GroundProcessor processor;
            ArrivalJitter jitter{std::chrono::milliseconds{kTickMs}, std::chrono::milliseconds{1}};
            std::vector<Event> events;
            while (true) {
                auto d = queue.pop_for(std::chrono::milliseconds{100});
                if (d) {
                    jitter.on_arrival(d->arrived);
                    processor.on_datagram(d->bytes.data(), d->size, d->arrived, events);
                } else if (!g_running) {
                    break;
                }
                processor.update(GroundProcessor::Clock::now(), events);
                for (const Event& e : events) {
                    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(e.time - start).count();
                    if (e.kind == EventKind::LinkChanged) {
                        csv << ms << ",link," << link_name(e.link) << "\n";
                        std::printf("LINK %s\n", link_name(e.link));
                    } else {
                        csv << ms << ",battery_low," << static_cast<unsigned>(e.battery_pct) << "\n";
                        std::printf("ALERT battery %u%%\n", static_cast<unsigned>(e.battery_pct));
                    }
                }
                if (!events.empty()) csv.flush();
                events.clear();
                board.put(processor.stats());
            }
            final_stats = processor.stats();
            final_jitter = jitter.stats();
        });

        std::thread display([&] {
            FixedRateLoop loop{std::chrono::milliseconds{1000}};
            while (g_running) {
                loop.wait_next();
                const auto s = board.latest();
                if (!s) continue;
                const std::uint64_t rejected = s->bad_length + s->bad_sync + s->bad_version + s->bad_crc;
                std::printf("[%s] valid %llu, lost %llu, duplicates %llu, late %llu, rejected %llu",
                            link_name(s->link),
                            static_cast<unsigned long long>(s->valid),
                            static_cast<unsigned long long>(s->sequence.lost),
                            static_cast<unsigned long long>(s->sequence.duplicates),
                            static_cast<unsigned long long>(s->sequence.late),
                            static_cast<unsigned long long>(rejected));
                if (const auto& m = s->last_message) {
                    std::printf(" | battery %u%%, altitude %u.%u m, speed %u.%02u m/s%s%s%s",
                                static_cast<unsigned>(m->battery_pct),
                                static_cast<unsigned>(m->altitude_dm / 10),
                                static_cast<unsigned>(m->altitude_dm % 10),
                                static_cast<unsigned>(m->speed_cms / 100),
                                static_cast<unsigned>(m->speed_cms % 100),
                                m->armed ? ", armed" : "",
                                m->gps_fix ? ", gps" : "",
                                m->camera_on ? ", camera" : "");
                }
                std::printf("\n");
                std::fflush(stdout);
            }
        });

        receiver.join();
        processor_thread.join();
        display.join();

        std::printf("datagrams %llu, valid %llu, bad length %llu, bad sync %llu, bad version %llu, bad crc %llu, "
                    "lost %llu, duplicates %llu, late %llu, queue drops %llu\n",
            static_cast<unsigned long long>(final_stats.datagrams),
            static_cast<unsigned long long>(final_stats.valid),
            static_cast<unsigned long long>(final_stats.bad_length),
            static_cast<unsigned long long>(final_stats.bad_sync),
            static_cast<unsigned long long>(final_stats.bad_version),
            static_cast<unsigned long long>(final_stats.bad_crc),
            static_cast<unsigned long long>(final_stats.sequence.lost),
            static_cast<unsigned long long>(final_stats.sequence.duplicates),
            static_cast<unsigned long long>(final_stats.sequence.late),
            static_cast<unsigned long long>(queue_drops.load()));

        const auto ms = [](std::int64_t us) { return static_cast<double>(us) / 1000.0; };
        const double within_pct = final_jitter.intervals == 0
            ? 0.0
            : 100.0 * static_cast<double>(final_jitter.within_tolerance) / static_cast<double>(final_jitter.intervals);
        std::printf("arrival gaps %llu: min %.3f ms, mean %.3f ms, max %.3f ms, within 20 +/- 1 ms %.1f%%\n",
            static_cast<unsigned long long>(final_jitter.intervals),
            ms(final_jitter.min_us), ms(final_jitter.mean_us), ms(final_jitter.max_us), within_pct);

        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ground_station: %s\n", e.what());
        return 1;
    }
}
