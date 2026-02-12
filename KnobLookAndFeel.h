/*
  ==============================================================================

    KnobLookAndFeel.h
    Created: 10 Feb 2026
    Description: Kirchhoff EQ-inspired rotary knob rendering

  ==============================================================================
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class KnobLookAndFeel : public juce::LookAndFeel_V4
{
public:
    KnobLookAndFeel()
    {
        // Modern dark theme colors
        setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xFF00D9FF));
        setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xFF333333));
        setColour(juce::Slider::thumbColourId, juce::Colours::white);
        setColour(juce::Slider::textBoxTextColourId, juce::Colours::white);
        setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0x00000000)); // Transparent
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0x00000000));
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                         float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                         juce::Slider& slider) override
    {
        auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(10);
        auto radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) / 2.0f;
        auto toAngle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
        auto lineW = juce::jmin(8.0f, radius * 0.5f);
        auto arcRadius = radius - lineW * 0.5f;

        // Background circle
        g.setColour(juce::Colour(0xFF1A1A1F));
        g.fillEllipse(bounds);

        // Outer ring (track)
        juce::Path backgroundArc;
        backgroundArc.addCentredArc(bounds.getCentreX(),
                                   bounds.getCentreY(),
                                   arcRadius,
                                   arcRadius,
                                   0.0f,
                                   rotaryStartAngle,
                                   rotaryEndAngle,
                                   true);

        g.setColour(slider.findColour(juce::Slider::rotarySliderOutlineColourId));
        g.strokePath(backgroundArc, juce::PathStrokeType(lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Value arc (filled portion)
        if (slider.isEnabled())
        {
            juce::Path valueArc;
            valueArc.addCentredArc(bounds.getCentreX(),
                                  bounds.getCentreY(),
                                  arcRadius,
                                  arcRadius,
                                  0.0f,
                                  rotaryStartAngle,
                                  toAngle,
                                  true);

            auto fillColour = slider.findColour(juce::Slider::rotarySliderFillColourId);
            
            // Glow effect
            g.setColour(fillColour.withAlpha(0.3f));
            g.strokePath(valueArc, juce::PathStrokeType(lineW + 4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            
            g.setColour(fillColour);
            g.strokePath(valueArc, juce::PathStrokeType(lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Pointer (indicator line)
        juce::Path p;
        auto pointerLength = radius * 0.6f;
        auto pointerThickness = 3.0f;
        p.addRectangle(-pointerThickness * 0.5f, -radius * 0.85f, pointerThickness, pointerLength);
        p.applyTransform(juce::AffineTransform::rotation(toAngle).translated(bounds.getCentreX(), bounds.getCentreY()));

        g.setColour(slider.findColour(juce::Slider::thumbColourId));
        g.fillPath(p);

        // Center dot
        auto centerDotRadius = radius * 0.15f;
        g.setColour(juce::Colour(0xFF2A2A2F));
        g.fillEllipse(bounds.getCentreX() - centerDotRadius, 
                     bounds.getCentreY() - centerDotRadius, 
                     centerDotRadius * 2.0f, 
                     centerDotRadius * 2.0f);
    }

    juce::Label* createSliderTextBox(juce::Slider& slider) override
    {
        auto* l = new juce::Label();
        l->setJustificationType(juce::Justification::centred);
        l->setColour(juce::Label::textColourId, slider.findColour(juce::Slider::textBoxTextColourId));
        l->setColour(juce::Label::backgroundColourId, slider.findColour(juce::Slider::textBoxBackgroundColourId));
        l->setColour(juce::Label::outlineColourId, slider.findColour(juce::Slider::textBoxOutlineColourId));
        l->setColour(juce::Label::textWhenEditingColourId, slider.findColour(juce::Slider::textBoxTextColourId));
        l->setFont(juce::FontOptions(12.0f).withStyle("Bold"));
        
        return l;
    }

    void setKnobColour(juce::Colour colour)
    {
        setColour(juce::Slider::rotarySliderFillColourId, colour);
    }
};
