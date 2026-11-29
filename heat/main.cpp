/** heat
 *
 *  Amp-style stereo distortion for Aurora.
 *
 *  Knobs (each also has its CV input, summed with the knob):
 *    WARP        Drive
 *    TIME        Sustain (compression + release)
 *    BLUR        Character: overdrive -> fuzz (clip asymmetry)
 *    REFLECT     Cab tone: dark -> bright
 *    MIX         Dry/wet
 *    ATMOSPHERE  Octave-down layer
 *  Buttons:
 *    REVERSE     Toggle soft / hard clipping (also gate-input controllable)
 *    FREEZE      Hold for lead boost (more drive, full sustain); also gate input
 *  Shift layer (hold Shift, turn knob):
 *    Shift+MIX   Input level          Shift+WARP  Tight (pre-drive high-pass)
 *    Shift+TIME  Noise gate threshold
 */
#include "aurora.h"
#include "dsp.h"
#include "controls.h"
#include "leds.h"

using namespace daisy;
using namespace aurora;

Hardware hw;

static heat::Engine      engine;
static heat::ShiftParam  inputLevel(0.5f), tight(0.3f), gate(0.1f);
static heat::Toggle      hardClip(false);

static float prime(int knob, int cv) { return heat::knobPlusCv(hw.GetKnobValue(knob), hw.GetCvValue(cv)); }

// Latest primary values, held while Shift is down so shifted edits don't move them.
static float vDrive = 0.5f, vSustain = 0.3f, vChar = 0.2f, vTone = 0.5f, vMix = 1.f, vSub = 0.f;

void AudioCallback(AudioHandle::InputBuffer in, AudioHandle::OutputBuffer out, size_t size)
{
    hw.ProcessAllControls();
    bool shift = hw.GetButton(SW_SHIFT).Pressed();

    inputLevel.update(shift, hw.GetKnobValue(KNOB_MIX));
    tight.update(shift, hw.GetKnobValue(KNOB_WARP));
    gate.update(shift, hw.GetKnobValue(KNOB_TIME));

    if (!shift)
    {
        vDrive   = prime(KNOB_WARP, CV_WARP);
        vSustain = prime(KNOB_TIME, CV_TIME);
        vChar    = prime(KNOB_BLUR, CV_BLUR);
        vTone    = prime(KNOB_REFLECT, CV_REFLECT);
        vMix     = prime(KNOB_MIX, CV_MIX);
        vSub     = prime(KNOB_ATMOSPHERE, CV_ATMOSPHERE);
    }

    bool revPressed = hw.GetButton(SW_REVERSE).Pressed() && !shift;
    hardClip.update(revPressed || hw.GetGateTrig(GATE_REVERSE));

    heat::Params p;
    p.drive = vDrive; p.sustain = vSustain; p.character = vChar; p.tone = vTone;
    p.mix = vMix; p.sub = vSub;
    p.inputGain = inputLevel.value(); p.tight = tight.value(); p.gate = gate.value();
    p.hard = hardClip.state();
    p.boost = hw.GetButton(SW_FREEZE).Pressed() || hw.GetGateState(GATE_FREEZE);
    engine.setParams(p);

    for (size_t i = 0; i < size; i++)
        engine.process(in[0][i], in[1][i], out[0][i], out[1][i]);
}

int main(void)
{
    hw.Init();
    engine.init(hw.AudioSampleRate());
    hw.StartAudio(AudioCallback);

    const Leds ring[6] = { LED_1, LED_2, LED_3, LED_4, LED_5, LED_6 };
    const Leds bot[3]  = { LED_BOT_1, LED_BOT_2, LED_BOT_3 };

    while (1)
    {
        hw.ClearLeds();

        // Ring: input meter, green when clean -> blue -> purple as the signal clips.
        float level = heat::clampf(engine.level() * 2.f, 0.f, 1.f);
        heat::Rgb c = heat::ringColour(engine.clipAmount());
        for (int i = 0; i < 6; i++)
        {
            float b = heat::meterBrightness(i, level);
            hw.SetLed(ring[i], c.r * b, c.g * b, c.b * b);
        }
        // Hard clipping engaged: reverse LED purple (soft = blue).
        if (hardClip.state()) hw.SetLed(LED_REVERSE, 0.6f, 0.f, 1.f);
        else                  hw.SetLed(LED_REVERSE, 0.f, 0.f, 0.4f);
        if (hw.GetButton(SW_FREEZE).Pressed() || hw.GetGateState(GATE_FREEZE))
            hw.SetLed(LED_FREEZE, 1.f, 1.f, 1.f);

        // Bottom LEDs: blue when the sub layer is on.
        if (engine.subActive())
            for (int i = 0; i < 3; i++) hw.SetLed(bot[i], 0.f, 0.f, 0.6f);

        hw.WriteLeds();
    }
}
