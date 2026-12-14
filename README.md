# Radio Huba 1.1.4

Radio Huba is an internet radio plug-in by Glinki Audio. Play live radio directly on a track, browse stations by country or genre, search by name, or let Random pick a station. Save stations to Favorites and record the stream through your DAW.

## Download and install

Download the artifact for your platform from the [latest successful Actions run](https://github.com/bezdess/RadioHuba_VST_MAC/actions/workflows/radio-huba.yml).

- **macOS (Apple Silicon and Intel)**: Unzip the download, open the DMG, and run **Install Radio Huba.pkg**. It installs VST3 and AU. FFmpeg is included. Apple notarization is unavailable for this build.
- **Linux (x86_64, built on Ubuntu 24.04)**: Unzip the download and copy the entire `Radio Huba (Glinki Audio).vst3` directory to `~/.vst3/`. The Ubuntu 24.04 runtime packages for the decoder are `libavformat60 libavcodec60 libavutil58 libswresample4`.

Add Radio Huba to an empty DAW track. It generates stereo audio directly from the stream and requires an internet connection. Station availability depends on the broadcaster.

Radio Huba uses the [Radio Browser station directory](https://www.radio-browser.info/). The Mac build ships shared FFmpeg 7.1.1 libraries under the LGPL, with [source code](https://ffmpeg.org/releases/ffmpeg-7.1.1.tar.xz), [build instructions](ci/build-ffmpeg-macos.sh) and the [license text](docs/FFmpeg-COPYING.LGPLv2.1).
