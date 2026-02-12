/*
  ==============================================================================

    PinkPopLookAndFeel.h
    Created: 6 Feb 2026
    Description: Custom LookAndFeel for "Pink Pop" theme

  ==============================================================================
*/

#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

class PinkPopLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PinkPopLookAndFeel()
    {
        // Define Color Palette
        // Background: LavenderBlush usually ~0xFFFFF0F5, we make it opaque
        setColour(juce::ResizableWindow::backgroundColourId, juce::Colour(0xFFFFF0F5)); 
        
        // Accents
        setColour(juce::Slider::thumbColourId, juce::Colour(0xFFFF69B4)); // HotPink
        setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xFFC71585)); // MediumVioletRed
        setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colours::white);
        
        // Text
        setColour(juce::Label::textColourId, juce::Colour(0xFFC71585));
        setColour(juce::GroupComponent::textColourId, juce::Colour(0xFFC71585));
        setColour(juce::GroupComponent::outlineColourId, juce::Colour(0xFFFFB6C1)); // LightPink
        
        // NEW: PopupMenu Customization
        setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xFF200510)); // Very Dark Pink/Black
        setColour(juce::PopupMenu::textColourId, juce::Colours::white);
        setColour(juce::PopupMenu::headerTextColourId, juce::Colour(0xFFFF69B4)); // HotPink
        setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xFFFF1493)); // DeepPink
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    }

    // Modern flat vector drawing for Rotary Sliders
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                          const float rotaryStartAngle, const float rotaryEndAngle,
                          juce::Slider& slider) override
    {
        auto radius = (float)juce::jmin(width / 2, height / 2) - 4.0f;
        auto centreX = (float)x + (float)width * 0.5f;
        auto centreY = (float)y + (float)height * 0.5f;
        auto rx = centreX - radius;
        auto ry = centreY - radius;
        auto rw = radius * 2.0f;
        
        auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        // 1. Background Circle (Light Pink)
        g.setColour(juce::Colour(0xFFFFB6C1)); // LightPink
        g.fillEllipse(rx, ry, rw, rw);

        // 2. Track (Background Arc)
        juce::Path p;
        auto arcWidth = 5.0f;
        p.addArc(rx + arcWidth/2, ry + arcWidth/2, rw - arcWidth, rw - arcWidth, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(juce::Colours::white);
        g.strokePath(p, juce::PathStrokeType(arcWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 3. Value Arc (Darker Pink)
        if (slider.isEnabled())
        {
            juce::Path valuePath;
            valuePath.addArc(rx + arcWidth/2, ry + arcWidth/2, rw - arcWidth, rw - arcWidth, rotaryStartAngle, angle, true);
            g.setColour(findColour(juce::Slider::rotarySliderFillColourId));
            g.strokePath(valuePath, juce::PathStrokeType(arcWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 4. Thumb Indicator (Small white dot)
        juce::Path pointer;
        auto pointerRadius = 4.0f;
        // Position it at the top of the circle (before rotation) inside the rim
        pointer.addEllipse(-pointerRadius, -radius + 8.0f, pointerRadius * 2.0f, pointerRadius * 2.0f);
        
        // Rotate around center
        pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(centreX, centreY));
        
        g.setColour(juce::Colours::white);
        g.fillPath(pointer);
    }
    // Override removed to avoid compilation error with getTypeface()
};
