#include "room_code.h"

#include <cstdio>
#include <random>

namespace vern {

uint32_t randomRoomCode() {
    std::random_device device;
    return std::uniform_int_distribution<uint32_t>(0, kRoomCodes - 1)(device);
}

std::string roomText(uint32_t code) {
    char text[16];
    std::snprintf(text, sizeof(text), "%03u %03u", code / 1000 % 1000, code % 1000);
    return text;
}

uint32_t loadRoom(const std::string& folder) {
    uint32_t code = kRoomCodes;
    if (FILE* f = std::fopen((folder + "/room.txt").c_str(), "r")) {
        if (std::fscanf(f, "%u", &code) != 1) code = kRoomCodes;
        std::fclose(f);
    }
    if (code < kRoomCodes) return code;
    code = randomRoomCode();
    saveRoom(folder, code);
    return code;
}

void saveRoom(const std::string& folder, uint32_t code) {
    if (FILE* f = std::fopen((folder + "/room.txt").c_str(), "w")) {
        std::fprintf(f, "%u\n", code);
        std::fclose(f);
    }
}

}  // namespace vern
