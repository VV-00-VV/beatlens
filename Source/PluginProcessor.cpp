#include "PluginProcessor.h"
#include "PluginEditor.h"

BeatLensAudioProcessor::BeatLensAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

void BeatLensAudioProcessor::prepareToPlay (double, int) {}
void BeatLensAudioProcessor::releaseResources() {}

bool BeatLensAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void BeatLensAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    // Transparent utility effect: leave the host's audio untouched.
    // Clear any output channels that have no corresponding input.
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    for (int ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());
}

juce::AudioProcessorEditor* BeatLensAudioProcessor::createEditor()
{
    return new BeatLensAudioProcessorEditor (*this);
}

void BeatLensAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree state ("BeatLensState");
    state.setProperty ("lastUrl", lastUrl, nullptr);
    state.setProperty ("outputFolder", service.getOutputFolder().getFullPathName(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void BeatLensAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        if (state.hasType ("BeatLensState"))
        {
            lastUrl = state.getProperty ("lastUrl").toString();
            auto folder = state.getProperty ("outputFolder").toString();
            if (folder.isNotEmpty())
            {
                lastOutputFolder = folder;
                service.setOutputFolder (juce::File (folder));
            }
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BeatLensAudioProcessor();
}
