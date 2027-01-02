// Joins equal corners of a mesh, makes its coarser versions, and puts
// everything in the order a graphics chip likes. Links with meshoptimizer
// (MIT licence, see README.md). Used by build.py.
//   simplify in.bin out.bin [care] [rough]
// care: how much bends and the picture count against a change of shape (1)
//       below 0.5 it may also drop small pieces and join seams in the picture
// rough: when too many separate pieces remain, let small ones go
// in:  corner count, version count, then for every version its share of the
//      triangles and the largest error allowed (metres); then the corners:
//      place 3, normal 3, picture 2, tangent 3, handedness, layer (12 floats)
// out: for every version: vertex count, index count, vertices, indices
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "meshoptimizer.h"

struct Corner { float place[3], normal[3], uv[2], tangent[3], hand, layer; };

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    FILE* f = fopen(argv[1], "rb");
    uint32_t head[2];
    if (!f || fread(head, 4, 2, f) != 2) return 1;
    std::vector<float> want(head[1] * 2);
    std::vector<Corner> all(head[0]);
    if (fread(want.data(), 4, want.size(), f) != want.size() || fread(all.data(), sizeof(Corner), all.size(), f) != all.size()) return 1;
    fclose(f);

    std::vector<uint32_t> remap(all.size());
    const size_t unique = meshopt_generateVertexRemap(remap.data(), nullptr, all.size(), all.data(), all.size(), sizeof(Corner));
    std::vector<uint32_t> index(all.size());
    std::vector<Corner> v(unique);
    meshopt_remapIndexBuffer(index.data(), nullptr, all.size(), remap.data());
    meshopt_remapVertexBuffer(v.data(), all.data(), all.size(), sizeof(Corner), remap.data());

    f = fopen(argv[2], "wb");
    const float scale = meshopt_simplifyScale(v[0].place, v.size(), sizeof(Corner));
    std::vector<uint32_t> from = index;
    for (uint32_t k = 0; k < head[1]; ++k) {
        std::vector<uint32_t> now = from;
        const size_t target = size_t(float(index.size() / 3) * want[k * 2]) * 3;
        if (want[k * 2] < 1) {
            const float care = argc > 3 ? float(atof(argv[3])) : 1, weights[5] = {0.6f * care, 0.6f * care, 0.6f * care, 0.4f * care, 0.4f * care};
            float error = 0;
            now.resize(meshopt_simplifyWithAttributes(now.data(), from.data(), from.size(), v[0].place, v.size(), sizeof(Corner), v[0].normal, sizeof(Corner), weights, 5, nullptr, target, want[k * 2 + 1] / scale, care < 0.5f ? meshopt_SimplifyPrune | meshopt_SimplifyPermissive : 0, &error));
            if (argc > 4 && now.size() > target * 5 / 4) {
                std::vector<uint32_t> rough(from.size());
                rough.resize(meshopt_simplifySloppy(rough.data(), from.data(), from.size(), v[0].place, v.size(), sizeof(Corner), target, want[k * 2 + 1] * 1.5f / scale, &error));
                if (rough.size() >= 36) now = rough;
            }
        }
        meshopt_optimizeVertexCache(now.data(), now.data(), now.size(), v.size());
        std::vector<Corner> out(v.size());
        std::vector<uint32_t> order = now;
        out.resize(meshopt_optimizeVertexFetch(out.data(), order.data(), order.size(), v.data(), v.size(), sizeof(Corner)));
        const uint32_t sizes[2] = {uint32_t(out.size()), uint32_t(order.size())};
        fwrite(sizes, 4, 2, f);
        fwrite(out.data(), sizeof(Corner), out.size(), f);
        fwrite(order.data(), 4, order.size(), f);
    }
    fclose(f);
}
