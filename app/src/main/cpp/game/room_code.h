// Six-digit room codes, and remembering the last one used.
#pragma once

#include <cstdint>
#include <string>

namespace vern {

inline constexpr uint32_t kRoomCodes = 1000000;  // 000000 to 999999

uint32_t randomRoomCode();
std::string roomText(uint32_t code);  // "482 193"

// The saved room, or a new random one if there is none.
uint32_t loadRoom(const std::string& folder);
void saveRoom(const std::string& folder, uint32_t code);

}  // namespace vern
