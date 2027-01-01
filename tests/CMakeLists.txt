# Host tests. No Android tools needed:
#   cmake -S tests -B build-tests && cmake --build build-tests && ctest --test-dir build-tests --output-on-failure
cmake_minimum_required(VERSION 3.20)
project(vern_tests CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
include(../cmake/jolt.cmake)

set(SRC ../app/src/main/cpp)
add_library(vern_logic STATIC
    ${SRC}/game/game.cpp ${SRC}/physics/physics_world.cpp ${SRC}/player/avatar.cpp ${SRC}/player/player.cpp
    ${SRC}/world/scene.cpp)
target_link_libraries(vern_logic PUBLIC Jolt)
add_executable(test_core test_core.cpp)
add_executable(test_game test_game.cpp)
foreach(target vern_logic test_core test_game)
    if(NOT MSVC)
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endforeach()
target_link_libraries(test_core PRIVATE vern_logic)
target_link_libraries(test_game PRIVATE vern_logic)

enable_testing()
add_test(NAME core COMMAND test_core)
add_test(NAME game COMMAND test_game)
