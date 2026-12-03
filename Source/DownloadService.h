#pragma once
#include "Core.h"
#include "AudioAnalysis.h"

namespace beatlens
{
class DownloadService : private juce::Thread
{
public:
    enum class Stage { Idle, Metadata, Downloading, Converting, Analyzing, Ready, Failed, Cancelled };

    struct Snapshot
    {
        Stage stage = Stage::Idle;
        double progress = 0.0;             // 0..1, -1 = indeterminate
        juce::String status;
        juce::String title;
        juce::String error;
        juce::File wav;
        AnalysisResult analysis;
        bool toolsOk = false;
    };

    DownloadService();
    ~DownloadService() override;

    bool startDownload (const juce::String& youTubeUrl);
    bool analyzeLocal (const juce::File& audioFile);
    void cancel();
    bool isBusy() const;

    Snapshot getSnapshot() const;
    juce::File getOutputFolder() const;
    void setOutputFolder (const juce::File& folder);
    juce::File getToolsFolder() const;
    bool dependenciesPresent() const;

private:
    void run() override;
    void publish (Stage stage, double progress, const juce::String& status,
                  const juce::String& error = {}, const juce::File& wav = {},
                  const AnalysisResult& analysis = {});
    bool checkCancelled();
    void runDownload (const juce::String& url);
    void runLocalAnalysis (const juce::File& file);

    mutable juce::CriticalSection lock;
    Snapshot snapshot;
    std::atomic<bool> cancelFlag { false };
    juce::String pendingUrl;
    juce::File pendingLocalFile;
    juce::File outputFolder;
    juce::File toolsFolder;
};
}
