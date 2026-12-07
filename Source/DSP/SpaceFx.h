// uChain - stereo space effects: doubler, tempo-synced delay, FDN reverb, look-ahead limiter
#pragma once

#include "DspBlocks.h"

namespace uchain::dsp
{
//==============================================================================
// Two short modulated delays panned L/R -> natural double-track width, low end stays mono.
class Doubler
{
public:
    void prepare (float sampleRate)
    {
        fs = sampleRate;
        dl.prepare ((int) (0.05f * fs));
        for (auto* f : { &hpL, &hpR }) f->setCutoff (fs, 280.0f);
        for (auto* f : { &lpL, &lpR }) f->setCutoff (fs, 8500.0f);
        incL = 2 * kPi * 0.31f / fs;
        incR = 2 * kPi * 0.23f / fs;
        reset();
    }

    void reset() noexcept
    {
        dl.reset(); hpL.reset(); hpR.reset(); lpL.reset(); lpR.reset();
        phL = 0; phR = 1.7f;
    }

    inline void process (float x, float amount, float& outL, float& outR) noexcept
    {
        dl.write (x);
        phL += incL; if (phL > 2 * kPi) phL -= 2 * kPi;
        phR += incR; if (phR > 2 * kPi) phR -= 2 * kPi;

        const float dL = (0.0135f + 0.0012f * std::sin (phL)) * fs;
        const float dR = (0.0190f + 0.0014f * std::sin (phR)) * fs;

        const float g = amount * 0.55f;
        outL = x + g * lpL.process (hpL.process (dl.read (dL)));
        outR = x + g * lpR.process (hpR.process (dl.read (dR)));
    }

private:
    float fs = 48000, phL = 0, phR = 0, incL = 0, incR = 0;
    DelayLine dl;
    OnePoleHP hpL, hpR;
    OnePoleLP lpL, lpR;
};

//==============================================================================
// Tempo-synced ping-pong / slap delay with filtered feedback (darker repeats).
class StereoDelay
{
public:
    void prepare (float sampleRate)
    {
        fs = sampleRate;
        dlL.prepare ((int) (2.6f * fs));
        dlR.prepare ((int) (2.6f * fs));
        timeCoef = tauCoef (0.08f, fs);
        reset();
    }

    void reset() noexcept
    {
        dlL.reset(); dlR.reset();
        for (auto* b : { &hpL, &hpR, &lpL, &lpR }) b->reset();
        curTime = -1;
    }

    void setParams (float timeSeconds, float feedback_, float hpHz, float lpHz, bool pingPong_) noexcept
    {
        targetTime = clampf (timeSeconds, 0.01f, 2.5f) * fs;
        if (curTime < 0) curTime = targetTime;
        feedback = clampf (feedback_, 0.0f, 0.75f);
        pingPong = pingPong_;
        if (differs (hpHz, hp) || differs (lpHz, lp))
        {
            hp = hpHz; lp = lpHz;
            hpL.setHighPass (fs, hp, 0.707f); hpR.setHighPass (fs, hp, 0.707f);
            lpL.setLowPass (fs, lp, 0.707f);  lpR.setLowPass (fs, lp, 0.707f);
        }
    }

    inline void process (float in, float& outL, float& outR) noexcept
    {
        curTime = targetTime + timeCoef * (curTime - targetTime);

        if (pingPong)
        {
            const float rL = dlL.read (curTime - 1.0f);
            const float rR = dlR.read (curTime - 1.0f);
            dlL.write (lpL.process (hpL.process (in + feedback * rR)));
            dlR.write (lpR.process (hpR.process (feedback * rL)));
            outL = rL; outR = rR;
        }
        else
        {
            // slap: same echo both sides, right side slightly later for width
            const float rL = dlL.read (curTime - 1.0f);
            const float rR = dlL.read (curTime - 1.0f + 0.007f * fs);
            dlL.write (lpL.process (hpL.process (in + feedback * rL)));
            dlR.write (0.0f);
            outL = rL; outR = rR;
        }
    }

private:
    float fs = 48000, targetTime = 0, curTime = -1, timeCoef = 0;
    float feedback = 0.3f, hp = -1, lp = -1;
    bool pingPong = true;
    DelayLine dlL, dlR;
    Biquad hpL, hpR, lpL, lpR;
};

//==============================================================================
// 8-line feedback delay network reverb (Householder matrix) with damping + diffusion.
class FdnReverb
{
public:
    static constexpr int N = 8;

    void prepare (float sampleRate)
    {
        fs = sampleRate;
        for (auto& l : lines) l.prepare ((int) (0.12f * 1.6f * fs) + 8);
        preDelay.prepare ((int) (0.12f * fs));
        const float apMs[4] = { 1.3f, 2.1f, 3.7f, 5.3f };
        for (int i = 0; i < 4; ++i) diff[(size_t) i].prepare ((int) (apMs[i] * 0.001f * fs), 0.62f);
        inHp.setHighPass (fs, 220.0f, 0.707f);
        inLp.setLowPass (fs, 8000.0f, 0.707f);
        rt = size = damp = pre = -1;
        setParams (1.2f, 1.0f, 7000.0f, 0.025f);
        reset();
    }

    void reset() noexcept
    {
        for (auto& l : lines) l.reset();
        for (auto& d : diff) d.reset();
        for (auto& z : lp) z.reset();
        preDelay.reset(); inHp.reset(); inLp.reset();
    }

    void setParams (float rt60, float size_, float dampHz, float preDelaySec) noexcept
    {
        if (! (differs (rt60, rt) || differs (size_, size) || differs (dampHz, damp) || differs (preDelaySec, pre))) return;
        rt = rt60; size = size_; damp = dampHz; pre = preDelaySec;

        static constexpr float baseMs[N] = { 31.1f, 37.3f, 41.9f, 47.3f, 53.9f, 61.1f, 67.3f, 73.7f };
        for (int i = 0; i < N; ++i)
        {
            len[(size_t) i] = std::max (8, (int) (baseMs[i] * clampf (size, 0.4f, 1.6f) * 0.001f * fs));
            gains[(size_t) i] = std::pow (10.0f, -3.0f * (float) len[(size_t) i] / (std::max (0.1f, rt) * fs));
            lp[(size_t) i].setCutoff (fs, damp);
        }
        preSamples = clampf (pre, 0.0f, 0.11f) * fs;
    }

    inline void process (float in, float& outL, float& outR) noexcept
    {
        preDelay.write (inLp.process (inHp.process (in)));
        float x = preDelay.read (preSamples);
        for (auto& d : diff) x = d.process (x);

        std::array<float, N> v;
        float sum = 0;
        for (int i = 0; i < N; ++i)
        {
            v[(size_t) i] = lp[(size_t) i].process (lines[(size_t) i].readInt (len[(size_t) i] - 1)) * gains[(size_t) i];
            sum += v[(size_t) i];
        }
        const float k = 2.0f / N * sum;
        float l = 0, r = 0;
        for (int i = 0; i < N; ++i)
        {
            const float sign = (i & 2) ? -1.0f : 1.0f;
            lines[(size_t) i].write (v[(size_t) i] - k + x * sign * 0.35f);
            if (i & 1) r += v[(size_t) i] * sign; else l += v[(size_t) i] * sign;
        }
        outL = l * 0.5f;
        outR = r * 0.5f;
    }

private:
    float fs = 48000, rt = -1, size = -1, damp = -1, pre = -1, preSamples = 0;
    std::array<DelayLine, N> lines;
    std::array<int, N> len {};
    std::array<float, N> gains {};
    std::array<OnePoleLP, N> lp;
    std::array<AllPass, 4> diff;
    DelayLine preDelay;
    Biquad inHp, inLp;
};

//==============================================================================
// Stereo-linked look-ahead peak limiter (min-hold + release + box smoothing => no overshoot).
class Limiter
{
public:
    void prepare (float sampleRate)
    {
        fs = sampleRate;
        look = std::max (8, (int) std::round (0.0015f * fs));
        dL.prepare (look + 4); dR.prepare (look + 4);
        reqBuf.assign ((size_t) look, 1.0f);
        boxBuf.assign ((size_t) look, 1.0f);
        relCoef = tauCoef (0.080f, fs);
        reset();
    }

    void reset() noexcept
    {
        dL.reset(); dR.reset();
        std::fill (reqBuf.begin(), reqBuf.end(), 1.0f);
        std::fill (boxBuf.begin(), boxBuf.end(), 1.0f);
        pos = 0; rel = 1.0f; boxSum = (double) look; grDb = 0;
    }

    int getLatency() const noexcept { return look - 1; }

    void setCeilingDb (float db) noexcept { ceiling = dbToGain (db); }

    inline void process (float& l, float& r, bool enabled) noexcept
    {
        dL.write (l); dR.write (r);

        const float peak = std::max (std::abs (l), std::abs (r));
        const float req = (enabled && peak > ceiling) ? ceiling / peak : 1.0f;
        reqBuf[(size_t) pos] = req;

        float hold = 1.0f;
        for (float v : reqBuf) hold = std::min (hold, v);

        rel = (hold < rel) ? hold : hold + relCoef * (rel - hold);

        boxSum += (double) rel - (double) boxBuf[(size_t) pos];
        boxBuf[(size_t) pos] = rel;
        if (++pos >= look) { pos = 0; recomputeSum(); }

        const float g = (float) (boxSum / (double) look);
        l = dL.readInt (look - 1) * g;
        r = dR.readInt (look - 1) * g;

        if (enabled)
        {
            l = clampf (l, -ceiling, ceiling);
            r = clampf (r, -ceiling, ceiling);
        }
        grDb = gainToDb (g);
    }

    float getGrDb() const noexcept { return grDb; }

private:
    float fs = 48000, ceiling = 0.891f, relCoef = 0, rel = 1, grDb = 0;
    int look = 64, pos = 0;
    double boxSum = 64;
    std::vector<float> reqBuf, boxBuf;
    DelayLine dL, dR;

    void recomputeSum() noexcept
    {
        double s = 0;
        for (float v : boxBuf) s += v;
        boxSum = s;
    }
};

} // namespace uchain::dsp
