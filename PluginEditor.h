/*
  ==============================================================================

    PluginEditor.h
    Created: 6 Feb 2026
    Updated: 6 Feb 2026 (Full Implementation)
    Description: Main Editor GUI implementing Pink Pop theme and educational tooltips

  ==============================================================================
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "PinkPopLookAndFeel.h"
#include "SmartComponents.h"
#include "SpectrumGraphComponent.h"

//==============================================================================
class SmartEqAudioProcessorEditor  : public juce::AudioProcessorEditor
{
public:
    SmartEqAudioProcessorEditor (SmartEqAudioProcessor&);
    ~SmartEqAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // Reference to the processor
    SmartEqAudioProcessor& audioProcessor;

    // Custom LookAndFeel
    PinkPopLookAndFeel pinkPopLookAndFeel;

    // Graph Component (Now the main view)
    SpectrumGraphComponent graphComponent;
    
    // -- Attachments --
    // Note: Attachments are now managed inside the Graph Component's overlay panel logic.
    // Or we keep them here if we want to share them? 
    // Actually, for a floating panel, we create/destroy components dynamically or hide/show them.
    // For simplicity in this step, let's clear the old static members.
    // The GraphComponent will need to access APVTS directly or we move attachment logic there.
    
    // NEW: Header Buttons
    juce::TextButton analyzerSettingsButton;
    juce::TextButton phaseSettingsButton; // NEW
    juce::TextButton resizeLockButton;
    juce::TextButton autoGainButton; // NEW
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoGainAttachment;

    // Info Label (Tooltip) - Keep this for now
    juce::Label infoLabel;




    const juce::String defaultInfoText = juce::String::fromUTF8("パラメータにマウスを合わせてね！解説が出るよ！");

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SmartEqAudioProcessorEditor)
};
