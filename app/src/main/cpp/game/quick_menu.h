// A small panel that the menu button opens in front of you, pressed with a fingertip.
#pragma once

#include <string>
#include <vector>

#include "../core/math.h"
#include "../render/draw_list.h"

namespace vern {

enum class MenuChoice : uint8_t { None, RespawnMe, RespawnHelicopter, RespawnTank, StartMatch, EndMatch, SwitchTeam, BotsOn, BotsOff, SpawnBase, Spawn1, Spawn2, Spawn3, NextHour, GunParts, PartsDone, Part0 };  // Part0 and on: one for each GunPart

struct MenuItem {
    MenuChoice choice = MenuChoice::None;
    std::string label;
    Paint color;
    bool lit = false;  // the one chosen now
};

class QuickMenu {
public:
    // Everything here is in tracking space, so the panel stays with you when you walk or fly.
    void toggle(Pose head);
    void show(Pose head) { if (!open_) toggle(head); closing_ = -1; words_.clear(); }
    bool open() const { return open_; }
    void close() { open_ = false; }
    void setItems(std::string title, std::vector<MenuItem> items) { title_ = std::move(title); items_ = std::move(items); pressed_.resize(items_.size()); }
    void say(std::string words) { words_ = std::move(words); closing_ = 2.2f; }  // then it closes by itself
    MenuChoice update(const Vec3 fingertips[2], const bool usable[2], float dt, int* hand);
    void draw(DrawList& out, Pose rig) const;

    int count() const { return int(items_.size()); }
    const MenuItem& item(int i) const { return items_[size_t(i)]; }
    Vec3 centerOf(int index) const;  // on the face of the button
    Vec3 facing() const { return rotate(place_.rotation, {0, 0, 1}); }

private:
    float rowY(int i) const { return (float(items_.size() - 1) * 0.5f - float(i)) * 0.066f - 0.012f; }
    bool open_ = false, inside_[2] = {true, true};
    Pose place_;
    std::vector<MenuItem> items_;
    std::vector<float> pressed_;
    float age_ = 0, closing_ = -1;
    std::string title_, words_;
};

}  // namespace vern
