#include "AudioAnalysis.h"
#include "UrlValidation.h"
#include "ProcessRunner.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static std::vector<float> clicks (double bpm, double seconds = 12.0, double sr = 22050.0)
{
    std::vector<float> x ((size_t) (seconds * sr), 0.0f);
    std::mt19937 rng (42);
    std::uniform_real_distribution<float> noise (-1.0f, 1.0f);
    double period = sr * 60.0 / bpm;
    for (double t = 0; t < (double) x.size(); t += period)
    {
        size_t start = (size_t) t;
        int len = (int) (0.012 * sr);
        for (int i = 0; i < len && start + (size_t) i < x.size(); ++i)
            x[start + (size_t) i] += noise (rng) * std::exp (-i / (0.003 * sr)) * 0.8f;
    }
    return x;
}

static std::vector<float> chord (const std::vector<double>& freqs, double seconds = 8.0, double sr = 22050.0)
{
    std::vector<float> x ((size_t) (seconds * sr), 0.0f);
    for (size_t i = 0; i < x.size(); ++i)
    {
        double t = (double) i / sr;
        double s = 0;
        for (auto f : freqs)
            for (int h = 1; h <= 4; ++h)
                s += std::sin (2.0 * juce::MathConstants<double>::pi * f * h * t) / (h * h);
        x[i] = (float) (s / (double) freqs.size() * 0.2);
    }
    return x;
}

int main()
{
    using namespace beatlens;
    CHECK (canonicalYouTubeUrl ("https://www.youtube.com/watch?v=dQw4w9WgXcQ") == "https://www.youtube.com/watch?v=dQw4w9WgXcQ");
    CHECK (canonicalYouTubeUrl ("https://youtu.be/dQw4w9WgXcQ?t=10") == "https://www.youtube.com/watch?v=dQw4w9WgXcQ");
    CHECK (canonicalYouTubeUrl ("https://www.youtube.com/shorts/dQw4w9WgXcQ") == "https://www.youtube.com/watch?v=dQw4w9WgXcQ");
    CHECK (canonicalYouTubeUrl ("https://music.youtube.com/watch?v=dQw4w9WgXcQ&list=PL123") == "https://www.youtube.com/watch?v=dQw4w9WgXcQ");
    CHECK (canonicalYouTubeUrl ("https://evil.com/watch?v=dQw4w9WgXcQ").isEmpty());
    CHECK (canonicalYouTubeUrl ("https://youtube.com.evil.com/watch?v=dQw4w9WgXcQ").isEmpty());
    CHECK (canonicalYouTubeUrl ("file:///etc/passwd").isEmpty());
    CHECK (canonicalYouTubeUrl ("https://www.youtube.com/watch?v=tooShort").isEmpty());
    CHECK (canonicalYouTubeUrl ("https://www.youtube.com/playlist?list=PL123").isEmpty());

    for (double bpm : { 90.0, 120.0, 140.0 })
    {
        auto x = clicks (bpm);
        auto r = analyzeMono (x.data(), x.size(), 22050.0);
        std::printf("clicks %.0f -> bpm %.2f conf %.2f ok %d\n", bpm, r.bpm, r.bpmConfidence, r.ok);
        CHECK (r.ok);
        CHECK (std::abs (r.bpm - bpm) <= 2.0);
    }

    {
        auto x = chord ({ 261.63, 329.63, 392.00 }); // C major
        auto r = analyzeMono (x.data(), x.size(), 22050.0);
        std::printf("C major chord -> key %s conf %.2f ok %d err %s\n", r.key.toRawUTF8(), r.keyConfidence, r.ok, r.error.toRawUTF8());
        CHECK (r.ok);
        CHECK (r.key == "C major");
    }
    {
        auto x = chord ({ 220.00, 261.63, 329.63 }); // A minor
        auto r = analyzeMono (x.data(), x.size(), 22050.0);
        std::printf("A minor chord -> key %s conf %.2f ok %d\n", r.key.toRawUTF8(), r.keyConfidence, r.ok);
        CHECK (r.ok);
        CHECK (r.key == "A minor");
    }
    {
        // analyzeFile round-trip through a real 24-bit WAV.
        auto x = clicks (128.0, 8.0);
        auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory)
                        .getChildFile ("beatlens_test_" + juce::String (juce::Time::getCurrentTime().toMilliseconds()) + ".wav");
        auto* out = new juce::FileOutputStream (temp);
        out->setPosition (0);
        out->truncate();
        juce::WavAudioFormat wav;
        juce::AudioBuffer<float> buf (1, (int) x.size());
        std::memcpy (buf.getWritePointer (0), x.data(), x.size() * sizeof (float));
        std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (out, 22050, 1, 24, {}, 0));
        CHECK (writer != nullptr);
        if (writer == nullptr) { delete out; }
        else
        {
            CHECK (writer->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples()));
            writer.reset(); // writer owns and deletes the stream
            auto r = analyzeFile (temp);
            std::printf ("WAV round-trip -> bpm %.2f ok %d sr %.0f ch %d\n", r.bpm, r.ok, r.sampleRate, r.channels);
            CHECK (r.ok);
            CHECK (std::abs (r.bpm - 128.0) <= 2.0);
            CHECK (r.channels == 1);
        }
        temp.deleteFile();
    }
    {
        // ProcessRunner: no shell, captures output, returns exit code.
        juce::StringArray args;
      #if JUCE_WINDOWS
        args = { "cmd.exe", "/c", "echo", "beatlens_ok" };
      #else
        args = { "echo", "beatlens_ok" };
      #endif
        juce::String captured;
        int code = ProcessRunner::run (args, 5000,
            [&] (const juce::String& line) { captured += line + "\n"; },
            [] { return false; });
        CHECK (code == 0);
        CHECK (captured.contains ("beatlens_ok"));
    }
    {
        // ProcessRunner cancellation kills the child and returns -1.
        juce::StringArray args;
      #if JUCE_WINDOWS
        args = { "ping", "-n", "6", "127.0.0.1" };
      #else
        args = { "sleep", "5" };
      #endif
        int code = ProcessRunner::run (args, 10000, [] (const juce::String&) {}, [] { return true; });
        CHECK (code == -1);
    }
    {
        std::vector<float> silence (22050 * 3, 0.0f);
        auto r = analyzeMono (silence.data(), silence.size(), 22050.0);
        CHECK (! r.ok);
    }

    if (failures == 0) { std::printf ("ALL TESTS PASSED\n"); return 0; }
    std::printf ("%d FAILURES\n", failures);
    return 1;
}
