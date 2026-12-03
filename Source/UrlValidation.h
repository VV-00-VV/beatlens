#pragma once
#include <juce_core/juce_core.h>

namespace beatlens
{
// Returns a canonical https://www.youtube.com/watch?v=... URL, or an empty
// string. Only YouTube video URLs are accepted; playlists alone, arbitrary
// hosts, credentials in URLs and non-HTTP schemes are rejected.
juce::String canonicalYouTubeUrl (const juce::String& input);
juce::String youTubeVideoId (const juce::String& canonicalUrl);
}
