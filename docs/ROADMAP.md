# Roadmap

## How we work

1. **Measure.** Move each control of a leading plugin of the same kind, feed it test signals and record what comes out.
2. **Explain.** Find the published method that fits: a paper, a standard or a textbook. If none fits, say so.
3. **Build.** Write our own code from that method, or use credited open source. See [SOURCES.md](SOURCES.md).
4. **Compare.** Run the same tests on both and write down the difference.

We aim to match how the controls behave and how good the result sounds. Names, artwork, presets and text are always our own.

**The bar:** a part is finished when it measures at least as well as the reference in the same test, and holds up in listening. Extra features are welcome on top, never instead. Where we fall short, the gap is listed here.

## Openwork EQ

### Behaviour still to measure and compare

Only the bell has been measured so far. These parts were built from published methods and our own judgement:

- Shelves, cuts, notch, band pass and tilt: curve shapes, and how Q acts on them
- Every slope, including fractional ones
- Dynamic bands: threshold, knee, attack, release, and how far a band moves
- Spectral dynamics: what counts as sticking out, speed and resolution
- Linear phase: latency and accuracy at each setting
- Auto gain and gain scale
- The meaning of the Q value. Ours is the textbook one

### Left for the next round

- Surround
- A phase mode between zero latency and linear phase
- Automatic threshold for dynamic bands
- Selectivity control for spectral mode
- Slopes for bells, and a brickwall cut
- Spectrum of another track behind your own, to spot clashes
- Matching the tone of a reference track
- Gentle saturation, unless Openwork Saturator covers it
- Factory presets tuned by ear
- Narrow notches close to 20 kHz at 44.1 and 48 kHz, up to 7 dB off beside the null
- Checks with independent plugin validators and in more hosts

## Openwork Limiter

Next. Measure first, then build. Nothing postponed yet.

## Openwork Compressor

Planned. Nothing postponed yet.

## Openwork Reverb

Planned, based on the Skyloom engine. Nothing postponed yet.

## Openwork De-Esser, Gate, Multiband, Saturator, Delay and Filter

Planned. Nothing postponed yet.

## The whole suite

- Shared look and controls in one place, used by every plugin
- Installers and automatic builds for Linux, Windows and macOS
- Manual and web page
