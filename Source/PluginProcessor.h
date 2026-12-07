#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/VocalChain.h"

namespace ParamID
{
    inline constexpr const char* style     = "style";
    inline constexpr const char* rescue    = "rescue";
    inline constexpr const char* gate      = "gate";
    inline constexpr const char* deess     = "deess";
    inline constexpr const char* punch     = "punch";
    inline constexpr const char* warmth    = "warmth";
    inline constexpr const char* air       = "air";
    inline constexpr const char* width     = "width";
    inline constexpr const char* delay     = "delay";
    inline constexpr const char* reverb    = "reverb";
    inline constexpr const char* delaySync = "delaySync";
    inline constexpr const char* input     = "input";
    inline constexpr const char* output    = "output";
    inline constexpr const char* mix       = "mix";
    inline constexpr const char* autoGain  = "autoGain";
    inline constexpr const char* limiter   = "limiter";
}

//==============================================================================
class UChainAudioProcessor : public juce::AudioProcessor
{
public:
    UChainAudioProcessor();
    ~UChainAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    // Host programs are kept to a single one on purpose: factory presets live in the
    // plugin's own menu so a host can never overwrite saved settings with a preset.
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    static int getNumPresets();
    static juce::String getPresetName (int index);
    void applyPreset (int index);
    int getLastPreset() const noexcept { return lastPreset; }

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    // ---- meters (written by the audio thread, read + reset by the UI) ----
    struct Meter
    {
        std::atomic<float> value;
        float resetTo;
        explicit Meter (float r) : value (r), resetTo (r) {}
        void pushMax (float v) noexcept { float o = value.load(); while (v > o && ! value.compare_exchange_weak (o, v)) {} }
        void pushMin (float v) noexcept { float o = value.load(); while (v < o && ! value.compare_exchange_weak (o, v)) {} }
        float take() noexcept { return value.exchange (resetTo); }
    };

    Meter inPeak { -100.0f }, outPeak { -100.0f }, compGr { 0.0f }, deessGr { 0.0f }, gateGr { 0.0f }, limGr { 0.0f };
    std::atomic<float> autoGainDb { 0.0f }, noiseFloorDb { -100.0f };

private:
    uchain::VocalChain chain;
    juce::AudioBuffer<float> scratch;
    std::atomic<int> lastPreset { 0 };

    std::atomic<float>* pStyle = nullptr;  std::atomic<float>* pRescue = nullptr; std::atomic<float>* pGate = nullptr;
    std::atomic<float>* pDeess = nullptr;  std::atomic<float>* pPunch = nullptr;  std::atomic<float>* pWarmth = nullptr;
    std::atomic<float>* pAir = nullptr;    std::atomic<float>* pWidth = nullptr;  std::atomic<float>* pDelay = nullptr;
    std::atomic<float>* pReverb = nullptr; std::atomic<float>* pSync = nullptr;   std::atomic<float>* pInput = nullptr;
    std::atomic<float>* pOutput = nullptr; std::atomic<float>* pMix = nullptr;    std::atomic<float>* pAutoGain = nullptr;
    std::atomic<float>* pLimiter = nullptr;

    uchain::Params readParams() const noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UChainAudioProcessor)
};
