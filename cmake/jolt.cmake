# Jolt Physics (MIT licence), downloaded once at a fixed version and built from source.
include(FetchContent)
foreach(option
        GENERATE_DEBUG_SYMBOLS OVERRIDE_CXX_FLAGS INTERPROCEDURAL_OPTIMIZATION FLOATING_POINT_EXCEPTIONS_ENABLED
        ENABLE_ALL_WARNINGS DEBUG_RENDERER_IN_DEBUG_AND_RELEASE PROFILER_IN_DEBUG_AND_RELEASE ENABLE_OBJECT_STREAM
        ENABLE_INSTALL JPH_USE_DX12 JPH_USE_VK JPH_USE_MTL JPH_USE_CPU_COMPUTE
        # Newer PC instructions, off so the server runs on any machine. No effect on the headset.
        USE_AVX USE_AVX2 USE_F16C USE_FMADD USE_LZCNT USE_TZCNT)
    set(${option} OFF CACHE BOOL "" FORCE)
endforeach()
FetchContent_Declare(JoltPhysics
    GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
    GIT_TAG v5.7.0
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR Build)
FetchContent_MakeAvailable(JoltPhysics)
