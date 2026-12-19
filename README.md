# Resborroverb

**A modern reverb plugin for trap, pop and hip-hop production.**

Resborroverb is a free, open-source reverb for Logic Pro and other DAWs. It aims for the lush, smooth tails that Valhalla-style reverbs are loved for, and adds a dark brushed-metal interface and tools made for modern vocals, 808s and beats: ducking, saturation, a built-in compressor, a gated mood, and freeze.

![Resborroverb](docs/screenshot.png)

> **Status: early release (0.1.x).** The DSP, interface, installers and in-plugin updater are working and covered by automated tests. It has been built and tested headless on Linux; the macOS and Windows builds come from CI. Please report anything odd in a real DAW session as an issue.

## Sound

Four moods, each with its own voicing:

| Mood | Character |
| --- | --- |
| **Dream** | Wide, airy, soft. Larger room, more modulation, brighter tail. |
| **Dark** | Deep and cinematic. Heavy damping and a darker tone, built for trap. |
| **Tight** | Short, clean and present. Keeps a vocal up front and dry. |
| **Creative** | Gated tail. The reverb closes shortly after the input stops. |

Controls:

- **Size**, **Decay** (0.1 to 15 s), **Pre-delay** (0 to 250 ms)
- **Damping**, **Width**, **Mod**
- **Tone**: one knob from dark to bright
- **Duck**: the reverb lowers while the dry signal plays and blooms back in the gaps
- **Sat**: warm, 2x oversampled saturation of the reverb only, with a touch of even harmonics
- **Comp**: a stereo-linked compressor on the reverb with a gain-reduction readout, to keep tails dense and controlled
- **Low cut**, **High cut**, **Mix** (equal-power), **Output**
- **Freeze**: holds the current tail indefinitely
- 10 factory presets, **A/B** comparison, **undo/redo**
- Resizable window

## Built for professional work

- 32-bit float processing, no latency, no allocations on the audio thread
- All parameters are smoothed: no clicks or zipper noise when turning knobs or changing mood
- Mono and stereo in and out (mono in, stereo out as well)
- Sample rates from 44.1 kHz to 192 kHz, any block size
- Tail length is reported to the host, so bounces include the full tail
- Automated tests check stability at extreme settings, tail decay, freeze, ducking, saturation, the compressor, the Creative decay, tail smoothness, level consistency, state recall and every preset

## Install

Download the installer for your system from the [latest release](https://github.com/Erfonico/Resborroverb/releases/latest). Compare it with `SHA256SUMS.txt` if you want to verify it.

| System | File | Installs |
| --- | --- | --- |
| macOS 11+ (Apple Silicon and Intel) | `Resborroverb-<version>-macos.pkg` | Audio Unit and VST3 |
| Windows 10/11 (64-bit) | `Resborroverb-<version>-windows-setup.exe` | VST3 |
| Linux (64-bit) | `Resborroverb-<version>-linux.tar.gz` | VST3, user install |

**The installers are not code-signed or notarized.** Signing needs paid developer accounts, which this project does not have yet.

- **macOS:** if the installer is blocked, open *System Settings > Privacy & Security* and choose *Open Anyway*.
- **Windows:** SmartScreen shows a warning on first run. Choose *More info*, then *Run anyway*.
- **Linux:** extract the archive and run `./install.sh` (no admin rights; it installs to `~/.vst3`). Use `--system` for `/usr/lib/vst3` and `--uninstall` to remove it.

### Logic Pro

After installing, Logic scans the Audio Unit on the next launch. If it does not appear, open *Logic Pro > Settings > Plug-in Manager*, select Resborroverb and click *Reset & Rescan Selection*. You will find it under *Audio FX > Audio Units > Erfonico > Resborroverb*.

## Updates inside the plugin

When the plugin window opens, Resborroverb checks this repository's GitHub releases, at most once every 6 hours. If a newer version exists, the version button in the top right turns green.

- **macOS and Windows:** click the button and choose *Download and install*. The installer is downloaded, checked against the published `SHA256SUMS.txt`, discarded if the checksum does not match, and otherwise opened for you.
- **Linux:** the plugin never checks on its own. The button opens the releases page.
- Automatic checks can be turned off from the same menu. The plugin only contacts `api.github.com` and the release download URLs, and sends no data about you or your projects.

Close your DAW before running the installer, so the old plugin file is not in use.

## Build from source

Requirements: CMake 3.22+, a C++20 compiler, and on Linux the JUCE system libraries:

```bash
sudo apt-get install libasound2-dev libfontconfig1-dev libfreetype-dev libcurl4-openssl-dev \
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev \
  libxrender-dev libgl1-mesa-dev libglu1-mesa-dev
```

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

JUCE 8.0.10 is downloaded automatically. The plugin is written to `build/Resborroverb_artefacts/Release/` (AU and VST3 on macOS, VST3 on Windows and Linux). Useful options:

- `-DRESBORROVERB_BUILD_PLUGIN=OFF` builds only the DSP tests
- `-DRESBORROVERB_BUILD_SNAPSHOT=ON` builds `ResborroverbSnapshot`, which renders the editor to a PNG (`ResborroverbSnapshot out.png [preset] [scale]`; on Linux run it under `xvfb-run`)

### Project layout

```
Source/Dsp/        reverb engine: pre-delay, diffusion, 8-line feedback delay network, filters
Source/Gui/        look and feel (brushed-metal knobs)
Source/Update/     GitHub release check, checksum verification, installer launch
Source/            plugin processor and editor
Tests/             unit tests, plugin tests, snapshot tool
packaging/         macOS .pkg, Windows Inno Setup script, Linux install script
.github/workflows/ build, test, package and release
```

### How the reverb works

The input goes through a pre-delay, then early reflections tapped from the pre-delay line and six allpass diffusers per channel, into a 16-line feedback delay network with a Householder mixing matrix. Each line has a cubic-interpolated delay modulated by two slow, unrelated LFOs, its own allpass diffuser, a damping low-pass, and a gain set so the whole tail reaches -60 dB at the chosen decay time. The wet signal then passes tone shelving, low and high cut, 2x oversampled saturation, the compressor, a mid/side width control, the ducker and, in Creative mode, the gate. In Creative mode the gate hold time scales with the decay, so a longer decay always gives a longer tail.

## Releasing

The version lives in one place: `RESBORROVERB_VERSION` in `CMakeLists.txt`. Every push to `main` builds and tests on macOS, Windows and Linux. When the version is new and all builds pass, GitHub Actions publishes release `v<version>` with the three installers and `SHA256SUMS.txt`. To publish a new version, bump that line and push to `main`. The in-plugin updater picks the new release up from there.

## Roadmap

Ideas for later versions, not promises: shimmer and reverse modes, oversampling for the modulated lines, surround support, Apple Developer ID signing and notarization, Windows code signing, and a Standalone and AAX build.

## License

The Resborroverb source code is released under the [MIT License](LICENSE). The plugin binaries link against [JUCE](https://juce.com), which is used here under its AGPLv3 license, so the binaries are distributed under the terms of the AGPLv3. If you redistribute modified binaries, follow JUCE's license terms. Using Resborroverb in your own commercial audio work is allowed.
