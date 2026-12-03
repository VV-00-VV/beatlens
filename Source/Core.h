#pragma once

// Headless core: no GUI, no VST3, no network. This keeps the analysis testable
// on a CI machine without opening a DAW.
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>

#include <atomic>
#include <vector>
#include <utility>
