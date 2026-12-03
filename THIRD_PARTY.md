# Third-party components

BeatLens itself is AGPL-3.0-or-later (see `LICENSE`). The Windows installer
bundles the following helper programs. They are separate executables invoked
as child processes; they are not linked into the VST3 binary.

## JUCE 9.0.6
- Used by: the VST3 plugin (linked).
- License: AGPLv3 / commercial dual license. This project uses AGPLv3.
- Source: https://github.com/juce-framework/JUCE/tree/9.0.6
- The exact source archive and SHA256 are pinned in `CMakeLists.txt`.

## yt-dlp 2026.11.23
- Used by: downloading YouTube audio.
- License: Unlicense (public domain dedication).
- Binary: https://github.com/yt-dlp/yt-dlp/releases/download/2026.11.23/yt-dlp.exe
- Source: https://github.com/yt-dlp/yt-dlp/tree/2026.11.23
- The official Windows executable bundles the `yt-dlp-ejs` challenge scripts.

## Deno 2.9.8
- Used by: JavaScript runtime required by yt-dlp for YouTube challenges.
- License: MIT.
- Binary: https://github.com/denoland/deno/releases/tag/v2.9.8
- Source: https://github.com/denoland/deno/tree/v2.9.8
- License text is extracted into `licenses/Deno-LICENSE.md` by `scripts/fetch_deps.py`.

## FFmpeg 9.0.2 (gyan.dev essentials build)
- Used by: decoding downloaded audio to 24-bit PCM WAV.
- License: GPLv3 (this static essentials build).
- Binary: https://www.gyan.dev/ffmpeg/builds/packages/ffmpeg-9.0.2-essentials_build.zip
- Corresponding source: https://github.com/FFmpeg/FFmpeg/tree/n9.0.2
- Build scripts / packaging: https://github.com/GyanD/codexffmpeg
- License text is extracted into `licenses/FFmpeg-LICENSE.txt` by `scripts/fetch_deps.py`.
- If you redistribute the installer, you must comply with GPLv3 for FFmpeg,
  including providing the corresponding source or a valid written offer.

## Steinberg VST3 SDK
- Used by: JUCE's VST3 wrapper (bundled inside JUCE).
- License: Steinberg VST3 SDK license (see JUCE source tree).
- Source: https://github.com/steinbergmedia/vst3sdk
