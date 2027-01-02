#include "gear.h"

#include <cstring>

extern "C" const unsigned char vern_gear[], vern_soldier[], vern_vehicles[];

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

bool loadVehicles(VehicleFile* out) {
    struct Head { uint32_t vertices, indices, part[kVehicleParts][2]; };
    uint32_t magic[2];
    std::memcpy(magic, vern_vehicles, sizeof(magic));
    if (magic[0] != 0x49484556u || magic[1] != uint32_t(kVehicles)) return false;
    const unsigned char* at = vern_vehicles + sizeof(magic);
    for (auto& vehicle : out->version)
        for (VehicleFile::Version& v : vehicle) {
            Head h;
            std::memcpy(&h, at, sizeof(h));
            at += sizeof(h);
            v.all = {out->indexCount, h.indices, int32_t(out->vertexCount), h.vertices};
            for (int p = 0; p < kVehicleParts; ++p) v.part[p] = {out->indexCount + h.part[p][0], h.part[p][1], int32_t(out->vertexCount), h.vertices};
            out->vertexCount += h.vertices;
            out->indexCount += h.indices;
        }
    out->vertices = reinterpret_cast<const GearVertex*>(at);  // all corners, then all triangles
    out->indices = reinterpret_cast<const uint32_t*>(at + size_t(out->vertexCount) * sizeof(GearVertex));
    return true;
}

}  // namespace vern
