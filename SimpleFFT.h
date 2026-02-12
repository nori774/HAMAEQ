/*
  ==============================================================================

    SimpleFFT.h
    Created: 6 Feb 2026
    Description: Simple FFT wrapper for Spectrum Analyzer

  ==============================================================================
*/

#pragma once
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <algorithm>

/**
 * A simple helper to accumulate samples and perform FFT.
 * Designed to be safe for use between Audio Thread (producer) and message thread (consumer).
 */
class SimpleFFT
{
public:
    enum
    {
        maxOrder = 13,             // Max 8192 points
        maxSize  = 1 << maxOrder
    };

    SimpleFFT() : currentOrder(11), currentSize(2048), 
                  forwardFFT(11), 
                  window(2048, juce::dsp::WindowingFunction<float>::hann)
    {
        fifo.resize(maxSize, 0.0f);
        fftData.resize(2 * maxSize, 0.0f);
    }

    void setOrder(int newOrder)
    {
        if (newOrder == currentOrder) return;
        if (newOrder < 10 || newOrder > maxOrder) return;

        currentOrder = newOrder;
        currentSize = 1 << currentOrder;
        
        // Re-initialize DSP objects
        forwardFFT = juce::dsp::FFT(currentOrder);
        window.fillWindowingTables(currentSize, juce::dsp::WindowingFunction<float>::hann);
        
        // Reset state
        fifoIndex = 0;
        nextFFTBlockReady = false;
        std::fill(fifo.begin(), fifo.end(), 0.0f);
        std::fill(fftData.begin(), fftData.end(), 0.0f);
    }

    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate;
    }

    // Call this from the Audio Thread
    void pushNextSample(float sample)
    {
        if (fifoIndex >= currentSize)
        {
            if (!nextFFTBlockReady)
            {
                // Copy to FFT buffer
                std::copy(fifo.begin(), fifo.begin() + currentSize, fftData.begin());
                nextFFTBlockReady = true;
            }
            fifoIndex = 0;
        }

        fifo[fifoIndex++] = sample;
    }

    // Call this from the UI Timer (e.g., 60fps)
    bool getNextBlock(std::vector<float>& outputScopeData)
    {
        if (nextFFTBlockReady)
        {
            // Apply windowing and FFT
            window.multiplyWithWindowingTable(fftData.data(), currentSize);
            forwardFFT.performFrequencyOnlyForwardTransform(fftData.data());

            // Convert to Decibels
            auto numBins = (size_t)currentSize / 2;
            
            if (outputScopeData.size() != numBins)
                outputScopeData.resize(numBins);

            for (size_t i = 0; i < numBins; ++i)
            {
                float skew = fftData[i];
                if (!std::isnormal(skew)) skew = 0.0f;
                // Normalize by size? JUCE FFT output is usually scaled.
                // Standard normalization is 1/N but usually for visualization we tune it.
                // Keeping original logic but with currentSize
                float db = juce::Decibels::gainToDecibels(skew) - juce::Decibels::gainToDecibels((float)currentSize);
                outputScopeData[i] = db; 
            }

            nextFFTBlockReady = false;
            return true;
        }
        return false;
    }

    float getBinFrequency(int index) const
    {
        return (float)index * (float)sampleRate / (float)currentSize;
    }

private:
    int currentOrder;
    int currentSize;

    juce::dsp::FFT forwardFFT;
    juce::dsp::WindowingFunction<float> window;

    std::vector<float> fifo;
    std::vector<float> fftData;
    int fifoIndex = 0;
    bool nextFFTBlockReady = false;
    
    double sampleRate = 48000.0;
};
