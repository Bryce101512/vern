// The detailed models, made by tools/models and built straight into the program.
// Each has three versions: near, middling and far.
#pragma once

#include <cstdint>

#include "../core/math.h"
#include "model_names.h"

namespace vern {

// 24 bytes, read directly by shaders/model.vert.
struct ModelVertex {
    float position[3];
    int8_t normal[4];    // w: wear
    uint8_t color[4];    // square roots of linear colour, share of paint
    uint8_t surface[4];  // occlusion, finish, lamp light, free
};
static_assert(sizeof(ModelVertex) == 24);

inline constexpr int kLods = 3;

struct ModelRange {
    uint32_t firstIndex = 0, indexCount = 0;
    int32_t firstVertex = 0;
    uint32_t vertexCount = 0;
};

struct ModelFile {
    const ModelVertex* vertices = nullptr;
    const uint32_t* indices = nullptr;
    uint32_t vertexCount = 0, indexCount = 0;
    ModelRange range[kModels][kLods];
};
// False if the file does not belong to this program.
bool loadModels(ModelFile* out);

}  // namespace vern
