/*
  ==============================================================================

    EqDspEngine.h
    Created: 6 Feb 2026
    Updated: 7 Feb 2026 (Phase 4: Dynamic & M/S - Fix)
    Description: Advanced DSP Engine with Dynamic EQ and Mid/Side capabilities
                 Fixed: Using IIR::Filter directly instead of ProcessorDuplicator for per-sample access.

  ==============================================================================
*/

#pragma once
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <complex>
#include <cmath>
#include <array>
#include <atomic>

namespace my_dsp
{

using FilterType = juce::dsp::IIR::Filter<float>;
using FilterCoefs = juce::dsp::IIR::Coefficients<float>;

enum class FilterMode { LowCut = 0, LowShelf, Peak, HighShelf, HighCut };
enum class StereoMode { Stereo = 0, Left, Right, Mid, Side };

struct DynamicParameters
{
    bool active = false;
    float thresholdDb = 0.0f;
    float rangeDb = 0.0f; // Max boost/cut applied by dynamics
    float attackMs = 10.0f;
    float releaseMs = 100.0f;
    int source = 0; // 0=Internal (Pre-Filter), 1=Sidechain
};

struct EqBandParameters
{
    bool active = true;
    float frequency = 1000.0f;
    float quality = 0.707f;
    float gainDb = 0.0f; 
    int type = 2; // Peak
    int stereoMode = 0; // Stereo
    int slope = 12; // NEW: 6, 12, 18, 24, 36, 48 dB/oct
    DynamicParameters dynamics;
    
    // OPTIMIZATION: Parameter change detection hash
    size_t getHash() const
    {
        // Simple hash combining (good enough for parameter change detection)
        size_t h = 0;
        auto hash_combine = [&h](auto value) {
            h ^= std::hash<decltype(value)>{}(value) + 0x9e3779b9 + (h << 6) + (h >> 2);
        };
        
        hash_combine(active);
        hash_combine(frequency);
        hash_combine(quality);
        hash_combine(gainDb);
        hash_combine(type);
        hash_combine(stereoMode);
        
        if (dynamics.active) {
            hash_combine(dynamics.thresholdDb);
            hash_combine(dynamics.rangeDb);
            hash_combine(dynamics.attackMs);
            hash_combine(dynamics.releaseMs);
        }
        
        return h;
    }
};

struct EqParameters
{
    bool autoGain = false;
    float masterStereoMode = 0.0f;
    int phaseMode = 0;
    int phaseRes = 4096;
    std::array<EqBandParameters, 24> bands;
};

// =============================================================================
// Single Band Processor (Custom to handle Dynamics & M/S)
// =============================================================================
class EqBandProcessor
{
public:
    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = (float)spec.sampleRate;
        for (auto& f : filtersL) f.prepare(spec);
        for (auto& f : filtersR) f.prepare(spec);
        
        envelopeL.prepare(spec);
        envelopeR.prepare(spec);
        
        smoothedFreq.reset(sampleRate, 0.05);
        smoothedGain.reset(sampleRate, 0.05);
        smoothedQ.reset(sampleRate, 0.05);
        
        coeffsDirty = true;
    }

    void updateParameters(const EqBandParameters& newParams)
    {
        if (newParams.getHash() != lastParamHash)
        {
            params = newParams;
            lastParamHash = params.getHash();
            coeffsDirty = true;
            
            smoothedFreq.setTargetValue(params.frequency);
            smoothedGain.setTargetValue(params.gainDb);
            smoothedQ.setTargetValue(params.quality);
            
            envelopeL.setAttackTime(params.dynamics.attackMs);
            envelopeL.setReleaseTime(params.dynamics.releaseMs);
            envelopeR.setAttackTime(params.dynamics.attackMs);
            envelopeR.setReleaseTime(params.dynamics.releaseMs);
        }
    }

    float getMagnitude(double frequency) const
    {
        float mag = 1.0f;
        int stages = getNumStages();
        float currentGain = params.gainDb;
        
        auto mode = static_cast<FilterMode>(params.type);
        float stageGainDb = currentGain;
        if (mode == FilterMode::LowShelf || mode == FilterMode::HighShelf || mode == FilterMode::Peak)
             stageGainDb /= static_cast<float>(stages);

        for (int i = 0; i < stages; ++i)
        {
             FilterCoefs::Ptr tempCoeffs;
             const_cast<EqBandProcessor*>(this)->updateSingleStageCoeffs(tempCoeffs, stageGainDb, params.frequency, params.quality);
             if (tempCoeffs) mag *= (float)tempCoeffs->getMagnitudeForFrequency(frequency, (double)sampleRate);
        }
        return mag;
    }

    float getMagnitudeForGain(double freq, float gainDb)
    {
        float mag = 1.0f;
        int stages = getNumStages();
        
        auto mode = static_cast<FilterMode>(params.type);
        float stageGainDb = gainDb;
        if (mode == FilterMode::LowShelf || mode == FilterMode::HighShelf || mode == FilterMode::Peak)
             stageGainDb /= static_cast<float>(stages);

        for (int i = 0; i < stages; ++i)
        {
             FilterCoefs::Ptr tempCoeffs;
             updateSingleStageCoeffs(tempCoeffs, stageGainDb, params.frequency, params.quality);
             if (tempCoeffs) mag *= (float)tempCoeffs->getMagnitudeForFrequency(freq, (double)sampleRate);
        }
        return mag;
    }

    void process(juce::dsp::AudioBlock<float>& block, const juce::dsp::AudioBlock<float>& sidechainBlock)
    {
        if (!params.active) return;

        auto mode = static_cast<StereoMode>(params.stereoMode);
        bool isDynamic = params.dynamics.active;
        float threshLin = juce::Decibels::decibelsToGain(params.dynamics.thresholdDb);
        float rangeDb = params.dynamics.rangeDb;
        int dynSource = params.dynamics.source;

        const int updateInterval = 128;

        if (!isDynamic)
        {
            bool smoothing = smoothedFreq.isSmoothing() || smoothedGain.isSmoothing() || smoothedQ.isSmoothing();
            if (coeffsDirty || smoothing) {
                if (coeffsDirty && !smoothing) {
                    updateCoefficientsWrapper(params.gainDb, params.gainDb, params.frequency, params.quality);
                    coeffsDirty = false;
                }
            }
            if (!smoothing) {
                smoothedFreq.skip(static_cast<int>(block.getNumSamples()));
                smoothedGain.skip(static_cast<int>(block.getNumSamples()));
                smoothedQ.skip(static_cast<int>(block.getNumSamples()));
            }
            resetDynamic();
        }

        if (mode == StereoMode::Mid || mode == StereoMode::Side) {
            processMSMode(block, sidechainBlock, mode, isDynamic, threshLin, rangeDb, updateInterval, dynSource);
        } else {
            processStereoMode(block, sidechainBlock, mode, isDynamic, threshLin, rangeDb, updateInterval, dynSource);
        }
    }

    float getDynamicGainOffset(int channel) const
    {
        if (channel == 0) return currentGainOffsetL.load(std::memory_order_relaxed);
        return currentGainOffsetR.load(std::memory_order_relaxed);
    }

    const EqBandParameters& getParams() const { return params; } 
    void resetDynamic()
    {
        currentGainOffsetL.store(0.0f, std::memory_order_relaxed);
        currentGainOffsetR.store(0.0f, std::memory_order_relaxed);
    }

private:
    float sampleRate = 44100.0f;
    EqBandParameters params;
    size_t lastParamHash = 0;
    bool coeffsDirty = true;

    std::array<FilterType, 4> filtersL, filtersR;
    std::array<FilterCoefs::Ptr, 4> targetCoeffsL, targetCoeffsR;
    juce::dsp::BallisticsFilter<float> envelopeL, envelopeR;
    std::atomic<float> currentGainOffsetL { 0.0f }, currentGainOffsetR { 0.0f };
    juce::LinearSmoothedValue<float> smoothedFreq, smoothedGain, smoothedQ;

    int getNumStages() const {
        if (params.slope == 6 || params.slope == 12) return 1;
        if (params.slope == 18 || params.slope == 24) return 2;
        if (params.slope == 36) return 3;
        if (params.slope == 48) return 4;
        return 1;
    }

    void updateCoefficientsWrapper(float gainDbL, float gainDbR, float freq, float q)
    {
        updateChainCoefficients(targetCoeffsL, filtersL, gainDbL, freq, q);
        updateChainCoefficients(targetCoeffsR, filtersR, gainDbR, freq, q);
    }

    void updateChainCoefficients(std::array<FilterCoefs::Ptr, 4>& coeffsArray, 
                                 std::array<FilterType, 4>& filterArray, 
                                 float gainDb, float freq, float q)
    {
        int stages = getNumStages();
        float stageGainDb = gainDb;
        if (params.type == 1 || params.type == 2 || params.type == 3) stageGainDb /= (float)stages;

        for (int i = 0; i < stages; ++i) {
            updateSingleStageCoeffs(coeffsArray[i], stageGainDb, freq, q); 
            filterArray[i].coefficients = coeffsArray[i];
        }
    }

    void updateSingleStageCoeffs(FilterCoefs::Ptr& coeffs, float gainDb, float currentFreq, float currentQ)
    {
        float fs = sampleRate;
        float freq = juce::jlimit(20.0f, fs * 0.44f, currentFreq); 
        float q = juce::jlimit(0.1f, 15.0f, currentQ);
        float gainLin = juce::Decibels::decibelsToGain(juce::jlimit(-36.0f, 36.0f, gainDb));
        auto mode = static_cast<FilterMode>(params.type);
        float warpedFreq = (fs / juce::MathConstants<float>::pi) * std::tan(juce::MathConstants<float>::pi * freq / fs);
        
        if (params.slope == 6) {
             switch (mode) {
                 case FilterMode::LowCut:    coeffs = FilterCoefs::makeFirstOrderHighPass(fs, freq); break;
                 case FilterMode::LowShelf:  coeffs = FilterCoefs::makeLowShelf(fs, freq, q, gainLin); break; 
                 case FilterMode::Peak:      coeffs = FilterCoefs::makePeakFilter(fs, freq, q, gainLin); break;
                 case FilterMode::HighShelf: coeffs = FilterCoefs::makeHighShelf(fs, freq, q, gainLin); break;
                 case FilterMode::HighCut:   coeffs = FilterCoefs::makeFirstOrderLowPass(fs, freq); break;
             }
             return;
        }

        switch (mode) {
            case FilterMode::LowCut:    coeffs = FilterCoefs::makeHighPass(fs, warpedFreq, q); break;
            case FilterMode::LowShelf:  coeffs = FilterCoefs::makeLowShelf(fs, warpedFreq, q, gainLin); break;
            case FilterMode::Peak:      coeffs = FilterCoefs::makePeakFilter(fs, warpedFreq, q, gainLin); break;
            case FilterMode::HighShelf: coeffs = FilterCoefs::makeHighShelf(fs, warpedFreq, q, gainLin); break;
            case FilterMode::HighCut:   coeffs = FilterCoefs::makeLowPass(fs, warpedFreq, q); break;
        }
    }

    float processSampleStages(std::array<FilterType, 4>& filterArray, float sample, int stages) {
        float s = sample;
        for (int i = 0; i < stages; ++i) s = filterArray[i].processSample(s);
        return s;
    }

    void processMSMode(juce::dsp::AudioBlock<float>& block, const juce::dsp::AudioBlock<float>& sidechainBlock, StereoMode mode,
                      bool isDynamic, float threshLin, float rangeDb, int updateInterval, int dynSource)
    {
        auto left = block.getChannelPointer(0); auto right = block.getChannelPointer(1);
        int numSamples = (int)block.getNumSamples(); int stages = getNumStages();
        const float* sideL = (dynSource == 1 && sidechainBlock.getNumChannels() > 0) ? sidechainBlock.getChannelPointer(0) : nullptr;
        const float* sideR = (dynSource == 1 && sidechainBlock.getNumChannels() > 1) ? sidechainBlock.getChannelPointer(1) : sideL;
        bool smoothing = smoothedFreq.isSmoothing() || smoothedGain.isSmoothing() || smoothedQ.isSmoothing();

        for (int i = 0; i < numSamples; ++i) {
            float curFreq = smoothing ? smoothedFreq.getNextValue() : params.frequency;
            float curGain = smoothing ? smoothedGain.getNextValue() : params.gainDb;
            float curQ = smoothing ? smoothedQ.getNextValue() : params.quality;
            float procL = 0.5f * (left[i] + right[i]); float procR = 0.5f * (left[i] - right[i]);

            if (isDynamic) {
                float detect = (mode == StereoMode::Mid) ? std::abs(procL) : std::abs(procR);
                if (dynSource == 1 && sideL) detect = 0.5f * std::abs(sideL[i] + (sideR ? sideR[i] : sideL[i]));
                float lvl = (mode == StereoMode::Mid) ? envelopeL.processSample(0, detect) : envelopeR.processSample(0, detect);
                float gainOffset = 0.0f;
                if (lvl > threshLin) gainOffset = juce::jlimit(-24.0f, 24.0f, rangeDb * ((lvl - threshLin) / threshLin));
                if (mode == StereoMode::Mid) currentGainOffsetL.store(gainOffset, std::memory_order_relaxed);
                else currentGainOffsetR.store(gainOffset, std::memory_order_relaxed);
                if (i % updateInterval == 0) updateCoefficientsWrapper(curGain + gainOffset, curGain + gainOffset, curFreq, curQ);
            } else if (smoothing && i % updateInterval == 0) updateCoefficientsWrapper(curGain, curGain, curFreq, curQ);

            if (mode == StereoMode::Mid) procL = processSampleStages(filtersL, procL, stages);
            else procR = processSampleStages(filtersR, procR, stages);
            left[i] = procL + procR; right[i] = procL - procR;
        }
    }

    void processStereoMode(juce::dsp::AudioBlock<float>& block, const juce::dsp::AudioBlock<float>& sidechainBlock, StereoMode mode,
                          bool isDynamic, float threshLin, float rangeDb, int updateInterval, int dynSource)
    {
        auto left = block.getChannelPointer(0); auto right = block.getChannelPointer(1);
        int numSamples = (int)block.getNumSamples(); int stages = getNumStages();
        const float* sideL = (dynSource == 1 && sidechainBlock.getNumChannels() > 0) ? sidechainBlock.getChannelPointer(0) : nullptr;
        const float* sideR = (dynSource == 1 && sidechainBlock.getNumChannels() > 1) ? sidechainBlock.getChannelPointer(1) : sideL;
        bool smoothing = smoothedFreq.isSmoothing() || smoothedGain.isSmoothing() || smoothedQ.isSmoothing();

        for (int i = 0; i < numSamples; ++i) {
            float curFreq = smoothing ? smoothedFreq.getNextValue() : params.frequency;
            float curGain = smoothing ? smoothedGain.getNextValue() : params.gainDb;
            float curQ = smoothing ? smoothedQ.getNextValue() : params.quality;
            float procL = left[i], procR = right[i];

            if (isDynamic) {
                float detectL = std::abs(procL), detectR = std::abs(procR);
                if (dynSource == 1 && sideL) { detectL = std::abs(sideL[i]); detectR = std::abs(sideR ? sideR[i] : sideL[i]); }
                float lvlL = envelopeL.processSample(0, detectL), lvlR = envelopeR.processSample(0, detectR);
                float gainOffsetL = (lvlL > threshLin) ? juce::jlimit(-24.0f, 24.0f, rangeDb * ((lvlL - threshLin) / threshLin)) : 0.0f;
                float gainOffsetR = (lvlR > threshLin) ? juce::jlimit(-24.0f, 24.0f, rangeDb * ((lvlR - threshLin) / threshLin)) : 0.0f;
                currentGainOffsetL.store(gainOffsetL, std::memory_order_relaxed); currentGainOffsetR.store(gainOffsetR, std::memory_order_relaxed);
                if (i % updateInterval == 0) updateCoefficientsWrapper(curGain + gainOffsetL, curGain + gainOffsetR, curFreq, curQ);
            } else if (smoothing && i % updateInterval == 0) updateCoefficientsWrapper(curGain, curGain, curFreq, curQ);

            if (mode == StereoMode::Stereo) { procL = processSampleStages(filtersL, procL, stages); procR = processSampleStages(filtersR, procR, stages); }
            else if (mode == StereoMode::Left) procL = processSampleStages(filtersL, procL, stages);
            else if (mode == StereoMode::Right) procR = processSampleStages(filtersR, procR, stages);
            left[i] = procL; right[i] = procR;
        }
    }
};

// =============================================================================
// Main Engine
// =============================================================================
class EqDspEngine : public juce::Thread
{
public:
    EqDspEngine() : juce::Thread("EqFirWorker") {}
    ~EqDspEngine() 
    {
        stopThread(4000);
    }
    void prepare(const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = (float)spec.sampleRate;
        for (auto& band : bands) band.prepare(spec);
        
        // NEW: Prepare Auto Gain Filters
        auto prepareFilter = [&](auto& f) {
            f.prepare(spec);
            f.setType(juce::dsp::FirstOrderTPTFilterType::lowpass);
            f.setCutoffFrequency(5.0f);
        };
        
        prepareFilter(inRmsL); prepareFilter(inRmsR);
        prepareFilter(outRmsL); prepareFilter(outRmsR);
        
        prepareFilter(gainSmoothL); gainSmoothL.setCutoffFrequency(10.0f);
        prepareFilter(gainSmoothR); gainSmoothR.setCutoffFrequency(10.0f);

        // Prepare Convolution
        specForConv = spec;
        setupLinearPhase();

        if (!isThreadRunning()) startThread();
    }

    void updatePhaseSettings(int mode, int res)
    {
        bool changed = (params.phaseMode != mode || params.phaseRes != res);
        params.phaseMode = mode;
        params.phaseRes = res;
        
        if (changed) {
            setupLinearPhase();
            firDirty = true;
        }
    }

    void updateParameters(const EqParameters& newParams)
    {
        // Global
        params.autoGain = newParams.autoGain;
        params.masterStereoMode = newParams.masterStereoMode;
        
        // Phase Mode handled via updatePhaseSettings or here
        updatePhaseSettings(newParams.phaseMode, newParams.phaseRes);

        for (int i = 0; i < 24; ++i)
            bands[i].updateParameters(newParams.bands[i]);
    }

    void setLatencySamples(int& latency)
    {
        if (params.phaseMode == 1) { // Linear Phase
            latency = params.phaseRes / 2;
        } else {
            latency = 0;
        }
    }

    void process(juce::dsp::AudioBlock<float>& block, const juce::dsp::AudioBlock<float>& sidechainBlock = {})
    {
        if (isBypassed) return;

        // NEW: Measure Input RMS for Auto Gain (Before processing)
        if (params.autoGain)
        {
             auto left = block.getChannelPointer(0);
             auto right = block.getChannelPointer(1);
             int numSamples = (int)block.getNumSamples();
             for (int i = 0; i < numSamples; ++i)
             {
                  currentInRmsL = inRmsL.processSample(0, std::abs(left[i]));
                  currentInRmsR = inRmsR.processSample(0, std::abs(right[i]));
             }
        }

        // 1. PHASE MODE DISPATCH
        if (params.phaseMode == 1) // Linear Phase
        {
            updateLinearPhaseIfNeeded();
            juce::dsp::ProcessContextReplacing<float> context(block);
            convL.process(context);
        }
        else // Minimum Phase (Standard IIR)
        {
            // Solo Mode Check
            if (isSoloActive && soloBandIndex >= 0 && soloBandIndex < 24)
            {
                size_t currentHash = bands[soloBandIndex].getParams().getHash();
                if (currentHash != lastSoloParamHash) {
                    updateSoloCoeffs();
                    lastSoloParamHash = currentHash;
                }
                processSolo(block);
            }
            else 
            {
                // Normal Processing
                int startBand = (params.masterStereoMode > 0.5f) ? 8 : 0;
                int endBand   = (params.masterStereoMode > 0.5f) ? 24 : 8;

                for (int i = startBand; i < endBand; ++i)
                    bands[i].process(block, sidechainBlock);
            }
        }

        // 2. POST-PROCESSING: Auto Gain
        if (params.autoGain) applyAutoGain(block);

        // --- Output Monitoring Logic (Post-Process) ---
        if (monitoringMode != MonitoringMode::Stereo)
        {
            auto left = block.getChannelPointer(0);
            auto right = block.getChannelPointer(1);
            int numSamples = (int)block.getNumSamples();

            for (int i = 0; i < numSamples; ++i)
            {
                float l = left[i];
                float r = right[i];
                
                // Decode to M/S
                float m = 0.5f * (l + r);
                float s = 0.5f * (l - r);

                if (monitoringMode == MonitoringMode::MidOnly)
                {
                    left[i] = m;
                    right[i] = m;
                }
                else if (monitoringMode == MonitoringMode::SideOnly)
                {
                    left[i] = s;
                    right[i] = s;
                }
                else if (monitoringMode == MonitoringMode::Mute)
                {
                    left[i] = 0.0f;
                    right[i] = 0.0f;
                }
            }
        }
    }

    void processSolo(juce::dsp::AudioBlock<float>& block)
    {
        auto left = block.getChannelPointer(0);
        auto right = block.getChannelPointer(1);
        int numSamples = (int)block.getNumSamples();
        bool isStereoBand = (soloBandIndex <= 7);
        bool isMidBand = (soloBandIndex >= 8 && soloBandIndex <= 15);

        for (int i = 0; i < numSamples; ++i)
        {
            float l = left[i], r = right[i];
            if (isStereoBand) {
                left[i] = soloFilterL.processSample(l);
                right[i] = soloFilterR.processSample(r);
            } else {
                float m = 0.5f * (l + r), s = 0.5f * (l - r);
                if (isMidBand) { m = soloFilterL.processSample(m); s = 0.0f; }
                else { s = soloFilterR.processSample(s); m = 0.0f; }
                left[i] = m + s; right[i] = m - s;
            }
        }
    }

    void applyAutoGain(juce::dsp::AudioBlock<float>& block)
    {
        auto left = block.getChannelPointer(0);
        auto right = block.getChannelPointer(1);
        int numSamples = (int)block.getNumSamples();
        for (int i = 0; i < numSamples; ++i)
        {
            float outL = outRmsL.processSample(0, std::abs(left[i]));
            float outR = outRmsR.processSample(0, std::abs(right[i]));
            float targetGainL = (outL > 0.0001f) ? (currentInRmsL / outL) : 1.0f;
            float targetGainR = (outR > 0.0001f) ? (currentInRmsR / outR) : 1.0f;
            targetGainL = juce::jlimit(0.25f, 4.0f, targetGainL);
            targetGainR = juce::jlimit(0.25f, 4.0f, targetGainR);
            left[i] *= gainSmoothL.processSample(0, targetGainL);
            right[i] *= gainSmoothR.processSample(0, targetGainR);
        }
    }

    float getDynamicMagnitudeAtFrequency(double freq, int stereoMode, int activeBank)
    {
        float mag = 1.0f;
        int startBand = (activeBank == 1) ? 8 : 0;
        int endBand   = (activeBank == 1) ? 24 : 8;
        for (int i = startBand; i < endBand; ++i)
        {
            auto& band = bands[i]; const auto& p = band.getParams(); if (!p.active) continue;
            bool applies = false; int channel = 0;
            if (activeBank == 1) {
                if (stereoMode == 3 && i >= 8 && i < 16) { applies = true; channel = 0; }
                if (stereoMode == 4 && i >= 16)          { applies = true; channel = 1; }
            } else {
                if (p.stereoMode == 0) applies = true;
                if (p.stereoMode == 1 && stereoMode == 1) applies = true;
                if (p.stereoMode == 2 && stereoMode == 2) { applies = true; channel = 1; }
            }
            if (applies) mag *= band.getMagnitudeForGain(freq, p.gainDb + band.getDynamicGainOffset(channel));
        }
        return mag;
    }

    enum class MonitoringMode { Stereo, MidOnly, SideOnly, Mute };
    void setMonitoringMode(MonitoringMode m) { monitoringMode = m; }
    MonitoringMode getMonitoringMode() const { return monitoringMode; }
    void setBypassed(bool b) { isBypassed = b; }
    void setBandSolo(int index, bool active) { soloBandIndex = index; isSoloActive = active; if (active) updateSoloCoeffs(); }

    float getMagnitude(double freq, int channel)
    {
        float mag = 1.0f;
        for (auto& band : bands)
        {
             const auto& p = band.getParams();
             if (!p.active) continue;
             int bandMode = p.stereoMode; bool applies = false;
             if (channel == 0) { if (bandMode == 0 || bandMode == 1 || bandMode == 3) applies = true; }
             else { if (bandMode == 0 || bandMode == 2 || bandMode == 4) applies = true; }
             if (applies) mag *= band.getMagnitude(freq);
        }
        return mag;
    }

    float getMagnitudeAtFrequency(double frequency, int targetChannel = 0, int forceBank = -1)
    {
        float mag = 1.0f;
        bool isMS = (params.masterStereoMode > 0.5f);
        if (forceBank != -1) isMS = (forceBank == 1); 
        int startBand = isMS ? 8 : 0;
        int endBand   = isMS ? 24 : 8;
        for (int i = startBand; i < endBand; ++i)
        {
            auto& band = bands[i];
            int bandMode = band.getParams().stereoMode;
            bool shouldInclude = false;
            if (targetChannel == 0) shouldInclude = true; 
            else if (targetChannel == 3 && (bandMode == 0 || bandMode == 3)) shouldInclude = true;
            else if (targetChannel == 4 && (bandMode == 0 || bandMode == 4)) shouldInclude = true;
            if (shouldInclude) mag *= band.getMagnitude(frequency);
        }
        return mag;
    }

    const EqBandParameters& getBandParams(int index) const { return bands[index].getParams(); }

private:
    float sampleRate = 44100.0f;
    bool isBypassed = false;
    MonitoringMode monitoringMode = MonitoringMode::Stereo;
    bool isSoloActive = false;
    int soloBandIndex = -1;
    size_t lastSoloParamHash = 0;
    juce::dsp::IIR::Filter<float> soloFilterL, soloFilterR;
    std::array<EqBandProcessor, 24> bands;
    EqParameters params;

    juce::dsp::ProcessSpec specForConv;
    juce::dsp::Convolution convL;
    std::atomic<bool> firDirtyLoad { true };
    std::atomic<bool> firWorkerDirty { false };
    size_t lastAllParamsHash = 0;

    juce::dsp::FirstOrderTPTFilter<float> inRmsL, inRmsR, outRmsL, outRmsR, gainSmoothL, gainSmoothR;
    float currentInRmsL = 0.0f, currentInRmsR = 0.0f;

    void updateSoloCoeffs()
    {
        if (soloBandIndex < 0 || soloBandIndex >= 24) return;
        const auto& p = bands[soloBandIndex].getParams();
        auto coeffs = juce::dsp::IIR::Coefficients<float>::makeBandPass((double)sampleRate, p.frequency, std::max(0.1f, p.quality));
        soloFilterL.coefficients = coeffs; soloFilterR.coefficients = coeffs;
    }

    void setupLinearPhase() { convL.prepare(specForConv); }

    void updateLinearPhaseIfNeeded()
    {
        size_t currentHash = 0;
        for (auto& band : bands) currentHash += band.getParams().getHash();
        
        if (currentHash != lastAllParamsHash || firDirtyLoad) {
            lastAllParamsHash = currentHash;
            firDirtyLoad = false;
            firWorkerDirty.store(true);
            notify(); // Trigger worker thread
        }
    }

    void run() override
    {
        while (!threadShouldExit())
        {
            if (firWorkerDirty.exchange(false))
            {
                generateFIR();
            }
            wait(50); // Sleep briefly or wait for notify()
        }
    }

    void generateFIR()
    {
        int N = params.phaseRes; if (N < 256) N = 2048;
        
        // 1. Pre-calculate coefficients for ALL active bands to avoid redundant calculations in the bin loop
        struct BandInfo { 
            std::vector<FilterCoefs::Ptr> stages; 
            int mode; 
        };
        std::vector<BandInfo> activeBands;
        
        for (auto& band : bands) {
            const auto& p = band.getParams();
            if (!p.active) continue;
            
            BandInfo info;
            info.mode = p.stereoMode;
            int numStages = band.getNumStages();
            float stageGainDb = p.gainDb;
            auto mode = static_cast<FilterMode>(p.type);
            if (mode == FilterMode::LowShelf || mode == FilterMode::HighShelf || mode == FilterMode::Peak)
                 stageGainDb /= static_cast<float>(numStages);

            for (int s = 0; s < numStages; ++s) {
                FilterCoefs::Ptr c;
                band.updateSingleStageCoeffs(c, stageGainDb, p.frequency, p.quality);
                if (c) info.stages.push_back(c);
            }
            if (!info.stages.empty()) activeBands.push_back(info);
        }

        juce::AudioBuffer<float> ir(2, N); ir.clear();
        std::vector<float> magL(N / 2 + 1), magR(N / 2 + 1);
        
        // 2. Sample magnitude at FFT bins using precomputed coefficients
        for (int i = 0; i <= N / 2; ++i) {
            double f = (double)i * (double)sampleRate / (double)N;
            float mL = 1.0f, mR = 1.0f;
            
            for (auto& b : activeBands) {
                float bMag = 1.0f;
                for (auto& s : b.stages) {
                    float sMag = (float)s->getMagnitudeForFrequency(f, (double)sampleRate);
                    // Stability guard: ignore NaNs or excessive gain
                    if (std::isfinite(sMag)) bMag *= juce::jlimit(0.0f, 1000.0f, sMag);
                }
                
                if (b.mode == 0) { mL *= bMag; mR *= bMag; }
                else if (b.mode == 1 || b.mode == 3) { mL *= bMag; }
                else if (b.mode == 2 || b.mode == 4) { mR *= bMag; }
            }
            magL[i] = mL; magR[i] = mR;
        }

        juce::dsp::FFT fft((int)std::log2(N));
        std::vector<std::complex<float>> freqL(N), freqR(N), timeL(N), timeR(N);
        for (int i = 0; i <= N / 2; ++i) {
            freqL[i] = { magL[i], 0.0f }; freqR[i] = { magR[i], 0.0f };
            if (i > 0 && i < N / 2) { 
                freqL[N - i] = { magL[i], 0.0f }; 
                freqR[N - i] = { magR[i], 0.0f }; 
            }
        }

        fft.perform(freqL.data(), timeL.data(), true); 
        fft.perform(freqR.data(), timeR.data(), true);

        auto* lP = ir.getWritePointer(0); auto* rP = ir.getWritePointer(1);
        for (int i = 0; i < N; ++i) {
            float h = 0.5f * (1.0f - std::cos(2.0f * juce::MathConstants<float>::pi * i / (float)(N - 1)));
            int idx = (i + N / 2) % N;
            float valL = timeL[idx].real() * h;
            float valR = timeR[idx].real() * h;
            
            // Final safety clamp to prevent explosions
            lP[i] = std::isfinite(valL) ? juce::jlimit(-2.0f, 2.0f, valL) : 0.0f;
            rP[i] = std::isfinite(valR) ? juce::jlimit(-2.0f, 2.0f, valR) : 0.0f;
        }
        
        convL.loadImpulseResponse(std::move(ir), (double)sampleRate, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    }
};

} // namespace my_dsp
