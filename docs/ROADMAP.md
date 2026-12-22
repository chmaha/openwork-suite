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

Curve shapes, slopes, Q and dynamic bands are done, in zero latency mode. At 96 kHz they follow the reference to within 0.1 dB in most settings. At 48 kHz, with bands from 5 to 20 kHz, ours stay closer to the ideal analogue curve in 321 of 336 settings, or within 0.05 dB of the reference's error.

Dynamic bands follow the reference's level curve to within 0.15 dB, and steady timing to within 0.2 dB on average. The automatic threshold lands within 0.8 dB on noise.

Spectral mode follows the reference to within 0.15 dB on steady tones. It adds no delay, where the reference adds about 106 ms. The cost is that sudden peaks pass for the first 10 to 20 ms, and noise is treated up to about 4 dB differently.

Linear phase is as accurate as the reference or better at Low, Medium and High, with the same delay or less. Auto gain agrees to within 0.2 dB.

Still to settle:

- The meaning of the Q value. Ours is the textbook one

### Left for the next round

- Surround
- A phase mode between zero latency and linear phase, with a few milliseconds of delay
- Two finer linear phase settings for the deepest bass
- Free choice of the frequencies a dynamic band listens to
- Spectral mode: lighter on the processor, now about 15 % of one core, and finer detail in the bass
- Controls for the brickwall cut, the all pass and slopes between the fixed steps. The filters themselves are done and tested
- 6 dB/oct for band passes
- Spectrum of another track behind your own, to spot clashes
- Matching the tone of a reference track
- Gentle saturation, unless Openwork Saturator covers it
- Factory presets tuned by ear
- Very steep, wide notches from 10 kHz up at 44.1 and 48 kHz, up to about 3 dB off beside the null
- Very steep high cuts near 20 kHz, up to 0.3 dB behind the reference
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
