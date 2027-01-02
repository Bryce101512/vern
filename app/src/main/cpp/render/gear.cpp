#include "gear.h"

#include <cstring>

extern "C" const unsigned char vern_gear[], vern_soldier[];

namespace vern {

bool loadGear(GearFile* out) {
    uint32_t head[4];
    std::memcpy(head, vern_gear, sizeof(head));
    if (head[0] != 0x52414547u || head[1] != uint32_t(kGears)) return false;
    const unsigned char* at = vern_gear + sizeof(head);
    std::memcpy(out->range, at, sizeof(out->range));
    at += sizeof(out->range);
    out->vertexCount = head[2];
    out->indexCount = head[3];
    out->vertices = reinterpret_cast<const GearVertex*>(at);
    out->indices = reinterpret_cast<const uint32_t*>(at + size_t(head[2]) * sizeof(GearVertex));
    return true;
}

bool loadPerson(PersonFile* out) {
    uint32_t head[3];
    std::memcpy(head, vern_soldier, sizeof(head));
    if (head[0] != 0x444C4F53u) return false;
    const unsigned char* at = vern_soldier + sizeof(head);
    std::memcpy(out->range, at, sizeof(out->range));
    at += sizeof(out->range);
    out->vertexCount = head[1];
    out->indexCount = head[2];
    out->vertices = reinterpret_cast<const PersonVertex*>(at);
    out->indices = reinterpret_cast<const uint32_t*>(at + size_t(head[1]) * sizeof(PersonVertex));
    return true;
}

}  // namespace vern
