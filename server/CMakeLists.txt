# The dedicated server. Builds on any Linux machine:
#   cmake -S server -B build-server && cmake --build build-server && PORT=10000 build-server/vern_server
cmake_minimum_required(VERSION 3.20)
project(vern_server CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/jolt.cmake)

set(SRC ${CMAKE_CURRENT_SOURCE_DIR}/../app/src/main/cpp)
add_executable(vern_server main.cpp
    ${SRC}/game/props.cpp ${SRC}/game/blast.cpp ${SRC}/game/seats.cpp
    ${SRC}/game/gun_spec.cpp ${SRC}/game/gun_parts.cpp ${SRC}/net/protocol.cpp ${SRC}/net/server_world.cpp ${SRC}/net/server_bots.cpp ${SRC}/net/server_blasts.cpp ${SRC}/net/server_tank.cpp ${SRC}/net/nav_grid.cpp ${SRC}/net/match.cpp ${SRC}/net/websocket.cpp
    ${SRC}/physics/car_model.cpp ${SRC}/physics/helicopter.cpp ${SRC}/physics/physics_world.cpp ${SRC}/physics/soft_body.cpp ${SRC}/world/scene.cpp ${SRC}/world/builder.cpp ${SRC}/world/buildings.cpp ${SRC}/world/city.cpp ${SRC}/world/furniture.cpp ${SRC}/world/terrain.cpp)
target_compile_options(vern_server PRIVATE -Wall -Wextra -fno-rtti)
target_link_libraries(vern_server PRIVATE Jolt)
