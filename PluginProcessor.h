/*
  ==============================================================================

    PluginProcessor.h
    Created: 6 Feb 2026
    Description: Full Processor Header with APVTS and DSP integration

  ==============================================================================
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "EqDspEngine.h"
#include "SimpleFFT.h"

//==============================================================================
class SmartEqAudioProcessor  : public juce::AudioProcessor
{
public:
    //==============================================================================
    SmartEqAudioProcessor();
    ~SmartEqAudioProcessor() override;

    // Public accessors for Editor
    my_dsp::EqDspEngine& getDspEngine() { return dspEngine; }
    
    SimpleFFT& getFFTMid() { return fftMid; }
    SimpleFFT& getFFTSide() { return fftSide; }
    SimpleFFT& getFFTMidIn() { return fftMidIn; }
    SimpleFFT& getFFTSideIn() { return fftSideIn; }

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override { return "Smart EQ"; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    //==============================================================================
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int /*index*/) override {}
    const juce::String getProgramName (int /*index*/) override { return {}; }
    void changeProgramName (int /*index*/, const juce::String& /*newName*/) override {}

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    
    //==============================================================================
    // Expose APVTS for Editor
    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }

private:
    //==============================================================================
    // Helper to create parameters
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    
    // The State
    juce::AudioProcessorValueTreeState apvts;

    // The DSP Engine
    my_dsp::EqDspEngine dspEngine;
    
    // The FFT Engines (Mid and Side separated)
    // The FFT Engines (Mid and Side separated)
    SimpleFFT fftMid, fftSide;     // Post-EQ (Output)
    SimpleFFT fftMidIn, fftSideIn; // Pre-EQ (Input)
    
    // Parameter synchronization helper
    void updateEngineParameters();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SmartEqAudioProcessor)
};
