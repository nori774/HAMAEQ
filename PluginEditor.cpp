/*
  ==============================================================================

    PluginEditor.cpp
    Created: 6 Feb 2026
    Updated: 6 Feb 2026
    Description: Implementation of Editor GUI with full linkage

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
//==============================================================================
SmartEqAudioProcessorEditor::SmartEqAudioProcessorEditor (SmartEqAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p), graphComponent(p)
{
    // Apply LookAndFeel
    juce::LookAndFeel::setDefaultLookAndFeel(&pinkPopLookAndFeel);

    // Graph - 100% View
    addAndMakeVisible(graphComponent);

    // Info Label - Overlay at BOTTOM, smaller and click-through
    // Specifying "Meiryo" explicitly to fix Mojibake
    infoLabel.setFont(juce::FontOptions("Meiryo", 12.0f, juce::Font::plain));
    infoLabel.setJustificationType(juce::Justification::centred); 
    infoLabel.setColour(juce::Label::textColourId, juce::Colour(0xFFFF69B4)); 
    infoLabel.setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack); // Transparent
    infoLabel.setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack); // No border
    infoLabel.setInterceptsMouseClicks(false, false); // Allow clicks to pass through
    addAndMakeVisible(infoLabel);
    
    // Connect Tooltip Callback
    graphComponent.onHoverAction = [this](const juce::String& text) {
        if (text.isEmpty())
            infoLabel.setText("", juce::dontSendNotification); // Clear when empty
        else
            infoLabel.setText(text, juce::dontSendNotification);
    };
    
    // NEW: Analyzer Button
    addAndMakeVisible(analyzerSettingsButton);
    analyzerSettingsButton.setButtonText("Analyzer");
    analyzerSettingsButton.onClick = [this] { graphComponent.toggleAnalyzerSettings(); };

    // NEW: Phase Settings Button
    addAndMakeVisible(phaseSettingsButton);
    phaseSettingsButton.setButtonText("Phase");
    phaseSettingsButton.onClick = [this] { 
        juce::PopupMenu m;
        auto& apvts = audioProcessor.getAPVTS();
        
        // Mode Submenu
        auto* modeParam = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter("phase_mode"));
        juce::PopupMenu modeMenu;
        if (modeParam) {
            for (int i = 0; i < modeParam->choices.size(); ++i)
                modeMenu.addItem(i + 1, modeParam->choices[i], true, i == modeParam->getIndex());
        }
        
        m.addSubMenu("Phase Mode", modeMenu);
        
        // Quality/Resolution Submenu
        auto* resParam = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter("phase_res"));
        juce::PopupMenu resMenu;
        if (resParam) {
            for (int i = 0; i < resParam->choices.size(); ++i)
                resMenu.addItem(100 + i + 1, resParam->choices[i], true, i == resParam->getIndex());
        }
        
        m.addSubMenu("Linear Phase Quality (Latency)", resMenu);
        
        m.showMenuAsync(juce::PopupMenu::Options(), [this, modeParam, resParam](int result) {
            if (result >= 1 && result <= 2 && modeParam) modeParam->setValueNotifyingHost(modeParam->getNormalisableRange().convertTo0to1(result - 1));
            else if (result >= 101 && result <= 104 && resParam) resParam->setValueNotifyingHost(resParam->getNormalisableRange().convertTo0to1(result - 101));
        });
    };

    // NEW: Auto Gain Button (Toggle)
    addAndMakeVisible(autoGainButton);
    autoGainButton.setButtonText("Auto Gain");
    autoGainButton.setClickingTogglesState(true);
    autoGainButton.setColour(juce::TextButton::buttonOnColourId, juce::Colours::limegreen); // distinct
    autoGainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(audioProcessor.getAPVTS(), "auto_gain", autoGainButton);

    // NEW: Lock Button
    addAndMakeVisible(resizeLockButton);
    resizeLockButton.setButtonText("Lock Size");
    // Ensure initial state matches window
    resizeLockButton.setToggleState(!isResizable(), juce::dontSendNotification);
    resizeLockButton.setClickingTogglesState(true);
    resizeLockButton.onClick = [this] { setResizable(!resizeLockButton.getToggleState(), !resizeLockButton.getToggleState()); };

    // Make sure editor is resizable
    setResizable(true, true);
    setSize (1000, 600); // Standard "Big" UI size
}

SmartEqAudioProcessorEditor::~SmartEqAudioProcessorEditor()
{
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
}

//==============================================================================
void SmartEqAudioProcessorEditor::paint (juce::Graphics& g)
{
    // Background is handled by GraphComponent
    g.fillAll(juce::Colours::black); 
}

void SmartEqAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();
    
    // NEW: Header Layout (Top Right Overlay)
    // We'll place them at the very bottom along with info label or better yet, top right of the graph
    // Let's put them at the bottom right for now, next to info label
    
    auto bottomArea = area.removeFromBottom(24);
    resizeLockButton.setBounds(bottomArea.removeFromRight(80).reduced(2));
    bottomArea.removeFromRight(5);
    analyzerSettingsButton.setBounds(bottomArea.removeFromRight(80).reduced(2));
    bottomArea.removeFromRight(5);
    phaseSettingsButton.setBounds(bottomArea.removeFromRight(80).reduced(2));
    bottomArea.removeFromRight(5);
    autoGainButton.setBounds(bottomArea.removeFromRight(80).reduced(2));
    bottomArea.removeFromRight(5);
    
    // Floating Info Label at BOTTOM stripe - Minimal Height
    auto helpArea = area.removeFromBottom(20);
    infoLabel.setBounds(helpArea);
    
    graphComponent.setBounds(area); // Graph takes the rest (Top)
}
