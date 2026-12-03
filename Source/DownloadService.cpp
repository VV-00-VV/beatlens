#include "DownloadService.h"
#include "ProcessRunner.h"
#include "UrlValidation.h"

#if JUCE_WINDOWS
 #include <windows.h>
#endif

namespace beatlens
{
static juce::File defaultOutputFolder()
{
    auto docs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    return docs.getChildFile ("BeatLens");
}

static juce::File findToolsFolder()
{
    if (auto env = juce::SystemStats::getEnvironmentVariable ("BEATLENS_TOOLS_DIR", {}); env.isNotEmpty())
        return juce::File (env);

  #if JUCE_WINDOWS
    auto readReg = [] (HKEY root) -> juce::File
    {
        wchar_t buf[2048];
        DWORD size = sizeof (buf);
        DWORD type = 0;
        if (RegGetValueW (root, L"Software\\BeatLens", L"ToolsDir", RRF_RT_REG_SZ, &type, buf, &size) == ERROR_SUCCESS)
            return juce::File (juce::String (buf));
        return {};
    };
    if (auto f = readReg (HKEY_LOCAL_MACHINE); f.isDirectory()) return f;
    if (auto f = readReg (HKEY_CURRENT_USER); f.isDirectory()) return f;
    auto local = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                     .getChildFile ("BeatLens").getChildFile ("tools");
    if (local.isDirectory()) return local;
    auto pf = juce::SystemStats::getEnvironmentVariable ("ProgramFiles", "C:\\Program Files");
    return juce::File (pf).getChildFile ("BeatLens").getChildFile ("tools");
  #else
    return juce::File::getCurrentWorkingDirectory().getChildFile ("tools");
  #endif
}

static juce::String exeName (const char* base)
{
  #if JUCE_WINDOWS
    return juce::String (base) + ".exe";
  #else
    return juce::String (base);
  #endif
}

static juce::String sanitizeTitle (const juce::String& title)
{
    auto s = title.trim();
    s = s.replaceCharacters ("/\\:*?\"<>|", "-");
    s = s.replaceCharacters ("\r\n\t", " ");
    while (s.contains ("  ")) s = s.replace ("  ", " ");
    s = s.trim();
    if (s.isEmpty()) s = "beat";
    if (s.length() > 90) s = s.substring (0, 90).trim();
    return s;
}

static juce::File uniqueWavPath (const juce::File& folder, const juce::String& title, const juce::String& id)
{
    auto base = sanitizeTitle (title) + " [" + id + "]";
    auto p = folder.getChildFile (base + ".wav");
    int n = 2;
    while (p.exists())
        p = folder.getChildFile (base + " (" + juce::String (n++) + ").wav");
    return p;
}

DownloadService::DownloadService() : juce::Thread ("BeatLens download/analysis")
{
    outputFolder = defaultOutputFolder();
    toolsFolder = findToolsFolder();
    snapshot.toolsOk = dependenciesPresent();
    snapshot.status = snapshot.toolsOk ? "Ready" : "Tools not found. Reinstall BeatLens.";
}

DownloadService::~DownloadService()
{
    cancelFlag.store (true);
    signalThreadShouldExit();
    stopThread (15000);
}

bool DownloadService::dependenciesPresent() const
{
    return toolsFolder.getChildFile (exeName ("yt-dlp")).existsAsFile()
        && toolsFolder.getChildFile (exeName ("ffmpeg")).existsAsFile()
        && toolsFolder.getChildFile (exeName ("deno")).existsAsFile();
}

bool DownloadService::startDownload (const juce::String& youTubeUrl)
{
    if (isBusy()) return false;
    auto canonical = canonicalYouTubeUrl (youTubeUrl);
    if (canonical.isEmpty())
    {
        publish (Stage::Failed, 0, "Invalid YouTube URL",
                 "Use a youtube.com/watch, youtu.be, shorts or live video link.");
        return false;
    }
    if (! dependenciesPresent())
    {
        publish (Stage::Failed, 0, "Missing tools",
                 "yt-dlp, ffmpeg or deno was not found. Reinstall BeatLens.");
        return false;
    }
    {
        const juce::ScopedLock sl (lock);
        snapshot = Snapshot {};
        snapshot.toolsOk = dependenciesPresent();
        pendingUrl = canonical;
        pendingLocalFile = juce::File();
        cancelFlag.store (false);
    }
    startThread();
    return true;
}

bool DownloadService::analyzeLocal (const juce::File& audioFile)
{
    if (isBusy()) return false;
    if (! audioFile.existsAsFile()) return false;
    {
        const juce::ScopedLock sl (lock);
        snapshot = Snapshot {};
        snapshot.toolsOk = dependenciesPresent();
        pendingLocalFile = audioFile;
        pendingUrl = {};
        cancelFlag.store (false);
    }
    startThread();
    return true;
}

void DownloadService::cancel()
{
    cancelFlag.store (true);
    signalThreadShouldExit();
}

bool DownloadService::isBusy() const
{
    return isThreadRunning();
}

DownloadService::Snapshot DownloadService::getSnapshot() const
{
    const juce::ScopedLock sl (lock);
    auto s = snapshot;
    s.toolsOk = dependenciesPresent();
    return s;
}

juce::File DownloadService::getOutputFolder() const
{
    const juce::ScopedLock sl (lock);
    return outputFolder;
}

void DownloadService::setOutputFolder (const juce::File& folder)
{
    const juce::ScopedLock sl (lock);
    outputFolder = folder;
}

juce::File DownloadService::getToolsFolder() const
{
    return toolsFolder;
}

void DownloadService::publish (Stage stage, double progress, const juce::String& status,
                               const juce::String& error, const juce::File& wav,
                               const AnalysisResult& analysis)
{
    const juce::ScopedLock sl (lock);
    snapshot.stage = stage;
    snapshot.progress = progress;
    snapshot.status = status;
    snapshot.error = error;
    if (wav != juce::File()) snapshot.wav = wav;
    if (analysis.ok || ! analysis.error.isEmpty()) snapshot.analysis = analysis;
}

bool DownloadService::checkCancelled()
{
    if (cancelFlag.load() || threadShouldExit())
    {
        publish (Stage::Cancelled, 0, "Cancelled");
        return true;
    }
    return false;
}

void DownloadService::run()
{
    juce::String url;
    juce::File local;
    {
        const juce::ScopedLock sl (lock);
        url = pendingUrl;
        local = pendingLocalFile;
    }
    if (local != juce::File()) runLocalAnalysis (local);
    else if (url.isNotEmpty()) runDownload (url);
}

void DownloadService::runLocalAnalysis (const juce::File& file)
{
    publish (Stage::Analyzing, -1, "Analysing " + file.getFileName());
    auto r = analyzeFile (file, &cancelFlag);
    if (checkCancelled()) return;
    if (! r.ok) { publish (Stage::Failed, 0, "Analysis failed", r.error, file); return; }
    publish (Stage::Ready, 1, "Analysis complete", {}, file, r);
}

void DownloadService::runDownload (const juce::String& url)
{
    const auto id = youTubeVideoId (url);
    juce::File outDir;
    {
        const juce::ScopedLock sl (lock);
        outDir = outputFolder;
    }
    outDir.createDirectory();
    auto job = outDir.getChildFile ("jobs").getChildFile (id + "-" + juce::String (juce::Time::getCurrentTime().toMilliseconds()));
    job.createDirectory();

    auto yt = toolsFolder.getChildFile (exeName ("yt-dlp")).getFullPathName();
    auto ffmpeg = toolsFolder.getChildFile (exeName ("ffmpeg")).getFullPathName();
    auto deno = toolsFolder.getChildFile (exeName ("deno")).getFullPathName();

    juce::StringArray log;
    auto capture = [&log] (const juce::String& line)
    {
        log.add (line);
        if (log.size() > 120) log.removeRange (0, log.size() - 120);
    };
    auto tail = [&log] (int n)
    {
        juce::String s;
        for (int i = juce::jmax (0, log.size() - n); i < log.size(); ++i) s += log[i] + "\n";
        return s.trim();
    };

    // 1) Metadata: reject live streams and very long videos before downloading.
    publish (Stage::Metadata, -1, "Fetching video info...");
    juce::StringArray metaArgs {
        yt, "--ignore-config", "--no-playlist", "--skip-download", "--write-info-json",
        "--no-write-playlist-metafiles", "--paths", "home:" + job.getFullPathName(),
        "--output", id, "--match-filters", "!is_live",
        "--js-runtimes", "deno:" + deno,
        "--remote-components", "ejs:github",
        "--ffmpeg-location", toolsFolder.getFullPathName(),
        "--socket-timeout", "30", "--retries", "2", "--extractor-retries", "2",
        url
    };
    int metaCode = ProcessRunner::run (metaArgs, 180000, capture, [this] { return cancelFlag.load() || threadShouldExit(); });
    if (checkCancelled()) { job.deleteRecursively(); return; }
    auto infoFile = job.getChildFile (id + ".info.json");
    if (metaCode != 0 || ! infoFile.existsAsFile())
    {
        publish (Stage::Failed, 0, "Could not fetch video",
                 "The video may be unavailable, private, age-restricted, region-blocked, or YouTube changed. "
                 "Update yt-dlp / reinstall BeatLens and try again.\n\n" + tail (8));
        job.deleteRecursively();
        return;
    }
    auto infoVar = juce::JSON::parse (infoFile);
    auto* info = infoVar.getDynamicObject();
    if (info == nullptr)
    {
        publish (Stage::Failed, 0, "Could not parse video info");
        job.deleteRecursively();
        return;
    }
    auto title = info->getProperty ("title").toString();
    double duration = (double) info->getProperty ("duration");
    if (duration < 1.0 || duration > 1200.0)
    {
        publish (Stage::Failed, 0, "Unsupported length",
                 "BeatLens accepts videos from 1 second to 20 minutes. Live streams are not supported.");
        job.deleteRecursively();
        return;
    }
    {
        const juce::ScopedLock sl (lock);
        snapshot.title = title;
    }
    if (checkCancelled()) { job.deleteRecursively(); return; }

    // 2) Download best available audio-only stream. No quality is invented.
    publish (Stage::Downloading, 0, "Downloading best available audio...");
    juce::StringArray dlArgs {
        yt, "--ignore-config", "--no-playlist", "--no-continue", "--no-mtime",
        "--format", "bestaudio/best", "--max-filesize", "512M",
        "--paths", "home:" + job.getFullPathName(), "--output", "source.%(ext)s",
        "--no-write-info-json", "--newline", "--no-colors", "--progress",
        "--js-runtimes", "deno:" + deno,
        "--remote-components", "ejs:github",
        "--ffmpeg-location", toolsFolder.getFullPathName(),
        "--socket-timeout", "30", "--retries", "3", "--fragment-retries", "3",
        url
    };
    int dlCode = ProcessRunner::run (dlArgs, 1800000,
        [&] (const juce::String& line)
        {
            capture (line);
            if (line.startsWith ("[download]") && line.contains ("%"))
            {
                auto pct = line.fromFirstOccurrenceOf("]", false, false).trim().upToFirstOccurrenceOf ("%", false, false).trim().getDoubleValue();
                publish (Stage::Downloading, juce::jlimit (0.0, 1.0, pct / 100.0), "Downloading best available audio...");
            }
        },
        [this] { return cancelFlag.load() || threadShouldExit(); });
    if (checkCancelled()) { job.deleteRecursively(); return; }
    if (dlCode != 0)
    {
        publish (Stage::Failed, 0, "Download failed", tail (10));
        job.deleteRecursively();
        return;
    }
    juce::File source;
    juce::int64 bestSize = -1;
    for (auto& f : job.findChildFiles (juce::File::findFiles, false, "source.*"))
    {
        if (f.getFileExtension() == ".part" || f.getFileName().endsWith (".info.json")) continue;
        if (f.getSize() > bestSize) { bestSize = f.getSize(); source = f; }
    }
    if (! source.existsAsFile())
    {
        publish (Stage::Failed, 0, "No audio file was downloaded", tail (8));
        job.deleteRecursively();
        return;
    }
    if (checkCancelled()) { job.deleteRecursively(); return; }

    // 3) Decode to 24-bit PCM WAV, preserving source sample rate and channels.
    publish (Stage::Converting, 0, "Converting to WAV (24-bit PCM)...");
    auto tempWav = job.getChildFile ("output.wav");
    juce::StringArray ffArgs {
        ffmpeg, "-hide_banner", "-nostdin", "-loglevel", "error",
        "-i", source.getFullPathName(),
        "-map", "0:a:0", "-vn", "-sn", "-dn",
        "-map_metadata", "-1", "-map_chapters", "-1",
        "-c:a", "pcm_s24le",
        "-progress", "pipe:1", "-nostats",
        tempWav.getFullPathName()
    };
    int ffCode = ProcessRunner::run (ffArgs, 600000,
        [&] (const juce::String& line)
        {
            capture (line);
            if (line.startsWith ("out_time_us=") || line.startsWith ("out_time_ms="))
            {
                double us = line.fromFirstOccurrenceOf("=", false, false).getDoubleValue();
                publish (Stage::Converting, juce::jlimit (0.0, 1.0, us / 1e6 / duration), "Converting to WAV (24-bit PCM)...");
            }
        },
        [this] { return cancelFlag.load() || threadShouldExit(); });
    if (checkCancelled()) { job.deleteRecursively(); return; }
    if (ffCode != 0 || ! tempWav.existsAsFile())
    {
        publish (Stage::Failed, 0, "WAV conversion failed", tail (10));
        job.deleteRecursively();
        return;
    }

    // 4) Move into the user's output folder, then analyse.
    auto finalWav = uniqueWavPath (outDir, title, id);
    if (! tempWav.moveFileTo (finalWav))
    {
        publish (Stage::Failed, 0, "Could not move WAV to output folder",
                 "Check that the folder is writable: " + outDir.getFullPathName());
        return;
    }
    job.deleteRecursively();
    if (checkCancelled()) return;

    publish (Stage::Analyzing, -1, "Analysing BPM and key...", {}, finalWav);
    auto r = analyzeFile (finalWav, &cancelFlag);
    if (checkCancelled()) return;
    if (! r.ok)
    {
        publish (Stage::Failed, 0, "WAV saved, but analysis failed", r.error, finalWav);
        return;
    }
    publish (Stage::Ready, 1, "Done - drag the WAV into FL Studio", {}, finalWav, r);
}
}
