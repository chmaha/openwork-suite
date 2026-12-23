# Sources

What each part of our code rests on. A part is added here in the same change that adds the code.

## Rules

- **Paper or standard**: give the author, title, year and where to find it.
- **Open source code**: give the project, author, licence, link, exact commit and what we changed.
- **Our own work**: say so.

## In use

| Part | Files | Basis | Licence | Notes |
|---|---|---|---|---|
| Analogue filter shapes | `eq/dsp/Bands.cpp` | Robert Bristow-Johnson, Audio EQ Cookbook, for the second-order prototypes; standard Butterworth pole positions for steeper slopes | Published formulas | Q follows the cookbook definition |
| Steep bells, notches and band passes | `eq/dsp/Bands.cpp` | Butterworth prototypes turned into bands: Sophocles Orfanidis, High-Order Digital Parametric Equalizer Design, JAES 53, 2005; Martin Holters and Udo Zölzer, Parametric Higher-Order Shelving Filters, EUSIPCO 2006 | Published methods | Our own code, checked against the closed formula in `eq/tests/curves.cpp` |
| In-between slopes and brickwall | `shared/dsp/Prototypes.h`, `eq/dsp/Bands.cpp` | Our own least-squares fits to the ideal curves, and an elliptic (Cauer) filter with standard bilinear transform. Tables are made by `tools/design/prototypes.py` | GPL 3 | Within 0.1 dB of the ideal for 9, 15 and 21 dB per octave |
| All pass | `eq/dsp/Bands.cpp` | Standard all pass sections with Butterworth pole positions | Published formulas | |
| Q on shelves | `eq/dsp/Bands.cpp` | Common practice; the exponent 5 / log2 1600 was chosen by measuring a leading plugin | GPL 3 | Acts more gently than on bells and cuts |
| Flat tilt | `eq/dsp/Bands.cpp` | Evenly spaced real poles and zeros: Julius Orion Smith and Harrison Freeman Smith, Closed Form Fractional Integration and Differentiation via Real Exponentially Spaced Pole-Zero Pairs, 2016 | Published method | Our own code, one pair per octave |
| Matching digital filters to analogue curves | `shared/dsp/Matched.h` | Our own work: a least-squares fit of the level curve, solved with the Levenberg-Marquardt method (Levenberg 1944, Marquardt 1963) | GPL 3 | Positive coefficients keep every filter stable. |
| Fitting all sections of a steep filter together | `shared/dsp/Refine.h` | Our own work: the same Levenberg-Marquardt method, run on the whole filter at once | GPL 3 | Removes the small errors that add up over many sections |
| State-variable filter | `shared/dsp/Matched.h` | Vadim Zavalishin, The Art of VA Filter Design; Andrew Simper, Cytomic technical papers | Published formulas | Keeps moving filters stable |
| Dynamic bands | `eq/dsp/Bands.h`, `eq/dsp/Engine.cpp` | Soft knee and smoothing in the gain domain: Dimitrios Giannoulis, Michael Massberg and Joshua Reiss, Digital Dynamic Range Compressor Design, JAES 60, 2012 | Published method | Our own code. Knee width, times and the automatic threshold were set by measuring a leading plugin |
| Natural phase | `eq/dsp/Natural.cpp` | Our own work: a short FIR filter, made with the window method, adds the phase difference between the digital filters and their analogue models | GPL 3 | Within 0.1 degrees of analogue up to 20 kHz at 48 kHz, with 320 samples of delay |
| Character | `eq/dsp/Character.h` | Waveshaping with a square term and tanh: Marc Le Brun, Digital Waveshaping Synthesis, JAES 27, 1979. Emphasis before and the reverse after is common practice | Published method | Our own code. The constants were fitted to measurements of a leading plugin |
| Oversampling | `shared/dsp/Halfband.h`, `compressor/dsp/Compressor.cpp` | Half-band filters from two chains of all pass sections, elliptic design: Reinaldo Valenzuela and Anthony Constantinides, Digital Signal Processing Schemes for Efficient Interpolation and Decimation, IEE Proceedings G 130, 1983. The coefficient formulas follow [HIIR](https://github.com/unevens/hiir) by Laurent de Soras (WTFPL) | Published method | Our own code |
| Free sidechain range | `eq/dsp/Engine.cpp` | Second-order low cut and high cut with the bilinear transform, from the Audio EQ Cookbook | Published formulas | |
| Linear phase | `eq/dsp/Linear.cpp` | Overlap-save fast convolution and the window method for FIR design: Oppenheim and Schafer, Discrete-Time Signal Processing | Published methods | Uses the analogue curve directly. The two longest settings spread their work over many small steps, our own work |
| Overlapping frames for spectral bands | `eq/dsp/Spectral.cpp` | Short-time Fourier analysis and overlap-add: Jont Allen, Short Term Spectral Analysis, Synthesis, and Modification by Discrete Fourier Transform, IEEE Transactions on Acoustics, Speech, and Signal Processing 25, 1977 | Published method | Our own code. Adds 91 ms at 48 kHz |
| Spectral dynamics | `eq/dsp/Spectral.cpp` | A compressor on every frequency, with a user threshold, attack and release, as in [FreqTweak](https://freqtweak.sourceforge.io/) by Jesse Chappell, 2003. Lopsided analysis window after Dirk Mauler and Rainer Martin, A Low Delay, Variable Resolution, Perfect Reconstruction Spectral Analysis-Synthesis System for Speech Enhancement, EUSIPCO 2007 | GPL 3 | Our own code, none taken from FreqTweak. Widths, times and the automatic threshold were set by measuring a leading plugin |
| FFT | `shared/dsp/Fft.h` | Cooley and Tukey, An Algorithm for the Machine Calculation of Complex Fourier Series, 1965 | Published method | |
| Auto gain | `eq/dsp/Bands.cpp` | Our own work | GPL 3 | Averages the curve's amplitude evenly over octaves from 42 Hz to 14 kHz. The rule was set by measuring a leading plugin |
| Limiter | `limiter/dsp/Limiter.cpp` | Level measured ahead of the sound and gain worked out in decibels: Dimitrios Giannoulis, Michael Massberg and Joshua Reiss, Digital Dynamic Range Compressor Design, JAES 60, 2012. A fast and a slow recovery side by side is common practice | Published method | Our own code. One gain, made from both recoveries, is applied once. The styles are our own settings |
| Sliding maximum | `shared/dsp/Smooth.h` | Daniel Lemire, Streaming Maximum-Minimum Filter Using No More than Three Comparisons per Element, Nordic Journal of Computing 13, 2006 | Published method | Our own code |
| Smooth dips before a peak | `shared/dsp/Smooth.h` | Several moving averages in a row, a standard way to build a smooth FIR filter | Common practice | They are never longer than the lookahead, so the ceiling holds exactly |
| True peak | `limiter/dsp/Limiter.cpp` | [Recommendation ITU-R BS.1770-5](https://www.itu.int/rec/R-REC-BS.1770), Annex 2, with its filter coefficients. A second, longer filter uses the Kaiser window method | Published standard | The higher of the two readings counts |
| Loudness | `shared/dsp/Loudness.h` | ITU-R BS.1770-5, Annex 1. Filter formulas for other sample rates follow [libebur128](https://github.com/jiixyj/libebur128) (MIT) | Published standard | Our own code. Agrees with ffmpeg to 0.1 LU on two test pieces |
| Dither and noise shaping | `shared/dsp/Dither.h` | Stanley Lipshitz, Robert Wannamaker and John Vanderkooy, Quantization and Dither: A Theoretical Survey, JAES 40, 1992. Shaping filter from Lipshitz, Vanderkooy and Wannamaker, Minimally Audible Noise Shaping, JAES 39, 1991 | Published methods | Our own code. Random numbers: George Marsaglia, Xorshift RNGs, 2003 |
| Compressor | `compressor/dsp/Compressor.cpp` | Level in decibels, soft knee and separate attack and release smoothing: Dimitrios Giannoulis, Michael Massberg and Joshua Reiss, Digital Dynamic Range Compressor Design, JAES 60, 2012 | Published method | Our own code. The styles are our own settings. Times are given to 90 %, and auto gain is a third of the reduction at full scale; both rules match a leading plugin we measured |
| Peak hold and two-stage recovery | `compressor/dsp/Compressor.cpp` | A short hold keeps the volume steady within each wave. A fast and a slow recovery side by side, the slow one charged by sustained sound | Common practice | |
| Threshold that follows the level | `compressor/dsp/Compressor.cpp` | Setting the threshold from the average power of the sound: Dimitrios Giannoulis, Michael Massberg and Joshua Reiss, Parameter Automation in a Dynamic Range Compressor, JAES 61, 2013 | Published idea | Our own code: a three-second average that mostly ignores quiet gaps |
| Sidechain filters | `shared/dsp/Tone.h` | Robert Bristow-Johnson, Audio EQ Cookbook | Published formulas | |
| Colours | `shared/dsp/Tone.h` | Waveshaping with tanh: Marc Le Brun, Digital Waveshaping Synthesis, JAES 27, 1979. Emphasis before and the reverse after is common practice | Published method | Our own code and settings |
| De-esser | `deesser/dsp/DeEsser.cpp` | A level detector on a band of highs that turns the sound down is common practice. Comparing the highs with the whole sound to recognise an S is described by Robert Orban in US patent 5,574,791, 1996, expired | Common practice | Our own code. How the cut grows with level, the timing, and where voice mode switches were set by measuring a leading plugin |
| De-esser band | `deesser/dsp/DeEsser.cpp` | Fourth-order Butterworth edges times a bell, from the Audio EQ Cookbook, matched to the analogue curves with `shared/dsp/Matched.h` | Published formulas | How the bell grows as the band gets narrower is a rule we fitted to measurements of a leading plugin |
| Moving high shelf | `shared/dsp/Shelf.h` | First-order filter in state-variable form: Vadim Zavalishin, The Art of VA Filter Design | Published formulas | Our own code. How its corner moves with the cut was fitted to measurements of a leading plugin |
| Interface | `shared/interface`, `shared/plugin`, `deesser/plugin`, `eq/plugin`, `limiter/plugin`, `compressor/plugin` | Our own work | GPL 3 | |
| Factory presets | `eq/plugin/Presets.cpp`, `limiter/plugin/Editor.cpp`, `compressor/plugin/Editor.cpp`, `deesser/plugin/Editor.cpp` | Our own work, from common practice | GPL 3 | Starting points, still to be tuned by ear |
| Knobs | `shared/interface/Skin.cpp` | Adapted from Septima by chmaha, `src/gui/Knob.cpp` | GPL 3 | Restyled, with a glow and a colour for each band |
| Visual direction | `eq/plugin` | Inspired by [ReEQ2](https://github.com/Justin-Johnson/ReJJ) by Justin Johnson | MIT | Dark ground with one colour per band. No code, colours or artwork copied |
| Plugin framework | `CMakeLists.txt` | [JUCE 8](https://github.com/juce-framework/JUCE) | AGPL 3 or commercial | Git submodule in `libs`, unmodified |
| CLAP support | `CMakeLists.txt` | [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions) | MIT | Git submodule in `libs`, unmodified |
| Typeface | `shared/fonts` | Figtree, Erik Kennedy | SIL Open Font License 1.1 | See `OFL.txt` |
