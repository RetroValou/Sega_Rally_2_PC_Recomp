# SEGA Rally Championship 2 (PC) — static recompilation: the unit tests only
# (the shared trace library and its tests; no game needed, what the CI runs).
# The game itself is not built here: scripts/build.py (Linux, platform/linux's
# Makefile) and scripts/build_vita.py (PS Vita), docs/building.md.
#
#   cmake -S . -B build/linux -G Ninja && cmake --build build/linux && ctest --test-dir build/linux
cmake_minimum_required(VERSION 3.20)
project(sr2recomp C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Floating point must match the original's (rules.md): no fast-math, no FMA
# contraction, anywhere.
add_compile_options(-Wall -Wextra -ffp-contract=off -fno-fast-math)

add_library(sr2trace STATIC src/trace/sr2trace.c)
target_include_directories(sr2trace PUBLIC src/trace)

enable_testing()
add_executable(test_sr2trace tests/unit/test_sr2trace.c)
target_link_libraries(test_sr2trace PRIVATE sr2trace)
add_test(NAME sr2trace COMMAND test_sr2trace ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_dx6 tests/unit/test_dx6.c)
target_include_directories(test_dx6 PRIVATE src/dx6)
target_link_libraries(test_dx6 PRIVATE m)
add_test(NAME dx6 COMMAND test_dx6)

# the performance probe's arithmetic (src/hal/prof.h; built into the PS Vita
# binary only with `make -C platform/vita PROF=1`)
add_executable(test_prof tests/unit/test_prof.c platform/common/prof.c)
target_compile_definitions(test_prof PRIVATE SR2_PROF)
target_include_directories(test_prof PRIVATE src/hal)
target_link_libraries(test_prof PRIVATE m)
add_test(NAME prof COMMAND test_prof)

# the readable layer's generated types (src/game/types.h): their offsetof and
# sizeof asserts hold (docs/readable-layer.md §4)
add_executable(test_types tests/unit/test_types.c)
set_property(TARGET test_types PROPERTY C_STANDARD 11)
target_include_directories(test_types PRIVATE src/game)
add_test(NAME types COMMAND test_types)

# the readable layer's colour kernels (src/game/color.c) against lrintf
add_executable(test_color tests/unit/test_color.c)
set_property(TARGET test_color PROPERTY C_STANDARD 11)
target_include_directories(test_color PRIVATE src/game)
target_compile_options(test_color PRIVATE -ffp-contract=off -fno-fast-math)
target_link_libraries(test_color PRIVATE m)
add_test(NAME color COMMAND test_color)

find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_test(NAME replay_metrics COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/unit/test_replay_metrics.py)
