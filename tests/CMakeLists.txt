# Host tests. No Android tools needed:
#   cmake -S tests -B build-tests && cmake --build build-tests && ctest --test-dir build-tests --output-on-failure
cmake_minimum_required(VERSION 3.20)
project(vern_tests C CXX ASM)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
include(../cmake/jolt.cmake)
include(../cmake/opus.cmake)

set(SRC ../app/src/main/cpp)
find_package(Threads REQUIRED)
# The recorded sounds are pulled into the program by recordings.S.
set_source_files_properties(${SRC}/audio/recordings.S PROPERTIES INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/${SRC}/audio OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${SRC}/audio/recordings.bin)
add_library(vern_logic STATIC
    ${SRC}/audio/mixer.cpp ${SRC}/audio/synth.cpp ${SRC}/audio/recordings.S ${SRC}/audio/voice_chat.cpp
     ${SRC}/game/effects.cpp ${SRC}/game/effects_blast.cpp ${SRC}/game/smoke.cpp ${SRC}/render/smoke_plan.cpp ${SRC}/game/blast.cpp ${SRC}/game/game_blasts.cpp ${SRC}/game/tank.cpp ${SRC}/game/game_tank.cpp ${SRC}/game/game.cpp ${SRC}/game/game_jeep.cpp ${SRC}/game/jeep.cpp
    ${SRC}/game/helicopter.cpp
    ${SRC}/game/game_heli.cpp ${SRC}/game/keypad.cpp ${SRC}/game/quick_menu.cpp ${SRC}/game/game_match.cpp ${SRC}/game/room_code.cpp ${SRC}/game/online.cpp ${SRC}/game/props.cpp ${SRC}/game/soundscape.cpp
    ${SRC}/net/net_client.cpp ${SRC}/net/plain_stream.cpp ${SRC}/net/protocol.cpp ${SRC}/net/server_world.cpp ${SRC}/net/server_bots.cpp ${SRC}/net/server_blasts.cpp ${SRC}/net/server_tank.cpp ${SRC}/net/nav_grid.cpp ${SRC}/net/match.cpp ${SRC}/net/websocket.cpp
    ${SRC}/render/text.cpp ${SRC}/render/visible.cpp ${SRC}/physics/car_model.cpp
    ${SRC}/physics/helicopter.cpp
    ${SRC}/game/seats.cpp
    ${SRC}/game/gun_spec.cpp ${SRC}/game/gun_parts.cpp ${SRC}/game/game_parts.cpp
    ${SRC}/game/game_guns.cpp ${SRC}/physics/physics_world.cpp ${SRC}/physics/soft_body.cpp ${SRC}/player/avatar.cpp ${SRC}/player/player.cpp ${SRC}/player/rig.cpp
    ${SRC}/world/scene.cpp ${SRC}/world/builder.cpp ${SRC}/world/buildings.cpp ${SRC}/world/city.cpp ${SRC}/world/furniture.cpp ${SRC}/world/terrain.cpp)
if(NOT MSVC)
    target_compile_options(vern_logic PRIVATE -fno-rtti)  # as Jolt itself is built
endif()
target_link_libraries(vern_logic PUBLIC Jolt Opus::opus Threads::Threads)
add_executable(test_core test_core.cpp)
add_executable(test_game test_game.cpp)
add_executable(test_online test_online.cpp)
add_executable(test_sound test_sound.cpp)
foreach(target vern_logic test_core test_game test_online test_sound)
    if(NOT MSVC)
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endforeach()
target_link_libraries(test_core PRIVATE vern_logic)
target_link_libraries(test_game PRIVATE vern_logic)
target_link_libraries(test_online PRIVATE vern_logic)
target_link_libraries(test_sound PRIVATE vern_logic)

enable_testing()
add_test(NAME core COMMAND test_core)
add_test(NAME game COMMAND test_game)
add_test(NAME online COMMAND test_online)
add_test(NAME sound COMMAND test_sound)

# Joins a real server. Needs a Java development kit, for the same TLS code the headset uses.
option(VERN_LIVE_CLIENT "Build the live test player" OFF)
if(VERN_LIVE_CLIENT)
    find_package(JNI REQUIRED)
    add_executable(live_client live_client.cpp ${SRC}/net/tls_stream.cpp)
    target_include_directories(live_client PRIVATE ${JNI_INCLUDE_DIRS})
    target_link_libraries(live_client PRIVATE vern_logic ${JAVA_JVM_LIBRARY})
    get_filename_component(JVM_DIR ${JAVA_JVM_LIBRARY} DIRECTORY)
    set_target_properties(live_client PROPERTIES BUILD_RPATH ${JVM_DIR})
endif()
