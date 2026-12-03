#include "PluginEditor.h"

using namespace beatlens;

class BeatLensAudioProcessorEditor::ProgressBar : public juce::Component
{
public:
    double value = 0; // -1 indeterminate
    bool active = false;
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff232838));
        g.fillRoundedRectangle (r, 4);
        if (active)
        {
            g.setColour (juce::Colour (0xff5b8cff));
            if (value < 0)
            {
                float x = (float) (juce::Time::getMillisecondCounter() % 1200) / 1200.0f;
                g.fillRoundedRectangle (r.withWidth (r.getWidth() * 0.25f).translated (x * r.getWidth() * 0.75f, 0), 4);
            }
            else
                g.fillRoundedRectangle (r.withWidth (r.getWidth() * (float) juce::jlimit (0.0, 1.0, value)), 4);
        }
    }
};

class BeatLensAudioProcessorEditor::DragPanel : public juce::Component
{
public:
    juce::File wav;
    juce::String title;
    explicit DragPanel (BeatLensAudioProcessorEditor& e) : editor (e) {}
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1);
        bool ready = wav.existsAsFile();
        g.setColour (ready ? juce::Colour (0xff1c2f28) : juce::Colour (0xff1a1e2b));
        g.fillRoundedRectangle (r, 10);
        g.setColour (ready ? juce::Colour (0xff3ddc97) : juce::Colour (0xff3a4157));
        g.drawRoundedRectangle (r, 10, 1.5f);
        g.setColour (ready ? juce::Colours::white : juce::Colour (0xff7c8499));
        g.setFont (juce::Font (juce::FontOptions().withHeight (18.0f)));
        g.drawText (ready ? "Drag WAV into FL Studio playlist" : "WAV will appear here after download",
                    r.reduced (16, 8), juce::Justification::centredLeft);
        if (ready)
        {
            g.setFont (juce::Font (juce::FontOptions().withHeight (13.0f)));
            g.setColour (juce::Colour (0xff9fb0c9));
            g.drawText (wav.getFileName(), r.reduced (16, 8).removeFromBottom (22), juce::Justification::centredLeft);
        }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! wav.existsAsFile()) return;
        if (e.getDistanceFromDragStart() > 8)
            performExternalDragDropOfFiles ({ wav.getFullPathName() }, false, this);
    }
    void mouseDown (const juce::MouseEvent&) override {}
private:
    BeatLensAudioProcessorEditor& editor;
};

BeatLensAudioProcessorEditor::BeatLensAudioProcessorEditor (BeatLensAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    lookAndFeel.setColour (juce::ResizableWindow::backgroundColourId, juce::Colour (0xff0f1220));
    lookAndFeel.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2a3350));
    lookAndFeel.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    lookAndFeel.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    lookAndFeel.setColour (juce::Label::textColourId, juce::Colours::white);
    lookAndFeel.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff181d2e));
    lookAndFeel.setColour (juce::TextEditor::textColourId, juce::Colours::white);
    lookAndFeel.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff3a4157));
    setLookAndFeel (&lookAndFeel);

    header.setText ("BeatLens", juce::dontSendNotification);
    header.setFont (juce::Font (juce::FontOptions().withHeight (30.0f).withStyle ("Bold")));
    addAndMakeVisible (header);
    subheader.setText ("YouTube -> WAV + BPM / key", juce::dontSendNotification);
    subheader.setColour (juce::Label::textColourId, juce::Colour (0xff9fb0c9));
    addAndMakeVisible (subheader);

    urlLabel.setText ("YouTube link", juce::dontSendNotification);
    urlLabel.setColour (juce::Label::textColourId, juce::Colour (0xff9fb0c9));
    addAndMakeVisible (urlLabel);
    urlEditor.setTextToShowWhenEmpty ("https://www.youtube.com/watch?v=...", juce::Colour (0xff6b7280));
    urlEditor.setText (processor.lastUrl, juce::dontSendNotification);
    urlEditor.onReturnKey = [this] { downloadButton.triggerClick(); };
    addAndMakeVisible (urlEditor);

    downloadButton.setButtonText ("Download + analyse");
    downloadButton.onClick = [this]
    {
        processor.lastUrl = urlEditor.getText().trim();
        processor.service.startDownload (processor.lastUrl);
        refresh();
    };
    addAndMakeVisible (downloadButton);

    cancelButton.setButtonText ("Cancel");
    cancelButton.onClick = [this] { processor.service.cancel(); refresh(); };
    addAndMakeVisible (cancelButton);

    localButton.setButtonText ("Analyse local WAV...");
    localButton.onClick = [this] { chooseLocalFile(); };
    addAndMakeVisible (localButton);

    folderButton.setButtonText ("Output folder...");
    folderButton.onClick = [this] { chooseOutputFolder(); };
    addAndMakeVisible (folderButton);

    openFolderButton.setButtonText ("Open downloads");
    openFolderButton.onClick = [this]
    {
        processor.service.getOutputFolder().createDirectory();
        processor.service.getOutputFolder().startAsProcess();
    };
    addAndMakeVisible (openFolderButton);

    auto setupCardTitle = [] (juce::Label& l, const juce::String& text)
    {
        l.setText (text, juce::dontSendNotification);
        l.setColour (juce::Label::textColourId, juce::Colour (0xff9fb0c9));
        l.setFont (juce::Font (juce::FontOptions().withHeight (13.0f)));
    };
    setupCardTitle (bpmTitle, "TEMPO");
    setupCardTitle (keyTitle, "KEY");
    setupCardTitle (infoTitle, "AUDIO");
    bpmValue.setText ("--", juce::dontSendNotification);
    bpmValue.setFont (juce::Font (juce::FontOptions().withHeight (40.0f).withStyle ("Bold")));
    keyValue.setText ("--", juce::dontSendNotification);
    keyValue.setFont (juce::Font (juce::FontOptions().withHeight (34.0f).withStyle ("Bold")));
    infoValue.setFont (juce::Font (juce::FontOptions().withHeight (15.0f)));
    infoValue.setColour (juce::Label::textColourId, juce::Colour (0xffc7d2e6));
    bpmConfidence.setFont (juce::Font (juce::FontOptions().withHeight (12.0f)));
    bpmConfidence.setColour (juce::Label::textColourId, juce::Colour (0xff7c8499));
    keyConfidence.setFont (juce::Font (juce::FontOptions().withHeight (12.0f)));
    keyConfidence.setColour (juce::Label::textColourId, juce::Colour (0xff7c8499));
    altLabel.setColour (juce::Label::textColourId, juce::Colour (0xff7c8499));
    altLabel.setFont (juce::Font (juce::FontOptions().withHeight (12.0f)));
    fileLabel.setColour (juce::Label::textColourId, juce::Colour (0xff7c8499));
    fileLabel.setFont (juce::Font (juce::FontOptions().withHeight (12.0f)));
    for (auto* l : { &bpmTitle, &bpmValue, &bpmConfidence, &keyTitle, &keyValue, &keyConfidence,
                     &infoTitle, &infoValue, &altLabel, &fileLabel })
        addAndMakeVisible (l);

    statusLabel.setColour (juce::Label::textColourId, juce::Colour (0xffc7d2e6));
    addAndMakeVisible (statusLabel);
    progressBar = std::make_unique<ProgressBar>();
    addAndMakeVisible (*progressBar);
    dragPanel = std::make_unique<DragPanel> (*this);
    addAndMakeVisible (*dragPanel);

    logBox.setMultiLine (true);
    logBox.setReadOnly (true);
    logBox.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff12162a));
    logBox.setColour (juce::TextEditor::textColourId, juce::Colour (0xff9fb0c9));
    logBox.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff232838));
    addAndMakeVisible (logBox);

    toolsLabel.setFont (juce::Font (juce::FontOptions().withHeight (11.0f)));
    toolsLabel.setColour (juce::Label::textColourId, juce::Colour (0xff6b7280));
    addAndMakeVisible (toolsLabel);

    setSize (780, 580);
    setResizable (true, true);
    if (auto* constrainer = getConstrainer())
    {
        constrainer->setMinimumSize (700, 520);
        constrainer->setMaximumSize (1400, 1000);
    }
    startTimerHz (10);
    refresh();
}

BeatLensAudioProcessorEditor::~BeatLensAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void BeatLensAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0f1220));
    auto card = [] (juce::Graphics& gg, juce::Rectangle<int> r)
    {
        gg.setColour (juce::Colour (0xff171c2d));
        gg.fillRoundedRectangle (r.toFloat(), 10);
    };
    card (g, juce::Rectangle<int> (20, 165, 230, 110));
    card (g, juce::Rectangle<int> (270, 165, 230, 110));
    card (g, juce::Rectangle<int> (520, 165, 240, 110));
}

void BeatLensAudioProcessorEditor::resized()
{
    header.setBounds (20, 14, 300, 38);
    subheader.setBounds (330, 24, 430, 24);
    urlLabel.setBounds (20, 62, 200, 18);
    urlEditor.setBounds (20, 82, getWidth() - 230, 36);
    downloadButton.setBounds (getWidth() - 190, 82, 170, 36);
    statusLabel.setBounds (20, 126, getWidth() - 40, 20);
    progressBar->setBounds (20, 150, getWidth() - 40, 6);

    bpmTitle.setBounds (34, 176, 200, 18);
    bpmValue.setBounds (34, 196, 200, 46);
    bpmConfidence.setBounds (34, 246, 200, 18);
    keyTitle.setBounds (284, 176, 200, 18);
    keyValue.setBounds (284, 196, 200, 46);
    keyConfidence.setBounds (284, 246, 200, 18);
    infoTitle.setBounds (534, 176, 210, 18);
    infoValue.setBounds (534, 198, 210, 66);

    altLabel.setBounds (20, 284, getWidth() - 40, 20);
    dragPanel->setBounds (20, 316, getWidth() - 40, 86);
    fileLabel.setBounds (20, 408, getWidth() - 40, 18);

    int bw = (getWidth() - 50) / 4;
    openFolderButton.setBounds (20, 434, bw, 34);
    localButton.setBounds (25 + bw, 434, bw, 34);
    folderButton.setBounds (30 + bw * 2, 434, bw, 34);
    cancelButton.setBounds (35 + bw * 3, 434, bw, 34);

    logBox.setBounds (20, 478, getWidth() - 40, 66);
    toolsLabel.setBounds (20, 550, getWidth() - 40, 18);
}

void BeatLensAudioProcessorEditor::timerCallback()
{
    refresh();
    progressBar->repaint();
}

void BeatLensAudioProcessorEditor::refresh()
{
    auto s = processor.service.getSnapshot();
    bool busy = processor.service.isBusy();
    downloadButton.setEnabled (! busy);
    cancelButton.setEnabled (busy);
    localButton.setEnabled (! busy);
    folderButton.setEnabled (! busy);
    urlEditor.setEnabled (! busy);

    statusLabel.setText (s.status, juce::dontSendNotification);
    progressBar->active = busy;
    progressBar->value = s.progress;

    if (s.analysis.ok)
    {
        bpmValue.setText (juce::String (s.analysis.bpm, 1), juce::dontSendNotification);
        bpmConfidence.setText ("confidence " + juce::String (s.analysis.bpmConfidence * 100.0, 0) + "% (heuristic)", juce::dontSendNotification);
        keyValue.setText (s.analysis.key, juce::dontSendNotification);
        keyConfidence.setText ("match " + juce::String (s.analysis.keyConfidence * 100.0, 0) + "% (heuristic)", juce::dontSendNotification);
        juce::String alts;
        for (size_t i = 0; i < s.analysis.tempoAlternatives.size(); ++i)
        {
            if (i > 0) alts += "   ";
            alts += juce::String (s.analysis.tempoAlternatives[i].first, 1);
        }
        altLabel.setText ("Tempo candidates: " + alts, juce::dontSendNotification);
        infoValue.setText (juce::String (s.analysis.sampleRate / 1000.0, 1) + " kHz\n"
                           + juce::String (s.analysis.channels) + " ch\n"
                           + juce::String (s.analysis.durationSeconds, 1) + " s", juce::dontSendNotification);
    }
    else if (! busy)
    {
        bpmValue.setText ("--", juce::dontSendNotification);
        keyValue.setText ("--", juce::dontSendNotification);
        bpmConfidence.setText ({}, juce::dontSendNotification);
        keyConfidence.setText ({}, juce::dontSendNotification);
        altLabel.setText ({}, juce::dontSendNotification);
        infoValue.setText ({}, juce::dontSendNotification);
    }

    dragPanel->wav = s.wav;
    dragPanel->title = s.title;
    dragPanel->repaint();
    fileLabel.setText (s.wav != juce::File() ? s.wav.getFullPathName() : "Output: " + processor.service.getOutputFolder().getFullPathName(),
                       juce::dontSendNotification);
    logBox.setText (s.error.isNotEmpty() ? s.error : s.status, false);
    toolsLabel.setText (s.toolsOk ? "Tools: yt-dlp + FFmpeg + Deno ready"
                                  : "Tools missing - reinstall BeatLens (yt-dlp / FFmpeg / Deno)",
                        juce::dontSendNotification);
}

void BeatLensAudioProcessorEditor::chooseLocalFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose audio file",
        juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.wav;*.aiff;*.flac;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safeThis = juce::Component::SafePointer<BeatLensAudioProcessorEditor> (this)] (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr) return;
            auto f = fc.getResult();
            if (f.existsAsFile()) safeThis->processor.service.analyzeLocal (f);
        });
}

void BeatLensAudioProcessorEditor::chooseOutputFolder()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose output folder", processor.service.getOutputFolder());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [safeThis = juce::Component::SafePointer<BeatLensAudioProcessorEditor> (this)] (const juce::FileChooser& fc)
        {
            if (safeThis == nullptr) return;
            auto f = fc.getResult();
            if (f.isDirectory()) safeThis->processor.service.setOutputFolder (f);
        });
}
