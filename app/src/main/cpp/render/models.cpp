#include "models.h"

#include <cstring>

extern "C" const unsigned char vern_models[];

namespace vern {

bool loadModels(ModelFile* out) {
    uint32_t head[4];
    std::memcpy(head, vern_models, sizeof(head));
    if (head[0] != 0x4C444D56u || head[1] != uint32_t(kModels)) return false;
    const unsigned char* at = vern_models + sizeof(head);
    std::memcpy(out->range, at, sizeof(out->range));
    at += sizeof(out->range);
    out->vertexCount = head[2];
    out->indexCount = head[3];
    out->vertices = reinterpret_cast<const ModelVertex*>(at);
    out->indices = reinterpret_cast<const uint32_t*>(at + size_t(head[2]) * sizeof(ModelVertex));
    return true;
}

}  // namespace vern
