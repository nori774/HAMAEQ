/*
  ==============================================================================

    SmartComponents.h
    Created: 6 Feb 2026
    Description: UI Components with educational interaction capabilities

  ==============================================================================
*/

#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

/**
 * SmartSlider
 * A slider that triggers a callback when the mouse hovers over it,
 * sending an explanatory string to be displayed elsewhere.
 */
class SmartSlider : public juce::Slider
{
public:
    // Callback function types
    using HoverCallback = std::function<void(const juce::String&)>;
    using ExitCallback = std::function<void()>;

    // Callbacks to be set by the parent Editor
    HoverCallback onOneHover;
    ExitCallback onHoverExit;

    // The educational text associated with this slider
    juce::String explanation;
    
    // Parameter ID for internal tracking if needed
    juce::String parameterID;

    SmartSlider(const juce::String& paramId, const juce::String& helpText) 
        : parameterID(paramId), explanation(helpText) 
    {
        // Default style settings can go here if needed
        setTextBoxStyle(juce::Slider::TextBoxBelow, false, 80, 20);
    }

    void mouseEnter(const juce::MouseEvent& e) override
    {
        juce::Slider::mouseEnter(e);
        if (onOneHover)
            onOneHover(explanation);
    }

    void mouseExit(const juce::MouseEvent& e) override
    {
        juce::Slider::mouseExit(e);
        if (onHoverExit)
            onHoverExit();
    }
};
