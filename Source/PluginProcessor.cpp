#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    struct Preset
    {
        const char* name;
        int style;
        float rescue, gate, deess, punch, warmth, air, width, delay, reverb;
        int sync;
    };

    // style: 0 Trap, 1 Plug, 2 Detroit, 3 West Coast   | values in %   | sync 0 = Auto
    const Preset presets[] =
    {
        { "Trap - Lead",                 0, 50, 50, 50, 50, 40, 50, 25, 20, 15, 0 },
        { "Trap - Ad-libs",              0, 50, 55, 55, 60, 45, 60, 70, 45, 30, 0 },
        { "Plug - Lead",                 1, 50, 45, 50, 45, 30, 60, 30, 25, 25, 0 },
        { "Plug - Dreamy",               1, 45, 45, 50, 40, 30, 70, 55, 40, 45, 0 },
        { "Detroit - Aggressive",        2, 50, 55, 55, 75, 65, 35, 10, 15,  8, 0 },
        { "Detroit - Hard Double",       2, 50, 55, 55, 70, 60, 40, 55, 20, 10, 0 },
        { "West Coast - Clean",          3, 50, 50, 50, 55, 45, 50, 20, 20, 15, 0 },
        { "West Coast - Bounce",         3, 50, 50, 50, 60, 50, 50, 35, 35, 20, 2 },
        { "Bad Mic Rescue (USB)",        0, 85, 70, 65, 55, 50, 65, 25, 20, 15, 0 },
        { "Phone / Headset Rescue",      0, 100, 80, 70, 60, 55, 75, 30, 20, 20, 0 },
    };
    constexpr int numPresets = (int) (sizeof (presets) / sizeof (presets[0]));

    juce::String percentText (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }
    juce::String dbText (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }
}

//==============================================================================
UChainAudioProcessor::UChainAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "uChainState", createLayout())
{
    pStyle    = apvts.getRawParameterValue (ParamID::style);
    pRescue   = apvts.getRawParameterValue (ParamID::rescue);
    pGate     = apvts.getRawParameterValue (ParamID::gate);
    pDeess    = apvts.getRawParameterValue (ParamID::deess);
    pPunch    = apvts.getRawParameterValue (ParamID::punch);
    pWarmth   = apvts.getRawParameterValue (ParamID::warmth);
    pAir      = apvts.getRawParameterValue (ParamID::air);
    pWidth    = apvts.getRawParameterValue (ParamID::width);
    pDelay    = apvts.getRawParameterValue (ParamID::delay);
    pReverb   = apvts.getRawParameterValue (ParamID::reverb);
    pSync     = apvts.getRawParameterValue (ParamID::delaySync);
    pInput    = apvts.getRawParameterValue (ParamID::input);
    pOutput   = apvts.getRawParameterValue (ParamID::output);
    pMix      = apvts.getRawParameterValue (ParamID::mix);
    pAutoGain = apvts.getRawParameterValue (ParamID::autoGain);
    pLimiter  = apvts.getRawParameterValue (ParamID::limiter);
}

juce::AudioProcessorValueTreeState::ParameterLayout UChainAudioProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto pct = [&] (const char* id, const char* name, float def)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                        NormalisableRange<float> (0.0f, 100.0f, 0.1f), def,
                        AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (percentText)));
    };

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::style, 1 }, "Style",
                    StringArray { "Trap", "Plug", "Detroit", "West Coast" }, 0));

    pct (ParamID::rescue, "Mic Rescue", 50.0f);
    pct (ParamID::gate,   "Gate",       50.0f);
    pct (ParamID::deess,  "De-Ess",     50.0f);
    pct (ParamID::punch,  "Punch",      50.0f);
    pct (ParamID::warmth, "Warmth",     40.0f);
    pct (ParamID::air,    "Air",        50.0f);
    pct (ParamID::width,  "Width",      25.0f);
    pct (ParamID::delay,  "Delay",      20.0f);
    pct (ParamID::reverb, "Reverb",     15.0f);

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::delaySync, 1 }, "Delay Time",
                    StringArray { "Auto", "1/4", "1/8", "1/8 D", "1/16", "Slap" }, 0));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::input, 1 }, "Input",
                    NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
                    AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::output, 1 }, "Output",
                    NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
                    AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText)));
    pct (ParamID::mix, "Mix", 100.0f);

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamID::autoGain, 1 }, "Auto Gain", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamID::limiter, 1 }, "Limiter", true));

    return layout;
}

//==============================================================================
bool UChainAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    return in.size() <= out.size();
}

void UChainAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    chain.prepare (sampleRate, samplesPerBlock);
    chain.setParams (readParams());
    scratch.setSize (1, juce::jmax (512, samplesPerBlock), false, true, true);
    setLatencySamples (chain.getLatencySamples());
}

uchain::Params UChainAudioProcessor::readParams() const noexcept
{
    uchain::Params p;
    p.style     = (int) pStyle->load();
    p.rescue    = pRescue->load() * 0.01f;
    p.gate      = pGate->load() * 0.01f;
    p.deess     = pDeess->load() * 0.01f;
    p.punch     = pPunch->load() * 0.01f;
    p.warmth    = pWarmth->load() * 0.01f;
    p.air       = pAir->load() * 0.01f;
    p.width     = pWidth->load() * 0.01f;
    p.delay     = pDelay->load() * 0.01f;
    p.reverb    = pReverb->load() * 0.01f;
    p.delaySync = (int) pSync->load();
    p.inGainDb  = pInput->load();
    p.outGainDb = pOutput->load();
    p.mix       = pMix->load() * 0.01f;
    p.autoGain  = pAutoGain->load() > 0.5f;
    p.limiter   = pLimiter->load() > 0.5f;
    return p;
}

void UChainAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int n = buffer.getNumSamples();
    if (n == 0 || numOut == 0) return;

    for (int ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, n);

    chain.setParams (readParams());

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                chain.setBpm (*bpm);

    float* L = buffer.getWritePointer (0);

    if (numOut >= 2)
    {
        if (numIn == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);   // mono in -> stereo out
        chain.process (L, buffer.getWritePointer (1), n);
    }
    else
    {
        // mono track: run the stereo engine and fold back to mono
        int done = 0;
        while (done < n)
        {
            const int len = juce::jmin (n - done, scratch.getNumSamples());
            float* R = scratch.getWritePointer (0);
            juce::FloatVectorOperations::copy (R, L + done, len);
            chain.process (L + done, R, len);
            for (int i = 0; i < len; ++i) L[done + i] = 0.5f * (L[done + i] + R[i]);
            done += len;
        }
    }

    const auto& m = chain.getMeters();
    inPeak.pushMax (m.inPeakDb);
    outPeak.pushMax (m.outPeakDb);
    compGr.pushMin (m.compGrDb);
    deessGr.pushMin (m.deessGrDb);
    gateGr.pushMin (m.gateGrDb);
    limGr.pushMin (m.limGrDb);
    autoGainDb.store (m.autoGainDb);
    noiseFloorDb.store (m.noiseFloorDb);
}

//==============================================================================
int UChainAudioProcessor::getNumPresets() { return numPresets; }

juce::String UChainAudioProcessor::getPresetName (int index)
{
    return juce::isPositiveAndBelow (index, numPresets) ? juce::String (presets[index].name) : juce::String();
}

void UChainAudioProcessor::applyPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, numPresets)) return;
    lastPreset = index;
    const auto& p = presets[index];

    auto set = [this] (const char* id, float value)
    {
        if (auto* param = apvts.getParameter (id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (value));
            param->endChangeGesture();
        }
    };

    set (ParamID::style,     (float) p.style);
    set (ParamID::rescue,    p.rescue);
    set (ParamID::gate,      p.gate);
    set (ParamID::deess,     p.deess);
    set (ParamID::punch,     p.punch);
    set (ParamID::warmth,    p.warmth);
    set (ParamID::air,       p.air);
    set (ParamID::width,     p.width);
    set (ParamID::delay,     p.delay);
    set (ParamID::reverb,    p.reverb);
    set (ParamID::delaySync, (float) p.sync);
    set (ParamID::mix,       100.0f);
}

//==============================================================================
void UChainAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", lastPreset.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void UChainAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            lastPreset = juce::jlimit (0, numPresets - 1, (int) tree.getProperty ("preset", 0));
            apvts.replaceState (tree);
        }
}

juce::AudioProcessorEditor* UChainAudioProcessor::createEditor()
{
    return new UChainAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new UChainAudioProcessor();
}
