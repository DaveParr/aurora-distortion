// Offline renderer: pushes synthetic pluck / bass / power-chord sources through
// the Heat engine and writes 16-bit stereo WAVs so the voicing can be auditioned
// without hardware. Usage: render <outdir>
#include "../dsp.h"
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
using namespace heat;
static const float SR = 48000.f;

static void writeWav(const std::string &path, const std::vector<float> &l, const std::vector<float> &r)
{
    FILE *f = fopen(path.c_str(), "wb");
    uint32_t n = l.size(), dataLen = n * 4, riff = 36 + dataLen, sr = 48000, br = sr * 4, fmtLen = 16;
    uint16_t pcm = 1, ch = 2, ba = 4, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    fwrite(&fmtLen, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f);
    fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&dataLen, 4, 1, f);
    for (uint32_t i = 0; i < n; i++)
    {
        int16_t a = (int16_t)(clampf(l[i], -1.f, 1.f) * 32000), b = (int16_t)(clampf(r[i], -1.f, 1.f) * 32000);
        fwrite(&a, 2, 1, f); fwrite(&b, 2, 1, f);
    }
    fclose(f);
}

static float saw(float &ph, float f) { ph += f / SR; if (ph >= 1.f) ph -= 1.f; return 2.f * ph - 1.f; }

// Karplus-Strong pluck
static std::vector<float> pluck(float f, float secs)
{
    int n = (int)(secs * SR), len = (int)(SR / f);
    std::vector<float> buf(len), out(n);
    unsigned s = 12345;
    for (auto &b : buf) { s = s * 1664525u + 1013904223u; b = ((s >> 8) & 0xffff) / 32768.f - 1.f; }
    int p = 0; float prev = 0.f;
    for (int i = 0; i < n; i++)
    {
        float y = 0.5f * (buf[p] + prev) * 0.998f;
        prev = buf[p]; buf[p] = y; p = (p + 1) % len; out[i] = y * 0.6f;
    }
    return out;
}

static void render(const std::string &path, const std::vector<float> &src, const Params &p)
{
    Engine e; e.init(SR); e.setParams(p);
    std::vector<float> l(src.size()), r(src.size());
    for (size_t i = 0; i < src.size(); i++) e.process(src[i], src[i], l[i], r[i]);
    writeWav(path, l, r);
}

int main(int argc, char **argv)
{
    std::string d = argc > 1 ? argv[1] : ".";
    // 1: Surface-style pluck, plucked E3 A3 D4 with sustain
    std::vector<float> pl;
    for (float f : {164.8f, 220.f, 293.7f, 329.6f}) { auto n = pluck(f, 1.2f); pl.insert(pl.end(), n.begin(), n.end()); }
    Params a; a.drive = 0.65f; a.sustain = 0.6f; a.character = 0.1f; a.tone = 0.45f; a.gate = 0.15f; a.tight = 0.35f;
    render(d + "/1_pluck_lead.wav", pl, a);
    // 2: bass line, saw through hard clip with sub
    std::vector<float> bs; float ph = 0.f;
    for (float f : {41.2f, 41.2f, 49.f, 55.f, 41.2f, 61.7f, 55.f, 49.f})
        for (int i = 0; i < (int)(0.3f * SR); i++) { float env = std::exp(-i / (0.25f * SR)); bs.push_back(0.5f * saw(ph, f) * env); }
    Params b; b.drive = 0.55f; b.sustain = 0.2f; b.character = 0.5f; b.tone = 0.3f; b.sub = 0.5f; b.hard = true; b.gate = 0.f;
    render(d + "/2_growl_bass.wav", bs, b);
    // 3: power chords (root, fifth, octave), tight
    std::vector<float> pc; float p1 = 0, p2 = 0, p3 = 0;
    struct C { float r; } ch[] = {{82.4f}, {98.f}, {110.f}, {82.4f}};
    for (auto c : ch)
        for (int i = 0; i < (int)(0.9f * SR); i++) { float env = std::exp(-i / (0.6f * SR));
            pc.push_back(0.3f * env * (saw(p1, c.r) + saw(p2, c.r * 1.498f) + saw(p3, c.r * 2.f))); }
    Params c; c.drive = 0.7f; c.sustain = 0.35f; c.character = 0.1f; c.tone = 0.5f; c.tight = 0.6f; c.hard = false; c.gate = 0.f;
    render(d + "/3_power_chords.wav", pc, c);
}
