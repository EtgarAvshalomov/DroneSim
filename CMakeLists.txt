cmake_minimum_required(VERSION 3.16)
project(DroneSim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

# The shared code: headers in include/dronesim/, sources in src/core/.
# Header-only templates (BoundedQueue, Mailbox) need no .cpp; regular classes do.
add_library(dronesim_core STATIC
  src/core/arrival_jitter.cpp
  src/core/crc.cpp
  src/core/fault_injector.cpp
  src/core/fixed_rate_loop.cpp
  src/core/flight_script.cpp
  src/core/ground_processor.cpp
  src/core/link_state.cpp
  src/core/packet.cpp
  src/core/precise_sleep.cpp
  src/core/sender_options.cpp
  src/core/sequence_tracker.cpp
)
target_include_directories(dronesim_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(dronesim_core PUBLIC Threads::Threads)
if(WIN32)
  target_sources(dronesim_core PRIVATE src/core/udp_socket.cpp)
  target_link_libraries(dronesim_core PUBLIC winmm)  # timeBeginPeriod (timer_resolution.hpp)
  target_link_libraries(dronesim_core PUBLIC ws2_32)  # Winsock (udp_socket.cpp)
  target_compile_definitions(dronesim_core PUBLIC _WIN32_WINNT=0x0A00 NOMINMAX)  # Windows 10+ APIs
endif()
if(MSVC)
  target_compile_options(dronesim_core PUBLIC /W4)
else()
  target_compile_options(dronesim_core PUBLIC -Wall -Wextra -Wpedantic)
endif()

add_executable(drone_sim src/drone_sim.cpp)
target_link_libraries(drone_sim PRIVATE dronesim_core)

add_executable(ground_station src/ground_station.cpp)
target_link_libraries(ground_station PRIVATE dronesim_core)

# Tests: each file in tests/ is its own executable that returns non-zero on failure.
enable_testing()

function(dronesim_add_test name)
  add_executable(${name} tests/${name}.cpp)
  target_link_libraries(${name} PRIVATE dronesim_core)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

dronesim_add_test(test_bounded_queue)
dronesim_add_test(test_mailbox)
dronesim_add_test(test_fixed_rate_loop)
dronesim_add_test(test_packet)
dronesim_add_test(test_crc)
dronesim_add_test(test_sequence_tracker)
dronesim_add_test(test_link_state)
dronesim_add_test(test_fault_injector)
dronesim_add_test(test_flight_script)
dronesim_add_test(test_sender_options)
dronesim_add_test(test_ground_processor)
dronesim_add_test(test_arrival_jitter)
if(WIN32)
  dronesim_add_test(test_udp_socket)
endif()
