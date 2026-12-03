#pragma once
#include "Core.h"

namespace beatlens
{
struct AnalysisResult
{
    bool ok = false;
    juce::String error;
    double bpm = 0.0;
    double bpmConfidence = 0.0;          // heuristic separation, NOT a probability
    juce::String key;                    // e.g. "A minor" / "C major"
    double keyConfidence = 0.0;          // profile-match separation, NOT a probability
    std::vector<std::pair<double, double>> tempoAlternatives; // bpm, score
    double durationSeconds = 0.0;
    double sampleRate = 0.0;
    int channels = 0;
};

// Offline heuristic analyser. Input is mono; sampleRate is arbitrary.
// It estimates tempo from spectral-flux autocorrelation and key from a
// Krumhansl-Schmuckler chroma profile. No ML model or external service.
AnalysisResult analyzeMono (const float* samples, size_t count, double sampleRate,
                            std::atomic<bool>* cancelled = nullptr);

// Reads any JUCE-supported audio file, downmixes to mono and box-resamples to
// 22050 Hz while streaming, so long files do not need a full-size float buffer.
AnalysisResult analyzeFile (const juce::File& file, std::atomic<bool>* cancelled = nullptr);
}
