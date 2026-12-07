// uChain - DSP building blocks (no external dependencies)
// Biquads, envelopes, delay lines, oversampler, dynamics, saturation, delay, reverb, limiter.
#pragma once

#include <cmath>
#include <vector>
#include <array>
#include <algorithm>
#include <cstdint>

namespace uchain::dsp
{
constexpr float kPi = 3.14159265358979323846f;
constexpr double kPiD = 3.14159265358979323846;

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float powToDb (float p) noexcept { return 10.0f * std::log10 (std::max (p, 1.0e-18f)); }

// one-pole coefficient for a time constant in seconds
inline float tauCoef (float seconds, float fs) noexcept
{
    if (seconds <= 0.0f) return 0.0f;
    return std::exp (-1.0f / (seconds * fs));
}

inline float clampf (float v, float lo, float hi) noexcept { return std::min (hi, std::max (lo, v)); }

// "has this setting changed?" without exact float comparison
inline bool differs (float a, float b) noexcept { return std::abs (a - b) > 1.0e-6f * std::max (1.0f, std::abs (b)); }

//==============================================================================
// RBJ biquad, transposed direct form II
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1 = 0, z2 = 0;

    void reset() noexcept { z1 = z2 = 0; }

    inline float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void setIdentity() noexcept { b0 = 1; b1 = b2 = a1 = a2 = 0; }

    static float safeFreq (float f, float fs) noexcept { return clampf (f, 10.0f, 0.45f * fs); }

    void normalise (float a0, float nb0, float nb1, float nb2, float na1, float na2) noexcept
    {
        const float inv = 1.0f / a0;
        b0 = nb0 * inv; b1 = nb1 * inv; b2 = nb2 * inv; a1 = na1 * inv; a2 = na2 * inv;
    }

    void setLowPass (float fs, float f, float q) noexcept
    {
        const float w = 2 * kPi * safeFreq (f, fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        normalise (1 + al, (1 - c) * 0.5f, 1 - c, (1 - c) * 0.5f, -2 * c, 1 - al);
    }

    void setHighPass (float fs, float f, float q) noexcept
    {
        const float w = 2 * kPi * safeFreq (f, fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        normalise (1 + al, (1 + c) * 0.5f, -(1 + c), (1 + c) * 0.5f, -2 * c, 1 - al);
    }

    // constant 0 dB peak gain band-pass
    void setBandPass (float fs, float f, float q) noexcept
    {
        const float w = 2 * kPi * safeFreq (f, fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        normalise (1 + al, al, 0, -al, -2 * c, 1 - al);
    }

    void setPeak (float fs, float f, float q, float gainDb) noexcept
    {
        if (std::abs (gainDb) < 0.01f) { setIdentity(); return; }
        const float A = std::pow (10.0f, gainDb / 40.0f);
        const float w = 2 * kPi * safeFreq (f, fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        normalise (1 + al / A, 1 + al * A, -2 * c, 1 - al * A, -2 * c, 1 - al / A);
    }

    void setLowShelf (float fs, float f, float q, float gainDb) noexcept
    {
        if (std::abs (gainDb) < 0.01f) { setIdentity(); return; }
        const float A = std::pow (10.0f, gainDb / 40.0f), sA = std::sqrt (A);
        const float w = 2 * kPi * safeFreq (f, fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        normalise ((A + 1) + (A - 1) * c + 2 * sA * al,
                   A * ((A + 1) - (A - 1) * c + 2 * sA * al),
                   2 * A * ((A - 1) - (A + 1) * c),
                   A * ((A + 1) - (A - 1) * c - 2 * sA * al),
                   -2 * ((A - 1) + (A + 1) * c),
                   (A + 1) + (A - 1) * c - 2 * sA * al);
    }

    void setHighShelf (float fs, float f, float q, float gainDb) noexcept
    {
        if (std::abs (gainDb) < 0.01f) { setIdentity(); return; }
        const float A = std::pow (10.0f, gainDb / 40.0f), sA = std::sqrt (A);
        const float w = 2 * kPi * safeFreq (f, fs) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        normalise ((A + 1) - (A - 1) * c + 2 * sA * al,
                   A * ((A + 1) + (A - 1) * c + 2 * sA * al),
                   -2 * A * ((A - 1) + (A + 1) * c),
                   A * ((A + 1) + (A - 1) * c - 2 * sA * al),
                   2 * ((A - 1) - (A + 1) * c),
                   (A + 1) - (A - 1) * c - 2 * sA * al);
    }
};

//==============================================================================
struct OnePoleLP
{
    float a = 0, z = 0;
    void setCutoff (float fs, float f) noexcept { a = 1.0f - std::exp (-2 * kPi * clampf (f, 1.0f, 0.49f * fs) / fs); }
    void reset() noexcept { z = 0; }
    inline float process (float x) noexcept { z += a * (x - z); return z; }
};

struct OnePoleHP
{
    OnePoleLP lp;
    void setCutoff (float fs, float f) noexcept { lp.setCutoff (fs, f); }
    void reset() noexcept { lp.reset(); }
    inline float process (float x) noexcept { return x - lp.process (x); }
};

//==============================================================================
// Delay line with fractional (linear) read. read(d): d = 0 is the most recently written sample.
struct DelayLine
{
    std::vector<float> buf;
    int mask = 0, w = 0;

    void prepare (int maxSamples)
    {
        int size = 1;
        while (size < maxSamples + 4) size <<= 1;
        buf.assign ((size_t) size, 0.0f);
        mask = size - 1;
        w = 0;
    }

    void reset() noexcept { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }

    inline void write (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }

    inline float readInt (int d) const noexcept { return buf[(size_t) ((w - 1 - d) & mask)]; }

    inline float read (float d) const noexcept
    {
        d = clampf (d, 0.0f, (float) (mask - 2));
        const int i = (int) d;
        const float fr = d - (float) i;
        const float a = buf[(size_t) ((w - 1 - i) & mask)];
        const float b = buf[(size_t) ((w - 2 - i) & mask)];
        return a + fr * (b - a);
    }
};

//==============================================================================
// Schroeder all-pass for diffusion
struct AllPass
{
    DelayLine dl;
    int delay = 1;
    float g = 0.6f;

    void prepare (int samples, float gain) { dl.prepare (samples + 2); delay = std::max (1, samples); g = gain; }
    void reset() noexcept { dl.reset(); }

    inline float process (float x) noexcept
    {
        const float d = dl.readInt (delay - 1);
        const float y = d - g * x;
        dl.write (x + g * y);
        return y;
    }
};

//==============================================================================
// 2x oversampler using a linear-phase half-band FIR (Blackman windowed sinc).
class Oversampler2x
{
public:
    static constexpr int kTaps = 63;                       // odd
    static constexpr int kLatency = (kTaps - 1) / 2;       // in base-rate samples (up + down)

    Oversampler2x()
    {
        const int M = (kTaps - 1) / 2;
        double sum = 0;
        for (int n = 0; n < kTaps; ++n)
        {
            const double t = (n - M) * 0.5;
            const double sinc = (n == M) ? 1.0 : std::sin (kPiD * t) / (kPiD * t);
            const double win = 0.42 - 0.5 * std::cos (2 * kPiD * n / (kTaps - 1)) + 0.08 * std::cos (4 * kPiD * n / (kTaps - 1));
            h[(size_t) n] = (float) (0.5 * sinc * win);
            sum += h[(size_t) n];
        }
        for (auto& c : h) c = (float) (c / sum);   // unity DC gain
        reset();
    }

    void reset() noexcept
    {
        upBuf.fill (0); downBuf.fill (0);
        upPos = downPos = 0;
    }

    // produce two oversampled samples from one input
    inline void up (float x, float& y0, float& y1) noexcept
    {
        y0 = pushUp (2.0f * x);
        y1 = pushUp (0.0f);
    }

    // consume two oversampled samples, return one base-rate sample
    // (keeps the even phase so the total delay is exactly kLatency base samples)
    inline float down (float x0, float x1) noexcept
    {
        pushDown (x0);
        const float y = convolve (downBuf, downPos);
        pushDown (x1);
        return y;
    }

private:
    std::array<float, kTaps> h {};
    std::array<float, kTaps * 2> upBuf {}, downBuf {};
    int upPos = 0, downPos = 0;

    inline float convolve (const std::array<float, kTaps * 2>& b, int pos) const noexcept
    {
        // b[pos .. pos+kTaps-1] holds the newest-first window
        float acc = 0;
        const float* s = b.data() + pos;
        for (int k = 0; k < kTaps; ++k) acc += h[(size_t) k] * s[k];
        return acc;
    }

    inline float pushUp (float x) noexcept
    {
        upPos = (upPos == 0) ? kTaps - 1 : upPos - 1;
        upBuf[(size_t) upPos] = x;
        upBuf[(size_t) (upPos + kTaps)] = x;
        return convolve (upBuf, upPos);
    }

    inline void pushDown (float x) noexcept
    {
        downPos = (downPos == 0) ? kTaps - 1 : downPos - 1;
        downBuf[(size_t) downPos] = x;
        downBuf[(size_t) (downPos + kTaps)] = x;
    }
};

//==============================================================================
// Noise floor estimator (minimum statistics): the floor is the minimum short-term
// level seen over the last ~4 s. Breaths and gaps between phrases reveal the room/mic noise.
class NoiseFloor
{
public:
    void prepare (float sampleRate)
    {
        fs = sampleRate;
        coef = tauCoef (0.020f, fs);
        subLen = (int) (0.5f * fs);
        reset();
    }

    void reset() noexcept
    {
        pow_ = 0; count = 0; idx = 0;
        curMin = 1.0e9f;
        mins.fill (kInitDb);
        floorDb = kInitDb;
    }

    inline void process (float x) noexcept
    {
        const float x2 = x * x;
        pow_ = x2 + coef * (pow_ - x2);
        if ((count & 15) == 0) curMin = std::min (curMin, powToDb (pow_));
        if (++count >= subLen)
        {
            mins[(size_t) idx] = std::max (curMin, -110.0f);
            idx = (idx + 1) % (int) mins.size();
            curMin = 1.0e9f; count = 0;
            floorDb = *std::min_element (mins.begin(), mins.end());
        }
    }

    float getDb() const noexcept { return std::min (floorDb, curMin); }
    float getShortDb() const noexcept { return powToDb (pow_); }

private:
    static constexpr float kInitDb = -60.0f;
    float fs = 48000, coef = 0, pow_ = 0, curMin = 1e9f, floorDb = kInitDb;
    int subLen = 24000, count = 0, idx = 0;
    std::array<float, 8> mins {};
};

//==============================================================================
// Downward expander / noise gate. The threshold follows the measured noise floor
// (+ margin), so it works without setting a dB value. Also reports "voice active".
class Gate
{
public:
    void prepare (float sampleRate) { fs = sampleRate; setTimes(); reset(); }
    void reset() noexcept { lvl = 0; gainDb = 0; hold = 0; open = false; }

    // amount 0..1 : 0 = off
    void setAmount (float amount) noexcept
    {
        enabled = amount > 0.005f;
        margin = 5.0f + 7.0f * amount;
        range = 6.0f + 34.0f * amount;
    }

    inline float process (float x, float noiseFloorDb) noexcept
    {
        const float x2 = x * x;
        lvl = x2 + (x2 > lvl ? lvlAtt : lvlRel) * (lvl - x2);
        const float lvlDb = powToDb (lvl);
        const float thr = std::min (noiseFloorDb + margin, -18.0f);

        if (lvlDb > thr) { hold = holdSamples; open = true; }
        else if (lvlDb < thr - 3.0f && hold <= 0) open = false;
        if (hold > 0) --hold;

        if (! enabled) { gainDb = 0; return x; }

        const float target = open ? 0.0f : std::max (-range, (lvlDb - thr) * 2.0f - 6.0f);
        gainDb = target + (target > gainDb ? attCoef : relCoef) * (gainDb - target);
        return x * dbToGain (gainDb);
    }

    bool isOpen() const noexcept { return open; }
    float getGainDb() const noexcept { return gainDb; }

private:
    float fs = 48000, margin = 8, range = 20;
    bool enabled = true, open = false;
    float lvl = 0, gainDb = 0, lvlAtt = 0, lvlRel = 0, attCoef = 0, relCoef = 0;
    int hold = 0, holdSamples = 0;

    void setTimes()
    {
        lvlAtt = tauCoef (0.0015f, fs);
        lvlRel = tauCoef (0.020f, fs);
        attCoef = tauCoef (0.0008f, fs);
        relCoef = tauCoef (0.120f, fs);
        holdSamples = (int) (0.070f * fs);
    }
};

//==============================================================================
// Slow automatic level control: brings the voice to a consistent level before the
// compressors so they behave the same no matter how loud/quiet the recording was.
class AutoGain
{
public:
    void prepare (float sampleRate)
    {
        fs = sampleRate;
        rmsCoef = tauCoef (0.30f, fs);
        gainCoef = tauCoef (0.9f, fs);
        reset();
    }

    void reset() noexcept { rms = 0; gainDb = 0; targetDb = 0; }

    inline float process (float x, bool enabled, bool voiceActive) noexcept
    {
        const float x2 = x * x;
        if (voiceActive) rms = x2 + rmsCoef * (rms - x2);   // only measure while singing

        if (enabled)
        {
            const float rmsDb = powToDb (rms);
            if (voiceActive && rmsDb > -65.0f)
                targetDb = clampf (kTarget - rmsDb, -12.0f, 18.0f);
        }
        else targetDb = 0.0f;

        gainDb = targetDb + gainCoef * (gainDb - targetDb);
        return x * dbToGain (gainDb);
    }

    float getGainDb() const noexcept { return gainDb; }
    static constexpr float kTarget = -20.0f;

private:
    float fs = 48000, rms = 0, gainDb = 0, targetDb = 0;
    float rmsCoef = 0, gainCoef = 0;
};

//==============================================================================
// Feed-forward compressor, soft knee. Peak (FET-like) or RMS (opto-like) detection.
class Compressor
{
public:
    enum class Mode { fet, opto };

    void prepare (float sampleRate, Mode m) { fs = sampleRate; mode = m; reset(); updateCoefs(); }
    void reset() noexcept { grDb = 0; rms = 0; }

    void setParams (float thresholdDb, float ratio_, float attackMs, float releaseMs, float kneeDb) noexcept
    {
        thr = thresholdDb; ratio = std::max (1.0f, ratio_); knee = std::max (0.01f, kneeDb);
        if (differs (attackMs, attMs) || differs (releaseMs, relMs)) { attMs = attackMs; relMs = releaseMs; updateCoefs(); }
    }

    float staticGainDb (float inDb) const noexcept
    {
        const float d = inDb - thr;
        if (2 * d < -knee) return 0.0f;
        if (2 * std::abs (d) <= knee)
        {
            const float t = d + knee * 0.5f;
            return (1.0f / ratio - 1.0f) * t * t / (2 * knee);
        }
        return (thr + d / ratio) - inDb;
    }

    inline float processGain (float x) noexcept   // returns linear gain to apply
    {
        float levelDb;
        if (mode == Mode::fet)
            levelDb = gainToDb (std::abs (x));
        else
        {
            const float x2 = x * x;
            rms = x2 + rmsCoef * (rms - x2);
            levelDb = powToDb (rms) + 3.0f;   // RMS -> approx peak-equivalent of a sine
        }

        const float target = staticGainDb (levelDb);
        if (target < grDb)
            grDb = target + attCoef * (grDb - target);
        else
        {
            float rc = relCoef;
            if (mode == Mode::opto)
            {
                // program dependent: more reduction -> slower release (opto cell memory)
                const float k = clampf (-grDb / 10.0f, 0.0f, 1.0f);
                rc = relCoef + (relSlowCoef - relCoef) * k;
            }
            grDb = target + rc * (grDb - target);
        }
        return dbToGain (grDb);
    }

    float getGrDb() const noexcept { return grDb; }

private:
    Mode mode = Mode::fet;
    float fs = 48000, thr = -18, ratio = 4, knee = 6, attMs = 1, relMs = 60;
    float attCoef = 0, relCoef = 0, relSlowCoef = 0, rmsCoef = 0;
    float grDb = 0, rms = 0;

    void updateCoefs()
    {
        attCoef = tauCoef (attMs * 0.001f, fs);
        relCoef = tauCoef (relMs * 0.001f, fs);
        relSlowCoef = tauCoef (relMs * 0.006f, fs);
        rmsCoef = tauCoef (0.008f, fs);
    }
};

//==============================================================================
// Dynamic band with level-independent ("relative") detection.
// highBand mode = split-band de-esser (lp + g*hp, perfect reconstruction when g = 1)
// bell mode     = dynamic bell cut (x + (g-1)*bandpass)
class DynamicBand
{
public:
    enum class Mode { highBand, bell };

    void prepare (float sampleRate, Mode m) { fs = sampleRate; mode = m; times(); reset(); }
    void reset() noexcept { split.reset(); detect.reset(); bandPow = fullPow = 0; grDb = 0; }

    // relThresholdDb: band level relative to full-band level (level independent)
    // absThresholdDb: absolute band level (catches voiced sibilance), use > 0 to disable
    void setParams (float freq, float q, float relThresholdDb, float absThresholdDb, float ratio_, float maxCutDb) noexcept
    {
        absThr = absThresholdDb;
        if (differs (freq, f) || differs (q, Q))
        {
            f = freq; Q = q;
            if (mode == Mode::highBand) { split.setLowPass (fs, f, 0.707f); detect.setBandPass (fs, f * 1.25f, 0.9f); }
            else                        { split.setBandPass (fs, f, Q); detect.setBandPass (fs, f, Q); }
        }
        relThr = relThresholdDb; ratio = std::max (1.0f, ratio_); maxCut = std::max (0.0f, maxCutDb);
    }

    inline float process (float x) noexcept
    {
        const float s = split.process (x);
        const float d = detect.process (x);

        const float d2 = d * d, x2 = x * x;
        bandPow = d2 + (d2 > bandPow ? attCoef : relCoef) * (bandPow - d2);
        fullPow = x2 + (x2 > fullPow ? attCoef : relCoef) * (fullPow - x2);

        float target = 0;
        if (maxCut > 0.05f)
        {
            const float fullDb = powToDb (fullPow);
            if (fullDb > -60.0f)
            {
                const float bandDb = powToDb (bandPow);
                const float over = std::max ((bandDb - fullDb) - relThr, bandDb - absThr);
                if (over > 0) target = -std::min (maxCut, over * (1.0f - 1.0f / ratio));
            }
        }
        grDb = target + (target < grDb ? gAtt : gRel) * (grDb - target);
        const float g = dbToGain (grDb);

        if (mode == Mode::highBand) return s + g * (x - s);
        return x + (g - 1.0f) * s;
    }

    float getGrDb() const noexcept { return grDb; }

private:
    Mode mode = Mode::highBand;
    float fs = 48000, f = -1, Q = -1, relThr = -10, absThr = 100, ratio = 4, maxCut = 6;
    Biquad split, detect;
    float bandPow = 0, fullPow = 0, grDb = 0;
    float attCoef = 0, relCoef = 0, gAtt = 0, gRel = 0;

    void times()
    {
        attCoef = tauCoef (0.0005f, fs);
        relCoef = tauCoef (0.020f, fs);
        gAtt = tauCoef (0.0008f, fs);
        gRel = tauCoef (0.045f, fs);
        f = Q = -1;
    }
};

//==============================================================================
// Saturation + harmonic exciter, meant to run at 2x sample rate.
class Saturator
{
public:
    enum class Type { tape = 0, tube = 1, grit = 2 };

    void prepare (float sampleRate2x)
    {
        fs = sampleRate2x;
        excHp1.setHighPass (fs, 3200.0f, 0.707f);
        excHp2.setHighPass (fs, 5500.0f, 0.707f);
        dc.setCutoff (fs, 12.0f);
        reset();
    }

    void reset() noexcept { excHp1.reset(); excHp2.reset(); dc.reset(); }

    void setParams (Type t, float driveDb, float mix_, float exciterAmount) noexcept
    {
        type = t;
        drive = dbToGain (driveDb);
        invDrive = 1.0f / drive;
        mix = clampf (mix_, 0.0f, 1.0f);
        exc = std::max (0.0f, exciterAmount);
    }

    inline float process (float x, float excGain = 1.0f) noexcept
    {
        float y = x;
        if (mix > 0.0005f)
        {
            const float s = shape (x * drive) * invDrive;
            y = x + mix * (s - x);
        }
        if (exc > 0.0005f)
        {
            // full-wave rectifier is level independent (|a*x| = a*|x|): it folds the
            // 3-9 kHz content an octave up, re-creating the "air" a cheap mic never captured
            const float h = excHp1.process (x);
            const float e = std::abs (h);
            y += exc * excGain * excHp2.process (e);
        }
        return dc.process (y);
    }

private:
    Type type = Type::tape;
    float fs = 96000, drive = 1, invDrive = 1, mix = 0, exc = 0;
    Biquad excHp1, excHp2;
    OnePoleHP dc;

    inline float shape (float v) const noexcept
    {
        switch (type)
        {
            case Type::tube:
            {
                // asymmetric -> even harmonics (warm, "tube" colour)
                constexpr float b = 0.25f;
                constexpr float tb = 0.24491866f;            // tanh(0.25)
                constexpr float norm = 1.0f / (1.0f - tb * tb);
                return (std::tanh (v + b) - tb) * norm;
            }
            case Type::grit:
            {
                // harder knee, more odd harmonics (aggressive)
                const float c = clampf (v, -1.0f, 1.0f);
                const float cub = (c - c * c * c / 3.0f) * 1.5f;
                return (0.5f * std::tanh (v) + 0.5f * cub) * 0.8f;
            }
            case Type::tape:
            default:
                return std::tanh (v);
        }
    }
};

} // namespace uchain::dsp
