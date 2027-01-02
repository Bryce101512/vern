cmake_minimum_required(VERSION 3.22.1)
project(vern LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# --- Shaders: GLSL -> SPIR-V at build time, using the compiler in the NDK ---
find_program(GLSLC glslc
    HINTS "${ANDROID_NDK}/shader-tools/${ANDROID_HOST_TAG}"
          "${ANDROID_NDK}/shader-tools/windows-x86_64"
          "${ANDROID_NDK}/shader-tools/linux-x86_64"
          "${ANDROID_NDK}/shader-tools/darwin-x86_64"
    NO_CMAKE_FIND_ROOT_PATH REQUIRED)
set(SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
set(SHADER_OUT "${CMAKE_CURRENT_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${SHADER_OUT}")
set(SHADER_INCLUDES "${SHADER_DIR}/frame.glsl" "${SHADER_DIR}/light.glsl" "${SHADER_DIR}/surface.glsl" "${SHADER_DIR}/finish.glsl" "${SHADER_DIR}/metal.glsl" "${SHADER_DIR}/smoke.glsl" "${SHADER_DIR}/smoke_seen.glsl")
set(SHADER_OUTPUTS "")
foreach(name world.vert world.frag sky.vert sky.frag object.vert object.frag shadow.vert shadow.frag puff.vert puff.frag person.vert glass.vert glass.frag depth.vert depth_copy.vert depth_person.vert gear.vert gear.frag depth_leaf.vert depth_leaf.frag car.vert depth_car.vert pane.frag letter.vert letter.frag
        smoke_fill.comp smoke_light.comp smoke_shade.comp smoke_march.comp fog.comp fog_smooth.comp)
    add_custom_command(
        OUTPUT "${SHADER_OUT}/${name}.inc"
        COMMAND "${GLSLC}" --target-env=vulkan1.1 -O -mfmt=num -I "${SHADER_DIR}"
                "${SHADER_DIR}/${name}" -o "${SHADER_OUT}/${name}.inc"
        DEPENDS "${SHADER_DIR}/${name}" ${SHADER_INCLUDES}
        COMMENT "Compiling shader ${name}"
        VERBATIM)
    list(APPEND SHADER_OUTPUTS "${SHADER_OUT}/${name}.inc")
endforeach()

# --- Android's native entry point helper (source ships with the NDK) ---
add_library(native_app_glue STATIC
    "${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c")
target_include_directories(native_app_glue PUBLIC
    "${ANDROID_NDK}/sources/android/native_app_glue")

# --- OpenXR loader (from Maven, see app/build.gradle.kts) ---
find_package(OpenXR REQUIRED CONFIG)

# --- Physics ---
include("${CMAKE_CURRENT_SOURCE_DIR}/../../../../cmake/jolt.cmake")

# --- Voice ---
include("${CMAKE_CURRENT_SOURCE_DIR}/../../../../cmake/opus.cmake")

# --- The game ---
# The recorded sounds are pulled into the program by recordings.S.
set_source_files_properties(audio/recordings.S PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/audio"
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/audio/recordings.bin")
# So are the detailed models, made by tools/models/build.py.
set_source_files_properties(render/gear.S PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/render"
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/render/gear.bin")
set_source_files_properties(render/vehicles.S PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/render"
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/render/vehicles.bin")
set_source_files_properties(render/soldier.S PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/render"
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/render/soldier.bin")
set_source_files_properties(render/models.S PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/render"
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/render/models.bin")
# And the photographed surfaces and skies, made by tools/textures and tools/gear.
file(GLOB PICTURES "${CMAKE_CURRENT_SOURCE_DIR}/render/*.vtex" "${CMAKE_CURRENT_SOURCE_DIR}/render/*.vox")
set_source_files_properties(render/textures.S PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/render"
    OBJECT_DEPENDS "${PICTURES}")
add_library(vern SHARED
    audio/device.cpp
    audio/mixer.cpp
    audio/synth.cpp
    audio/recordings.S
    audio/voice_chat.cpp
    game/effects.cpp
    game/effects_blast.cpp
    game/smoke.cpp
    game/blast.cpp
    game/game_blasts.cpp
    game/tank.cpp
    game/game_tank.cpp
    game/game.cpp
    game/game_jeep.cpp
    game/jeep.cpp
    game/helicopter.cpp
    game/game_heli.cpp
    game/keypad.cpp
    game/quick_menu.cpp
    game/game_match.cpp
    game/online.cpp
    game/props.cpp
    game/room_code.cpp
    game/soundscape.cpp
    net/net_client.cpp
    net/protocol.cpp
    net/tls_stream.cpp
    net/websocket.cpp
    physics/car_model.cpp
    physics/helicopter.cpp
    game/seats.cpp
    game/gun_spec.cpp
    game/gun_parts.cpp
    game/game_parts.cpp
    game/game_guns.cpp
    physics/physics_world.cpp
    physics/soft_body.cpp
    platform/main_android.cpp
    platform/mic_permission.cpp
    player/avatar.cpp
    player/player.cpp
    player/rig.cpp
    render/gpu.cpp
    render/models.cpp
    render/gear.cpp
    render/gear.S
    render/soldier.S
    render/vehicles.S
    render/models.S
    render/renderer.cpp
    render/shaders_builtin.cpp
    render/shadow_maps.cpp
    render/shapes.cpp
    render/smoke_plan.cpp
    render/smoke_renderer.cpp
    render/text.cpp
    render/textures.cpp
    render/textures.S
    render/visible.cpp
    world/builder.cpp
    world/buildings.cpp
    world/city.cpp
    world/furniture.cpp
    world/scene.cpp
    world/terrain.cpp
    xr/xr_app.cpp
    xr/xr_input.cpp
    ${SHADER_OUTPUTS})
target_include_directories(vern PRIVATE "${SHADER_OUT}")
target_compile_options(vern PRIVATE -Wall -Wextra -Wno-missing-field-initializers -fno-exceptions -fno-rtti)
target_link_libraries(vern PRIVATE native_app_glue OpenXR::openxr_loader Jolt Opus::opus vulkan aaudio android log)
# Keep the entry point Android looks up by name.
target_link_options(vern PRIVATE -Wl,-u,ANativeActivity_onCreate)
