#pragma once
#include <algorithm>
#include <cmath>

// Derived from HellyAI/LiquidGlass/src/Motion.h. The demo remains standalone.
// Lens geometry is expressed in fractions of the width of the owning track.
namespace glass::controls {
enum class Kind { Switch, Slider };
constexpr float End = .175f;
constexpr float Rail = .433f;
constexpr float clamp(float x, float lo = 0, float hi = 1) { return x < lo ? lo : (x > hi ? hi : x); }

struct Pose {
    float x{},w{},h{},value{},lift{},rim{};
    bool operator==(const Pose&) const=default;
};
struct Spring {
    float x = 0, v = 0;
    void reset(float target) { x = target; v = 0; }
    bool advance(float target, float hz, float damping, float dt);
};

struct Control {
    Kind kind;
    int selection = 1;
    float slider = .415f;
    Spring position{}, lift{}, rim{}, color{}, stretch{}, lead{};
    bool held = false, dragged = false;
    float downX = 0, target = 0, offset = 0, pressureX = 0, pressureY = 0;
    float age = 10, holdUntil = 0, startTravel = 0;
    float minDrag = 0;
    int initial = 1;
    float initialLevel = 0;
    explicit Control(Kind k);
    float destination() const;
    Pose pose() const;
    void press(float x, float y, float threshold);
    void move(float x, float y);
    void release(bool cancel = false);
    void change(float value, bool animate = true);
    bool advance(float dt, bool reduce);
};
} // namespace glass::controls
