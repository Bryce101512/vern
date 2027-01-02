// Turns pictures into ASTC blocks, the texture format the Quest reads directly,
// and back into plain pixels for looking at them on a computer without it.
// Links with Arm's astc-encoder (see README.md). Used by vtex.py.
//   squeeze jobs.bin blocks.bin pixels.bin [quality]
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

#include "astcenc.h"

struct Job { int32_t width, height, kind, block; size_t in, out, size; };  // kind: 0 colour, 1 normal map, 2 numbers

int main(int argc, char** argv) {
    if (argc < 4) return 1;
    const float quality = argc > 4 ? float(atof(argv[4])) : ASTCENC_PRE_MEDIUM;
    FILE* f = fopen(argv[1], "rb");
    int32_t count = 0;
    if (!f || fread(&count, 4, 1, f) != 1) return 1;
    std::vector<Job> jobs(size_t(count), Job{});
    size_t pixels = 0, blocks = 0;
    for (Job& j : jobs) {
        int32_t h[4];
        if (fread(h, 4, 4, f) != 4) return 1;
        j = {h[0], h[1], h[2], h[3], pixels, blocks, 0};
        j.size = size_t((j.width + j.block - 1) / j.block) * size_t((j.height + j.block - 1) / j.block) * 16;
        pixels += size_t(j.width) * size_t(j.height) * 4;
        blocks += j.size;
    }
    std::vector<uint8_t> in(pixels), out(blocks), seen(pixels);
    if (fread(in.data(), 1, pixels, f) != pixels) return 1;
    fclose(f);

    std::atomic<size_t> next{0};
    std::atomic<bool> failed{false};
    const auto work = [&] {
        for (size_t i; (i = next.fetch_add(1)) < jobs.size();) {
            const Job& j = jobs[i];
            astcenc_config config{};
            const astcenc_profile profile = j.kind == 0 ? ASTCENC_PRF_LDR_SRGB : ASTCENC_PRF_LDR;
            const unsigned flags = j.kind == 1 ? ASTCENC_FLG_MAP_NORMAL : 0;
            astcenc_context* context = nullptr;
            if (astcenc_config_init(profile, unsigned(j.block), unsigned(j.block), 1, quality, flags, &config) != ASTCENC_SUCCESS ||
                astcenc_context_alloc(&config, 1, &context, nullptr) != ASTCENC_SUCCESS) { failed = true; return; }
            void* slice = in.data() + j.in;
            astcenc_image image{unsigned(j.width), unsigned(j.height), 1, ASTCENC_TYPE_U8, &slice};
            const astcenc_swizzle two{ASTCENC_SWZ_R, ASTCENC_SWZ_R, ASTCENC_SWZ_R, ASTCENC_SWZ_G}, four{ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A};
            if (astcenc_compress_image(context, &image, j.kind == 1 ? &two : &four, out.data() + j.out, j.size, 0) != ASTCENC_SUCCESS) failed = true;
            void* back = seen.data() + j.in;
            astcenc_image view{unsigned(j.width), unsigned(j.height), 1, ASTCENC_TYPE_U8, &back};
            if (astcenc_decompress_image(context, out.data() + j.out, j.size, &view, &four, 0) != ASTCENC_SUCCESS) failed = true;
            astcenc_context_free(context);
        }
    };
    std::vector<std::thread> crew;
    for (unsigned t = 0; t < std::thread::hardware_concurrency(); ++t) crew.emplace_back(work);
    for (std::thread& t : crew) t.join();
    if (failed) return 1;
    f = fopen(argv[2], "wb"); fwrite(out.data(), 1, out.size(), f); fclose(f);
    f = fopen(argv[3], "wb"); fwrite(seen.data(), 1, seen.size(), f); fclose(f);
    return 0;
}
