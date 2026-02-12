/*
  ==============================================================================

    PluginProcessor.cpp
    Created: 6 Feb 2026
    Description: Implementation of Audio Logic and DSP connection

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
SmartEqAudioProcessor::SmartEqAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
     : AudioProcessor (BusesProperties()
                     .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                     .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                     .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)),
#endif
       apvts(*this, nullptr, "Parameters", createParameterLayout())
{
}

SmartEqAudioProcessor::~SmartEqAudioProcessor()
{
}

//==============================================================================
// Define all parameters here
juce::AudioProcessorValueTreeState::ParameterLayout SmartEqAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto createFloatParam = [](juce::String id, juce::String name, float min, float max, float def) {
        return std::make_unique<juce::AudioParameterFloat>(id, name, 
            juce::NormalisableRange<float>(min, max, 0.01f), def);
    };

    auto createFreqParam = [](juce::String id, juce::String name, float def) {
        return std::make_unique<juce::AudioParameterFloat>(id, name,
            juce::NormalisableRange<float>(20.0f, 20000.0f, 1.0f, 0.25f), def); // 0.25 skew for log feel
    };

    // Generic Band Creator
    auto createBandParams = [&](int bandIndex, float defaultFreq, int defaultType, int defaultMode = 0) {
        juce::String prefix = "band" + juce::String(bandIndex) + "_";
        juce::String namePrefix = "Band " + juce::String(bandIndex) + " ";
        
        // --- Core EQ ---
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID(prefix + "active", 1), namePrefix + "Active", 0.0f, 1.0f, 0.0f)); 
        
        juce::StringArray types = { "Low Cut", "Low Shelf", "Bell", "High Shelf", "High Cut" };
        layout.add(std::make_unique<juce::AudioParameterChoice>(prefix + "type", namePrefix + "Type", types, defaultType));
        
        layout.add(createFreqParam(prefix + "freq", namePrefix + "Freq", defaultFreq));
        
        // Gain (dB) -24 to +24
        layout.add(std::make_unique<juce::AudioParameterFloat>(prefix + "gain", namePrefix + "Gain", 
            juce::NormalisableRange<float>(-24.0f, 24.0f, 0.1f), 0.0f));

        layout.add(createFloatParam(prefix + "q", namePrefix + "Q", 0.1f, 10.0f, 0.707f));
        
        // --- Advanced: Stereo Mode ---
        juce::StringArray modes = { "Stereo", "Left", "Right", "Mid", "Side" };
        // Default mode passed here
        layout.add(std::make_unique<juce::AudioParameterChoice>(prefix + "mode", namePrefix + "Mode", modes, defaultMode));

        // --- Advanced: Dynamics ---
        layout.add(std::make_unique<juce::AudioParameterBool>(prefix + "dyn_active", namePrefix + "Dyn Active", false));
        
        // Threshold: -60dB to 0dB
        layout.add(std::make_unique<juce::AudioParameterFloat>(prefix + "dyn_thresh", namePrefix + "Threshold", 
            juce::NormalisableRange<float>(-60.0f, 0.0f, 0.5f), -20.0f));
            
        // Range: -24dB to +24dB (Max reduction/boost)
        // Default set to -6.0dB so effect is immediately audible/visible
        layout.add(std::make_unique<juce::AudioParameterFloat>(prefix + "dyn_range", namePrefix + "Dyn Range", 
            juce::NormalisableRange<float>(-24.0f, 24.0f, 0.1f), -6.0f));
            
        // Attack: 0.1ms to 500ms
        layout.add(createFloatParam(prefix + "dyn_attack", namePrefix + "Attack", 0.1f, 500.0f, 10.0f));
        
        // Release: 10ms to 2000ms
        layout.add(createFloatParam(prefix + "dyn_release", namePrefix + "Release", 10.0f, 2000.0f, 100.0f));
        
        // NEW: Slope (6, 12, 18, 24, 36, 48 dB/oct)
        juce::StringArray slopes = { "6dB", "12dB", "18dB", "24dB", "36dB", "48dB" };
        layout.add(std::make_unique<juce::AudioParameterChoice>(prefix + "slope", namePrefix + "Slope", slopes, 1));

        // NEW: Dynamic Source (Internal, Sidechain)
        juce::StringArray dynSources = { "Internal", "Sidechain" };
        layout.add(std::make_unique<juce::AudioParameterChoice>(prefix + "dyn_source", namePrefix + "Dyn Source", dynSources, 0));
    };

    // Bank 1: Stereo (Default Mode 0) - ALL INACTIVE BY DEFAULT (User adds on-demand)
    // --- BANK 1: STEREO (1-8) --- ALL INACTIVE BY DEFAULT
    // Default Type 0 (Low Cut) for Band 1, else 2 (Bell)
    createBandParams(1, 40.0f, 2, 0); 
    createBandParams(2, 200.0f, 2, 0);   
    createBandParams(3, 1000.0f, 2, 0);  
    createBandParams(4, 4000.0f, 2, 0);  
    createBandParams(5, 8000.0f, 2, 0);  // Changed to Bell (User Request)  
    createBandParams(6, 12000.0f, 2, 0); 
    createBandParams(7, 500.0f, 2, 0);   
    createBandParams(8, 2500.0f, 2, 0);  
    
    // --- BANK 2: MID (9-16) --- ALL INACTIVE BY DEFAULT
    // Default Mode 3 (Mid)
    createBandParams(9,  40.0f, 2, 3);   // Bell
    createBandParams(10, 200.0f, 2, 3);    
    createBandParams(11, 1000.0f, 2, 3); 
    createBandParams(12, 4000.0f, 2, 3); 
    createBandParams(13, 8000.0f, 2, 3); // Bell
    createBandParams(14, 12000.0f, 2, 3);
    createBandParams(15, 500.0f, 2, 3);  
    createBandParams(16, 2500.0f, 2, 3); 
    
    // --- BANK 3: SIDE (17-24) --- ALL INACTIVE BY DEFAULT
    // Default Mode 4 (Side)
    createBandParams(17, 40.0f, 2, 4);   // Bell
    createBandParams(18, 200.0f, 2, 4);    
    createBandParams(19, 1000.0f, 2, 4); 
    createBandParams(20, 4000.0f, 2, 4); 
    createBandParams(21, 8000.0f, 2, 4); // Bell
    createBandParams(22, 12000.0f, 2, 4);
    createBandParams(23, 500.0f, 2, 4);  
    createBandParams(24, 2500.0f, 2, 4); 
    
    // Global Master Switch (Controlled by UI Toggle)
    layout.add(std::make_unique<juce::AudioParameterBool>("global_ms_mode", "Global M/S Mode", false));

    // Global Output Gain
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("output_gain", 1), "Output Gain", -24.0f, 24.0f, 0.0f));
    
    // Auto Gain Toggle
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID("auto_gain", 1), "Auto Gain", false));

    // Analyzer Settings
    // Decay Rate: 0=Fast, 1=Medium, 2=Slow, 3=Infinite
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("analyzer_decay", 1), "Analyzer Decay", juce::StringArray{"Fast", "Medium", "Slow", "Infinite"}, 1));
    // Resolution: 0=Low(2048), 1=Med(4096), 2=High(8192)
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("analyzer_res", 1), "Analyzer Res", juce::StringArray{"2048", "4096", "8192"}, 1));
    // Source: 0=Pre, 1=Post, 2=Sidechain
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("analyzer_source", 1), "Analyzer Source", juce::StringArray{"Input", "Output", "Sidechain"}, 1));
    
    // NEW: Analyzer Tilt (Spectrum Slope)
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("analyzer_tilt", 1), "Analyzer Tilt (dB/oct)", -6.0f, 6.0f, 0.0f));

    // NEW: Phase Settings
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("phase_mode", 1), "Phase Mode", juce::StringArray{"Min Phase", "Linear Phase"}, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("phase_res", 1), "Phase Resolution", juce::StringArray{"2048", "4096", "8192", "16384"}, 1));

    return layout;
}

//==============================================================================
void SmartEqAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = samplesPerBlock;
    spec.numChannels = getTotalNumOutputChannels();

    dspEngine.prepare(spec);
    
    fftMid.prepare(sampleRate);
    fftSide.prepare(sampleRate);
    fftMidIn.prepare(sampleRate);
    fftSideIn.prepare(sampleRate);
    
    updateEngineParameters();
}

void SmartEqAudioProcessor::releaseResources()
{
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool SmartEqAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;

    return true;
}
#endif

void SmartEqAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused(midiMessages);
    juce::ScopedNoDenormals noDenormals;
    auto totalNumInputChannels  = getTotalNumInputChannels();
    auto totalNumOutputChannels = getTotalNumOutputChannels();

    // Clear unused output channels
    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    updateEngineParameters(); // Can optimize by checking dirty flag, but for now safe

    // NEW: Capture Input for Pre-EQ Visualization
    auto* inL = buffer.getReadPointer(0);
    auto* inR = (buffer.getNumChannels() > 1) ? buffer.getReadPointer(1) : nullptr;
    
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        float l = inL[i];
        float r = (inR != nullptr) ? inR[i] : l;
        float m = 0.5f * (l + r);
        float s = 0.5f * (l - r);
        fftMidIn.pushNextSample(m);
        fftSideIn.pushNextSample(s);
    }

    // Process DSP
    juce::dsp::AudioBlock<float> block(buffer);
    juce::dsp::AudioBlock<float> mainBlock = block.getSubsetChannelBlock(0, totalNumInputChannels); // Safety? 
    // Actually block(buffer) uses all channels.
    // We should treat "block" as Main Bus only for dspEngine.process?
    // dspEngine.process assumes block is Main.
    // If buffer has sidechain channels appened, dspEngine might process them if we pass the whole buffer!
    // We must pass ONLY Main channels to dspEngine.process(block).
    
    // int mainNumChannels = getTotalNumInputChannels(); // REMOVED: unused
    // getMainBusNumInputChannels() is better.
    int mainInChannels = getMainBusNumInputChannels();
    juce::dsp::AudioBlock<float> mainAudioBlock = block.getSubsetChannelBlock(0, mainInChannels);

    // Extract Sidechain
    juce::dsp::AudioBlock<float> sidechainBlock;
    if (auto* scBus = getBus(true, 1))
    {
        if (scBus->isEnabled())
        {
            int scIdx = scBus->getChannelIndexInProcessBlockBuffer(0);
            int scCh = scBus->getCurrentLayout().size();
            if (scIdx + scCh <= buffer.getNumChannels())
                sidechainBlock = block.getSubsetChannelBlock(scIdx, scCh);
        }
    }

    juce::dsp::ProcessContextReplacing<float> context(mainAudioBlock); 
    dspEngine.process(mainAudioBlock, sidechainBlock);

    // Feed Dual FFT (Mid & Side)
    // Even if input is Mono, we treat as Mid=Input, Side=0
    auto* left = buffer.getReadPointer(0);
    auto* right = (buffer.getNumChannels() > 1) ? buffer.getReadPointer(1) : nullptr;
    
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        float l = left[i];
        float r = (right != nullptr) ? right[i] : l; // Treat mono as dual-mono

        float m = 0.0f;
        float s = 0.0f;
        
        // NEW: Check Monitoring Mode to ensure correct FFT feed
        auto mode = dspEngine.getMonitoringMode();
        using MM = my_dsp::EqDspEngine::MonitoringMode;

        if (mode == MM::SideOnly)
        {
            // Output is Side on both L/R -> taking 'l' extracts Side
            s = l; 
            m = 0.0f; 
        }
        else if (mode == MM::MidOnly)
        {
            // Output is Mid on both L/R
            m = l;
            s = 0.0f;
        }
        else
        {
            // Normal Stereo
            m = 0.5f * (l + r);
            s = 0.5f * (l - r);
        }
        
        fftMid.pushNextSample(m);  // Mid (or Sum)
        fftSide.pushNextSample(s); // Side (or Difference)
    }
}

void SmartEqAudioProcessor::updateEngineParameters()
{
    my_dsp::EqParameters params;
    
    if (auto* p = apvts.getRawParameterValue("global_ms_mode"))
        params.masterStereoMode = *p;
        
    if (auto* p = apvts.getRawParameterValue("auto_gain"))
        params.autoGain = *p > 0.5f;

    // NEW: Phase Settings
    if (auto* p = apvts.getRawParameterValue("phase_mode"))
        params.phaseMode = (int)*p;
    
    if (auto* p = apvts.getRawParameterValue("phase_res")) {
        int idx = (int)*p;
        params.phaseRes = 2048 << idx;
    }
        
    static const int slopeMap[] = { 6, 12, 18, 24, 36, 48 };

    auto updateBand = [&](int index) {
        juce::String prefix = "band" + juce::String(index + 1) + "_";
        auto& band = params.bands[index];

        band.active = *apvts.getRawParameterValue(prefix + "active") > 0.5f;
        band.type   = (int)*apvts.getRawParameterValue(prefix + "type");
        band.frequency = *apvts.getRawParameterValue(prefix + "freq");
        band.quality   = *apvts.getRawParameterValue(prefix + "q");
        band.gainDb = *apvts.getRawParameterValue(prefix + "gain");
        band.stereoMode = (int)*apvts.getRawParameterValue(prefix + "mode");
        
        // NEW: Map Slope
        int slopeIdx = (int)*apvts.getRawParameterValue(prefix + "slope");
        if (slopeIdx >= 0 && slopeIdx < 6) band.slope = slopeMap[slopeIdx];
        else band.slope = 12; // Default
        
        band.dynamics.active = *apvts.getRawParameterValue(prefix + "dyn_active") > 0.5f;
        band.dynamics.thresholdDb = *apvts.getRawParameterValue(prefix + "dyn_thresh");
        band.dynamics.rangeDb = *apvts.getRawParameterValue(prefix + "dyn_range");
        band.dynamics.attackMs = *apvts.getRawParameterValue(prefix + "dyn_attack");
        band.dynamics.releaseMs = *apvts.getRawParameterValue(prefix + "dyn_release");
        
        // NEW: Map Source
        if (auto* p = apvts.getRawParameterValue(prefix + "dyn_source"))
            band.dynamics.source = (int)*p;
    };

    for (int i = 0; i < 24; ++i)
        updateBand(i);

    // NEW: Update FFT Resolution
    int resIndex = 1; // Default
    if (auto* p = apvts.getRawParameterValue("analyzer_res"))
        resIndex = (int)*p;
    
    int targetOrder = 11 + resIndex; // 0->11, 1->12, 2->13
    
    // SimpleFFT::setOrder checks for change internally
    fftMid.setOrder(targetOrder);
    fftSide.setOrder(targetOrder);
    fftMidIn.setOrder(targetOrder);
    fftSideIn.setOrder(targetOrder);

    dspEngine.updateParameters(params);

    // NEW: Latency Reporting
    int currentLatency = getLatencySamples();
    int newLatency = 0;
    dspEngine.setLatencySamples(newLatency);
    if (newLatency != currentLatency)
        setLatencySamples(newLatency);
}

//==============================================================================
bool SmartEqAudioProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* SmartEqAudioProcessor::createEditor()
{
    return new SmartEqAudioProcessorEditor (*this);
}

//==============================================================================
void SmartEqAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void SmartEqAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState.get() != nullptr)
        if (xmlState->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

//==============================================================================
// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SmartEqAudioProcessor();
}
