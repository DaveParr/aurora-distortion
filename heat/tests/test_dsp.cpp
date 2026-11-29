#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "../dsp.h"
#include <vector>

using namespace heat;
static const float kSr = 48000.f;

static std::vector<float> sine(float f, float amp, int n)
{
    std::vector<float> v(n);
    for (int i = 0; i < n; i++) v[i] = amp * std::sin(2.f * kPi * f * i / kSr);
    return v;
}

static float rms(const std::vector<float> &v, int from)
{
    double s = 0; int n = 0;
    for (size_t i = from; i < v.size(); i++) { s += v[i] * v[i]; n++; }
    return static_cast<float>(std::sqrt(s / n));
}

// Run a mono signal through the engine (both channels) and return the left output.
static std::vector<float> run(Engine &e, const std::vector<float> &in)
{
    std::vector<float> out(in.size());
    float r;
    for (size_t i = 0; i < in.size(); i++) e.process(in[i], in[i], out[i], r);
    return out;
}

// Magnitude of one frequency component (single-bin DFT).
static float bin(const std::vector<float> &v, float f, int from)
{
    double re = 0, im = 0; int n = 0;
    for (size_t i = from; i < v.size(); i++, n++)
    {
        double ph = 2.0 * kPi * f * i / kSr;
        re += v[i] * std::cos(ph); im += v[i] * std::sin(ph);
    }
    return static_cast<float>(2.0 * std::sqrt(re * re + im * im) / n);
}

TEST_CASE("clippers are bounded and odd-symmetric when asym=0")
{
    for (float x = -20.f; x <= 20.f; x += 0.37f)
    {
        CHECK(std::fabs(softClip(x)) <= 1.f);
        CHECK(std::fabs(hardClip(x)) <= 1.f);
        CHECK(clipStage(x, false, 0.f) == doctest::Approx(-clipStage(-x, false, 0.f)).epsilon(1e-5));
        CHECK(clipStage(x, true, 0.f) == doctest::Approx(-clipStage(-x, true, 0.f)).epsilon(1e-5));
    }
}

TEST_CASE("asymmetry adds even harmonics")
{
    auto in = sine(200.f, 0.5f, 48000);
    Engine a, b;
    Params p; p.drive = 0.8f; p.sustain = 0.f; p.tone = 1.f; p.gate = 0.f;
    a.init(kSr); b.init(kSr);
    p.character = 0.f; a.setParams(p);
    p.character = 1.f; b.setParams(p);
    float h2sym  = bin(run(a, in), 400.f, 24000);
    float h2asym = bin(run(b, in), 400.f, 24000);
    CHECK(h2asym > 4.f * h2sym);
}

TEST_CASE("more drive gives more harmonic content (3rd harmonic)")
{
    auto in = sine(200.f, 0.3f, 48000);
    Engine lo, hi;
    Params p; p.sustain = 0.f; p.gate = 0.f; p.tone = 1.f;
    lo.init(kSr); hi.init(kSr);
    p.drive = 0.1f; lo.setParams(p);
    p.drive = 0.9f; hi.setParams(p);
    float rLo = bin(run(lo, in), 600.f, 24000) / bin(run(lo, in), 200.f, 24000);
    float rHi = bin(run(hi, in), 600.f, 24000) / bin(run(hi, in), 200.f, 24000);
    CHECK(rHi > 3.f * rLo);
}

TEST_CASE("output is always bounded, even with hot input and max settings")
{
    Engine e; e.init(kSr);
    Params p; p.drive = 1.f; p.sustain = 1.f; p.sub = 1.f; p.inputGain = 1.f; p.boost = true; p.gate = 0.f;
    e.setParams(p);
    auto out = run(e, sine(110.f, 4.f, 48000));
    for (float s : out) CHECK(std::fabs(s) <= 1.f);
}

TEST_CASE("output level stays comparable across drive settings")
{
    auto in = sine(220.f, 0.4f, 48000);
    float lvl[2];
    for (int i = 0; i < 2; i++)
    {
        Engine e; e.init(kSr);
        Params p; p.sustain = 0.f; p.gate = 0.f; p.drive = i ? 0.9f : 0.2f;
        e.setParams(p);
        lvl[i] = rms(run(e, in), 24000);
    }
    CHECK(lvl[1] < 3.f * lvl[0]);
    CHECK(lvl[1] > 0.3f * lvl[0]);
}

TEST_CASE("cab filter: tone knob changes high frequency content")
{
    auto in = sine(4000.f, 0.3f, 48000);
    float lvl[2];
    for (int i = 0; i < 2; i++)
    {
        Engine e; e.init(kSr);
        Params p; p.sustain = 0.f; p.gate = 0.f; p.tone = i ? 1.f : 0.f;
        e.setParams(p);
        lvl[i] = rms(run(e, in), 24000);
    }
    CHECK(lvl[1] > 4.f * lvl[0]);
}

TEST_CASE("sustain keeps a decaying note louder")
{
    // exponentially decaying 220 Hz pluck
    std::vector<float> in(48000);
    for (int i = 0; i < 48000; i++)
        in[i] = 0.5f * std::exp(-i / 6000.f) * std::sin(2.f * kPi * 220.f * i / kSr);
    float tail[2];
    for (int i = 0; i < 2; i++)
    {
        Engine e; e.init(kSr);
        Params p; p.gate = 0.f; p.drive = 0.6f; p.sustain = i ? 1.f : 0.f;
        e.setParams(p);
        auto out = run(e, in);
        std::vector<float> t(out.begin() + 30000, out.begin() + 40000);
        tail[i] = rms(t, 0);
    }
    CHECK(tail[1] > 3.f * tail[0]);
}

TEST_CASE("noise gate silences signal below threshold, passes loud signal")
{
    Engine e; e.init(kSr);
    Params p; p.gate = 1.f; p.sustain = 0.f; p.drive = 0.8f;
    e.setParams(p);
    float quiet = rms(run(e, sine(220.f, 0.005f, 24000)), 12000);
    Engine f; f.init(kSr); f.setParams(p);
    float loud = rms(run(f, sine(220.f, 0.5f, 24000)), 12000);
    CHECK(quiet < 0.002f);
    CHECK(loud > 0.05f);
}

TEST_CASE("sub-octave: a 110 Hz input produces a 55 Hz component")
{
    auto in = sine(110.f, 0.5f, 96000);
    Engine off, on;
    Params p; p.drive = 0.f; p.sustain = 0.f; p.gate = 0.f; p.mix = 1.f;
    off.init(kSr); on.init(kSr);
    p.sub = 0.f; off.setParams(p);
    p.sub = 1.f; on.setParams(p);
    float a = bin(run(off, in), 55.f, 48000);
    float b = bin(run(on, in), 55.f, 48000);
    CHECK(b > 0.1f);
    CHECK(b > 5.f * a);
}

TEST_CASE("mix=0 passes the dry signal")
{
    Engine e; e.init(kSr);
    Params p; p.mix = 0.f; e.setParams(p);
    float l, r;
    e.process(0.3f, -0.2f, l, r);
    CHECK(l == doctest::Approx(softClip(0.3f)).epsilon(1e-5));
    CHECK(r == doctest::Approx(softClip(-0.2f)).epsilon(1e-5));
}

TEST_CASE("stereo channels stay independent for hard-panned input")
{
    Engine e; e.init(kSr);
    Params p; p.sub = 0.f; e.setParams(p);
    float l = 0, r = 0, maxR = 0;
    for (int i = 0; i < 4800; i++)
    {
        e.process(0.5f * std::sin(2.f * kPi * 220.f * i / kSr), 0.f, l, r);
        maxR = std::fmax(maxR, std::fabs(r));
    }
    CHECK(maxR < 1e-4f);
}
