cmake_minimum_required(VERSION 3.20)
project(gpu_fabric_sim CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra -Wpedantic)

set(CORE_SOURCES
    src/topology/clos_generator.cpp
    src/routing/router.cpp
    src/routing/ecmp_router.cpp
    src/routing/congestion_router.cpp
    src/sim/simulator.cpp
    src/flow/allreduce_pattern.cpp
    src/flow/scenario.cpp
    src/sim/telemetry.cpp
)

add_library(fabric_core ${CORE_SOURCES})
target_include_directories(fabric_core PUBLIC src)

add_executable(fabric_sim src/main.cpp)
target_link_libraries(fabric_sim PRIVATE fabric_core)

add_executable(run_comparison bench/run_comparison.cpp)
target_link_libraries(run_comparison PRIVATE fabric_core)

add_executable(heatmap_data bench/heatmap_data.cpp)
target_link_libraries(heatmap_data PRIVATE fabric_core)

# ---- Phase 7/8: transport and RDMA demos ----
# Deliberately NOT linked against fabric_core. See docs/architecture.md:
# "transport/ and rdma/ are siblings to, not dependencies of, the simulator
# core" — enforced here at the build-graph level, not just by convention.
find_package(Threads REQUIRED)

add_executable(udp_demo bench/udp_demo.cpp src/transport/udp_socket.cpp)
target_include_directories(udp_demo PRIVATE src)
target_link_libraries(udp_demo PRIVATE Threads::Threads)

add_executable(rdma_demo bench/rdma_demo.cpp src/rdma/verbs_model.cpp)
target_include_directories(rdma_demo PRIVATE src)

# ---- Tests ----
option(BUILD_TESTS "Build unit tests" ON)
if(BUILD_TESTS)
    include(FetchContent)
    FetchContent_Declare(
        catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.5.4
    )
    FetchContent_MakeAvailable(catch2)

    add_executable(unit_tests
        tests/test_topology.cpp
        tests/test_event_queue.cpp
        tests/test_ecmp.cpp
        tests/test_allreduce.cpp
        tests/test_telemetry.cpp
        tests/test_congestion_router.cpp
    )
    target_link_libraries(unit_tests PRIVATE fabric_core Catch2::Catch2WithMain)

    # Separate executable for transport/rdma tests, same reasoning as the
    # demos above: these modules don't depend on fabric_core, so their tests
    # don't link it either — keeps the isolation real, not just asserted.
    add_executable(unit_tests_isolated
        tests/test_udp_socket.cpp
        tests/test_rdma_model.cpp
        src/transport/udp_socket.cpp
        src/rdma/verbs_model.cpp
    )
    target_include_directories(unit_tests_isolated PRIVATE src)
    target_link_libraries(unit_tests_isolated PRIVATE Catch2::Catch2WithMain Threads::Threads)

    include(CTest)
    include(Catch)
    catch_discover_tests(unit_tests)
    catch_discover_tests(unit_tests_isolated)
endif()