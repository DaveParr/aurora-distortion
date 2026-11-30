#pragma once
// Heat: stereo amp-style distortion DSP. Header-only, no Daisy dependencies,
// so it can be unit-tested on the host.
#include <cmath>

namespace heat {

constexpr float kPi = 3.14159265358979f;

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

/** Exponential map: t=0 -> lo, t=1 -> hi. */
inline float expMap(float t, float lo, float hi) { return lo * std::pow(hi / lo, clampf(t, 0.f, 1.f)); }

struct OnePole
{
    float a = 0.f, z = 0.f;
    void  setCutoff(float fc, float sr) { a = 1.f - std::exp(-2.f * kPi * fc / sr); }
    float lp(float x) { z += a * (x - z); return z; }
    float hp(float x) { return x - lp(x); }
    void  reset() { z = 0.f; }
};

/** Smooth saturator, approximates tanh. Output is bounded to [-1, 1]. */
inline float softClip(float x)
{
    if (x >= 3.f)  return 1.f;
    if (x <= -3.f) return -1.f;
    return x * (27.f + x * x) / (27.f + 9.f * x * x);
}

/** Diode-ish hard clip: linear up to a knee, then a short rounded shoulder. */
inline float hardClip(float x)
{
    const float knee = 0.6f;
    float a = std::fabs(x);
    if (a <= knee) return x;
    float over = (a - knee) / (1.f - knee);
    float y = knee + (1.f - knee) * softClip(over * 3.f);
    return x < 0.f ? -y : y;
}

/**
 * Asymmetric clipper. `asym` (0..1) adds a DC bias before clipping, which
 * adds even harmonics (fuzzier, more octave-y) and is removed afterwards.
 */
inline float clipStage(float x, bool hard, float asym)
{
    float bias = asym * 0.5f;
    float y = hard ? hardClip(x + bias) : softClip(x + bias);
    float y0 = hard ? hardClip(bias) : softClip(bias);
    return y - y0;
}

/** User-facing parameters, all normalised 0..1 unless noted. */
struct Params
{
    float drive     = 0.5f;   // Warp
    float sustain   = 0.3f;   // Time: sustain amount (and faster release)
    float character = 0.2f;   // Blur: clip asymmetry (overdrive -> fuzz)
    float tone      = 0.5f;   // Reflect: cab brightness
    float mix       = 1.0f;   // Mix: dry/wet
    float sub       = 0.0f;   // Atmosphere: octave-down layer
    float inputGain = 0.5f;   // Shift+Mix: 0.5 = unity
    float tight     = 0.3f;   // Shift+Warp: pre-drive high-pass
    float gate      = 0.1f;   // Shift+Time: noise gate threshold
    bool  hard      = false;  // Reverse: soft/hard clip
    bool  boost     = false;  // Freeze: lead boost
};

inline float inputGainFromParam(float p) { return std::pow(2.f, 2.f * clampf(p, 0.f, 1.f) - 1.f); }
inline float driveGainFromParam(float p)  { return expMap(p, 1.f, 120.f); }

class Engine
{
  public:
    void init(float sampleRate)
    {
        sr_ = sampleRate;
        for (int c = 0; c < 2; c++)
        {
            ch_[c] = Channel{};
            ch_[c].outHp.setCutoff(60.f, sr_);
        }
        subLp_.setCutoff(180.f, sr_);
        subSmooth_.setCutoff(110.f, sr_);
        subEnv_ = 0.f;
        env_ = 0.f;
        gateGain_ = 0.f;
        clipAmt_ = 0.f;
        atk_ = 1.f - std::exp(-1.f / (0.001f * sr_));
    }

    void setParams(const Params &p)
    {
        p_ = p;
        inGain_ = inputGainFromParam(p.inputGain);
        float d = p.drive + (p.boost ? 0.15f : 0.f);
        drive_ = driveGainFromParam(clampf(d, 0.f, 1.f));
        // post-clip level compensation so loudness stays comparable across drive
        makeup_ = 1.f / std::sqrt(drive_) * (p.hard ? 1.1f : 1.3f);
        float sus = p.boost ? 1.f : p.sustain;
        susAmt_ = sus * 0.8f;
        rel_ = 1.f - std::exp(-1.f / (expMap(sus, 0.25f, 0.06f) * sr_));
        gateThresh_ = p.gate * 0.05f;
        float preHp = expMap(p.tight, 20.f, 400.f);
        float cab = expMap(p.tone, 1200.f, 9000.f);
        for (int c = 0; c < 2; c++)
        {
            ch_[c].preHp.setCutoff(preHp, sr_);
            for (int s = 0; s < 3; s++) ch_[c].cab[s].setCutoff(cab, sr_);
        }
    }

    void process(float inL, float inR, float &outL, float &outR)
    {
        float xl = inL * inGain_;
        float xr = inR * inGain_;

        // --- level detection (linked) ---
        float lvl = std::fmax(std::fabs(xl), std::fabs(xr));
        env_ += (lvl > env_ ? atk_ : rel_) * (lvl - env_);

        // --- noise gate (smoothed, fast open / slower close) ---
        float gateTarget = env_ > gateThresh_ ? 1.f : 0.f;
        gateGain_ += (gateTarget > gateGain_ ? 0.05f : 0.002f) * (gateTarget - gateGain_);
        if (gateThresh_ <= 0.f) gateGain_ = 1.f;

        // --- sustain: push quiet tails up, capped ---
        float sustainGain = 1.f;
        if (susAmt_ > 0.f)
            sustainGain = clampf(std::pow(0.33f / (env_ + 0.03f), susAmt_), 1.f, 25.f);

        float g = drive_ * sustainGain * gateGain_;
        float wetL = shape(0, xl, g);
        float wetR = shape(1, xr, g);

        // --- sub-octave from mono sum of the dry input ---
        float sub = 0.f;
        if (p_.sub > 0.f)
        {
            sub = subOctave(0.5f * (xl + xr)) * p_.sub * 1.5f;
        }

        wetL += sub;
        wetR += sub;

        // --- mix + safety ---
        float oL = lerpf(inL, wetL, p_.mix);
        float oR = lerpf(inR, wetR, p_.mix);
        outL = softClip(oL);
        outR = softClip(oR);
    }

    /** Fraction (0..1) of recent signal that is being clipped. For LEDs. */
    float clipAmount() const { return clipAmt_; }
    float level() const { return env_; }
    bool  subActive() const { return p_.sub > 0.02f; }

  private:
    struct Channel
    {
        OnePole preHp, outHp;
        OnePole cab[3];
    };

    float shape(int c, float x, float g)
    {
        Channel &ch = ch_[c];
        float y = ch.preHp.hp(x) * g;
        float mag = std::fabs(y);
        clipAmt_ += 0.0005f * ((mag > 1.f ? 1.f : mag) - clipAmt_);
        y = clipStage(y, p_.hard, p_.character);
        y *= makeup_;
        for (int s = 0; s < 3; s++) y = ch.cab[s].lp(y);
        return ch.outHp.hp(y);
    }

    float subOctave(float x)
    {
        float lo = subLp_.lp(subLp_.lp(x));
        // Schmitt trigger on the low-passed signal, toggle on each rising edge
        if (!armed_ && lo < -0.005f) armed_ = true;
        if (armed_ && lo > 0.005f)
        {
            armed_ = false;
            flip_ = !flip_;
        }
        float e = std::fabs(lo);
        subEnv_ += (e > subEnv_ ? 0.01f : 0.0004f) * (e - subEnv_);
        float sq = flip_ ? 1.f : -1.f;
        return subSmooth_.lp(subSmooth_.lp(sq)) * clampf(subEnv_ * 6.f, 0.f, 1.f);
    }

    float  sr_ = 48000.f;
    Params p_;
    Channel ch_[2];
    OnePole subLp_, subSmooth_;
    bool   armed_ = false, flip_ = false;
    float  subEnv_ = 0.f, env_ = 0.f, gateGain_ = 0.f, clipAmt_ = 0.f;
    float  inGain_ = 1.f, drive_ = 1.f, makeup_ = 1.f, susAmt_ = 0.f, rel_ = 0.01f, atk_ = 0.02f;
    float  gateThresh_ = 0.f;
};

}  // namespace heat
