#pragma once
#include <juce_core/juce_core.h>
#include <functional>

namespace beatlens
{
// Runs an executable without a shell and streams merged stdout/stderr.
// Safe against shell metacharacters in URLs/titles because arguments are passed
// as an argv array (POSIX) or a quoted CommandLineToArgvW string (Windows).
class ProcessRunner
{
public:
    using OutputCallback = std::function<void (const juce::String&)>;

    // Returns exit code, or -1 on launch failure / timeout / kill.
    static int run (const juce::StringArray& args, int timeoutMs,
                    const OutputCallback& onOutput,
                    const std::function<bool()>& shouldCancel);
};
}
