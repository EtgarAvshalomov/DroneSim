cmake_minimum_required(VERSION 3.16)
project(DroneSim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

# Headers live in include/dronesim/. Every target links this to see them.
add_library(dronesim_core INTERFACE)
target_include_directories(dronesim_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(dronesim_core INTERFACE Threads::Threads)
if(MSVC)
  target_compile_options(dronesim_core INTERFACE /W4)
else()
  target_compile_options(dronesim_core INTERFACE -Wall -Wextra -Wpedantic)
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
