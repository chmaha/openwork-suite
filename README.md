# Openwork Suite

![Openwork EQ](docs/img/openwork-eq.png)

Free, open source mixing and mastering plugins, as VST3 and CLAP.

Openwork is an original design built on published research. It is not affiliated with or endorsed by any other plugin maker. [SOURCES.md](docs/SOURCES.md) lists what each part rests on. [ROADMAP.md](docs/ROADMAP.md) lists what comes next.

## Status

| Plugin | State |
|---|---|
| Openwork EQ | Early version: 24 bands, ten shapes, slopes from 6 dB/oct to brickwall, stereo, left, right, mid or side per band, dynamic and spectral bands, sidechain, zero latency, natural or linear phase, subtle and warm saturation, auto gain, gain scale, presets, A / B, analyser |
| Openwork Limiter | Early version: six styles, true peak, separate linking for peaks and recovery, loudness meters with a target, dither with noise shaping, unity gain, hear what is removed, presets, A / B |
| Compressor | Planned next |
| De-Esser, Gate, Multiband | Planned |
| Saturator, Delay, Filter | Planned |
| Reverb | Planned, last |

Plugin settings may change before version 1.0.

## Using the EQ

| Action | Result |
|---|---|
| Click the line and drag | Add a bell and shape it in one move |
| Double-click the graph | Add a band. The shape depends on where you click |
| Drag a band | Frequency and gain. A selected group moves together. Hold Shift for fine moves, Alt to keep the frequency |
| Mouse wheel | Q |
| Double-click a band | Reset its gain |
| Right-click a band | Shape, reset or remove |
| Shift-click, or drag a box | Select several bands |
| Ctrl+C, Ctrl+V, Ctrl+A | Copy, paste and select all |
| Ctrl+Z, Ctrl+Shift+Z | Undo and redo |
| Delete | Remove the selected bands |

Turn **Range** away from zero to make a band move by up to that amount when the signal passes the threshold.

- **Spectral** moves only the frequencies that pass the threshold, not the whole band. **Density** sets how narrow the cuts are, and **Tilt** makes highs react as readily as lows. Using it adds 91 ms of latency at 48 kHz.
- **Sidechain** sets what a dynamic band listens to: the main signal or the sidechain input, around the band or in a range you drag on the graph. You can also hear what the band hears.
- **Headphones** let you hear only the part of the sound the band works on.
- **Character**, next to Auto gain, adds saturation. **Subtle** rounds off peaks above full scale. **Warm** adds second harmonics, most in the bass. Neither adds latency.
- **Natural phase** gives the phase of analogue filters right up to the highest frequencies, and adds 320 samples of latency.
- **Linear phase** keeps the phase intact and adds latency: 48, 96, 192, 405 or 811 ms at 48 kHz, from Low to Highest. The longer settings are for narrow bands in deep bass.

## Using the limiter

![Openwork Limiter](docs/img/openwork-limiter.png)

Turn up **Gain** until the sound is as loud as you want. The output never passes the **Ceiling**, which you can also drag on the display.

- **Style** sets how the volume recovers after a peak, from Loud to Gentle.
- **Lookahead** starts each dip a little before the peak. Longer is cleaner, shorter is louder. The latency stays at 6 ms at 48 kHz wherever you set it.
- **Attack** and **Release** shape the slow recovery that takes over when the sound stays loud.
- **Link peaks** and **Link recovery** set how closely left and right move together.
- **Unity gain** takes the added gain back off, so you can judge the sound without the extra loudness. Turn it off before you export.
- **Removed** lets you hear only what the limiter takes away.
- **Dither** is for exporting to a lower bit depth. Use it as the last step.
- Click the meters to restart the loudness reading.
- Pick a loudness target under the meters. **Match** sets Gain from what has been heard so far to reach it. When the limiter is working hard, play the part again and press it once more to get closer.
- The pale line across the display is the short-term loudness. The dashed line is your target. The time button shows from 5 seconds to 5 minutes.
- Click a peak on the display to read how loud it was and how far it was turned down.

## Build

There are no installers yet, so you build it yourself. JUCE and CMake support Linux, Windows and macOS. So far we have only built and tested it on Linux, so please report anything that needs fixing elsewhere.

You need Git, CMake 3.22 or later, Ninja and a C++20 compiler. On Debian or Ubuntu:

    sudo apt install git cmake ninja-build g++ libasound2-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev \
        libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev

Then:

    git clone --recursive https://github.com/chmaha/openwork-suite
    cd openwork-suite
    cmake -S . -B build/plugin -G Ninja -DOPENWORK_COPY_AFTER_BUILD=ON
    cmake --build build/plugin

This puts the VST3 in `~/.vst3` and the CLAP in `~/.clap`. Leave out `-DOPENWORK_COPY_AFTER_BUILD=ON` to keep them in the build folder. Run the tests with `ctest --test-dir build/plugin`.

## Licence

GPL 3. See [LICENSE](LICENSE).
