#include <cstdint>
#include <cstdio>
#include <random>
#include <stdexcept>
#include <thread>
#include <chrono>
#include <atomic>
#include <csignal>
#include <exception>

#include "dronesim/sender_options.hpp"
#include "dronesim/bounded_queue.hpp"
#include "dronesim/fixed_rate_loop.hpp"
#include "dronesim/flight_script.hpp"
#include "dronesim/timer_resolution.hpp"
#include "dronesim/fault_injector.hpp"
#include "dronesim/packet.hpp"
#include "dronesim/udp_socket.hpp"

using namespace dronesim;

namespace {
    
std::atomic<bool> g_running{true};

void on_ctrl_c(int) { g_running = false; }

}

int main(int argc, char* argv[]) {
    TimerResolution timer_resolution;
    SenderOptions options;
    try {
        options = parse_sender_options(argc, argv);
    } catch (const std::invalid_argument& e) {
        std::fprintf(stderr, "drone_sim: %s\n%s", e.what(), sender_usage());
        return 2;
    }
    const std::uint32_t seed = options.seed ? *options.seed : std::random_device{}();
    std::printf("drone_sim: sending to 127.0.0.1:%u, seed %u\n", static_cast<unsigned>(options.port), seed);

    std::signal(SIGINT, on_ctrl_c);

    constexpr std::size_t kQueueCapacity = 64;
    BoundedQueue<Message> queue(kQueueCapacity);
    FaultStats stats{};
    bool failed = false;

    std::thread producer([&] {
        FixedRateLoop loop{std::chrono::milliseconds{kTickMs}};
        for (std::uint32_t tick = 0; g_running && (options.count == 0 || tick < options.count); ++tick) {
            const Message msg = flight_message(tick);
            if (!queue.push(msg)) break;
            loop.wait_next();
        }
        queue.close();
    });

    std::thread sender([&] {
        try {
            UdpSocket socket;
            FaultInjector injector(options.faults, seed);
            while (auto m = queue.pop()) {
                const FaultOutput out = injector.process(pack(*m));
                for (std::size_t i = 0; i < out.count; ++i) {
                    socket.send_to(options.port, out.packets[i].data(), out.packets[i].size());
                }
            }
            if (auto held = injector.flush()) socket.send_to(options.port, held->data(), held->size());
            stats = injector.stats();
        } catch (const std::exception& e) {
            std::fprintf(stderr, "drone_sim: %s\n", e.what());
            g_running = false;
            queue.close();
            failed = true;
        }
    });

    producer.join();
    sender.join();
    if(failed) return 1;
    std::printf("packets in %llu, out %llu, dropped %llu, duplicated %llu, reordered %llu, corrupted %llu\n",
            static_cast<unsigned long long>(stats.packets_in),
            static_cast<unsigned long long>(stats.packets_out),
            static_cast<unsigned long long>(stats.dropped),
            static_cast<unsigned long long>(stats.duplicated),
            static_cast<unsigned long long>(stats.reordered),
            static_cast<unsigned long long>(stats.corrupted));
    return 0;
}
