#include "UrlValidation.h"

namespace beatlens
{
static bool validId (const juce::String& s)
{
    if (s.length() != 11) return false;
    for (auto c : s)
        if (! ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
               || (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return false;
    return true;
}

juce::String canonicalYouTubeUrl (const juce::String& input)
{
    auto trimmed = input.trim();
    if (trimmed.isEmpty() || trimmed.length() > 4096) return {};
    if (trimmed.containsAnyOf (" \t\r\n")) return {};

    juce::URL url (trimmed);
    auto scheme = url.getScheme().toLowerCase();
    if (scheme != "http" && scheme != "https") return {};
    if (trimmed.contains ("@")) return {};

    auto host = url.getDomain().toLowerCase();
    if (host.startsWith ("www.")) host = host.substring (4);
    const bool isYouTube = host == "youtube.com" || host == "m.youtube.com"
                        || host == "music.youtube.com" || host == "youtu.be";
    if (! isYouTube) return {};

    juce::String id;
    auto path = url.getSubPath();
    if (! path.startsWithChar ('/')) path = "/" + path;
    if (host == "youtu.be")
    {
        id = path.fromFirstOccurrenceOf("/", false, false).upToFirstOccurrenceOf("/", false, false);
    }
    else if (path == "/watch")
    {
        auto names = url.getParameterNames();
        auto values = url.getParameterValues();
        for (int i = 0; i < names.size(); ++i)
            if (names[i] == "v") id = values[i];
    }
    else if (path.startsWith ("/shorts/") || path.startsWith ("/live/") || path.startsWith ("/embed/"))
    {
        auto rest = path.substring (path.indexOfChar (1, '/') + 1);
        id = rest.upToFirstOccurrenceOf("/", false, false);
    }

    if (! validId (id)) return {};
    return "https://www.youtube.com/watch?v=" + id;
}

juce::String youTubeVideoId (const juce::String& canonicalUrl)
{
    return canonicalUrl.fromLastOccurrenceOf("v=", false, false);
}
}
