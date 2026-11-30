#pragma once
// LED colour logic, host-testable. Colours follow Aurora's language:
// green = input signal, blue = clean/default state, purple = hot.
#include "dsp.h"

namespace heat {

struct Rgb { float r, g, b; };

/** Ring colour: green when clean, shifting through blue to purple as clipping increases. */
inline Rgb ringColour(float clipAmount)
{
    float c = clampf(clipAmount * 3.f, 0.f, 1.f);
    if (c < 0.5f)
    {
        float t = c * 2.f;  // green -> blue
        return {0.f, 1.f - t, t};
    }
    float t = (c - 0.5f) * 2.f;  // blue -> purple
    return {0.6f * t, 0.f, 1.f};
}

/** Brightness (0..1) of ring LED i (0..5) for a signal level (0..1); acts as a 6-segment meter. */
inline float meterBrightness(int i, float level)
{
    float pos = clampf(level, 0.f, 1.f) * 6.f;
    return clampf(pos - static_cast<float>(i), 0.f, 1.f);
}

}  // namespace heat
