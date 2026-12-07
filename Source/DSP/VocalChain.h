// uChain - complete vocal chain
//
//  in -> HPF(24dB/oct) -> Gate (auto threshold) -> Auto Gain -> Mud/Box cut -> dynamic Harsh cut
//     -> FET comp -> Opto comp -> Body/Presence/Air EQ -> De-esser
//     -> [2x oversampled: Saturation + Exciter] -> Doubler
//     -> + ducked Delay + ducked Reverb -> Mix -> Output -> Look-ahead limiter
//
// Each style (Trap / Plug / Detroit / West Coast) is a "voicing": a set of
// frequencies, ratios, times and colours. The macro knobs scale that voicing.
#pragma once

#include "DspBlocks.h"
#include "SpaceFx.h"

namespace uchain
{
using namespace dsp;

enum class Style { trap = 0, plug, detroit, westCoast };
enum class DelaySync { autoStyle = 0, quarter, eighth, dottedEighth, sixteenth, slap };

struct Params
{
    int   style       = 0;
    float inGainDb    = 0.0f;
    bool  autoGain    = true;
    float rescue      = 0.5f;   // 0..1
    float gate        = 0.5f;   // 0 = off
    float punch       = 0.5f;
    float deess       = 0.5f;
    float warmth      = 0.4f;
    float air         = 0.5f;
    float width       = 0.25f;
    float delay       = 0.2f;
    float reverb      = 0.15f;
    int   delaySync   = 0;
    float mix         = 1.0f;
    float outGainDb   = 0.0f;
    bool  limiter     = true;
};

//==============================================================================
enum VF
{
    HPF, MUD_F, MUD_CUT, BOX_F, HARSH_F,
    C1_RATIO, C1_ATT, C1_REL, C1_THR, C1_RANGE,
    C2_RATIO, C2_THR, C2_RANGE,
    DS_F,
    BODY_F, BODY_BASE, BODY_WARM,
    PRES_F, PRES_G,
    AIR_F, AIR_MAX, EXC_MAX,
    SAT_DRIVE,
    DLY_FB, DLY_HP, DLY_LP,
    REV_RT, REV_SIZE, REV_DAMP, REV_PRE,
    TRIM,
    NUM_VF
};

struct Voicing
{
    std::array<float, NUM_VF> f {};
    Saturator::Type sat = Saturator::Type::tape;
    DelaySync sync = DelaySync::quarter;
};

inline Voicing makeVoicing (Style s)
{
    Voicing v;
    auto& f = v.f;
    switch (s)
    {
        case Style::trap:          // bright, glued, airy, quarter-note throws
            f = { 95, 300, 2.5f, 650, 3000,
                  4.0f, 1.0f, 60, -10, 14,
                  3.0f, -14, 10,
                  5500,
                  200, 0.0f, 1.5f,
                  4500, 3.0f,
                  11000, 6.0f, 0.6f,
                  14,
                  0.32f, 350, 5000,
                  1.3f, 1.0f, 7000, 0.030f,
                  0.0f };
            v.sat = Saturator::Type::tape; v.sync = DelaySync::quarter;
            break;

        case Style::plug:          // soft, very airy, wide, dreamy dotted delay + long verb
            f = { 110, 280, 3.0f, 700, 3200,
                  3.0f, 2.0f, 80, -11, 12,
                  2.5f, -15, 9,
                  6000,
                  220, -0.5f, 1.0f,
                  5000, 2.5f,
                  12000, 7.5f, 0.8f,
                  10,
                  0.42f, 400, 4000,
                  2.2f, 1.3f, 9000, 0.040f,
                  0.0f };
            v.sat = Saturator::Type::tape; v.sync = DelaySync::dottedEighth;
            break;

        case Style::detroit:       // aggressive, upfront, dry, gritty, bite at 3k, slapback
            f = { 85, 320, 1.5f, 600, 2800,
                  6.0f, 0.4f, 50, -9, 16,
                  4.0f, -13, 11,
                  5000,
                  180, 1.0f, 2.0f,
                  3200, 4.0f,
                  10000, 4.0f, 0.4f,
                  18,
                  0.12f, 300, 3500,
                  0.7f, 0.7f, 5500, 0.012f,
                  -0.5f };
            v.sat = Saturator::Type::grit; v.sync = DelaySync::slap;
            break;

        case Style::westCoast:     // clean, warm (tube), punchy, 1/8 bounce, small plate
        default:
            f = { 90, 300, 2.0f, 650, 3000,
                  4.0f, 1.0f, 70, -10, 14,
                  3.0f, -14, 10,
                  5500,
                  200, 0.5f, 2.0f,
                  3800, 2.5f,
                  11000, 5.0f, 0.5f,
                  14,
                  0.22f, 300, 4500,
                  1.0f, 0.9f, 6500, 0.020f,
                  0.0f };
            v.sat = Saturator::Type::tube; v.sync = DelaySync::eighth;
            break;
    }
    return v;
}

//==============================================================================
class VocalChain
{
public:
    struct Meters
    {
        float inPeakDb = -100, outPeakDb = -100;
        float compGrDb = 0, deessGrDb = 0, gateGrDb = 0, harshGrDb = 0, limGrDb = 0, autoGainDb = 0, noiseFloorDb = -100;
    };

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        fs = (float) sampleRate;
        noiseFloor.prepare (fs);
        gate.prepare (fs);
        agc.prepare (fs);
        harsh.prepare (fs, DynamicBand::Mode::bell);
        deess.prepare (fs, DynamicBand::Mode::highBand);
        comp1.prepare (fs, Compressor::Mode::fet);
        comp2.prepare (fs, Compressor::Mode::opto);
        sat.prepare (fs * 2.0f);
        doubler.prepare (fs);
        delay.prepare (fs);
        reverb.prepare (fs);
        limiter.prepare (fs);
        limiter.setCeilingDb (-1.0f);
        dryL.prepare (Oversampler2x::kLatency + 8);
        dryR.prepare (Oversampler2x::kLatency + 8);
        duckCoefA = tauCoef (0.005f, fs);
        duckCoefR = tauCoef (0.300f, fs);
        reset();
    }

    void reset()
    {
        for (auto* b : { &hpf1, &hpf2, &mud, &box, &body, &pres, &airShelf }) b->reset();
        noiseFloor.reset(); gate.reset(); agc.reset(); harsh.reset(); deess.reset(); comp1.reset(); comp2.reset();
        os.reset(); sat.reset(); doubler.reset(); delay.reset(); reverb.reset(); limiter.reset();
        dryL.reset(); dryR.reset();
        duckEnv = 0;
        first = true;
    }

    int getLatencySamples() const noexcept { return Oversampler2x::kLatency + limiter.getLatency(); }

    void setParams (const Params& p) noexcept { target = p; }
    void setBpm (double bpm) noexcept { if (bpm > 20.0 && bpm < 400.0) hostBpm = (float) bpm; }

    const Meters& getMeters() const noexcept { return meters; }

    // Processes a stereo buffer in place (mono vocal path, stereo space).
    void process (float* left, float* right, int numSamples) noexcept
    {
        meters.inPeakDb = meters.outPeakDb = -100.0f;
        meters.compGrDb = meters.deessGrDb = meters.gateGrDb = meters.harshGrDb = meters.limGrDb = 0.0f;

        int done = 0;
        while (done < numSamples)
        {
            const int n = std::min (kChunk, numSamples - done);
            updateChunk (n);
            processChunk (left + done, right + done, n);
            done += n;
        }
        meters.autoGainDb = agc.getGainDb();
        meters.noiseFloorDb = noiseFloor.getDb();
    }

private:
    static constexpr int kChunk = 32;
    static constexpr float kOutTrimDb = 3.0f;

    float fs = 48000, hostBpm = 140;
    Params target, cur;
    Voicing vCur, vTarget;
    bool first = true;

    // derived, per chunk
    float inGain = 1, outGain = 1, wetTrim = 1, mixAmt = 1, makeup1 = 1, makeup2 = 1;
    float widthAmt = 0, delaySend = 0, revSend = 0;
    bool autoGainOn = true, limiterOn = true;

    // cached filter settings (to skip needless coefficient updates)
    std::array<float, 32> cache {};

    Biquad hpf1, hpf2, mud, box, body, pres, airShelf;
    NoiseFloor noiseFloor;
    Gate gate;
    AutoGain agc;
    DynamicBand harsh, deess;
    Compressor comp1, comp2;
    Oversampler2x os;
    Saturator sat;
    Doubler doubler;
    StereoDelay delay;
    FdnReverb reverb;
    Limiter limiter;
    DelayLine dryL, dryR;

    float duckEnv = 0, duckCoefA = 0, duckCoefR = 0;
    Meters meters;

    static bool moved (float& cached, float v) noexcept
    {
        if (std::abs (cached - v) > 1.0e-4f * std::max (1.0f, std::abs (v))) { cached = v; return true; }
        return false;
    }

    static void smooth (float& c, float t, float a) noexcept { c = t + a * (c - t); }

    float delayTimeSeconds() const noexcept
    {
        auto sync = (DelaySync) cur.delaySync;
        if (sync == DelaySync::autoStyle) sync = vCur.sync;
        const float beat = 60.0f / hostBpm;
        float t;
        switch (sync)
        {
            case DelaySync::quarter:      t = beat; break;
            case DelaySync::eighth:       t = beat * 0.5f; break;
            case DelaySync::dottedEighth: t = beat * 0.75f; break;
            case DelaySync::sixteenth:    t = beat * 0.25f; break;
            case DelaySync::slap:
            case DelaySync::autoStyle:
            default:                      t = 0.095f; break;
        }
        while (t > 2.4f) t *= 0.5f;
        return t;
    }

    bool delayIsPingPong() const noexcept
    {
        auto sync = (DelaySync) cur.delaySync;
        if (sync == DelaySync::autoStyle) sync = vCur.sync;
        return sync != DelaySync::slap;
    }

    void updateChunk (int n) noexcept
    {
        vTarget = makeVoicing ((Style) std::clamp (target.style, 0, 3));

        const float a = first ? 0.0f : std::exp (-(float) n / (0.06f * fs));
        smooth (cur.inGainDb, target.inGainDb, a);
        smooth (cur.outGainDb, target.outGainDb, a);
        smooth (cur.rescue, target.rescue, a);
        smooth (cur.punch, target.punch, a);
        smooth (cur.deess, target.deess, a);
        smooth (cur.warmth, target.warmth, a);
        smooth (cur.air, target.air, a);
        smooth (cur.width, target.width, a);
        smooth (cur.delay, target.delay, a);
        smooth (cur.reverb, target.reverb, a);
        smooth (cur.mix, target.mix, a);
        cur.gate = target.gate;
        cur.delaySync = target.delaySync;
        cur.style = target.style;
        cur.autoGain = target.autoGain;
        cur.limiter = target.limiter;

        for (int i = 0; i < NUM_VF; ++i) smooth (vCur.f[(size_t) i], vTarget.f[(size_t) i], a);
        vCur.sat = vTarget.sat;
        vCur.sync = vTarget.sync;
        first = false;

        const auto& v = vCur.f;
        const float r = cur.rescue;

        inGain  = dbToGain (cur.inGainDb);
        outGain = dbToGain (cur.outGainDb);
        wetTrim = dbToGain (v[TRIM] + kOutTrimDb);
        mixAmt  = cur.mix;
        autoGainOn = cur.autoGain;
        limiterOn = cur.limiter;

        // --- clean-up -------------------------------------------------------
        const float hpfF = v[HPF] + r * 35.0f;
        if (moved (cache[0], hpfF))
        {
            hpf1.setHighPass (fs, hpfF, 0.5412f);   // 4th-order Butterworth
            hpf2.setHighPass (fs, hpfF, 1.3066f);
        }
        const float mudG = -(v[MUD_CUT] + r * 2.5f);
        if (moved (cache[1], mudG) | moved (cache[2], v[MUD_F])) mud.setPeak (fs, v[MUD_F], 1.0f, mudG);
        const float boxG = -(r * 3.5f);
        if (moved (cache[3], boxG) | moved (cache[4], v[BOX_F])) box.setPeak (fs, v[BOX_F], 1.4f, boxG);

        gate.setAmount (cur.gate);
        harsh.setParams (v[HARSH_F], 1.4f, -15.0f - r * 4.0f, 100.0f, 3.0f, r * 6.0f);
        const float d = cur.deess;
        deess.setParams (v[DS_F], 0.707f, -4.0f - d * 8.0f, -12.0f - d * 12.0f, 6.0f, d > 0.005f ? 4.0f + 10.0f * d : 0.0f);

        // --- dynamics -------------------------------------------------------
        const float p = cur.punch;
        const float shape = 0.25f + 0.75f * p;
        comp1.setParams (v[C1_THR] - p * v[C1_RANGE], 1.0f + (v[C1_RATIO] - 1.0f) * shape, v[C1_ATT], v[C1_REL], 6.0f);
        comp2.setParams (v[C2_THR] - p * v[C2_RANGE], 1.0f + (v[C2_RATIO] - 1.0f) * shape, 12.0f, 90.0f, 10.0f);
        makeup1 = dbToGain (-comp1.staticGainDb (-12.0f) * 0.75f);
        makeup2 = dbToGain (-comp2.staticGainDb (-15.0f) * 0.75f);

        // --- tone -----------------------------------------------------------
        const float bodyG = v[BODY_BASE] + cur.warmth * v[BODY_WARM];
        if (moved (cache[5], bodyG) | moved (cache[6], v[BODY_F])) body.setPeak (fs, v[BODY_F], 0.8f, bodyG);
        const float presG = v[PRES_G] + r * 1.0f;
        if (moved (cache[7], presG) | moved (cache[8], v[PRES_F])) pres.setPeak (fs, v[PRES_F], 0.9f, presG);
        const float airG = cur.air * v[AIR_MAX] * 0.75f;
        if (moved (cache[9], airG) | moved (cache[10], v[AIR_F])) airShelf.setHighShelf (fs, v[AIR_F], 0.707f, airG);

        sat.setParams (vCur.sat, cur.warmth * v[SAT_DRIVE], cur.warmth, cur.air * v[EXC_MAX] * 2.0f);

        // --- space ----------------------------------------------------------
        widthAmt  = cur.width;
        delaySend = cur.delay * 0.5f;
        revSend   = cur.reverb * 0.7f;
        delay.setParams (delayTimeSeconds(), v[DLY_FB] * (0.8f + 0.4f * cur.delay), v[DLY_HP], v[DLY_LP], delayIsPingPong());
        reverb.setParams (v[REV_RT], v[REV_SIZE], v[REV_DAMP], v[REV_PRE]);
    }

    void processChunk (float* L, float* R, int n) noexcept
    {
        constexpr int osLat = Oversampler2x::kLatency;
        float inPk = 0, outPk = 0;

        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i], inR = R[i];
            dryL.write (inL);
            dryR.write (inR);

            float x = 0.5f * (inL + inR) * inGain;
            inPk = std::max (inPk, std::abs (x));

            // clean-up
            x = hpf2.process (hpf1.process (x));
            noiseFloor.process (x);
            x = gate.process (x, noiseFloor.getDb());
            x = agc.process (x, autoGainOn, gate.isOpen());
            x = box.process (mud.process (x));
            x = harsh.process (x);

            // dynamics
            x *= comp1.processGain (x) * makeup1;
            x *= comp2.processGain (x) * makeup2;

            // tone, then de-ess AFTER the brightening so boosted "s" get caught
            x = airShelf.process (pres.process (body.process (x)));
            x = deess.process (x);
            const float dsG = dbToGain (deess.getGrDb());
            const float excGain = dsG * dsG;    // exciter backs off on sibilants

            // colour (2x oversampled)
            float u0, u1;
            os.up (x, u0, u1);
            x = os.down (sat.process (u0, excGain), sat.process (u1, excGain));

            // width
            float wL, wR;
            doubler.process (x, widthAmt, wL, wR);

            // ducking envelope from the processed voice
            const float ax = std::abs (x);
            duckEnv = ax + (ax > duckEnv ? duckCoefA : duckCoefR) * (duckEnv - ax);
            const float envDb = gainToDb (duckEnv);
            const float duckDb = -clampf ((envDb + 45.0f) * 0.35f, 0.0f, 10.0f);
            const float duckDelay = dbToGain (duckDb);
            const float duckRev = dbToGain (duckDb * 0.5f);

            float dL = 0, dR = 0, rL = 0, rR = 0;
            delay.process (x * delaySend, dL, dR);
            dL *= duckDelay; dR *= duckDelay;
            reverb.process (x * revSend + (dL + dR) * 0.25f * revSend, rL, rR);
            rL *= duckRev; rR *= duckRev;

            const float wetL = wL + dL + rL;
            const float wetR = wR + dR + rR;

            float oL = (dryL.readInt (osLat) * (1.0f - mixAmt) + wetL * mixAmt * wetTrim) * outGain;
            float oR = (dryR.readInt (osLat) * (1.0f - mixAmt) + wetR * mixAmt * wetTrim) * outGain;

            limiter.process (oL, oR, limiterOn);

            L[i] = oL; R[i] = oR;
            outPk = std::max (outPk, std::max (std::abs (oL), std::abs (oR)));

            meters.compGrDb  = std::min (meters.compGrDb, comp1.getGrDb() + comp2.getGrDb());
            meters.deessGrDb = std::min (meters.deessGrDb, deess.getGrDb());
            meters.harshGrDb = std::min (meters.harshGrDb, harsh.getGrDb());
            meters.gateGrDb  = std::min (meters.gateGrDb, gate.getGainDb());
            meters.limGrDb   = std::min (meters.limGrDb, limiter.getGrDb());
        }

        meters.inPeakDb  = std::max (meters.inPeakDb, gainToDb (inPk));
        meters.outPeakDb = std::max (meters.outPeakDb, gainToDb (outPk));
    }
};

} // namespace uchain
