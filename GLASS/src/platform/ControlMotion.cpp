#include "ControlMotion.h"
// Press, drag and release dynamics from HellyAI/LiquidGlass/src/Motion.cpp.
// Only the switch and slider are used in settings.
namespace glass::controls {
// Closed form solution of a damped spring. No frame-rate-dependent easing.
bool Spring::advance(float target, float hz, float damping, float dt) {
    const float w = 6.283185307f * hz;
    const float a = w * damping;
    const float b = w * std::sqrt(std::max(.0001f, 1-damping*damping));
    const float delta = x - target;
    float e = std::exp(-a * dt), c = std::cos(b * dt), s = std::sin(b * dt) / b;
    float next = target + e * (delta * c + (v + a * delta) * s);
    v = e * (v * c - (a*v + w*w*delta) * s);
    x = next;
    if (std::abs(v) < .0008f && std::abs(x-target) < .00003f) {
        reset(target);
        return false;
    }
    return true;
}

static float softLimit(float x, float bound, float extra) {
    float over = std::abs(x) - bound;
    if (over <= 0) return x;
    return std::copysign(bound + extra * (1 - std::exp(-over / extra)), x);
}

Control::Control(Kind k) : kind(k) {
    target = destination();
    position.reset(target);
    color.reset(float(selection));
}

float Control::destination() const {
    if (kind == Kind::Switch) return selection ? End : -End;
    return (slider*2-1)*Rail;
}
Pose Control::pose() const {
    const float l = clamp(lift.x,0.f,1.08f);
    const float u = clamp(stretch.x);
    const float x = position.x;
    const float edge = clamp(rim.x);
    if (kind == Kind::Switch) {
        float optics = lift.v<0 ? l*clamp((l-.11f)/.17f) : l;
        return { x, .579f+.363f*l+.009f*u, .3733f+.249f*l-.004f*u,
                 clamp(color.x), clamp(optics), edge };
    }
    return { x, .1305f+.03f*l+.055f*u, .085f+.050f*l-.030f*u,
             clamp(x+lead.x,-.486f,.486f),clamp(l),edge };
}

void Control::press(float x, float y, float threshold) {
    held = true; dragged = false;
    age = holdUntil = startTravel = 0;
    downX = pressureX = x; pressureY = y;
    initial = selection;
    initialLevel = slider;
    minDrag = std::min(threshold,.033f);
    target = destination();
    offset = x-position.x;
    if (kind == Kind::Slider && std::abs(offset) > pose().w*.5f) {
        offset = 0;
        slider = clamp(.5f+x/(2*Rail));
        target = destination();
    }
}
void Control::move(float x, float y) {
    if (!held) return;
    if (std::abs(x-downX) > minDrag) dragged = true;
    pressureX = x; pressureY = y;
    if (!dragged) return;
    if (kind == Kind::Switch) {
        target = softLimit(x-offset,End,.04f);
    } else if (kind == Kind::Slider) {
        target = softLimit(x-offset,Rail,.018f);
        slider = clamp(.5f+target/(2*Rail));
    }
}
void Control::release(bool cancel) {
    if (!held) return;
    held = false;
    if (cancel) {
        selection = initial;
        slider = initialLevel;
        holdUntil = startTravel = 0;
    } else if (kind == Kind::Switch) {
        selection = dragged ? int(target >= 0) : 1-initial;
        startTravel = dragged ? 0.f : .107f;
        holdUntil = dragged ? std::max(.122f,age+.027f) : std::max(.214f,age+.105f);
    } else {
        holdUntil = .092f;
    }
    if (dragged) {
        startTravel = 0;
        position.v = clamp(position.v,-1.7f,1.7f);
    }
    if (age >= startTravel) target = destination();
}

void Control::change(float value, bool animate) {
    held = dragged = false;
    if (kind == Kind::Slider) slider = clamp(value);
    else selection = int(clamp(value));
    age = 0;
    startTravel = !animate ? 0.f : kind == Kind::Switch ? .107f : 0.f;
    if (!startTravel) target = destination();
    holdUntil = animate ? (kind == Kind::Switch ? .214f : .13f) : 0;
    pressureX = target; pressureY = 0;
}
bool Control::advance(float dt, bool reduce) {
    age = std::min(age+dt,10.f);
    if (!held && (age>=startTravel || reduce)) target = destination();
    bool active = held || age < holdUntil;
    float tint = kind==Kind::Switch && held && dragged ? clamp(.5f+target/(2*End))
                 : kind==Kind::Switch && age<startTravel ? float(target>0) : float(selection);
    if (reduce) {
        position.reset(target); color.reset(kind==Kind::Switch ? float(selection) : tint);
        lift.reset(held ? .56f : 0); rim.reset(held ? 1.f : 0);
        stretch.reset(0); lead.reset(0);
        return false;
    }
    const bool direct = held && dragged;
    const bool toggle = kind==Kind::Switch;
    const bool lit = active || (toggle && holdUntil>0 && age<holdUntil+.29f);
    bool moving = !held && lit;
    float hz = direct ? 17.f : toggle ? (dragged ? 3.85f : 1.813f) : 6.2f;
    float damping = direct ? .84f : toggle ? .653f : .84f;
    moving |= position.advance(target,hz,damping,dt);
    float bound = toggle ? .232f : .456f;
    if (std::abs(position.x)>bound) position.reset(std::copysign(bound,position.x));
    if (toggle) {
        moving |= lift.advance(active ? 1.f : 0.f,active ? 3.73f : 2.39f,active ? .80f : .996f,dt);
    } else {
        moving |= lift.advance(active ? 1.f : 0.f,active ? 5.9f : 5.2f,active ? .81f : .924f,dt);
    }
    moving |= rim.advance(lit ? 1.f : 0.f,lit ? 9.f : 1.86f,.746f,dt);
    moving |= color.advance(tint,direct ? 7.f : 2.26f,.919f,dt);
    // The width reacts to speed, then the short axis follows it back to rest.
    float distortion = clamp(std::abs(position.v) * .68f);
    moving |= stretch.advance(distortion * clamp(lift.x),5.5f,.64f,dt);
    moving |= lead.advance(clamp(position.v*.015f,-.020f,.020f)*clamp(lift.x),7.5f,.83f,dt);
    return moving;
}
} // namespace glass::controls
