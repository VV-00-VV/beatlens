#include "AudioAnalysis.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace beatlens
{
static const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

static double interp (const std::vector<double>& v, double x)
{
    if (x < 0 || x > (double) v.size() - 1) return 0.0;
    auto i = (size_t) std::floor (x);
    auto f = x - (double) i;
    if (i + 1 >= v.size()) return v[i];
    return v[i] * (1.0 - f) + v[i + 1] * f;
}

AnalysisResult analyzeMono (const float* samples, size_t count, double sampleRate,
                            std::atomic<bool>* cancelled)
{
    AnalysisResult r;
    if (samples == nullptr || sampleRate < 4000 || count < (size_t) (sampleRate * 2.0))
    {
        r.error = "Need at least two seconds of audio.";
        return r;
    }

    double energy = 0;
    for (size_t i = 0; i < count; ++i) energy += (double) samples[i] * samples[i];
    if (energy / (double) count < 1e-9)
    {
        r.error = "Audio is silent or too quiet to analyse.";
        return r;
    }

    constexpr int fftOrder = 10;
    constexpr int N = 1 << fftOrder;
    constexpr int hop = 256;
    const double fps = sampleRate / (double) hop;
    juce::dsp::FFT fft (fftOrder);
    std::vector<float> window (N), frame (2 * N), prevMag (N / 2, 0.0f);
    for (int i = 0; i < N; ++i)
        window[(size_t) i] = 0.5f * (1.0f - std::cos (2.0 * juce::MathConstants<double>::pi * i / (N - 1)));

    std::vector<double> flux, chroma (12, 0.0);
    flux.reserve (count / hop + 1);
    const int minBin = std::max (1, (int) std::floor (40.0 * N / sampleRate));
    const int maxBin = std::min (N / 2 - 1, (int) std::ceil (5000.0 * N / sampleRate));

    for (size_t start = 0; start + N <= count; start += hop)
    {
        if (cancelled != nullptr && cancelled->load()) { r.error = "Cancelled"; return r; }
        std::fill (frame.begin(), frame.end(), 0.0f);
        for (int i = 0; i < N; ++i) frame[(size_t) i] = samples[start + (size_t) i] * window[(size_t) i];
        fft.performFrequencyOnlyForwardTransform (frame.data());

        double f = 0;
        for (int b = minBin; b <= maxBin; ++b)
        {
            auto mag = frame[(size_t) b];
            auto logMag = std::log (1.0f + 20.0f * mag);
            auto prevLog = std::log (1.0f + 20.0f * prevMag[(size_t) b]);
            f += std::max (0.0f, logMag - prevLog);
            prevMag[(size_t) b] = mag;

            double freq = (double) b * sampleRate / N;
            int midi = (int) std::lround (69.0 + 12.0 * std::log2 (freq / 440.0));
            if (midi >= 36 && midi <= 96)
                chroma[(size_t) (midi % 12)] += std::sqrt ((double) mag);
        }
        flux.push_back (f);
    }

    if (flux.size() < 64) { r.error = "Audio is too short for tempo analysis."; return r; }

    // Local mean removal + half-wave rectification makes the envelope onset-like.
    const int localWin = std::max (3, (int) std::lround (fps * 0.7));
    std::vector<double> env (flux.size());
    double running = 0;
    for (size_t i = 0; i < flux.size(); ++i)
    {
        running += flux[i];
        if ((int) i >= localWin) running -= flux[i - (size_t) localWin];
        int n = (int) std::min ((size_t) localWin, i + 1);
        env[i] = std::max (0.0, flux[i] - running / n);
    }
    double mean = std::accumulate (env.begin(), env.end(), 0.0) / (double) env.size();
    double var = 0;
    for (auto& x : env) { x -= mean; var += x * x; }
    var /= (double) env.size();
    double sd = std::sqrt (std::max (1e-12, var));
    for (auto& x : env) x = std::max (0.0, x / sd);

    const int maxLag = std::min ((int) env.size() / 2, (int) std::ceil (fps * 2.2));
    const int minLag = std::max (2, (int) std::floor (fps * 60.0 / 200.0));
    std::vector<double> acf ((size_t) maxLag + 1, 0.0);
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        double sum = 0, e1 = 0, e2 = 0;
        size_t n = env.size() - (size_t) lag;
        for (size_t i = 0; i < n; ++i)
        {
            sum += env[i] * env[i + (size_t) lag];
            e1 += env[i] * env[i];
            e2 += env[i + (size_t) lag] * env[i + (size_t) lag];
        }
        acf[(size_t) lag] = sum / std::sqrt (std::max (1e-12, e1 * e2));
    }

    struct Cand { double bpm, score; };
    std::vector<Cand> cands;
    for (double bpm = 60.0; bpm <= 180.0001; bpm += 0.25)
    {
        double lag = fps * 60.0 / bpm;
        double a1 = interp (acf, lag);
        double a2 = interp (acf, lag * 2.0);
        double aHalf = lag * 0.5 >= minLag ? interp (acf, lag * 0.5) : 0.0;
        double prior = std::exp (-0.5 * std::pow (std::log2 (bpm / 120.0) / 0.7, 2.0));
        double score = std::max (0.0, a1 + 0.4 * a2 + 0.2 * aHalf) * prior;
        cands.push_back ({ bpm, score });
    }
    std::sort (cands.begin(), cands.end(), [] (const Cand& a, const Cand& b) { return a.score > b.score; });
    if (cands.empty() || cands[0].score <= 1e-6) { r.error = "No clear tempo found."; return r; }

    r.bpm = cands[0].bpm;
    double second = 0;
    for (size_t i = 1; i < cands.size(); ++i)
        if (std::abs (cands[i].bpm - r.bpm) > 5.0) { second = cands[i].score; break; }
    r.bpmConfidence = juce::jlimit (0.0, 1.0, (cands[0].score - second) / std::max (1e-6, cands[0].score));
    for (auto& c : cands)
    {
        bool distinct = true;
        for (auto& a : r.tempoAlternatives)
            if (std::abs (a.first - c.bpm) < 6.0) distinct = false;
        if (distinct)
        {
            r.tempoAlternatives.push_back ({ c.bpm, c.score / cands[0].score });
            if (r.tempoAlternatives.size() == 3) break;
        }
    }

    // Krumhansl-Schmuckler key profiles.
    const double major[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    const double minor[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    double chromaSum = std::accumulate (chroma.begin(), chroma.end(), 0.0);
    if (chromaSum > 1e-9)
    {
        for (auto& c : chroma) c /= chromaSum;
        struct KeyCand { int tonic; bool isMajor; double corr; };
        std::vector<KeyCand> keys;
        double cm = 0;
        for (int i = 0; i < 12; ++i) cm += chroma[(size_t) i];
        cm /= 12.0;
        for (int shift = 0; shift < 12; ++shift)
        {
            for (int mode = 0; mode < 2; ++mode)
            {
                const double* prof = mode == 0 ? major : minor;
                double pm = 0;
                for (int i = 0; i < 12; ++i) pm += prof[i];
                pm /= 12.0;
                double num = 0, dp = 0, dc = 0;
                for (int i = 0; i < 12; ++i)
                {
                    double p = prof[i] - pm;
                    double c = chroma[(size_t) ((i + shift) % 12)] - cm;
                    num += p * c; dp += p * p; dc += c * c;
                }
                double cor = num / std::sqrt (std::max (1e-12, dp * dc));
                keys.push_back ({ shift, mode == 0, cor });
            }
        }
        std::sort (keys.begin(), keys.end(), [] (const KeyCand& a, const KeyCand& b) { return a.corr > b.corr; });
        auto& best = keys[0];
        r.key = juce::String (noteNames[best.tonic]) + (best.isMajor ? " major" : " minor");
        double gap = best.corr - keys[1].corr;
        r.keyConfidence = juce::jlimit (0.0, 1.0, gap * 3.0);
    }
    else
    {
        r.key = "Unknown";
    }

    r.durationSeconds = (double) count / sampleRate;
    r.sampleRate = sampleRate;
    r.ok = true;
    return r;
}

AnalysisResult analyzeFile (const juce::File& file, std::atomic<bool>* cancelled)
{
    AnalysisResult r;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats(); // WAV, AIFF, FLAC, OGG where supported
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr) { r.error = "Cannot read audio file: " + file.getFullPathName(); return r; }
    if (reader->sampleRate < 4000 || reader->lengthInSamples < (juce::int64) (reader->sampleRate * 2))
    {
        r.error = "File is too short or has an unsupported sample rate.";
        return r;
    }
    r.sampleRate = reader->sampleRate;
    r.channels = (int) reader->numChannels;
    r.durationSeconds = (double) reader->lengthInSamples / reader->sampleRate;

    constexpr double targetRate = 22050.0;
    const double step = reader->sampleRate / targetRate;
    const size_t maxSamples = (size_t) (20.0 * 60.0 * targetRate);
    std::vector<float> mono;
    mono.reserve ((size_t) std::min ((double) maxSamples, r.durationSeconds * targetRate));

    juce::AudioBuffer<float> buffer ((int) reader->numChannels, 8192);
    juce::int64 pos = 0;
    double phase = 0, sum = 0;
    int sumCount = 0;
    while (pos < reader->lengthInSamples && mono.size() < maxSamples)
    {
        if (cancelled != nullptr && cancelled->load()) { r.error = "Cancelled"; return r; }
        int n = (int) std::min ((juce::int64) 8192, reader->lengthInSamples - pos);
        if (! reader->read (&buffer, 0, n, pos, true, true)) break;
        for (int i = 0; i < n; ++i)
        {
            float s = 0;
            for (int ch = 0; ch < (int) reader->numChannels; ++ch)
                s += buffer.getSample (ch, i);
            s /= (float) reader->numChannels;
            sum += s; ++sumCount; phase += 1.0;
            if (phase >= step)
            {
                mono.push_back ((float) (sum / sumCount));
                sum = 0; sumCount = 0; phase -= step;
                if (mono.size() >= maxSamples) break;
            }
        }
        pos += n;
    }
    if (sumCount > 0 && mono.size() < maxSamples) mono.push_back ((float) (sum / sumCount));

    auto result = analyzeMono (mono.data(), mono.size(), targetRate, cancelled);
    result.sampleRate = reader->sampleRate;
    result.channels = (int) reader->numChannels;
    result.durationSeconds = (double) reader->lengthInSamples / reader->sampleRate;
    return result;
}
}
