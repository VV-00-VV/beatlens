#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class BeatLensAudioProcessorEditor : public juce::AudioProcessorEditor,
                                     public juce::DragAndDropContainer,
                                     private juce::Timer
{
public:
    explicit BeatLensAudioProcessorEditor (BeatLensAudioProcessor&);
    ~BeatLensAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refresh();
    void chooseLocalFile();
    void chooseOutputFolder();

    class DragPanel;
    class ProgressBar;

    BeatLensAudioProcessor& processor;
    juce::Label header, subheader, urlLabel, statusLabel;
    juce::TextEditor urlEditor;
    juce::TextButton downloadButton, cancelButton, localButton, folderButton, openFolderButton;
    juce::Label bpmTitle, bpmValue, bpmConfidence;
    juce::Label keyTitle, keyValue, keyConfidence;
    juce::Label infoTitle, infoValue, altLabel, fileLabel, toolsLabel;
    std::unique_ptr<DragPanel> dragPanel;
    std::unique_ptr<ProgressBar> progressBar;
    juce::TextEditor logBox;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::LookAndFeel_V4 lookAndFeel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatLensAudioProcessorEditor)
};
