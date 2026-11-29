#pragma once
// Control mapping helpers: CV summing and Shift-layer parameters with
// pickup, so turning a knob with Shift held edits only the shifted value.
#include "dsp.h"

namespace heat {

/** Knob plus CV, clamped to 0..1. */
inline float knobPlusCv(float knob, float cv) { return clampf(knob + cv, 0.f, 1.f); }

/**
 * A parameter that is edited by turning a knob while Shift is held.
 * It keeps its value when Shift is released and ignores the knob until the
 * knob has moved away from where it was when Shift went down.
 */
class ShiftParam
{
  public:
    explicit ShiftParam(float initial = 0.5f) : value_(initial) {}

    void update(bool shiftHeld, float knob)
    {
        if (shiftHeld && !wasHeld_)
        {
            anchor_ = knob;
            moved_ = false;
        }
        wasHeld_ = shiftHeld;
        if (!shiftHeld) return;
        if (!moved_ && std::fabs(knob - anchor_) > 0.03f) moved_ = true;
        if (moved_) value_ = knob;
    }

    float value() const { return value_; }

  private:
    float value_;
    float anchor_ = 0.f;
    bool  moved_ = false, wasHeld_ = false;
};

/** Rising-edge latch for a toggle button. */
class Toggle
{
  public:
    explicit Toggle(bool initial = false) : state_(initial) {}
    void update(bool pressed)
    {
        if (pressed && !prev_) state_ = !state_;
        prev_ = pressed;
    }
    bool state() const { return state_; }

  private:
    bool state_, prev_ = false;
};

}  // namespace heat
