/*
  ==============================================================================

    SpectrumGraphComponent.h
    Created: 6 Feb 2026
    Updated: 7 Feb 2026 (Phase 6: Docked Panel & Strict M/S)
    Description: Interactive EQ Graph with Docked Control Panel

  ==============================================================================
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "PinkPopLookAndFeel.h"
#include "SmartComponents.h"
#include "KnobLookAndFeel.h" // NEW: Custom knob styling

// =============================================================================
// Band Control Panel (Docked Version)
// =============================================================================
class BandControlOverlay : public juce::Component
{
public:
    BandControlOverlay(SmartEqAudioProcessor& p) : audioProcessor(p)
    {
        // Layout adjusted for uniform spacing - Force Rebuild
        // --- Header / Type ---
        addAndMakeVisible(typeCombo);
        typeCombo.addItemList({ "Low Cut", "Low Shelf", "Bell", "High Shelf", "High Cut" }, 1);
        typeCombo.setTooltip(juce::String::fromUTF8("フィルタの種類"));
        
        addAndMakeVisible(slopeCombo);
        slopeCombo.addItemList({ "6dB", "12dB", "18dB", "24dB", "36dB", "48dB" }, 1);
        slopeCombo.setTooltip("Filter Slope");

        addAndMakeVisible(modeCombo);
        modeCombo.addItemList({ "Stereo", "Mid", "Side" }, 1); // IDs: 1, 4, 5 typically mapped
        // Note: We'll manage items dynamically in setBand
        modeCombo.setTooltip(juce::String::fromUTF8("処理モード (L/R/Mid/Side)"));

        // --- Main Controls ---
        auto setupLabel = [this](juce::Label& lbl)
        {
            addAndMakeVisible(lbl);
            lbl.setFont(juce::FontOptions(12.0f));
            lbl.setJustificationType(juce::Justification::centred);
            lbl.setColour(juce::Label::textColourId, juce::Colours::lightgrey);
        };

        setupLabel(freqLabel);
        setupLabel(gainLabel);
        setupLabel(qLabel);
        setupLabel(threshLabel);
        setupLabel(rangeLabel);
        setupLabel(attackLabel);
        setupLabel(releaseLabel);

        // NEW: Configure knob colors (Kirchhoff-style)
        freqKnobLAF.setKnobColour(juce::Colour(0xFF00D9FF)); // Cyan
        gainKnobLAF.setKnobColour(juce::Colour(0xFFFF69B4)); // Pink
        qKnobLAF.setKnobColour(juce::Colour(0xFFFFD700));    // Gold
        dynKnobLAF.setKnobColour(juce::Colour(0xFFFF8C00));  // Orange

        addControl(freqSlider, "Freq", " Hz", &freqKnobLAF);
        addControl(gainSlider, "Gain", " dB", &gainKnobLAF);
        addControl(qSlider,    "Q",    "",     &qKnobLAF);
        
        // --- Dynamics ---
        addAndMakeVisible(dynActiveButton);
        dynActiveButton.setTooltip(juce::String::fromUTF8("ダイナクス処理を有効化"));
        
        // NEW: Source Combo (hidden by default until active)
        addAndMakeVisible(dynSourceCombo);
        dynSourceCombo.addItemList({ "Internal", "Sidechain" }, 1);
        dynSourceCombo.setTooltip("Detector Source");
        
        addControl(threshSlider, "Thresh", " dB", &dynKnobLAF);
        addControl(rangeSlider,  "Range",  " dB", &dynKnobLAF);
        addControl(attackSlider, "Attack", " ms", &dynKnobLAF);
        addControl(releaseSlider,"Release"," ms", &dynKnobLAF);
    }

    void setBand(int bandIndex)
    {
        currentBandIndex = bandIndex;
        
        // Clear old attachments first
        typeAtt.reset(); modeAtt.reset();
        freqAtt.reset(); gainAtt.reset(); qAtt.reset();
        dynActiveAtt.reset(); dynSourceAtt.reset(); // NEW
        threshAtt.reset(); rangeAtt.reset(); attackAtt.reset(); releaseAtt.reset();

        if (bandIndex == -1) {
            // Optional: Disable all controls instead of hiding if we want a persistent panel?
            // For now, let's just keep it visible but maybe disabled or show "No Selection"
            // But usually simply hiding/showing controls or resetting them is better if we want a static look.
            // Let's just return and let the paint handle "No Band Selected".
            bandName = "No Selection";
            setEnabled(false);
            return;
        }
        setEnabled(true);

        bool isMidBank = (bandIndex >= 8 && bandIndex < 16);
        bool isSideBank = (bandIndex >= 16);

        juce::String prefix = "band" + juce::String(bandIndex + 1) + "_";
        auto& apvts = audioProcessor.getAPVTS();
        
        // --- Update Combo Box for M/S Logic ---
        modeCombo.clear();
        if (isMidBank)
        {
             // Force Mid
             modeCombo.addItem("Mid", 4); 
             modeCombo.setSelectedId(4, juce::dontSendNotification);
             modeCombo.setEnabled(false); // Lock it
             bandName = "Mid Band " + juce::String((bandIndex - 8) + 1);
        }
        else if (isSideBank)
        {
             // Force Side
             modeCombo.addItem("Side", 5); 
             modeCombo.setSelectedId(5, juce::dontSendNotification);
             modeCombo.setEnabled(false); // Lock it
             bandName = "Side Band " + juce::String((bandIndex - 16) + 1);
        }
        else
        {
             // Stereo Bank (0-7)
             modeCombo.addItem("Stereo", 1);
             modeCombo.addItem("Left", 2);
             modeCombo.addItem("Right", 3);
             modeCombo.addItem("Mid", 4);
             modeCombo.addItem("Side", 5);
             modeCombo.setEnabled(true);
             bandName = "Stereo Band " + juce::String(bandIndex + 1);
        }
        
        // --- CRITICAL FIX: Ensure Parameter Matches enforced Mode ---
        // Defaults might be 0 (Stereo) in old state, but UI forces "Mid" (4) or "Side" (5).
        // We must push this enforcement to the parameter if needed.
        if (!modeCombo.isEnabled())
        {
             if (auto* p = apvts.getParameter(prefix + "mode"))
             {
                 int targetIndex = isMidBank ? 3 : (isSideBank ? 4 : 0);
                 float targetVal = p->getNormalisableRange().convertTo0to1((float)targetIndex);
                 
                 // If current value is significantly different, force update
                 if (std::abs(p->getValue() - targetVal) > 0.01f)
                 {
                     p->setValueNotifyingHost(targetVal);
                 }
             }
        }

        // Create Attachments
        typeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, prefix + "type", typeCombo);
        slopeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, prefix + "slope", slopeCombo); // NEW
        
        // Only attach mode if enabled (otherwise we forced it above)
        if (modeCombo.isEnabled())
            modeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, prefix + "mode", modeCombo);
        
        freqAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts,   prefix + "freq", freqSlider);
        gainAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts,   prefix + "gain", gainSlider);
        qAtt    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts,   prefix + "q",    qSlider);
        


        dynActiveAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, prefix + "dyn_active", dynActiveButton);
        dynSourceAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, prefix + "dyn_source", dynSourceCombo); // NEW
        
        threshAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, prefix + "dyn_thresh", threshSlider);
        rangeAtt  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, prefix + "dyn_range",  rangeSlider);
        attackAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, prefix + "dyn_attack", attackSlider);
        releaseAtt= std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, prefix + "dyn_release",releaseSlider);
        
        // NEW: Trigger layout update when dynamic active is toggled
        dynActiveButton.onClick = [this] { resized(); };
        
        repaint();
    }
    
    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        
        // NEW: Floating Panel Background (Semi-transparent black with blur effect)
        g.setColour(juce::Colour(0xCC000000));
        g.fillRoundedRectangle(bounds, 8.0f);
        
        // Border glow
        g.setColour(juce::Colours::white.withAlpha(0.1f));
        g.drawRoundedRectangle(bounds.reduced(1), 8.0f, 2.0f);
        
        // Band name at left
        g.setColour(juce::Colours::white);
        g.setFont(juce::FontOptions(14.0f).withStyle("Bold"));
        g.drawText(bandName, 10, 5, 200, 20, juce::Justification::left, false);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        
        // Check if dynamics are active
        bool dynActive = dynActiveButton.getToggleState();
        
        // NEW: Horizontal layout - Type/Mode on left, then knobs in a row
        auto topRow = area.removeFromTop(30).reduced(10, 5);
        
        // Type & Mode combos
        // NEW: Removed Mode Combo as requested. Just Type combo.
        typeCombo.setBounds(topRow.removeFromLeft(100)); // Shrink for Slope 
        topRow.removeFromLeft(5);
        slopeCombo.setBounds(topRow.removeFromLeft(60)); // Add Slope
        topRow.removeFromLeft(10);

        // modeCombo.setBounds(topRow.removeFromLeft(100)); // REMOVED
        modeCombo.setVisible(false);
        topRow.removeFromLeft(20);
        
        // Dynamic toggle button (small)
        dynActiveButton.setBounds(topRow.removeFromLeft(100));
        
        // NEW: Source Combo
        if (dynActive) {
            topRow.removeFromLeft(5);
            dynSourceCombo.setVisible(true);
            dynSourceCombo.setBounds(topRow.removeFromLeft(80));
        } else {
            dynSourceCombo.setVisible(false);
        }
        
        // Knobs row (remaining 50px height)
        auto knobArea = area.reduced(10, 0);
        int knobSize = 60; // Slightly smaller to fit all
        int spacing = 8;
        
        // Filter knobs
        auto freqArea = knobArea.removeFromLeft(knobSize + spacing);
        freqLabel.setBounds(freqArea.removeFromTop(12));
        freqSlider.setBounds(freqArea.reduced(2, 0));
        
        auto gainArea = knobArea.removeFromLeft(knobSize + spacing);
        gainLabel.setBounds(gainArea.removeFromTop(12));
        gainSlider.setBounds(gainArea.reduced(2, 0));
        
        auto qArea = knobArea.removeFromLeft(knobSize + spacing);
        qLabel.setBounds(qArea.removeFromTop(12));
        qSlider.setBounds(qArea.reduced(2, 0));
        
        // Dynamics knobs (only if active)
        if (dynActive)
        {
            knobArea.removeFromLeft(20); // Separator
            
            auto threshArea = knobArea.removeFromLeft(knobSize + spacing);
            threshLabel.setBounds(threshArea.removeFromTop(12));
            threshSlider.setBounds(threshArea.reduced(2, 0));
            threshSlider.setVisible(true);
            threshLabel.setVisible(true);
            
            auto rangeArea = knobArea.removeFromLeft(knobSize + spacing);
            rangeLabel.setBounds(rangeArea.removeFromTop(12));
            rangeSlider.setBounds(rangeArea.reduced(2, 0));
            rangeSlider.setVisible(true);
            rangeLabel.setVisible(true);
            
            auto attackArea = knobArea.removeFromLeft(knobSize + spacing);
            attackLabel.setBounds(attackArea.removeFromTop(12));
            attackSlider.setBounds(attackArea.reduced(2, 0));
            attackSlider.setVisible(true);
            attackLabel.setVisible(true);
            
            auto releaseArea = knobArea.removeFromLeft(knobSize + spacing);
            releaseLabel.setBounds(releaseArea.removeFromTop(12));
            releaseSlider.setBounds(releaseArea.reduced(2, 0));
            releaseSlider.setVisible(true);
            releaseLabel.setVisible(true);
        }
        else
        {
            // Hide dynamics controls
            threshSlider.setVisible(false);
            threshLabel.setVisible(false);
            rangeSlider.setVisible(false);
            rangeLabel.setVisible(false);
            attackSlider.setVisible(false);
            attackLabel.setVisible(false);
            releaseSlider.setVisible(false);
            releaseLabel.setVisible(false);
        }
    }
    
    // ... Override drawLabel to be simpler or use paint
    // Re-implementing paint to match the new resized layout carefully.
    // Let's use getX() from components to place labels?
    // Can't access getX() easily inside paint for child components unless we iterate.
    // Easiest is to manually align or use Labels.
    // I will use `addAndMakeVisible` for Labels initialized in constructor? 
    // No, strictly requested "names listed firmly".
    // I will use paint, but updated with correct coordinates.




private:
    SmartEqAudioProcessor& audioProcessor;
    int currentBandIndex = -1;
    juce::String bandName = "Select a Band";

    juce::ComboBox typeCombo, modeCombo, slopeCombo; // NEW: Slope Combo
    juce::ComboBox dynSourceCombo; // NEW: Dynamic Source
    juce::ToggleButton dynActiveButton { "Dynamic Active" };

    class LabelledSlider : public juce::Slider
    {
    public:
        // NEW: Changed to Rotary style for knob UI
        LabelledSlider() : juce::Slider(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow) {}
    };
    
    LabelledSlider freqSlider, gainSlider, qSlider;
    LabelledSlider threshSlider, rangeSlider, attackSlider, releaseSlider;
    
    // NEW: Knob LookAndFeel instances for different colors
    KnobLookAndFeel freqKnobLAF, gainKnobLAF, qKnobLAF, dynKnobLAF;
    
    // Explicit Labels for above knobs
    juce::Label freqLabel   { "fl", "FREQ" };
    juce::Label gainLabel   { "gl", "GAIN" };
    juce::Label qLabel      { "ql", "Q" };
    juce::Label threshLabel { "tl", "THRESH" };
    juce::Label rangeLabel  { "rl", "RANGE" };
    juce::Label attackLabel { "al", "ATTACK" };
    juce::Label releaseLabel{ "rll","RELEASE" };

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> typeAtt, modeAtt, slopeAtt; // NEW: slopeAtt
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> dynSourceAtt; // NEW
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> freqAtt, gainAtt, qAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> dynActiveAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> threshAtt, rangeAtt, attackAtt, releaseAtt;

    void addControl(LabelledSlider& slider, const juce::String& label, const juce::String& suffix, KnobLookAndFeel* knobLAF = nullptr)
    {
        addAndMakeVisible(slider);
        slider.setTextValueSuffix(suffix);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 80, 20);
        slider.setNumDecimalPlacesToDisplay(1);
        slider.setTooltip(label);
        
        // NEW: Apply knob styling if provided
        if (knobLAF != nullptr)
            slider.setLookAndFeel(knobLAF);
    }
};

//==============================================================================
// SpectrumGraphComponent with Docked Overlay
//==============================================================================
class SpectrumGraphComponent : public juce::Component, public juce::Timer, public juce::AudioProcessorValueTreeState::Listener
{
public:
    std::function<void(const juce::String&)> onHoverAction;

    // --- Members for Dual Scope ---
    std::vector<float> scopeDataMid, scopeDataSide;
    juce::Path scopePathMid, scopePathSide;

    ~SpectrumGraphComponent() override
    {
         stopTimer();
         audioProcessor.getAPVTS().removeParameterListener("global_ms_mode", this);
    }

    // NEW: Parameter Listener for robust state handling
    void parameterChanged(const juce::String& parameterID, float newValue) override
    {
        juce::ignoreUnused(newValue);
        if (parameterID == "global_ms_mode")
        {
             // Clear solo mode immediately when switching modes
             if (soloedBand != -1)
             {
                 soloedBand = -1;
                 audioProcessor.getDspEngine().setBandSolo(-1, false);
                 // Trigger repaint on message thread
                 repaint();
             }
        }
    }

    void timerCallback() override
    {
        // Sync API
        if (auto* p = audioProcessor.getAPVTS().getParameter("global_ms_mode"))
        {
            bool paramState = p->getValue() > 0.5f;
            if (msViewParams.getToggleState() != paramState) {
                msViewParams.setToggleState(paramState, juce::dontSendNotification);
                updateMSControlsVisibility(); // Update visibility immediately
            }
        }
        
        // Ensure Monitoring Mode is synced (Backup for any state loss)
        updateMonitoringMode();

        // Decay Logic constants
        // Decay Logic
        float decayRate = 1.5f; // Default Medium
        if (auto* p = audioProcessor.getAPVTS().getRawParameterValue("analyzer_decay"))
        {
            float val = *p;
            if (val < 0.5f) decayRate = 3.0f; // Fast
            else if (val < 1.5f) decayRate = 1.5f; // Medium
            else if (val < 2.5f) decayRate = 0.5f; // Slow
            else decayRate = 0.0f; // Infinite
        }

        // Helper to process decay
        auto processDecay = [&](std::vector<float>& raw, std::vector<float>& display)
        {
            if (raw.size() != display.size()) display.resize(raw.size(), -100.0f);
            
            for (size_t i = 0; i < raw.size(); ++i)
            {
                float rawDb = raw[i]; // Data is already in dB from SimpleFFT
                // Clamp to reasonable range
                if (rawDb < -100.0f) rawDb = -100.0f;
                
                if (rawDb > display[i])
                    display[i] = rawDb; // Instant attack
                else
                    display[i] -= decayRate; // Slow decay
                
                if (display[i] < -100.0f) display[i] = -100.0f;
            }
        };

        bool newMid = audioProcessor.getFFTMid().getNextBlock(scopeDataMid);
        bool newSide = audioProcessor.getFFTSide().getNextBlock(scopeDataSide);
        bool newMidIn = audioProcessor.getFFTMidIn().getNextBlock(scopeDataMidIn);
        bool newSideIn = audioProcessor.getFFTSideIn().getNextBlock(scopeDataSideIn);
        juce::ignoreUnused(newMid, newSide, newMidIn, newSideIn);
        
        // Always process decay if we have data (even if no new block, to animate decay)
        processDecay(scopeDataMid, displayDataMid);
        processDecay(scopeDataSide, displayDataSide);
        processDecay(scopeDataMidIn, displayDataMidIn);
        processDecay(scopeDataSideIn, displayDataSideIn);

        prepareScopePaths(); // Always update paths for decay animation
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds();
        // Graph is FULL view now
        auto graphBounds = area; 
        
        // NEW: Pure Black Background (Professional Style)
        // NEW: Subtle Gradient Background (Rich/Premium feel)
        juce::ColourGradient bgGrad(juce::Colour(0xFF050505), 0, 0, 
                                    juce::Colour(0xFF181818), 0, (float)area.getHeight(), false);
        g.setGradientFill(bgGrad);
        g.fillAll(); // Use gradient logic implies fillRect(area) but fillAll works with setGradientFill in some contexts, 
                     // but safer to use fillRect with gradient.
        g.fillRect(area);

        drawGrid(g, graphBounds.toFloat());

        // NEW: Draw "Before" state (0dB reference line) - faintly visible
        float centerY = mapDbToY(0.0f, static_cast<float>(graphBounds.getHeight()));
        g.setColour(juce::Colours::white.withAlpha(0.15f));
        g.drawLine(0.0f, centerY, static_cast<float>(graphBounds.getWidth()), centerY, 1.5f);

        // Scope
        // Scope
        bool isMS = msViewParams.getToggleState();
        
        // NEW: Get Analyzer Source
        // 0=Input, 1=Output, 2=Sidechain
        auto& apvts = audioProcessor.getAPVTS();
        float sourceVal = 1.0f; // Default Output
        if (auto* p = apvts.getRawParameterValue("analyzer_source")) sourceVal = *p;
        int source = (int)sourceVal; 
        
        // Define styles
        auto drawScopeLine = [&](juce::Path& p, juce::Colour c, bool isMain)
        {
             if (p.isEmpty()) return;
             
             if (isMain)
             {
                 // Main Style: Bright, Glow, Fill
                 juce::Colour mainColor = c;
                 
                 // Soft Fill
                 juce::ColourGradient grad(mainColor.withAlpha(0.15f), 0, graphBounds.getHeight(),
                                          mainColor.withAlpha(0.0f), 0, mapDbToY(0.0f, graphBounds.getHeight()), false);
                 g.setGradientFill(grad);
                 // Need to close path for fill, but path is open stroke. 
                 // Fill works if start/end are managed, but stroke is safer.
                 // let's just use stroke glow.
                 
                 // Glow
                 g.setColour(mainColor.withAlpha(0.3f));
                 g.strokePath(p, juce::PathStrokeType(4.0f));
                 // Core
                 g.setColour(mainColor);
                 g.strokePath(p, juce::PathStrokeType(1.5f));
             }
             else
             {
                 // Secondary Style: Faint
                 g.setColour(c.withAlpha(0.15f));
                 g.strokePath(p, juce::PathStrokeType(1.0f));
             }
        };

        if (isMS) {
            // M/S View
            // Source 0 (Input): Show MidIn/SideIn as Main
            // Source 1 (Output): Show Mid/Side as Main
            // We always show "Other" as faint?
            
            bool showMid = showMidButton.getToggleState();
            bool showSide = showSideButton.getToggleState();

            // Draw Faint Layer first
            if (source == 1) // Output is Main -> Input is Faint
            {
                drawScopeLine(scopePathMidIn, juce::Colours::yellow, false);
                drawScopeLine(scopePathSideIn, juce::Colours::cyan, false);
            }
            else // Input is Main -> Output is Faint? Or Input is just Main.
            {
               // If Input selected, maybe we don't show Output at all? 
               // Or show Output faint? Let's show Output faint if Source=0.
               if (showMid) drawScopeLine(scopePathMid, juce::Colours::yellow, false);
               if (showSide) drawScopeLine(scopePathSide, juce::Colours::cyan, false);
            }

            // Draw Main Layer
            if (source == 1) // Output Main
            {
                if (showMid) drawScopeLine(scopePathMid, juce::Colours::yellow, true);
                if (showSide) drawScopeLine(scopePathSide, juce::Colours::cyan, true);
            }
            else if (source == 0) // Input Main
            {
                 // Input doesn't have Mid/Side buttons filtering usually, 
                 // but we can respect them if we assume Input is also M/S encoded?
                 // Our FFT logic does M/S encoding for Input.
                 if (showMid) drawScopeLine(scopePathMidIn, juce::Colours::yellow, true);
                 if (showSide) drawScopeLine(scopePathSideIn, juce::Colours::cyan, true);
            }
        } else {
            // Stereo View (L+R Sum / Mid)
            // Color: Pink (Output), White/Grey (Input)
            
            juce::Colour outColor = juce::Colour(0xFFFF69B4); // Pink
            juce::Colour inColor = juce::Colours::white;
            
            if (source == 1) // Output Main
            {
                drawScopeLine(scopePathMidIn, inColor, false); // Input Faint
                drawScopeLine(scopePathMid, outColor, true);   // Output Main
            }
            else if (source == 0) // Input Main
            {
                drawScopeLine(scopePathMid, outColor, false); // Output Faint
                drawScopeLine(scopePathMidIn, inColor, true); // Input Main
            }
            else // Sidechain?
            {
                // Just draw Output Main for now
                drawScopeLine(scopePathMid, outColor, true);
            }
        }
        
        drawResponseCurve(g, graphBounds.toFloat());
        // NEW: Draw Keyboard
        drawKeyboard(g, graphBounds.toFloat());

        drawNodes(g, graphBounds.toFloat());
        
        // NEW: Draw selection rectangle if dragging
        if (isDraggingSelection && !selectionRectangle.isEmpty())
        {
            g.setColour(juce::Colours::white.withAlpha(0.2f));
            g.fillRect(selectionRectangle);
            g.setColour(juce::Colours::white.withAlpha(0.6f));
            g.drawRect(selectionRectangle, 2);
        }
    }

    juce::ToggleButton msViewParams { "M/S View" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> msViewAtt;
    juce::ToggleButton showMidButton { "Mid" }, showSideButton { "Side" };
    juce::TextButton resetAllButton { "Reset All Bands" }; // NEW: Reset button

    SpectrumGraphComponent(SmartEqAudioProcessor& p) : audioProcessor(p), overlay(p)
    {
        // NEW: Start with overlay hidden (shows only when band selected)
        addAndMakeVisible(overlay);
        overlay.setVisible(false);

        // NEW: Enable keyboard focus for Delete key
        setWantsKeyboardFocus(true);

        // M/S Controls
        addAndMakeVisible(msViewParams);
        msViewAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            audioProcessor.getAPVTS(), "global_ms_mode", msViewParams);
        
        msViewParams.setColour(juce::ToggleButton::textColourId, juce::Colours::white);
        msViewParams.onClick = [this] { 
            updateMSControlsVisibility(); 
            // NEW: Clear Solo on Mode Switch
            if (soloedBand != -1) {
                soloedBand = -1;
                audioProcessor.getDspEngine().setBandSolo(-1, false);
            }
            repaint(); 
        };
        
        addAndMakeVisible(showMidButton);
        addAndMakeVisible(showSideButton);
        showMidButton.setToggleState(true, juce::dontSendNotification);
        showSideButton.setToggleState(true, juce::dontSendNotification);

        // NEW: Clear Solo on View Change
        showMidButton.onClick = [this] { 
            if (soloedBand != -1) {
                 soloedBand = -1;
                 audioProcessor.getDspEngine().setBandSolo(-1, false);
            }
            repaint();
        };
        showSideButton.onClick = [this] { 
            if (soloedBand != -1) {
                 soloedBand = -1;
                 audioProcessor.getDspEngine().setBandSolo(-1, false);
            }
            repaint();
        };
        
        showMidButton.setColour(juce::ToggleButton::tickColourId, juce::Colours::yellow);
        showMidButton.setColour(juce::ToggleButton::textColourId, juce::Colours::yellow);
        showSideButton.setColour(juce::ToggleButton::tickColourId, juce::Colours::cyan);
        showSideButton.setColour(juce::ToggleButton::textColourId, juce::Colours::cyan);
        
        // NEW: Reset All Bands button
        addAndMakeVisible(resetAllButton);
        resetAllButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF8B0000)); // Dark red
        resetAllButton.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
        resetAllButton.onClick = [this] 
        {
            auto& apvts = audioProcessor.getAPVTS();
            for (int i=0; i<24; ++i)
            {
                juce::String prefix = "band" + juce::String(i + 1) + "_";
                
                // Reset Active
                if (auto* p = apvts.getParameter(prefix + "active")) p->setValueNotifyingHost(0.0f);
                
                // Reset Gain to 0dB
                if (auto* p = apvts.getParameter(prefix + "gain")) p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(0.0f));
                
                // Reset Type (Band 1 -> Bell/2, others -> Bell/2)
                if (auto* p = apvts.getParameter(prefix + "type")) 
                {
                     if (auto* fp = dynamic_cast<juce::AudioParameterFloat*>(p))
                         fp->setValueNotifyingHost(fp->getNormalisableRange().convertTo0to1(2.0f));
                     else if (auto* cp = dynamic_cast<juce::AudioParameterChoice*>(p))
                         cp->setValueNotifyingHost(cp->getNormalisableRange().convertTo0to1(2.0f));
                }
            }
            
            // Also clear solo
            soloedBand = -1;
            audioProcessor.getDspEngine().setBandSolo(-1, false);
            repaint();
        };
        
        // Remove duplicate onClick handlers for showMid/SideButton (already defined above)
        // Move listener registration here
        audioProcessor.getAPVTS().addParameterListener("global_ms_mode", this);

        updateMSControlsVisibility();
        startTimer(60); // 60ms interval (approx 16fps) for lighter load
    }
    
    void updateMSControlsVisibility()
    {
        bool isMS = msViewParams.getToggleState();
        showMidButton.setVisible(isMS);
        showSideButton.setVisible(isMS);
        updateMonitoringMode();
    }

    void updateMonitoringMode()
    {
        bool isMS = msViewParams.getToggleState();
        bool m = showMidButton.getToggleState();
        bool s = showSideButton.getToggleState();
        
        using Mode = my_dsp::EqDspEngine::MonitoringMode;

        if (!isMS) {
            audioProcessor.getDspEngine().setMonitoringMode(Mode::Stereo);
        } else {
            if (m && s) audioProcessor.getDspEngine().setMonitoringMode(Mode::Stereo);
            else if (m && !s) audioProcessor.getDspEngine().setMonitoringMode(Mode::MidOnly);
            else if (!m && s) audioProcessor.getDspEngine().setMonitoringMode(Mode::SideOnly);
            else audioProcessor.getDspEngine().setMonitoringMode(Mode::Mute);
        }
    }



    // NEW: Analyzer Settings Popup
    void toggleAnalyzerSettings()
    {
        juce::PopupMenu menu;
        menu.addSectionHeader("Analyzer Settings");
        
        auto& apvts = audioProcessor.getAPVTS();
        
        if (auto* p = apvts.getRawParameterValue("analyzer_decay"))
        {
            menu.addItem(1, "Decay: Fast", true, *p < 0.5f);
            menu.addItem(2, "Decay: Medium", true, *p >= 0.5f && *p < 1.5f);
            menu.addItem(3, "Decay: Slow", true, *p >= 1.5f && *p < 2.5f);
            menu.addItem(4, "Decay: Infinite", true, *p >= 2.5f);
        }
        menu.addSeparator();
        
        if (auto* p = apvts.getRawParameterValue("analyzer_res"))
        {
            menu.addItem(11, "Res: 2048", true, *p < 0.5f);
            menu.addItem(12, "Res: 4096", true, *p >= 0.5f && *p < 1.5f);
            menu.addItem(13, "Res: 8192", true, *p >= 1.5f);
        }
        menu.addSeparator();

        // NEW: Source Selection
        if (auto* p = apvts.getRawParameterValue("analyzer_source"))
        {
            menu.addItem(21, "Source: Input", true, *p < 0.5f);
            menu.addItem(22, "Source: Output", true, *p >= 0.5f && *p < 1.5f);
            menu.addItem(23, "Source: Sidechain", true, *p >= 1.5f);
        }
        menu.addSeparator();

        // NEW: Tilt Selection
        if (auto* p = apvts.getRawParameterValue("analyzer_tilt"))
        {
            float tilt = *p;
            menu.addItem(31, "Tilt: 0 dB/oct (Flat)", true, std::abs(tilt) < 0.1f);
            menu.addItem(32, "Tilt: 3.0 dB/oct", true, std::abs(tilt - 3.0f) < 0.1f);
            menu.addItem(33, "Tilt: 4.5 dB/oct (Pink)", true, std::abs(tilt - 4.5f) < 0.1f);
            menu.addItem(34, "Tilt: 6.0 dB/oct", true, std::abs(tilt - 6.0f) < 0.1f);
        }
        
        menu.showMenuAsync(juce::PopupMenu::Options(), [this, &apvts](int result) {
            if (result >= 1 && result <= 4) 
                if (auto* p = apvts.getParameter("analyzer_decay")) p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1((float)(result - 1)));
            
            if (result >= 11 && result <= 13) 
                if (auto* p = apvts.getParameter("analyzer_res")) p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1((float)(result - 11)));
            
            if (result >= 21 && result <= 23)
                if (auto* p = apvts.getParameter("analyzer_source")) p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1((float)(result - 21)));

            if (result == 31) if (auto* p = apvts.getParameter("analyzer_tilt")) p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(0.0f));
            if (result == 32) if (auto* p = apvts.getParameter("analyzer_tilt")) p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(3.0f));
            if (result == 33) if (auto* p = apvts.getParameter("analyzer_tilt")) p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(4.5f));
            if (result == 34) if (auto* p = apvts.getParameter("analyzer_tilt")) p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(6.0f));
        });
    }

    void resized() override
    {
        auto bounds = getLocalBounds();
        
        // NEW: Floating overlay (only visible when bands selected)
        // Position at top-center of graph area
        bool dynActive = false;
        if (!selectedBands.empty())
        {
            int firstBand = *selectedBands.begin();
            juce::String prefix = "band" + juce::String(firstBand + 1) + "_";
            if (auto* p = audioProcessor.getAPVTS().getParameter(prefix + "dyn_active"))
                dynActive = p->getValue() > 0.5f;
        }
        
        // NEW: Widen overlay to fit all dynamic controls (Attack/Release were hidden)
        int overlayWidth = dynActive ? 850 : 500;
        // Ensure it fits
        overlayWidth = std::min(overlayWidth, bounds.getWidth() - 20);
        int overlayHeight = 100;
        int overlayX = (bounds.getWidth() - overlayWidth) / 2;
        int overlayY = bounds.getHeight() - overlayHeight - 30; // Bottom position
        
        overlay.setBounds(overlayX, overlayY, overlayWidth, overlayHeight);
        
        // Top Left Controls in Graph Area
        auto topBar = bounds.reduced(10); 
        auto controls = topBar.removeFromTop(30);
        
        msViewParams.setBounds(controls.removeFromLeft(90));
        controls.removeFromLeft(10); 
        showMidButton.setBounds(controls.removeFromLeft(60));
        controls.removeFromLeft(5); 
        showSideButton.setBounds(controls.removeFromLeft(60));
        
        // NEW: Reset All Bands button (top-right)
        controls.removeFromLeft(10);
        resetAllButton.setBounds(controls.removeFromLeft(130));
        

    }

    // --- UI INTERACTION LOGIC ---
    // (Mouse logic below - see mouseDown, mouseDrag, mouseUp, mouseDoubleClick)
        
    
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        juce::ignoreUnused(e);
        // NEW: Work with multi-selection (adjust Q for first selected band)
        if (!selectedBands.empty())
        {
            int bandToAdjust = *selectedBands.begin();
            juce::String prefix = "band" + juce::String(bandToAdjust + 1) + "_";
            if (auto* p = audioProcessor.getAPVTS().getParameter(prefix + "q"))
            {
                float currentQ = p->convertFrom0to1(p->getValue());
                float newQ = currentQ * (wheel.deltaY > 0 ? 1.1f : 0.9f);
                newQ = juce::jlimit(0.1f, 10.0f, newQ);
                p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(newQ));
            }
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        auto bounds = getLocalBounds();
        if (!bounds.contains(e.position.toInt())) return;

        bool isMS = msViewParams.getToggleState();
        std::vector<int> bandsToCheck;
        if (!isMS) { for(int i=0; i<8; ++i) bandsToCheck.push_back(i); }
        else {
            if (showMidButton.getToggleState()) for(int i=8; i<16; ++i) bandsToCheck.push_back(i);
            if (showSideButton.getToggleState()) for(int i=16; i<24; ++i) bandsToCheck.push_back(i);
        }

        auto& apvts = audioProcessor.getAPVTS();
        
        // NEW: Check if clicking on existing band
        int clickedBand = -1;
        for (int i : bandsToCheck)
        {
            juce::String prefix = "band" + juce::String(i + 1) + "_";
            if (auto* p = apvts.getParameter(prefix + "active"))
                if (p->getValue() < 0.5f) continue; // Skip inactive

            auto pos = getBandPosition(i, bounds.toFloat());
            if (pos.getDistanceFrom(e.position) < 18.0f) 
            {
                clickedBand = i;
                break;
            }
        }
        
        // NEW: Single Click to Add Band (If clicked empty space)
        if (clickedBand == -1 && !e.mods.isRightButtonDown())
        {
            // Try to find inactive band to verify we can add one
             // Find inactive band in current bank (for adding new band)
            int bankStart = 0;
            int bankEnd = 8;
            
            if (isMS) {
                if (showMidButton.getToggleState()) { bankStart = 8; bankEnd = 16; }
                else if (showSideButton.getToggleState()) { bankStart = 16; bankEnd = 24; }
                else return; // No bank visible
            }
            
            int newBandIndex = -1;
            for (int i = bankStart; i < bankEnd; ++i)
            {
                 juce::String prefix = "band" + juce::String(i + 1) + "_";
                 if (auto* p = apvts.getParameter(prefix + "active"))
                     if (p->getValue() < 0.5f) { newBandIndex = i; break; }
            }

            if (newBandIndex != -1)
            {
                float freq = mapXToFreq(e.position.x, static_cast<float>(bounds.getWidth()));
                float db = mapYToDb(e.position.y, static_cast<float>(bounds.getHeight()));
                
                freq = juce::jlimit(20.0f, 20000.0f, freq);
                db = juce::jlimit(-30.0f, 30.0f, db);

                juce::String prefix = "band" + juce::String(newBandIndex + 1) + "_";
                
                // Set params
                if (auto* p = apvts.getParameter(prefix + "freq")) p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(freq));
                if (auto* p = apvts.getParameter(prefix + "gain")) p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(db));
                if (auto* p = apvts.getParameter(prefix + "active")) p->setValueNotifyingHost(1.0f);
                
                // Select the new band immediately
                clickedBand = newBandIndex;
                selectedBands.clear();
                selectedBands.insert(newBandIndex);
                overlay.setBand(newBandIndex);
                overlay.setVisible(true);
                
                // Prepare for drag
                draggedBandIndex = newBandIndex;
                dragStartPos = e.position;
                dragOriginalPositions.clear();
                dragOriginalPositions[newBandIndex] = getBandPosition(newBandIndex, bounds.toFloat());
                
                repaint();
                return; // Done, band added
            }
        }

        // NEW: Right-click context menu
        if (e.mods.isRightButtonDown() && clickedBand != -1)
        {
            showContextMenuForBand(clickedBand);
            return;
        }

        // NEW: Left-click handling
        if (clickedBand != -1)
        {
            // Clicked on existing band
            if (e.mods.isShiftDown())
            {
                // Shift+Click: Add/Remove from selection
                if (selectedBands.find(clickedBand) != selectedBands.end())
                    selectedBands.erase(clickedBand);
                else
                    selectedBands.insert(clickedBand);
            }
            else
            {
                // Regular click: Select single band (start drag)
                if (selectedBands.find(clickedBand) == selectedBands.end())
                {
                    selectedBands.clear();
                    selectedBands.insert(clickedBand);
                }
                draggedBandIndex = clickedBand;
                dragStartPos = e.position;
                
                // Store original positions for multi-move
                dragOriginalPositions.clear();
                for (int idx : selectedBands)
                {
                    dragOriginalPositions[idx] = getBandPosition(idx, bounds.toFloat());
                }
            }
            
            // Update overlay to show controls for first selected band
            if (!selectedBands.empty())
            {
                overlay.setBand(*selectedBands.begin());
                overlay.setVisible(true); // NEW: Show overlay when band selected
            }
            else
            {
                overlay.setVisible(false); // NEW: Hide overlay when nothing selected
            }
            
            repaint();
        }
        else
        {
            // Clicked on empty area: Start selection rectangle
            if (!e.mods.isShiftDown())
                selectedBands.clear();
            
            isDraggingSelection = true;
            selectionRectangle = juce::Rectangle<int>(e.position.toInt(), e.position.toInt());
            repaint();
        }
    }
    
    void mouseDrag(const juce::MouseEvent& e) override
    {
        auto bounds = getLocalBounds();
        
        if (draggedBandIndex != -1 && !selectedBands.empty())
        {
            // NEW: Multi-band dragging
            float deltaX = e.position.x - dragStartPos.x;
            float deltaY = e.position.y - dragStartPos.y;
            
            for (int idx : selectedBands)
            {
                auto originalPos = dragOriginalPositions[idx];
                float newX = originalPos.x + deltaX;
                float newY = originalPos.y + deltaY;
                
                float freq = mapXToFreq(newX, static_cast<float>(bounds.getWidth()));
                float db = mapYToDb(newY, static_cast<float>(bounds.getHeight()));
                
                freq = juce::jlimit(20.0f, 20000.0f, freq);
                db = juce::jlimit(-30.0f, 30.0f, db); 

                // NEW: Hoisted definitions
                auto& apvts = audioProcessor.getAPVTS();
                juce::String prefix = "band" + juce::String(idx + 1) + "_";

                if (auto* p = apvts.getParameter(prefix + "freq")) 
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(freq));
                if (auto* p = apvts.getParameter(prefix + "gain")) 
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(db));
            }
            
            
            // REMOVED: Ctrl+Drag Solo (User requested Double-Click Solo instead)
            // if (e.mods.isCtrlDown()) { ... }
            
            repaint();
        }
        else if (isDraggingSelection)
        {
            // NEW: Update selection rectangle
            selectionRectangle = juce::Rectangle<int>(
                juce::Point<int>(selectionRectangle.getX(), selectionRectangle.getY()),
                e.position.toInt()
            );
            
            // Select all bands inside rectangle
            bool isMS = msViewParams.getToggleState();
            std::vector<int> bandsToCheck;
            if (!isMS) { for(int i=0; i<8; ++i) bandsToCheck.push_back(i); }
            else {
                if (showMidButton.getToggleState()) for(int i=8; i<16; ++i) bandsToCheck.push_back(i);
                if (showSideButton.getToggleState()) for(int i=16; i<24; ++i) bandsToCheck.push_back(i);
            }
            
            auto& apvts = audioProcessor.getAPVTS();
            for (int i : bandsToCheck)
            {
                juce::String prefix = "band" + juce::String(i + 1) + "_";
                if (auto* p = apvts.getParameter(prefix + "active"))
                    if (p->getValue() < 0.5f) continue;
                
                auto pos = getBandPosition(i, bounds.toFloat());
                if (selectionRectangle.toFloat().contains(pos))
                {
                    selectedBands.insert(i);
                }
            }
            
            repaint();
        }
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        juce::ignoreUnused(e);
        // REMOVED: Cancel Solo Mode - User wants toggle behavior on Double-Click
        // audioProcessor.getDspEngine().setBandSolo(-1, false);

        draggedBandIndex = -1;
        isDraggingSelection = false;
        selectionRectangle = juce::Rectangle<int>();
        dragOriginalPositions.clear();
        repaint();
    }

    // NEW: Double-Click Handler (Restored for Solo)
    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        auto bounds = getLocalBounds();
        // Identify which bands are currently visible/interactive
        bool isMS = msViewParams.getToggleState();
        std::vector<int> bandsToCheck;
        if (!isMS) { for(int i=0; i<8; ++i) bandsToCheck.push_back(i); }
        else {
            if (showMidButton.getToggleState()) for(int i=8; i<16; ++i) bandsToCheck.push_back(i);
            if (showSideButton.getToggleState()) for(int i=16; i<24; ++i) bandsToCheck.push_back(i);
        }

        auto& apvts = audioProcessor.getAPVTS();

        for (int i : bandsToCheck)
        {
             juce::String prefix = "band" + juce::String(i + 1) + "_";
             if (auto* p = apvts.getParameter(prefix + "active"))
                 if (p->getValue() < 0.5f) continue; // Skip inactive

             auto pos = getBandPosition(i, bounds.toFloat());
             if (pos.getDistanceFrom(e.position) < 18.0f) 
             {
                 // Toggle Solo
                 if (soloedBand == i) {
                     soloedBand = -1;
                     audioProcessor.getDspEngine().setBandSolo(-1, false);
                 } else {
                     soloedBand = i;
                     audioProcessor.getDspEngine().setBandSolo(i, true);
                 }
                 repaint();
                 return; // Handled
             }
        }
    }

    // NEW: Keyboard Handler
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
        {
            // Delete all selected bands
            deleteSelectedBands();
            return true;
        }
        return false;
    }

    // NEW: Context Menu Handler
    void showContextMenuForBand(int bandIndex)
    {
        juce::PopupMenu menu;
        auto& apvts = audioProcessor.getAPVTS();
        juce::String prefix = "band" + juce::String(bandIndex + 1) + "_";
        
        // 1. Filter Type Section
        juce::PopupMenu typeMenu;
        int currentType = 2; // Default Bell
        if (auto* p = apvts.getParameter(prefix + "type"))
            currentType = (int)p->convertFrom0to1(p->getValue());
            
        typeMenu.addItem(100, "Low Cut", true, currentType == 0);
        typeMenu.addItem(101, "Low Shelf", true, currentType == 1);
        typeMenu.addItem(102, "Bell", true, currentType == 2);
        typeMenu.addItem(103, "High Shelf", true, currentType == 3);
        typeMenu.addItem(104, "High Cut", true, currentType == 4);
        
        menu.addSubMenu("Filter Type", typeMenu);

        // NEW: Slope Section
        juce::PopupMenu slopeMenu;
        int slopeIdx = 1; // Default 12dB
        if (auto* p = apvts.getParameter(prefix + "slope"))
             slopeIdx = (int)p->convertFrom0to1(p->getValue());

        slopeMenu.addItem(200, "6 dB/oct", true, slopeIdx == 0);
        slopeMenu.addItem(201, "12 dB/oct", true, slopeIdx == 1);
        slopeMenu.addItem(202, "18 dB/oct", true, slopeIdx == 2);
        slopeMenu.addItem(203, "24 dB/oct", true, slopeIdx == 3);
        slopeMenu.addItem(204, "36 dB/oct", true, slopeIdx == 4);
        slopeMenu.addItem(205, "48 dB/oct", true, slopeIdx == 5);
        
        menu.addSubMenu("Slope", slopeMenu);
        menu.addSeparator();

        // 2. Band Controls
        bool isActive = true;
        if (auto* p = apvts.getParameter(prefix + "active")) isActive = p->getValue() > 0.5f;
        
        bool isSolo = (soloedBand == bandIndex);
        
        menu.addItem(1, "Bypass Band", true, !isActive); // Check if bypassed
        menu.addItem(2, "Solo Band", true, isSolo);
        
        bool dynActive = false;
        if (auto* p = apvts.getParameter(prefix + "dyn_active")) dynActive = p->getValue() > 0.5f;
        menu.addItem(3, "Dynamic EQ", true, dynActive);
        
        menu.addItem(4, "Invert Gain");
        
        menu.addSeparator();
        menu.addItem(5, "Reset Band");
        menu.addItem(6, "Delete Band");
        
        menu.showMenuAsync(juce::PopupMenu::Options(), [this, bandIndex, &apvts, prefix](int result) {
            // Type Handling
            if (result >= 100 && result <= 104) {
                if (auto* p = apvts.getParameter(prefix + "type"))
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1((float)(result - 100)));
            }
            // Slope Handling
            else if (result >= 200 && result <= 205) {
                if (auto* p = apvts.getParameter(prefix + "slope"))
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1((float)(result - 200)));
            }
            // Control Handling
            else if (result == 1) { // Bypass (Toggle Active)
                 if (auto* p = apvts.getParameter(prefix + "active"))
                     p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
            }
            else if (result == 2) { // Solo
                 if (soloedBand == bandIndex) {
                     soloedBand = -1;
                     audioProcessor.getDspEngine().setBandSolo(-1, false);
                 } else {
                     soloedBand = bandIndex;
                     audioProcessor.getDspEngine().setBandSolo(bandIndex, true);
                 }
                 repaint();
            }
            else if (result == 3) { // Dynamic EQ
                if (auto* p = apvts.getParameter(prefix + "dyn_active"))
                    p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
            }
            else if (result == 4) { // Invert Gain
                 if (auto* p = apvts.getParameter(prefix + "gain")) {
                     float currentDb = p->convertFrom0to1(p->getValue());
                     p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(-currentDb));
                 }
            }
            else if (result == 5) { // Reset
                if (auto* p = apvts.getParameter(prefix + "gain"))
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(0.0f));
                if (auto* p = apvts.getParameter(prefix + "q"))
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(0.707f));
            }
            else if (result == 6) { // Delete
                if (auto* p = apvts.getParameter(prefix + "active"))
                    p->setValueNotifyingHost(0.0f);
                selectedBands.erase(bandIndex);
                if (soloedBand == bandIndex) soloedBand = -1;
                repaint();
            }
        });
    }

    // NEW: Helper - Add new band at mouse position
    void addNewBandAtPosition(juce::Point<float> clickPos, juce::Rectangle<float> bounds)
    {
        // Find first inactive band
        bool isMS = msViewParams.getToggleState();
        int startIdx = isMS ? 8 : 0;
        int endIdx = isMS ? 24 : 8;
        
        auto& apvts = audioProcessor.getAPVTS();
        for (int i = startIdx; i < endIdx; ++i)
        {
            juce::String prefix = "band" + juce::String(i + 1) + "_";
            if (auto* p = apvts.getParameter(prefix + "active"))
            {
                if (p->getValue() < 0.5f) // Found inactive band
                {
                    // Activate it
                    p->setValueNotifyingHost(1.0f);
                    
                    // Set frequency and gain based on click position
                    float freq = mapXToFreq(clickPos.x, bounds.getWidth());
                    float db = mapYToDb(clickPos.y, bounds.getHeight());
                    freq = juce::jlimit(20.0f, 20000.0f, freq);
                    db = juce::jlimit(-30.0f, 30.0f, db);
                    
                    if (auto* freqParam = apvts.getParameter(prefix + "freq"))
                        freqParam->setValueNotifyingHost(freqParam->getNormalisableRange().convertTo0to1(freq));
                    if (auto* gainParam = apvts.getParameter(prefix + "gain"))
                        gainParam->setValueNotifyingHost(gainParam->getNormalisableRange().convertTo0to1(db));
                    
                    // Select the new band
                    selectedBands.clear();
                    selectedBands.insert(i);
                    overlay.setBand(i);
                    overlay.setVisible(true); // NEW: Show overlay for new band
                    
                    repaint();
                    return;
                }
            }
        }
    }

    // NEW: Helper - Delete all selected bands
    void deleteSelectedBands()
    {
        if (selectedBands.empty()) return;
        
        auto& apvts = audioProcessor.getAPVTS();
        for (int idx : selectedBands)
        {
            juce::String prefix = "band" + juce::String(idx + 1) + "_";
            if (auto* p = apvts.getParameter(prefix + "active"))
                p->setValueNotifyingHost(0.0f);
            
            if (soloedBand == idx)
                soloedBand = -1;
        }
        
        selectedBands.clear();
        overlay.setVisible(false); // NEW: Hide overlay when no bands selected
        repaint();
    }

    // NEW: Reset All Bands (deactivate all)
    void resetAllBands()
    {
        auto& apvts = audioProcessor.getAPVTS();
        
        // Deactivate all 24 bands
        for (int i = 0; i < 24; ++i)
        {
            juce::String prefix = "band" + juce::String(i + 1) + "_";
            if (auto* p = apvts.getParameter(prefix + "active"))
                p->setValueNotifyingHost(0.0f);
        }
        
        selectedBands.clear();
        soloedBand = -1;
        overlay.setVisible(false);
        repaint();
    }


    void drawNodes(juce::Graphics& g, juce::Rectangle<float> bounds)
    {
        bool isMS = msViewParams.getToggleState();
        
        std::vector<int> bandsToDraw;
        if (!isMS) { for(int i=0; i<8; ++i) bandsToDraw.push_back(i); }
        else {
            if (showMidButton.getToggleState()) for(int i=8; i<16; ++i) bandsToDraw.push_back(i);
            if (showSideButton.getToggleState()) for(int i=16; i<24; ++i) bandsToDraw.push_back(i);
        }

        auto& apvts = audioProcessor.getAPVTS();

        for (int i : bandsToDraw)
        {
            // Check Active State - ONLY DRAW ACTIVE BANDS
            juce::String prefix = "band" + juce::String(i + 1) + "_";
            if (auto* p = apvts.getParameter(prefix + "active"))
                if (p->getValue() < 0.5f) continue; // Skip inactive

            auto pos = getBandPosition(i, bounds);
            bool isSelected = (selectedBands.find(i) != selectedBands.end()); // NEW: Multi-select check
            bool isSoloed = (soloedBand == i); // NEW: Solo check
            
            juce::Colour bandColor = juce::Colour(0xFFFF1493); // Pink
            if (i >= 8 && i <= 15) bandColor = juce::Colours::yellow;
            else if (i >= 16 && i <= 23) bandColor = juce::Colours::cyan;

            // NEW: Solo indicator (larger glow)
            if (isSoloed) {
                g.setColour(juce::Colours::gold.withAlpha(0.4f));
                g.fillEllipse(pos.x - 30.0f, pos.y - 30.0f, 60.0f, 60.0f);
                g.setColour(juce::Colours::gold);
                g.drawEllipse(pos.x - 30.0f, pos.y - 30.0f, 60.0f, 60.0f, 2.0f);
            }

            // NEW: Dynamic EQ indicator
            bool isDynamic = false;
            juce::String prefix_dyn = prefix + "dyn_active"; // Helper
            
            // Check direct parameter first
            if (auto* dynParam = apvts.getParameter(prefix + "dyn_active"))
                isDynamic = dynParam->getValue() > 0.5f;
            
            if (isDynamic)
            {
                // Animated pulsing ring for dynamic EQ
                float pulsePhase = static_cast<float>(std::fmod(juce::Time::getMillisecondCounterHiRes() * 0.003, 1.0));
                float pulseAlpha = 0.3f + 0.3f * std::sin(pulsePhase * juce::MathConstants<float>::twoPi);
                
                g.setColour(juce::Colours::orange.withAlpha(pulseAlpha));
                g.drawEllipse(pos.x - 24.0f, pos.y - 24.0f, 48.0f, 48.0f, 2.5f);

                // NEW: Draw Threshold Line & Range Guide (Only if selected)
                if (isSelected)
                {
                    const auto& bandParams = audioProcessor.getDspEngine().getBandParams(i);
                    float threshDb = bandParams.dynamics.thresholdDb;
                    float rangeDb = bandParams.dynamics.rangeDb;
                    
                    float threshY = mapDbToY(threshDb, bounds.getHeight());
                    float rangeTopY = mapDbToY(threshDb + (rangeDb > 0 ? rangeDb : 0), bounds.getHeight());
                    float rangeBottomY = mapDbToY(threshDb + (rangeDb < 0 ? rangeDb : 0), bounds.getHeight());
                    
                    // Draw Threshold Line
                    float lineW = 60.0f;
                    g.setColour(juce::Colours::orange);
                    g.drawLine(pos.x - lineW/2, threshY, pos.x + lineW/2, threshY, 2.0f);
                    g.drawText("Thresh", static_cast<int>(pos.x + lineW/2 + 5), static_cast<int>(threshY - 7), 50, 14, juce::Justification::left, false);

                    // Draw Range Area (Semi-transparent rect between threshold and max gain)
                    g.setColour(juce::Colours::orange.withAlpha(0.2f));
                    // Check gain reduction direction
                    if (std::abs(rangeDb) > 0.1f)
                    {
                        float rY = (rangeDb > 0) ? rangeTopY : threshY;
                        float rH = std::abs(rangeBottomY - rangeTopY);
                        g.fillRect(pos.x - lineW/2, rY, lineW, rH);
                        
                        // Range Limit Line
                        g.setColour(juce::Colours::orange.withAlpha(0.6f));
                        float limitY = (rangeDb > 0) ? rangeTopY : rangeBottomY;
                        float dashes[] = { 4.0f, 2.0f };
                        g.drawDashedLine(juce::Line<float>(pos.x - lineW/2, limitY, pos.x + lineW/2, limitY), dashes, 2);
                    }
                }
            }

            float size = isSelected ? 20.0f : 16.0f; 
            if (isSelected) {
                g.setColour(juce::Colours::white.withAlpha(0.3f));
                g.fillEllipse(pos.x - size*1.5f, pos.y - size*1.5f, size*3.0f, size*3.0f);
            }
            g.setColour(bandColor); g.fillEllipse(pos.x - size/2, pos.y - size/2, size, size);
            g.setColour(juce::Colours::white); g.drawEllipse(pos.x - size/2, pos.y - size/2, size, size, 2.0f);
            g.setFont(isSelected ? 10.0f : 8.0f);
            g.drawText(juce::String((i % 8) + 1), static_cast<int>(pos.x - 10), static_cast<int>(pos.y - 10), 20, 20, juce::Justification::centred, false);
        }
    }

    
    void drawResponseCurve(juce::Graphics& g, juce::Rectangle<float> bounds)
    {
        auto& dsp = audioProcessor.getDspEngine();
        bool isMS = msViewParams.getToggleState();
        int activeBank = isMS ? 1 : 0; // 0 for Stereo, 1 for M/S
        float w = bounds.getWidth();
        float h = bounds.getHeight();

        // Helper to draw a curve
        auto drawCurve = [&](int stereoMode, juce::Colour color, float /*alpha*/, bool isDynamic)
        {
            juce::Path curve;
            bool started = false;
            
            // Optimization: Skip every other pixel for speed
            for (int x = 0; x < w; x += 2) 
            {
                float freq = mapXToFreq((float)x, w);
                
                // Static (Before) or Dynamic (After) magnitude
                float mag = isDynamic ? 
                    dsp.getDynamicMagnitudeAtFrequency(freq, stereoMode, activeBank) : 
                    dsp.getMagnitudeAtFrequency(freq, stereoMode, activeBank);
                
                float db = juce::Decibels::gainToDecibels(mag);
                float y = mapDbToY(db, h);
                
                if (!started) { curve.startNewSubPath((float)x, y); started = true; }
                else curve.lineTo((float)x, y);
            }
            
            // Draw Glow / Stroke
            if (isDynamic)
            {
                // Dynamic Curve (Bright)
                g.setColour(color.withAlpha(0.2f)); // Fill/Glow
                g.strokePath(curve, juce::PathStrokeType(4.0f));
                g.setColour(color); // Main line
                g.strokePath(curve, juce::PathStrokeType(2.0f));
            }
            else
            {
                // Static "Before" Curve (Faint)
                g.setColour(color.withAlpha(0.3f));
                g.strokePath(curve, juce::PathStrokeType(1.5f));
            }
        };

        if (isMS)
        {
            // Mid
            if (showMidButton.getToggleState())
            {
                drawCurve(3, juce::Colours::yellow, 0.3f, false); // Static
                
                // Dynamic (Mid) - Multi-layer Glow
                // Use generateCurvePath defined below
                // Since drawCurve helper is inside, we can't easily reuse.
                // Let's rely on drawCurve's internal logic, but we need to modify drawCurve to support multi-layer.
                // Current drawCurve is simple. Let's rewrite the calls below instead of using the helper, or update the helper.
                
                // Actually, let's just use the helper for Static, and custom logic for Dynamic to get the "Premium" look.
                // Refactoring drawCurve helper inline for clarity in this hunk is risky.
                // Let's update the helper in the previous hunk? No, this is multi-replace.
                
                // Let's just pass a flag to drawCurve or copy the logic.
                // copying logic is safer than complex lambda modification in replace_file_content.
                
                // Draw Dynamic Mid
                juce::Path dynCurve;
                generateCurvePath(dynCurve, 3, activeBank, w, h, dsp, true);
                
                g.setColour(juce::Colours::yellow.withAlpha(0.1f)); g.strokePath(dynCurve, juce::PathStrokeType(8.0f));
                g.setColour(juce::Colours::yellow.withAlpha(0.3f)); g.strokePath(dynCurve, juce::PathStrokeType(4.0f));
                g.setColour(juce::Colours::yellow);                 g.strokePath(dynCurve, juce::PathStrokeType(1.5f));
            }
            // Side
            if (showSideButton.getToggleState())
            {
                drawCurve(4, juce::Colours::cyan, 0.3f, false); // Static
                
                juce::Path dynCurve;
                generateCurvePath(dynCurve, 4, activeBank, w, h, dsp, true);
                
                g.setColour(juce::Colours::cyan.withAlpha(0.1f)); g.strokePath(dynCurve, juce::PathStrokeType(8.0f));
                g.setColour(juce::Colours::cyan.withAlpha(0.3f)); g.strokePath(dynCurve, juce::PathStrokeType(4.0f));
                g.setColour(juce::Colours::cyan);                 g.strokePath(dynCurve, juce::PathStrokeType(1.5f));
            }
        }
        else
        {
            // Stereo
            drawCurve(0, juce::Colours::white, 0.5f, false);
            
            juce::Path dynCurve;
            generateCurvePath(dynCurve, 0, activeBank, w, h, dsp, true);
            
            // Pinkish/White Premium Glow
            g.setColour(juce::Colour(0xFFFF69B4).withAlpha(0.15f)); g.strokePath(dynCurve, juce::PathStrokeType(10.0f)); // Wide faint glow
            g.setColour(juce::Colour(0xFFFF69B4).withAlpha(0.4f));  g.strokePath(dynCurve, juce::PathStrokeType(5.0f));  // Core glow
            g.setColour(juce::Colours::white);                      g.strokePath(dynCurve, juce::PathStrokeType(2.0f));  // Crisp core
        }
    }
    
    // NEW: Helper to generate path (extracted from drawResponseCurve)
    void generateCurvePath(juce::Path& path, int stereoMode, int activeBank, float w, float h, my_dsp::EqDspEngine& dsp, bool isDynamic)
    {
        bool started = false;
        for (int x = 0; x < w; x += 2)
        {
            float freq = mapXToFreq((float)x, w);
            float mag = isDynamic ? 
                dsp.getDynamicMagnitudeAtFrequency(freq, stereoMode, activeBank) : 
                dsp.getMagnitudeAtFrequency(freq, stereoMode, activeBank);
            float db = juce::Decibels::gainToDecibels(mag);
            float y = mapDbToY(db, h);
            if (!started) { path.startNewSubPath((float)x, y); started = true; }
            else path.lineTo((float)x, y);
        }
    }

private:
    SmartEqAudioProcessor& audioProcessor;
    BandControlOverlay overlay;
    
    // --- NEW: Multi-Selection & Interaction State ---
    std::set<int> selectedBands;              // Multi-selection support
    int soloedBand = -1;                      // -1 = no solo, 0-23 = soloed band
    juce::Rectangle<int> selectionRectangle;  // For drag-to-select
    bool isDraggingSelection = false;         // True when dragging selection box
    
    int draggedBandIndex = -1;                // Band being dragged (or -1)
    juce::Point<float> dragStartPos;          // Mouse position when drag started
    std::map<int, juce::Point<float>> dragOriginalPositions; // For multi-move

    // Helpers
    float mapFreqToX(float freq, float width) const
    {
        float norm = std::log10(freq / 20.0f) / std::log10(20000.0f / 20.0f);
        return norm * width;
    }

    float mapXToFreq(float x, float width) const
    {
        float norm = x / width;
        return 20.0f * std::pow(20000.0f / 20.0f, norm);
    }
    
    float mapDbToY(float db, float height) const
    {
        // +/- 18dB Range
        float norm = 1.0f - (db + 18.0f) / 36.0f;
        return norm * height;
    }

    float mapYToDb(float y, float height) const
    {
        float norm = 1.0f - (y / height);
        return (norm * 36.0f) - 18.0f;
    }

    void drawGrid(juce::Graphics& g, juce::Rectangle<float> bounds)
    {
        g.setFont(10.0f);
        
        // --- Frequency Grid Lines (Vertical) ---
        struct FreqLine { float freq; bool isMajor; };
        std::vector<FreqLine> freqLines = {
            {20, false}, {30, false}, {40, false}, {50, true}, 
            {60, false}, {70, false}, {80, false}, {90, false},
            {100, true}, {200, true}, {300, false}, {400, false}, {500, true},
            {600, false}, {700, false}, {800, false}, {900, false},
            {1000, true}, {2000, true}, {3000, false}, {4000, false}, {5000, true},
            {6000, false}, {7000, false}, {8000, false}, {9000, false},
            {10000, true}, {15000, false}, {20000, true}
        };
        
        for (const auto& line : freqLines)
        {
            float x = mapFreqToX(line.freq, bounds.getWidth());
            if (line.isMajor) {
                g.setColour(juce::Colour(0xFF444444)); 
                g.drawVerticalLine((int)x, 0.0f, bounds.getHeight());
                
                juce::String label = line.freq >= 1000 ? 
                    juce::String(line.freq / 1000.0f, 1) + "k" : 
                    juce::String((int)line.freq);
                g.setColour(juce::Colours::grey);
                g.drawText(label, (int)x - 20, (int)bounds.getHeight() - 16, 40, 12, juce::Justification::centred, false);
            } else {
                g.setColour(juce::Colour(0xFF222222));
                g.drawVerticalLine((int)x, 0.0f, bounds.getHeight());
            }
        }

        // --- EQ Gain Grid (Left Axis) ---
        // Scale: +18dB to -18dB
        struct GainLine { float db; bool isMajor; };
        std::vector<GainLine> gainLines = {
            {-18, true}, {-12, true}, {-6, true}, 
            {0, true}, {6, true}, {12, true}, {18, true}
        };
        
        for (const auto& line : gainLines)
        {
            float y = mapDbToY(line.db, bounds.getHeight());
            if (std::abs(line.db) < 0.01f) {
                g.setColour(juce::Colour(0xFF666666)); // 0dB line
            } else {
                g.setColour(juce::Colour(0xFF333333)); 
            }
            g.drawHorizontalLine((int)y, 0.0f, bounds.getWidth());
            
            // Left Label (EQ Gain)
            g.setColour(juce::Colours::grey);
            g.drawText(juce::String(line.db, 0), 4, (int)y - 6, 20, 12, juce::Justification::left, false);
        }

        // --- Analyzer Grid (Right Axis) ---
        // Scale: 0dB (at EQ +18) to -90dB (at EQ -18)
        // Alignment: Analyzer 0dB = EQ +18dB
        //            Analyzer -45dB = EQ 0dB
        //            Analyzer -90dB = EQ -18dB
        std::vector<float> anaLines = { 0, -15, -30, -45, -60, -75, -90 };
        
        for (float anaDb : anaLines)
        {
            // Convert Analyzer dB to EQ Y-coordinate
            // Formula: EQ_dB = (Ana_dB + 45) * 0.4
            float eqDb = (anaDb + 45.0f) * 0.4f;
            float y = mapDbToY(eqDb, bounds.getHeight());
            
            // Right Label (Analyzer dB)
            g.setColour(juce::Colours::darkgrey);
            g.drawText(juce::String((int)anaDb), static_cast<int>(bounds.getWidth() - 25), static_cast<int>(y - 6), 20, 12, juce::Justification::right, false);
        }
    }

    // NEW: Piano Keyboard Drawing
    void drawKeyboard(juce::Graphics& g, juce::Rectangle<float> bounds)
    {
        // Draw C0 to C8 approx
        float keyHeight = 12.0f;
        float y = bounds.getBottom() - keyHeight;
        
        // White Keys
        // Frequencies for C keys: C1=32.7, C2=65.4 etc.
        // Simplified drawing: Iterate semitones
        
        static const float rootA4 = 440.0f;
        int startNote = 21; // A0
        int endNote = 108; // C8
        
        for (int note = startNote; note <= endNote; ++note)
        {
            bool isBlack = (note % 12 == 1 || note % 12 == 3 || note % 12 == 6 || note % 12 == 8 || note % 12 == 10);
            float freq = rootA4 * std::pow(2.0f, (note - 69) / 12.0f);
            float nextFreq = rootA4 * std::pow(2.0f, (note + 1 - 69) / 12.0f);
            
            float x1 = mapFreqToX(freq, bounds.getWidth());
            float x2 = mapFreqToX(nextFreq, bounds.getWidth());
            
            if (!isBlack)
            {
                g.setColour(juce::Colours::white.withAlpha(0.2f));
                g.fillRect(x1, y, std::max(1.0f, x2 - x1), keyHeight);
                g.setColour(juce::Colours::black.withAlpha(0.5f));
                g.drawRect(x1, y, std::max(1.0f, x2 - x1), keyHeight, 0.5f);
            }
        }
        
        // Black Keys (Overlay)
        for (int note = startNote; note <= endNote; ++note)
        {
            bool isBlack = (note % 12 == 1 || note % 12 == 3 || note % 12 == 6 || note % 12 == 8 || note % 12 == 10);
            if (isBlack)
            {
                float freq = rootA4 * std::pow(2.0f, (note - 69) / 12.0f);
                float x = mapFreqToX(freq, bounds.getWidth());
                float w = 4.0f;
                
                g.setColour(juce::Colours::black);
                g.fillRect(x - w/2, y, w, keyHeight * 0.6f);
            }
        }
    }

    juce::Point<float> getBandPosition(int index, juce::Rectangle<float> bounds)
    {
        juce::String prefix = "band" + juce::String(index + 1) + "_";
        auto& apvts = audioProcessor.getAPVTS();
        
        float freq = 1000.0f;
        float gainDb = 0.0f; 
        
        if (auto* p = apvts.getParameter(prefix + "freq"))
             freq = p->convertFrom0to1(p->getValue());
        
        if (auto* p = apvts.getParameter(prefix + "gain"))
             gainDb = p->convertFrom0to1(p->getValue()); 

        return { mapFreqToX(freq, bounds.getWidth()), mapDbToY(gainDb, bounds.getHeight()) };
    }

    // NEW: Updated prepareScopePaths with Tilt
    void prepareScopePaths()
    {
        auto bounds = getLocalBounds();
        auto floatBounds = bounds.toFloat();
        float w = floatBounds.getWidth();
        float h = floatBounds.getHeight();
        
        auto& apvts = audioProcessor.getAPVTS();
        float tilt = 4.5f; // Default
        if (auto* p = apvts.getRawParameterValue("analyzer_tilt")) tilt = *p;
        
        auto createPath = [&](std::vector<float>& data, juce::Path& p)
        {
            p.clear();
            if (data.empty()) return;
            
            bool started = false;
            
            // Start from i=1 to avoid DC/0Hz issues
            for (size_t i = 1; i < data.size(); ++i)
            {
                float freq = audioProcessor.getFFTMid().getBinFrequency((int)i);
                if (freq < 20.0f) continue; // Skip very low freq
                if (freq > 20000.0f) break; 
                
                float x = mapFreqToX(freq, w);
                
                // Raw Analyzer dB
                float anaDb = data[i]; 
                
                // Apply Tilt: Pivot at 1kHz
                // Tilt is dB/oct. 
                // octaves from 1k = log2(freq / 1000)
                if (std::abs(tilt) > 0.01f)
                {
                    float octaves = std::log2(freq / 1000.0f);
                    anaDb += (octaves * tilt);
                }

                // Map to EQ Scale
                // Analyzer 0dB -> EQ +18dB
                // Analyzer -45dB -> EQ 0dB
                // Formula: EQ_dB = (Ana_dB + 45.0f) * 0.4f
                float eqDb = (anaDb + 45.0f) * 0.4f;
                
                float y = mapDbToY(eqDb, h); 
                
                // Clamp Y to prevent drawing way off screen too much, but allow some overdraw
                // y = juce::jlimit(-100.0f, h + 100.0f, y); 

                if (!started) { 
                    p.startNewSubPath(x, y); 
                    started = true; 
                }
                else {
                    p.lineTo(x, y);
                }
            }
        };

        createPath(displayDataMid, scopePathMid);
        createPath(displayDataSide, scopePathSide);
        createPath(displayDataMidIn, scopePathMidIn);
        createPath(displayDataSideIn, scopePathSideIn);
    }
    
    // NEW: Member variables for Input Scope
    std::vector<float> scopeDataMidIn, scopeDataSideIn;
    std::vector<float> displayDataMid, displayDataSide, displayDataMidIn, displayDataSideIn;
    
    juce::Path scopePathMidIn, scopePathSideIn;
};
