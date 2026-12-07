// Offline test bench for the uChain DSP core (no JUCE needed).
// g++ -O2 -std=c++17 -ISource tests/test_dsp.cpp -o test_dsp && ./test_dsp
#include "DSP/VocalChain.h"
#include <cstdio>
#include <random>
#include <chrono>
#include <string>
#include <fstream>
#if defined(__SSE__) || defined(_M_X64)
 #include <xmmintrin.h>
 #define UCHAIN_FTZ() _mm_setcsr (_mm_getcsr() | 0x8040)
#else
 #define UCHAIN_FTZ()
#endif

using namespace uchain;

struct Signal
{
    std::vector<float> x;
    std::vector<uint8_t> voiced;    // 1 = voice, 2 = sibilant, 0 = silence
};

// "Bad mic" synthetic vocal: formant voice + sibilants + rumble + hiss + boxy/harsh/no-air coloration
static Signal makeBadMicVocal (float fs, float seconds, float levelDb = -28.0f)
{
    const int n = (int) (fs * seconds);
    Signal s; s.x.assign ((size_t) n, 0.0f); s.voiced.assign ((size_t) n, 0);
    std::mt19937 rng (1234);
    std::normal_distribution<float> nd (0.0f, 1.0f);

    dsp::Biquad f1, f2, f3, sibHp, boxy, harsh, noAir1, noAir2;
    const float formants[3][3] = { { 700, 1220, 2600 }, { 400, 2000, 2550 }, { 550, 900, 2450 } };
    sibHp.setHighPass (fs, 5000, 0.7f);
    boxy.setPeak (fs, 500, 1.5f, 5.0f);
    harsh.setPeak (fs, 3200, 2.0f, 6.0f);
    noAir1.setLowPass (fs, 9000, 0.6f);
    noAir2.setLowPass (fs, 9000, 0.6f);

    double phase = 0;
    const float amp = dsp::dbToGain (levelDb) * 3.0f;
    int vowel = -1;

    for (int i = 0; i < n; ++i)
    {
        const float t = (float) i / fs;
        const float phraseT = std::fmod (t, 2.8f);
        const bool inPhrase = phraseT < 2.0f;
        const int syl = (int) (phraseT / 0.33f);
        const float sylT = std::fmod (phraseT, 0.33f);
        const bool sylOn = inPhrase && sylT < 0.25f;
        const bool sib = inPhrase && (syl % 4 == 1) && sylT < 0.11f;

        if (sylOn && vowel != syl % 3)
        {
            vowel = syl % 3;
            f1.setPeak (fs, formants[vowel][0], 5, 12);
            f2.setPeak (fs, formants[vowel][1], 6, 10);
            f3.setPeak (fs, formants[vowel][2], 8, 8);
        }

        const float f0 = 180.0f * (1.0f + 0.02f * std::sin (2 * dsp::kPi * 5.0f * t)) * (1.0f + 0.08f * (float) (syl % 3) / 3.0f);
        phase += f0 / fs;
        if (phase > 1.0) phase -= 1.0;

        float src = 0;
        const int nh = (int) (7000.0f / f0);
        for (int k = 1; k <= nh; ++k) src += std::sin (2 * dsp::kPi * (float) (k * phase)) / (float) k;
        src += 0.05f * nd (rng);

        float env = 0;
        if (sylOn)
        {
            const float a = std::min (1.0f, sylT / 0.02f), r = std::min (1.0f, (0.25f - sylT) / 0.04f);
            env = a * r * (0.6f + 0.4f * (float) ((syl * 7) % 5) / 4.0f);   // uneven syllable levels
        }
        if (sib) env *= std::min (1.0f, std::max (0.0f, (sylT - 0.09f) / 0.03f));   // unvoiced 's' before the vowel
        float voice = f3.process (f2.process (f1.process (src))) * env * 0.25f;

        float sibilant = 0;
        if (sib)
        {
            const float e = std::min (1.0f, sylT / 0.01f) * std::min (1.0f, (0.11f - sylT) / 0.02f);
            sibilant = sibHp.process (nd (rng)) * e * 0.9f;
        }
        else sibHp.process (0);

        float y = (voice + sibilant) * amp;
        y = harsh.process (boxy.process (y));
        y = noAir2.process (noAir1.process (y));
        y += dsp::dbToGain (-40.0f) * std::sin (2 * dsp::kPi * 45.0f * t);   // rumble
        y += dsp::dbToGain (-58.0f) * nd (rng);                              // hiss / room noise

        s.x[(size_t) i] = y;
        s.voiced[(size_t) i] = sib ? 2 : (sylOn && env > 0.5f ? 1 : (inPhrase ? 3 : 0));
    }
    return s;
}

static float rmsDb (const std::vector<float>& x, const std::vector<uint8_t>& m, uint8_t want, int offset = 0)
{
    double acc = 0; size_t cnt = 0;
    for (size_t i = 0; i < m.size(); ++i)
    {
        if (m[i] != want) continue;
        const long j = (long) i + offset;
        if (j < 0 || j >= (long) x.size()) continue;
        acc += (double) x[(size_t) j] * x[(size_t) j]; ++cnt;
    }
    return cnt ? 10.0f * std::log10 ((float) (acc / (double) cnt) + 1e-20f) : -200.0f;
}

static float bandDb (const std::vector<float>& x, const std::vector<uint8_t>& m, uint8_t want, float fs, float f, float q, int offset)
{
    dsp::Biquad bp; bp.setBandPass (fs, f, q);
    std::vector<float> y (x.size());
    for (size_t i = 0; i < x.size(); ++i) y[i] = bp.process (x[i]);
    return rmsDb (y, m, want, offset);
}

static float hfDb (const std::vector<float>& x, const std::vector<uint8_t>& m, uint8_t want, float fs, float f, int offset)
{
    dsp::Biquad h[4]; const float qs[4] = { 0.5098f, 0.6013f, 0.9000f, 2.5629f };   // 8th-order Butterworth
    for (int i = 0; i < 4; ++i) h[i].setHighPass (fs, f, qs[i]);
    std::vector<float> y (x.size());
    for (size_t i = 0; i < x.size(); ++i) { float v = x[i]; for (auto& b : h) v = b.process (v); y[i] = v; }
    return rmsDb (y, m, want, offset);
}

static void writeWav (const std::string& path, const std::vector<float>& L, const std::vector<float>& R, int fs)
{
    std::ofstream f (path, std::ios::binary);
    const uint32_t n = (uint32_t) L.size(), dataBytes = n * 2 * 2;
    auto w32 = [&] (uint32_t v) { f.write ((const char*) &v, 4); };
    auto w16 = [&] (uint16_t v) { f.write ((const char*) &v, 2); };
    f.write ("RIFF", 4); w32 (36 + dataBytes); f.write ("WAVE", 4);
    f.write ("fmt ", 4); w32 (16); w16 (1); w16 (2); w32 ((uint32_t) fs); w32 ((uint32_t) fs * 4); w16 (4); w16 (16);
    f.write ("data", 4); w32 (dataBytes);
    for (uint32_t i = 0; i < n; ++i)
        for (float v : { L[i], R[i] })
            w16 ((uint16_t) (int16_t) std::lround (dsp::clampf (v, -1.0f, 1.0f) * 32767.0f));
}

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("  FAIL: " __VA_ARGS__); std::printf ("\n"); } } while (0)

static void runChain (VocalChain& c, std::vector<float>& L, std::vector<float>& R, int block, std::mt19937* rng = nullptr)
{
    int pos = 0;
    const int n = (int) L.size();
    while (pos < n)
    {
        int b = block;
        if (rng) b = 1 + (int) ((*rng)() % 4096u);
        b = std::min (b, n - pos);
        c.process (L.data() + pos, R.data() + pos, b);
        pos += b;
    }
}

int main (int argc, char** argv)
{
    UCHAIN_FTZ();   // FTZ/DAZ like ScopedNoDenormals
    const bool wav = argc > 1 && std::string (argv[1]) == "wav";
    if (argc > 1 && std::string (argv[1]) == "dbg")
    {
        const float fs = 48000; Signal sig = makeBadMicVocal (fs, 14.0f);
        for (int st = 0; st < 4; ++st) {
        VocalChain c; c.prepare (fs, 32); Params p; p.style = st; p.delay = p.reverb = p.width = 0; c.setParams (p);
        std::vector<float> L = sig.x, R = sig.x;
        double acc[4][4] = {}; int cnt[4] = {};
        for (int pos = 0; pos + 32 <= (int) L.size(); pos += 32) {
            c.process (L.data() + pos, R.data() + pos, 32);
            if (pos < 4 * fs) continue;
            const auto& m = c.getMeters(); int k = sig.voiced[(size_t) pos]; if (k > 3) continue;
            acc[k][0] += m.deessGrDb; acc[k][1] += m.compGrDb; acc[k][2] += m.gateGrDb; acc[k][3] += m.harshGrDb; cnt[k]++;
        }
        const char* nm[] = { "gap", "voice", "sib", "between" };
        for (int k = 0; k < 4; ++k) std::printf ("style %d %-8s deess %.1f comp %.1f gate %.1f harsh %.1f\n", st, nm[k], acc[k][0]/cnt[k], acc[k][1]/cnt[k], acc[k][2]/cnt[k], acc[k][3]/cnt[k]);
        std::printf ("  autogain %.1f dB, noise floor %.1f dB\n", c.getMeters().autoGainDb, c.getMeters().noiseFloorDb); }
        return 0;
    }
    const char* names[] = { "Trap", "Plug", "Detroit", "WestCoast" };

    // ---------------------------------------------------------------- latency
    {
        std::printf ("[latency]\n");
        for (float fs : { 44100.0f, 48000.0f, 96000.0f })
        {
            VocalChain c; c.prepare (fs, 512);
            Params p; p.mix = 0.0f; p.limiter = false;
            c.setParams (p);
            std::vector<float> L (4096, 0.0f), R (4096, 0.0f);
            L[100] = R[100] = 0.5f;
            runChain (c, L, R, 256);
            int peakAt = 0; float pk = 0;
            for (int i = 0; i < 4096; ++i) if (std::abs (L[i]) > pk) { pk = std::abs (L[i]); peakAt = i; }
            const int lat = c.getLatencySamples();
            std::printf ("  fs=%.0f reported=%d measured=%d amp=%.3f\n", fs, lat, peakAt - 100, pk);
            CHECK (peakAt - 100 == lat, "latency mismatch at %.0f", fs);
            CHECK (std::abs (pk - 0.5f) < 1e-3f, "dry path not unity");
        }
        // wet path alignment: oversampler impulse response centre
        {
            Oversampler2x os; std::vector<float> y;
            for (int i = 0; i < 200; ++i) { float a, b; os.up (i == 10 ? 1.0f : 0.0f, a, b); y.push_back (os.down (a, b)); }
            int at = 0; for (int i = 0; i < 200; ++i) if (std::abs (y[i]) > std::abs (y[at])) at = i;
            std::printf ("  oversampler delay=%d (expected %d) peak=%.4f\n", at - 10, Oversampler2x::kLatency, y[at]);
            CHECK (at - 10 == Oversampler2x::kLatency, "oversampler latency");
        }
    }

    // ---------------------------------------------------------------- styles on bad-mic vocal
    const float fs = 48000;
    Signal sig = makeBadMicVocal (fs, 14.0f);
    const int skip = (int) (4.0f * fs);    // let auto gain settle
    auto tailMask = sig.voiced;
    for (int i = 0; i < skip; ++i) tailMask[(size_t) i] = 255;

    std::printf ("\n[input]  voice %.1f dB | sibilant %.1f | gaps(noise) %.1f | 45Hz rumble band %.1f | 3.2k band %.1f | 12k band %.1f\n",
                 rmsDb (sig.x, tailMask, 1), rmsDb (sig.x, tailMask, 2), rmsDb (sig.x, tailMask, 0),
                 bandDb (sig.x, tailMask, 1, fs, 45, 2, 0), bandDb (sig.x, tailMask, 1, fs, 3200, 2, 0), bandDb (sig.x, tailMask, 1, fs, 12000, 1.5f, 0));

    const float inVoice = rmsDb (sig.x, tailMask, 1), inGap = rmsDb (sig.x, tailMask, 0);
    const float inSib = rmsDb (sig.x, tailMask, 2) - rmsDb (sig.x, tailMask, 1);
    const float inHarsh = bandDb (sig.x, tailMask, 1, fs, 3200, 2.0f, 0) - rmsDb (sig.x, tailMask, 1);
    const float inAir = hfDb (sig.x, tailMask, 1, fs, 10000, 0) - rmsDb (sig.x, tailMask, 1);
    const float inBox = bandDb (sig.x, tailMask, 1, fs, 500, 1.5f, 0) - rmsDb (sig.x, tailMask, 1);

    for (int s = 0; s < 4; ++s)
    {
        VocalChain c; c.prepare (fs, 512);
        Params p; p.style = s; p.delay = 0; p.reverb = 0; p.width = 0;   // measure the dry chain
        c.setParams (p);
        std::vector<float> L = sig.x, R = sig.x;
        const auto t0 = std::chrono::high_resolution_clock::now();
        runChain (c, L, R, 512);
        const double secs = std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
        const int lat = c.getLatencySamples();

        bool finite = true; float pk = 0;
        for (size_t i = 0; i < L.size(); ++i) { finite &= std::isfinite (L[i]) && std::isfinite (R[i]); pk = std::max ({ pk, std::abs (L[i]), std::abs (R[i]) }); }

        const float v = rmsDb (L, tailMask, 1, lat), g = rmsDb (L, tailMask, 0, lat);
        const float sib = rmsDb (L, tailMask, 2, lat) - v;
        const float harsh = bandDb (L, tailMask, 1, fs, 3200, 2.0f, lat) - v;
        const float air = hfDb (L, tailMask, 1, fs, 10000, lat) - v;
        const float box = bandDb (L, tailMask, 1, fs, 500, 1.5f, lat) - v;
        const float rumble = bandDb (L, tailMask, 1, fs, 45, 2, lat);

        std::printf ("[%-9s] voice %.1f dB (in %.1f) | voice-to-noise %.1f dB (in %.1f) | sib %+.1f (in %+.1f) | harsh %+.1f (in %+.1f) | box %+.1f (in %+.1f) | air %+.1f (in %+.1f) | rumble %.1f | peak %.2f dBFS | cpu %.2f%%\n",
                     names[s], v, inVoice, v - g, inVoice - inGap, sib, inSib, harsh, inHarsh, box, inBox, air, inAir, rumble,
                     dsp::gainToDb (pk), 100.0 * secs / 14.0);

        CHECK (finite, "%s produced NaN/Inf", names[s]);
        CHECK (pk <= dsp::dbToGain (-1.0f) + 1e-4f, "%s exceeds ceiling", names[s]);
        CHECK ((v - g) > (inVoice - inGap) + 8.0f, "%s: noise not reduced enough", names[s]);
        {
            VocalChain c0; c0.prepare (fs, 512);
            Params p0 = p; p0.deess = 0; c0.setParams (p0);
            std::vector<float> L0 = sig.x, R0 = sig.x;
            runChain (c0, L0, R0, 512);
            const float sib0 = rmsDb (L0, tailMask, 2, lat) - rmsDb (L0, tailMask, 1, lat);
            std::printf ("             de-esser removes %.1f dB of 's' (s vs vowels: in %+.1f, no de-ess %+.1f, de-ess %+.1f)\n", sib0 - sib, inSib, sib0, sib);
            CHECK (sib < sib0 - 2.5f, "%s: de-esser too weak", names[s]);
            CHECK (sib < inSib + 1.5f, "%s: sibilants end up much louder than the raw take", names[s]);
        }
        CHECK (air > inAir + 2.5f, "%s: no air added", names[s]);
        CHECK (box < inBox, "%s: box not reduced", names[s]);
        CHECK (v > -24.0f && v < -8.0f, "%s: output level odd (%.1f)", names[s], v);

        if (wav)
        {
            VocalChain c2; c2.prepare (fs, 512);
            Params p2; p2.style = s; c2.setParams (p2);
            std::vector<float> L2 = sig.x, R2 = sig.x;
            runChain (c2, L2, R2, 512);
            writeWav (std::string ("out_") + names[s] + ".wav", L2, R2, (int) fs);
            if (s == 0) writeWav ("in_badmic.wav", sig.x, sig.x, (int) fs);
        }
    }

    // ---------------------------------------------------------------- space effects produce stereo & stay finite
    {
        std::printf ("\n[space]\n");
        for (int s = 0; s < 4; ++s)
        {
            VocalChain c; c.prepare (fs, 512);
            Params p; p.style = s; p.width = 0.6f; p.delay = 0.6f; p.reverb = 0.6f;
            c.setParams (p);
            std::vector<float> L = sig.x, R = sig.x;
            runChain (c, L, R, 480);
            double side = 0, mid = 0;
            for (size_t i = 0; i < L.size(); ++i) { const double m = 0.5 * (L[i] + R[i]), sd = 0.5 * (L[i] - R[i]); mid += m * m; side += sd * sd; }
            const float gapOut = rmsDb (L, tailMask, 0, c.getLatencySamples());
            std::printf ("  %-9s side/mid %.1f dB, level in gaps (tails) %.1f dB\n", names[s], 10 * std::log10 (side / mid), gapOut);
            CHECK (side / mid > 0.005, "%s no stereo", names[s]);
        }
    }

    // ---------------------------------------------------------------- fuzz: random params, rates, block sizes
    {
        std::printf ("\n[fuzz]\n");
        std::mt19937 rng (99);
        std::uniform_real_distribution<float> u (0, 1);
        int runs = 0;
        for (float rate : { 22050.0f, 44100.0f, 48000.0f, 88200.0f, 96000.0f, 192000.0f })
        {
            Signal sg = makeBadMicVocal (rate, 3.0f, -12.0f);
            for (int k = 0; k < 6; ++k)
            {
                VocalChain c; c.prepare (rate, 4096);
                std::vector<float> L = sg.x, R = sg.x;
                int pos = 0; bool ok = true; float pk = 0;
                while (pos < (int) L.size())
                {
                    Params p;
                    p.style = (int) (rng() % 4); p.inGainDb = -24 + 48 * u (rng); p.autoGain = rng() & 1;
                    p.rescue = u (rng); p.gate = u (rng); p.punch = u (rng); p.deess = u (rng);
                    p.warmth = u (rng); p.air = u (rng); p.width = u (rng); p.delay = u (rng); p.reverb = u (rng);
                    p.delaySync = (int) (rng() % 6); p.mix = u (rng); p.outGainDb = -24 + 36 * u (rng); p.limiter = true;
                    c.setParams (p);
                    c.setBpm (60 + 140 * u (rng));
                    const int b = std::min (1 + (int) (rng() % 4096u), (int) L.size() - pos);
                    c.process (L.data() + pos, R.data() + pos, b);
                    for (int i = pos; i < pos + b; ++i) { ok &= std::isfinite (L[i]) && std::isfinite (R[i]); pk = std::max ({ pk, std::abs (L[i]), std::abs (R[i]) }); }
                    pos += b;
                }
                ++runs;
                CHECK (ok, "fuzz NaN at fs=%.0f", rate);
                CHECK (pk <= dsp::dbToGain (-1.0f) + 1e-4f, "fuzz exceeded ceiling at fs=%.0f (%.2f dB)", rate, dsp::gainToDb (pk));
            }
        }
        // extreme: full-scale noise + all knobs max, limiter off -> must stay finite
        {
            VocalChain c; c.prepare (44100, 512);
            Params p; p.inGainDb = 24; p.outGainDb = 12; p.punch = p.warmth = p.air = p.width = p.delay = p.reverb = 1; p.limiter = false; p.deess = 1; p.rescue = 1;
            c.setParams (p);
            std::mt19937 r2 (5); std::uniform_real_distribution<float> uu (-1, 1);
            std::vector<float> L (44100 * 10), R (44100 * 10);
            for (size_t i = 0; i < L.size(); ++i) { L[i] = uu (r2); R[i] = uu (r2); }
            runChain (c, L, R, 333);
            bool ok = true; for (size_t i = 0; i < L.size(); ++i) ok &= std::isfinite (L[i]) && std::abs (L[i]) < 100.0f;
            CHECK (ok, "extreme settings unstable");
            ++runs;
        }
        // silence in -> silence out (no self-oscillation / denormal storms)
        {
            VocalChain c; c.prepare (48000, 512); Params p; p.delay = 1; p.reverb = 1; c.setParams (p);
            std::vector<float> L (48000 * 5, 0.0f), R (48000 * 5, 0.0f);
            L[1000] = R[1000] = 0.5f;
            runChain (c, L, R, 512);
            float tail = 0; for (size_t i = L.size() - 4800; i < L.size(); ++i) tail = std::max (tail, std::abs (L[i]));
            std::printf ("  impulse tail after 5 s: %.1f dB\n", dsp::gainToDb (tail));
            CHECK (tail < dsp::dbToGain (-60.0f), "tail does not decay");
            ++runs;
        }
        std::printf ("  %d fuzz runs done\n", runs);
    }

    std::printf ("\n%s (%d failures)\n", failures ? "TESTS FAILED" : "ALL TESTS PASSED", failures);
    return failures ? 1 : 0;
}
