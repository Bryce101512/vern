// The displays in vehicles. Their pictures are on the models (tools/gear/screens.py); what changes
// is written over them here: numbers, and on every map the place where you are.
#pragma once

#include <algorithm>
#include <string>

#include "../render/draw_list.h"
#include "../render/text.h"

namespace vern {

struct Display {
    Vec3 middle, right, up;  // in the space of whatever it is fitted to
    float wide, high;
    // A place on it: across from left to right and down from the top, both 0 to 1. A hair in front of the glass.
    Vec3 at(float across, float down) const { return middle + right * ((across - 0.5f) * wide) + up * ((0.5f - down) * high) + cross(right, up) * 0.0012f; }
};

inline constexpr float kScreenShine = 1.0f / 6;  // for a display that is a part of a vehicle (CarDraw::shine)
inline constexpr Paint kScreenText{0.72f, 0.84f, 0.90f, Material::Glow}, kScreenDim{0.15f, 0.24f, 0.31f, Material::Glow}, kScreenGood{0.07f, 0.62f, 0.20f, Material::Glow}, kScreenWarn{0.95f, 0.36f, 0.03f, Material::Glow}, kScreenAlarm{0.95f, 0.05f, 0.03f, Material::Glow};

// The look of every screen in the game: almost black glass, flat buttons, a thin line of colour.
inline constexpr Paint kScreenBack{0.007f, 0.010f, 0.015f, Material::Glow}, kScreenKey{0.026f, 0.034f, 0.046f, Material::Glow}, kScreenCase{0.020f, 0.021f, 0.023f};

// A flat rectangle on a screen: its middle and half its sides.
inline void fill(DrawList& out, Vec3 middle, Vec3 x, Vec3 y, Paint p) { out.add(Shape::Cube, middle, x, y, normalize(cross(x, y)) * 0.0004f, p); }

// A button with a line of its colour down the left. `lit` from 0 to 1: pressed, or the one chosen now.
inline void drawKey(DrawList& out, Vec3 middle, Vec3 x, Vec3 y, Paint color, float lit, float line) {
    const float most = std::max({color.r, color.g, color.b, 0.001f});
    const Paint bright{color.r / most * 0.80f, color.g / most * 0.80f, color.b / most * 0.80f, Material::Glow};
    const auto toward = [&](float from, float to) { return mixf(from, to, lit); };
    fill(out, middle, x, y, {toward(kScreenKey.r, bright.r * 0.45f), toward(kScreenKey.g, bright.g * 0.45f), toward(kScreenKey.b, bright.b * 0.45f), Material::Glow});
    if (line > 0) fill(out, middle - x * (1 - line / length(x)) + normalize(cross(x, y)) * 0.0005f, normalize(x) * line, y, bright);
}

// The middle and width of the city on every map: MAP in tools/gear/screens.py.
inline constexpr float kMapX = 60, kMapZ = -130, kMapAcross = 800;

// Words on a display; `across` is their middle.
inline void write(DrawList& out, const Display& d, const std::string& text, float across, float down, float height, Paint paint) { drawText(out, text, d.at(across, down), d.right, d.up, height, paint); }

// The title of a map, and an arrow where you are, pointing where you are heading. Outside the map it waits at the edge.
inline void drawYouAreHere(DrawList& out, const Display& map, Vec3 where, float yaw) {
    const float title = map.high * 0.066f;
    write(out, map, "RAVEN CITY", 0.03f + 0.5f * textWidth("RAVEN CITY", title) / map.wide, 0.057f, title, kScreenText);
    write(out, map, std::string("N ") + kUp, 0.93f, 0.057f, title, kScreenText);
    const float u = clampf(0.5f + (where.x - kMapX) / kMapAcross, 0.02f, 0.98f), v = clampf(0.5f + (where.z - kMapZ) / kMapAcross * map.wide / map.high, 0.16f, 0.96f);
    const float c = std::cos(yaw), s = std::sin(yaw);
    const Vec3 up = map.up * c - map.right * s, right = map.right * c + map.up * s;
    drawText(out, std::string(1, kSpot), map.at(u, v) - cross(map.right, map.up) * 0.0003f, map.right, map.up, map.high * 0.085f, {0.01f, 0.03f, 0.05f, Material::Glow});
    drawText(out, std::string(1, kPointer), map.at(u, v), right, up, map.high * 0.062f, {0.10f, 0.75f, 0.95f, Material::Glow});
}

}  // namespace vern
