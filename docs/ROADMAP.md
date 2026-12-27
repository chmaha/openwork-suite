# Roadmap

## How we work

1. **Measure.** Move each control of a leading plugin of the same kind, feed it test signals and record what comes out.
2. **Explain.** Find the published method that fits: a paper, a standard or a textbook. If none fits, say so.
3. **Build.** Write our own code from that method, or use credited open source. See [SOURCES.md](SOURCES.md).
4. **Compare.** Run the same tests on both and write down the difference.

We aim to match how the controls behave and how good the result sounds. Names, artwork, presets and text are always our own.

**The bar:** a part is finished when it measures at least as well as the reference in the same test, and holds up in listening. Extra features are welcome on top, never instead. Where we fall short, the gap is listed here.

## Still to add

The version of a plugin says how much is left to add. 0.9 means that nothing is, and that only listening, presets tuned by ear and checks in more hosts remain. 1.0 waits until people have used it and said what they think. A line leaves this list when it is built, and a new idea goes on it.

| Plugin | Version | Still to add |
|---|---|---|
| EQ | 0.8 | Another track's spectrum behind your own, with clashes lit up, and one window for every EQ in the session. Spectral mode without delay. Smart panel learning on several tracks at once |
| Limiter | 0.9 | Nothing |
| Compressor | 0.9 | Nothing |
| De-Esser | 0.9 | Nothing |
| Gate | 0.9 | Nothing. Opens for still has to be tried on real drum recordings |
| Multiband | 0.8 | One detector for several bands |
| Reverb | 0.8 | More than three narrow points at once. Less processor use for Clean |
| Loudness and Balance Meter | 0.8 | Opus files in reports. A scrolling spectrum and more displays |
| Analyser | 0.8 | A light theme for bright rooms. Colour by frequency in the Stereo/Frequency Scope. Still new, and not tried on slow graphics cards |
| Stereo | 0.7 | Linear phase for the curve |
| Analog Channel Strip | 0.6 | Nothing listed. Still new |
| Monitor | 0.6 | A small, dry control room |
| Rider | 0.6 | Saving finished files as louder or quieter copies |
| Space | 0.4 | A choice of heads, or a file of your own. A hall for dry recordings. Less processor use at 192 kHz |
| Align | 0.4 | A warning when two pairs are nearly equally loud. A place for the close microphone from left to right |
| The whole suite | | Installers. A manual and a web page |

## Openwork EQ

### Behaviour still to measure and compare

Curve shapes, slopes, Q and dynamic bands are done, in zero latency mode. At 96 kHz they follow the reference to within 0.1 dB in most settings. At 48 kHz, with bands from 5 to 20 kHz, ours stay as close to the ideal analogue curve or closer in all 336 settings tested.

Dynamic bands follow the reference's level curve to within 0.15 dB. On noise they are 0.14 dB apart on average and 0.5 dB at worst, with a fixed or an automatic threshold.

Spectral mode follows the reference to within 0.1 dB on steady tones with a fixed threshold. On noise and music with a range of 12 dB it is about 0.3 dB apart on average with a fixed threshold and 0.45 dB with an automatic one, and up to about 2.5 dB in places. Some of those signals were also used for tuning. With a range of 24 dB the shape of the cut differs more, by about 1 dB on average and up to 4.5 dB. That is left as it is: the shape is a matter of taste. It adds 91 ms of delay at 48 kHz, where the reference adds about 106 ms, and lets less of a sudden peak through. Those figures are for Medium resolution. At Low and High it is about 1.1 and 0.4 dB apart on noise with a fixed threshold, and at Low the bass reacts more than it should.

Slopes match the reference at every whole step. Cuts between steps keep the slope they are set to, where the reference is up to a third gentler. Bands from 18 to 30 kHz are within 0.6 dB of it at 44.1 and 48 kHz.

Natural phase follows analogue phase to within 0.1 degrees up to 20 kHz.

The free sidechain range follows the reference to within 0.4 dB.

Character: the second harmonic of Warm is within 0.1 dB from 100 Hz to 7 kHz below clipping. When driven past full scale, harmonics differ by up to a few dB. Warm keeps the level of the sound, where the reference turns it up by 0.6 dB.

Linear phase is as accurate as the reference or better at Low, Medium and High, with the same delay or less. Auto gain agrees to within 0.2 dB.

Smart panel: on a test sound with two known errors, a mastering equaliser we compared with came within 0.51 dB on average using seven filters. Our fitting came within 0.32 dB with two bands. That is one artificial sound. Resonances are placed within 0.5 % in our test. Eleven recordings from organ to pop gave no false resonances, but the limits were chosen with those same recordings. The built-in styles differ too little from each other below 100 Hz, because the data behind them is coarse there. Country, blues, organ, harpsichord, lute and solo strings are missing: too few artists or composers.

Width in the smart panel: between 17 pairs of recordings, each time one made as wide as the next, the smoothed difference went from 2.9 to 8.2 dB down to 0.6 to 2.1 dB with at most four bands. Differences over 9 dB are corrected by 9. Not judged by ear.

Low mono fades the sides out with 24 dB per octave. Without linear phase, the middle gets the same change of phase as the sides, as a matching crossover would.

Everything else: one dynamic gain for all that no other dynamic band covers, with threshold, ratio, range, attack and release, adding no delay. With two bands placed, their centres stay within 0.1 dB while the rest is held back by 12 to 16 dB. Where two bands overlap, the place is exempt only once. It listens only to what the bands leave, within 1.4 dB of the true level in the test. The drawn curve differs from the sound by up to 0.6 dB at 17 dB of reduction, because the shape of a bell changes a little with its depth. Tilt bands do not count as covering anything. It has no sidechain input of its own. Nobody has listened yet.

Gestures: the ends of the line make shelves, a double-click far down makes a notch, and one click on the empty graph adds a band while none is selected. Threshold and Range show the level of the band and its change. The headphones have a level of their own, set by dragging up or down. New bands leave the LFE alone.

Surround from LCR to 9.1.6: each band works on all speakers, all but the LFE, or one group (front, centre, wide, sides, rear, tops, LFE, the three in front, all surrounds, or the front, middle or rear tops), and within each pair on both, left, right, middle or sides. The curve and the analyser show the chosen group. A dynamic or spectral band listens to each pair on its own. In stereo every sample is the same as before. Not tried in a host yet.

### Left for the next round

- Spectral mode: a version without delay
- Link between tracks: the spectrum of another track behind your own, clashes lit up, and one window for every EQ in the session. Designed, not built
- Smart panel: learning on several tracks at once, and more listening tests on real music
- Factory presets tuned by ear
- Checks with independent plugin validators and in more hosts

## Openwork Limiter

Clear, Punch, Lively and Even add 6 ms of delay at 48 kHz, 8 with True peak. Bold, Full, Glue and Gentle look 50 ms ahead and add 56 to 58 ms. The clipper adds 2 ms more, or 10 ms when it treats the bass apart. The high limiter adds 1 ms, and 2 ms more when it comes after the limiter.

No sample passed the ceiling in any test, with or without Oversampling. With True peak on, the true peak on a standard loudness meter also stayed within 0.001 dB of the ceiling on four recordings at a lookahead of 0.2 ms, driven up to 9 dB over, and within 0.05 dB on white noise. There is no safety margin: a second look at the peaks between samples corrects the few that are left. Driven 18 dB over, it stayed within 0.05 dB in all styles. A finer filter than the standard one reads up to 0.6 dB over on harsh test signals. Oversampling lowers distortion and peaks between samples when True peak is off. With True peak on it changes little.

The Clear style follows the most transparent style of the leading limiter we compared. Taking one output away from the other leaves 52 to 60 dB less than the music, on four recordings driven 9 dB over, with True peak and 4x Oversampling on or off in any combination. The other seven styles follow the other seven of that limiter. What is left, in dB below the music: Lively 34 to 41, Even 33 to 42, Punch 32 to 39, Glue 34 to 41, Gentle 34 to 41, Full 30 to 36 and Bold 24 to 47. All were set on these same four recordings, so other music can differ more. In Bold, Full, Glue and Gentle, Attack, Release and Lookahead were also followed at several positions: averaged over the recordings, 27 to 41 dB below the music. Still weak: Bold at 14 dB of gain with 19, and Full at the shortest attack with 22. In Clear the knobs stay 52 dB below on average and 38 at the weakest position, in Lively 36, in Even 33 and in Punch 32. Weak there: Lively at the two longest attacks with 19 and 26, Even at the shortest attack and at 14 dB of gain with 24 to 26, Punch at a lookahead of 3 ms with 24. The two link knobs follow in all eight styles, 28 dB or more below at every position. As in the other limiter, Gentle keeps its own attack and lookahead whatever the knobs say.

Stages: a compressor, the main limiter, a high limiter and a clipper stand in a row under the graph. Each can be switched off, dragged to another place, mixed, set to work on left and right or on middle and sides, and heard alone (only what it takes away). The main limiter can move or be switched off too. The ceiling always comes last and catches what is left, tested in all 24 orders with white noise: no sample over, true peak within 0.001 dB. Changing the chain while music plays makes a short dip instead of a click. All stages together use about 13 % of one core, the limiter alone 2.5 %.

The high limiter follows a well-known limiter of this kind, measured with tones: a gentle shelf that holds the highs at a level, or that acts when they make up too much of the whole sound, at any loudness. Tones came within about 0.6 dB of it. Not compared on music yet. The compressor is the one from Openwork Compressor in three of its styles, not matched to that limiter.

Bands lets the ranges that make a peak take most of the reduction. One limiter looks at the whole sound and shares out what each peak needs over five ranges, so a bass drum leaves the highs alone. On four recordings driven 9 dB over, at 100 %, the highs moved 0.07, 0.24, 0.94 and 1.59 dB instead of 2.27, 2.20, 1.71 and 1.60, for 0.1 to 0.4 LU less loudness. On the last one, the densest, it did not help. No range falls by more than 1.25 times what the whole sound would need. It works in all eight styles, though Gentle gave up to 2.7 LU less on dense music in an earlier trial without that limit. Adds 9 ms of delay and uses about 5 to 7 % of one core. Off by default.

The main limiter can also treat middle and sides apart, with the same shared ceiling: loud sides then leave a voice in the middle alone. Focus chooses which ranges give way first when Bands is up. Its panel shows the distortion in each range: how much of the sound can no longer be explained by a change of volume there. A click on a range plays only that range, after all meters, so no reading changes; closing the panel or exporting brings the whole sound back. Bands always measures between the samples, also with True peak off, which makes Oversampling unnecessary there: stray tones from a loud 6 kHz tone are 58 dB down, 32 before. Oversampling goes up to 32x at 48 kHz (43 to 47 % of one core).

Highest when exporting, in the Oversampling menu, uses 32x for the file and the chosen rate for playback, with the same delay in both. The export was equal sample for sample to playing at 32x, also when the host switches without starting again. The compressor and the gate have it too, at 16x and 4x. Not tried in a host yet.

At 88.2 kHz and above, noise shaping uses filters worked out from the threshold of hearing. At 96 kHz the noise from 2 to 5 kHz falls by 14, 22 or 29 dB, while all noise together rises by 2, 4 or 7 dB.

The clipper flattens the tops of peaks, best in front of the limiter: behind it, nothing is left over the ceiling to clip, and the plugin says so. It has no attack or release, and sound below its level passes unchanged. On five recordings pushed 9 dB over, with the clip level at 3 dB, the most the limiter had to turn down fell from 9 dB to 3 or 4, and the result was 0.1 to 0.7 dB louder. Clipping always adds distortion. Clipping only the bass made almost no difference to the loudness of these recordings.

Auto release adapts one setting to different sounds. On six recordings at the same loudness it moved the volume as much as a fixed release set to suit, not less.

Try each style: the Smart window also plays the part it kept through all eight styles, six releases or five clipper settings, each brought to the same loudness within 0.1 LU, and shows how much of the attacks is left. An attack is a moment where the level of 10 ms stands out from the 200 ms before it, taken from the sound going in. On ten recordings turned up by 9 dB, Clear, Even and Bold kept the most and Glue less. Gentle could not reach the loudness on seven of them, and the page says so. A clipper in front of the limiter kept more on all ten, the more it clipped. The number says nothing about distortion, and nobody has compared it with listening yet.

Surround from LCR to 9.1.6, with the same Speakers panel as the gate. The whole chain follows it: the compressor, the limiter with or without Bands, the high limiter and the last look at the peaks. The clipper always works on each speaker alone. The LFE gets the same Gain as the others and is held under the ceiling by itself. With LFE joins in, it also works together with all the others. Peaks and recovery each have their own setting for how the speakers work together. In stereo every sample is the same as before. Not tried in a host yet.

Postponed:

- Factory presets and styles tuned by ear
- Checks with independent plugin validators and in more hosts

## Openwork Compressor

No delay until lookahead or oversampling is used.

Threshold, ratio, range and auto gain match the leading compressor we compared. The knee follows the published formula, and the reference differs from it slightly. How the styles compare is under "Third pass, styles" below.

Surround from LCR to 9.1.6, with the same Speakers panel as the gate. With all speakers together they also share the pause detection, the ridden level and the level a following threshold goes by. In stereo nothing changes. Not tried in a host yet.

Second pass, sidechain: six free filter bands on a graph, each on stereo, mid or side, down to 3 dB per octave. The middle can turn down the sides or the other way round, or both are compressed at once, the sides by how wide the sound is. The link can be tight in the bass only, and the beat can run at half to double speed. Where the reference mixes both sides before it listens, ours hears everything unless Difference is turned down. Width is measured over about 20 ms, so the sides cannot react faster than that when mid and sides are apart.

Third pass, sidechain: the graph takes the same gestures as the one in the EQ, bands have an all-pass shape, and on a surround track each can listen to chosen speakers. Oversampling goes up to 32 times.

Second pass, sound: four new styles (Feedback, Valve, Two-speed, Three-band), auto attack, attack shape, inertia, holding the reduction in sudden pauses, a ratio up to infinity, a soft end to Range, 16x oversampling, a separate dry level, balances for the input, wet and output levels, colour that grows with the reduction, and a part of the sound that can be spared. Weak spots: Clean, Open, Punch and Three-band still react to the fast beating between two close low tones, as the reference's Clean does. The new styles have not been compared with other compressors.

Second pass, display: scales from 12 to 90 dB, the whole session at a glance, a bar for the reduction, loudness right now, a clip light, the total change including makeup, how long the recovery will take from here, what sets the compressor off when that is not the track itself, and a compact window without the graph. A dot on a page button marks settings that differ from the start. The recovery shown agrees with what happens to within 10 % for sound that stops, not for styles that lift quiet sound.

Third pass, started: a Smart page. It hears the loudest part, or opens a recording, and you say how many dB to take off and how alive it should stay. It then runs the compressor over the sound until the loudest 5 % lose that much, usually in under a second. On a test sound it was within 0.05 dB for six different wishes. It does not guess the instrument. A slow level control before the compressor evens out passages by up to a set amount and leaves differences under 1 dB alone.

Third pass, stereo and recovery: with middle or sides only, Only that part fades from everything turning down together to the rest being left alone. The gain of both parts and what is heard follow the law measured in the leading compressor, within 0.03 dB on tones in all four modes. Long parts linger adds a second, slower recovery with its own time to build up and to let go, for every style. After a long part a tenth of the reduction is left at the set time, and a 10 ms hit hardly charges it. It is our own law, not matched to another product, and was tried on tones only.

Third pass, styles: all fourteen styles of a leading compressor now have a counterpart here that reacts like it, compared on 45 recordings each of steps, hits, a tone and noise. Typical difference in the reduction: Clean, Punch and Opto up to 0.02 dB; Pump, Glue, Master, Vocal, Open and Valve 0.04 to 0.12 dB; Smooth, Lift and Electro 0.2 to 0.3 dB; Classic 0.5 dB, up to 1.1 with the fastest attack; Three-band 0.1 to 0.35 dB on tones in each band. Two-speed is our own. Known differences: with a soft knee, Clean and Opto of the reference take up to 0.6 dB more at the loudest levels, Knee does little in Classic, Lift and Three-band stop lifting further below -72 dB, and automatic release is our own rule: it starts at half the set time and grows with how long the sound has lasted. In Lift the first tenth of a second is left out of the figure, because the reference starts from another state there. The styles were tuned on these same recordings, so other material may differ more. Not compared on whole songs, in stereo, or with oversampling.

Third pass, by frequency: a knob that puts the reduction where the sound is over a fixed line, tilted like the average of ten recordings. The compressor still decides how much and when, with every style, lookahead, oversampling and surround. The sound is split into five parts that add up to the original to within rounding, and each takes its own multiple of the reduction, at most 2.6 times. On a loud 100 Hz with a quiet 6 kHz tone, both lost 14.9 dB before; at 100 % the high one loses 2.9. On ten recordings the average level stayed within 0.3 dB of the usual way, and the highs moved up and down less in seven of them, more in three. Weak spots: it looks at 43 ms of sound at a time, so where the reduction lands changes no faster than that, and about 3 to 8 % of a core more. Not available for Three-band, the beat or MIDI notes. Nobody has listened yet.

Postponed:

- Factory presets and styles tuned by ear
- Checks with independent plugin validators and in more hosts

## Openwork De-Esser

The delay is 15 ms, or none with lookahead off. Turning down only the highs in linear phase adds 4 ms.

Compared with a leading de-esser on test signals at the same settings, with one band except where noted:

- The amount taken away follows it to within 0.1 dB at every level and frequency tested when turning down the whole sound. When turning down only the highs in linear phase, the slope matches at eight frequencies to within 0.5 % of full scale
- It reaches half its cut, and lets go of half, in the same time to within about 1 ms
- In voice mode both switch at the same point on tones. On four recorded voices and three bands the cut differs by about 0.3 dB on average while either would act. On steady white noise ours takes away 0.3 to 0.9 dB more with a range of 12 dB, and 1.7 to 2.6 dB more with 24 dB. A slower switch brings some of those closer but follows voices less well
- The stereo link, and the way from linked to the middle or the sides only, follow it to within 0.1 dB on steady tones

Third pass, colour of the S: a chosen shape (soft, balanced or sharp) and a knob that fades from turning every S down evenly to turning down only what sticks out of that shape. Nine narrow bands are held against a line set by Threshold, only while an S is caught, and only cut. No extra delay, about 3 % of a core. On four recorded voices at 100 %, the strongest band of the S lost 4 to 8 dB instead of 2 to 6. Above 12 kHz three of them lost less than before, by 2 to 5 dB, and one with a flat S lost slightly more. In Voice at any level, Threshold has no effect on what is caught, but it does set the line. Nobody has listened yet.

Surround from LCR to 9.1.6, with the same Speakers panel as the gate. In stereo nothing changes. Not tried in a host yet.

Second pass: a voice mode without a threshold, which looks only at how far the highs stand out from the sound of the same moment, so quiet and loud S sounds are treated alike (tested over 40 dB). A knob for how far they must stand out, a threshold that can be switched off, balances for input and output, the spectrum of what it hears, scales, the whole session at a glance and a compact window. The new mode was tried on tones only, not on recorded voices.

Third pass: linear phase for the highs (the choice without delay stays), a stereo link that follows the middle as in the reference, a gradual way to the middle or the sides only, a lookahead switch that keeps its value, and P and T thumps. On four recorded voices with 76 made-up pops added, all pops were caught and got 5.5 to 6.9 dB weaker. Without pops, the lows of the voices were turned down by more than 1 dB for 0, 1.4, 3.6 and 10.6 % of the time, most in the deepest voice. No real pops were tried yet.

Postponed:

- Presets tuned by ear
- Oversampling, where the reference showed no benefit
- Checks with independent plugin validators and in more hosts

## Openwork Gate

No delay until lookahead is used.

Compared with a leading gate at the same settings, on three recorded voices, made-up drums and plucked notes, with a range of 16 dB. The numbers are the typical (rms) difference in gain:

- Classic, Clean and Ducking: 0.1 to 0.6 dB
- Vocal: 0.1 to 1.0 dB
- Guitar: 0 to 1 dB with a fast attack. With a slow attack it is further apart: 1.8 to 3.9 dB at 62 ms and 0.3 to 5.4 dB at 316 ms
- Upward: 0.3 to 0.7 dB, and 0.1 to 0.9 dB with a slow attack
- On steady tones most settings agree to within 0.2 dB. With a ratio of 100:1, Clean and Vocal close faster than the reference once the sound is already about 50 dB down

Some of these sounds were also used for tuning Upward and Guitar. Two of the voices were kept out of the last tuning, and they came out about as close as the others.

Surround from LCR to 9.1.6: a Speakers panel sets whether each speaker works alone, left and right together, or all of them. The centre can stay out, and the LFE passes unchanged until it is switched on. A sidechain is still stereo: its left and right go to each pair. In stereo nothing changes. Not tried in a host yet.

The sides with the rear, and the tops, can also stay out of what all speakers share. The centre can also work as a group of three with the front left and right. This holds for the Limiter, Compressor, Gate, De-Esser and Multiband. With mid or sides chosen, the balance knobs weigh the middle against the sides, and balance never turns down a single speaker such as the centre.

Second pass: mid and sides gated apart, each side choosing what it hears and with a level of its own, MIDI notes that hold the gate open, gated level, balances, a ratio and range of its own for Upward, the threshold on the moving display, scales, the whole session at a glance and a compact window.

Third pass: each side hears the louder of both channels, and turning its knob fades one of them out, as measured in the reference (within 0.2 dB). A filter picture with edges to drag, a lookahead switch that keeps its value, 2x and 4x oversampling, a threshold of its own for Upward, and lows and highs that close less than the rest. In the reference, oversampling changes how fast the ducking style reacts with the shortest attack. In ours the gain stays the same. How the reference responds to notes was not measured.

Opens for: click a few hits and the gate opens only for hits that sound like them. Tried on made-up drum tracks with spill, against a gate that hears the wanted drum alone, with thresholds from -40 to -20 dB. On toms every hit came through and 11 to 26 dB less of the spill. On snares 94 to 100 % of the hits came through and 1 to 5 dB less spill, on kicks 78 to 97 % and 0 to 11 dB. Spill that comes while the wanted drum still rings gets through. Not tried on real recordings yet.

Postponed:

- Opens for on real multitrack recordings
- Presets tuned by ear
- Checks with independent plugin validators and in more hosts

## Openwork Reverb

Three styles: Clean, Vintage and Plate.

Second pass: tone points for left, right, mid or side only, points that can be switched off, tone slopes up to 96 dB/oct, dotted and triplet notes, an input level and balance that leave the original sound alone, bass of the reverb kept in the middle below a chosen frequency, scales for the tone, and edits that apply to every selected point.

Third pass: a notch in the decay curve, and up to three narrow points that go exactly as deep as drawn. A decay rate beside Decay that leaves the start alone. Movement goes on while frozen, by rotations that lose nothing: after 18 seconds the level is within 0.15 dB. Close settings are brighter. Ducking can work only at the frequencies of the original sound. Both curves can be edited without switching, points snap to notes, and a double-click asks for values.

Third pass: suggestions after listening. On test notes one to six a second, the count is right within a tenth, also with a second of reverb on them. Half a second or a second of reverb behind separate notes is heard within about a quarter. A long, quiet reverb behind quick notes is heard as shorter than it is, and in music without gaps none is heard. For a dry instrument the figure is how fast its own notes die away. The proposed numbers have not been judged by ear.

Compared with a leading reverb: its notch has the same depth and shape, and a sharp one is heard equally deep (0.71 s there, 0.72 s here, from about 2.5 s). Its movement knob does not change the early sound, so ours does not either.

Room readings: the reverb is measured in the background from its own impulse response, at 500 Hz and 1 kHz, bass at 125 and 250 Hz and treble at 4 kHz. The decay agrees with the drawn curve within about 2 %, and the clarity with the mix agreed with a real run within 0.01 dB in a test. Clarity is compared with halls for the reverb alone, because the original sound at a usual mix makes everything far clearer than a hall. In surround the readings describe the settings before any difference between front and rear. For a chosen kind of music, Suggest stays within the usual decay, first echo, bass and treble in Clean. Vintage and Plate ring longer in the bass and can fall outside. The ranges for organ and choir come mostly from churches measured empty.

It can read an impulse response and find settings that sound like it. On nine recordings of halls, rooms and plates, the level of each frequency and how it fades differ by 0.7 to 2.2 dB (rms). Music and noise are refused.

Surround from LCR to 9.1.6: every pair of speakers has a reverb with delays and echoes of its own. One sound in all speakers of 7.1.4 comes back equally loud from each pair, within 0.1 dB, and no two pairs are alike (0.02 at most, 1 would be the same). Share sets how much the pairs hear of each other: at 100 % a copy is about 10.5 dB under, and the level of the whole stays the same. Nine knobs can differ between front and rear. Each row of speakers has a level, a delay and a width. Decay and tone points work on all speakers or one group. Ducking and the gate listen to all speakers together, so the whole room goes down by the same amount. The LFE has no reverb until its level is turned up. In stereo every sample is the same as before. Clean uses about 48 % of one core with 16 speakers, Vintage and Plate about 13 %. Not tried in a host yet.

Still to do:

- Go through the 300 presets by ear. They were designed and matched in loudness by measurement
- The presets named after halls and churches now decay as measured ones do, in the bass and the highs. Listen to the eleven that changed: Warm Wooden, Bright Modern, Town, Recital, Grand Concert and Museum Hall, Opera House, Balcony Seat, Chapel, Basilica and Grand Piano Hall
- More than three narrow points at once: the others are drawn deeper than they sound
- Less processor use for Clean: about 5.5 % of one core in stereo at 48 kHz now, against 1.3 % for Vintage and Plate
- Matching impulse responses by ear: so far only measured

Output balance, a synced predelay stretched from 50 to 200 %, Movement that leans to the front or the rear, and a choice of what the analyser shows.

## Openwork Multiband

No delay until lookahead or linear phase is used. Compared with a leading multiband at the same settings:

- Band shapes agree to within 0.12 dB from 30 Hz to 18 kHz, with every slope and in all three phase modes
- On steady tones the amount of compression agrees to within 0.1 dB when the range is wide. A wide knee also softens the way to the range, in both. With a range smaller than the knee the reference starts later: up to 2 dB apart with a range of 4 dB and a knee of 24
- On four recorded voices and made-up drums in three bands, the typical (rms) difference in gain is 0.5 to 0.7 dB at medium and slow attack, and 1.1 dB at a fast attack and release. Up to 1.7 dB in the middle band on drums
- After a jump in level the reference waits a little before it recovers, up to 100 ms or so with a slow release. Ours starts at once
- Ratios follow the textbook in every mode, so the number means what it says. Below the threshold the reference also makes the slope gentler when the range is small
- On ten recordings, from baroque chamber music to pop, in three bands and three frequency ranges: 0.12 and 0.14 dB rms at medium and slow attack, 0.3 at a fast one. Expansion 0.17 and lifting 0.02, once the slope is set the same. With a range of 4 dB and a wide knee 1.6 dB, because the reference starts later

The voices and drums were partly the same ones used to choose the detector.

Surround from LCR to 9.1.6, with the same Speakers panel as the gate. The linking works for each band. In stereo nothing changes. Not tried in a host yet.

Second pass: mid and sides in one band, a balance for each band, an input level, thresholds down to -90 dB, longer attack and release, scales for the graph, a choice of spectrum with a hold, and bands that get wider or narrower with Ctrl. In all three phase modes the middle and the sides move apart to within 0.01 dB of what is set.

Third pass: each edge of a band has its own slope, from 6 to 48 dB per octave. In dynamic phase the sound follows the wanted curve to within 0.002 dB, or 0.07 dB with a 6 dB edge, for levels from -30 to +18 dB. Six such bands take 6 % of a core. One switch turns off the lookahead of every band.

The reference uses the same curves in dynamic phase, to within 0.01 dB. Two things differ: its slope control bends, so its "12" is really 9.4 dB per octave there, and it never lets a band get narrower than 0.8 octave. In linear phase its 6 dB edges follow another curve than in dynamic phase. Ours keeps the same curve in both, so that neighbouring bands always add up to the whole sound.

The graph can now change several bands together, push neighbours aside, zoom, take typed values, and add, split, solo and mute bands with buttons. Settings of one band can be saved as a preset, or as the start for new bands.

Still to do:

- A side by side comparison of lookahead, the free listening range and the sidechain input
- One detector for several bands
- Bands high up bend slightly towards the top at 48 kHz, compared with analogue filters. The graph shows it as it is
- Presets tuned by ear
- Checks with independent plugin validators and in more hosts

Balance of left against right and middle against sides, going in and coming out. The range line can be dragged on any band, and values show where you point.

## Openwork Loudness and Balance Meter

On six recordings, integrated loudness, loudness range and true peak agree with FFmpeg's meter to the 0.1 it shows. The usual balance is the same as in the EQ. Music sets the type of music for both pages, with its usual loudness and dynamics. A chosen goal overrides the usual loudness. For popular types these are estimates. Dynamics compares the highest peak with the loudness of the whole piece. The smart gain of the limiter uses another measure, peaks against the last three seconds, so the two numbers differ.

Bars at the left and the bottom of the map show how often each loudness and each dynamics occurred. Each dot is a moment of three seconds. Dynamics is peak minus loudness, so with steady peaks the dots fall on a slanted line. The live line of the balance page follows a new tone to within 6 dB after about 40 ms, and "Last 10 s" lets the average follow recent changes.

As heard: a third page with loudness as people hear it, in sone, after ISO 532-1. It needs the level at the listening seat, so it plays a test sound (soft noise from 500 Hz to 2 kHz at -20 dB, never in an export) and asks what a sound level meter shows. Steady test tones of the standard come out within 0.5 %, short tones too. On five of its recorded test signals, 99 to 100 % of all moments are within 5 % or 0.1 sone. The filters are our own, three numbers and a formula. Speakers are added up as unrelated sounds from the front, without the LFE, which is a simplification for a real room. 6 % of one core with 16 speakers. The other test signals of the standard were not run, and nobody has tried it with a sound level meter yet.

Reports: what was played, or files you choose, as a PDF, a web page or plain text. Each piece has its numbers, a waveform for each channel, loudness over time and the balance. Several pieces are also put side by side, with the loudness and range of all together. Everything that compares with other music can be left out, and switched on and off in the web page. The web page opens in the browser at once, from the temporary folder; its title can be changed there, and a button saves it as one file that works offline. Loudness goals you set yourself stay, because they are numbers. Files can be WAV, AIFF, FLAC, Ogg Vorbis and MP3, not Opus. The PDF has Latin letters only: others become question marks, and are right in the other two. Times are exact to a tenth of a second.

Surround from LCR to 9.1.6: one bar for each speaker, loudness of the whole layout with the weights of ITU-R BS.1770, and the name of the speaker with the highest true peak. The Speakers panel shows the level of each speaker. Balance, width and mono show the mix to stereo of ITU-R BS.775, or one group of speakers. One tone in one speaker at a time reads 1.5 dB more at the sides than in front, and nothing in the LFE. The level bars of the other plugins also show each speaker now. Not tried in a host yet.

All 70 files of the EBU loudness test set, version 5, pass, with those of real programmes and the shortest peaks.

Postponed:

- Opus files in reports
- A scrolling spectrum and more displays
- Listening alongside it on whole pieces

## Openwork Analyser

Seventeen modules in one window. None of them changes the sound. A hidden module uses no processor time. With all of them on show the audio side takes about 3 % of one core.

Needles: a tone reaches 99 % on the VU after 0.3 s and goes 1.2 % too far, within the 1 to 1.5 % the standard asks. Bursts of 10, 5, 3 and 0.4 ms read 0.8, 2.1, 3.6 and 14.5 dB low on the DIN and Nordic scales, and bursts of 10, 5, 1.5 and 0.5 ms read 2.0, 3.9, 9.4 and 16.6 dB low on the BBC and EBU ones. The tables these were compared with are second-hand: the standards themselves were not at hand.

The tuner reads test tones to within 0.2 cents. It follows one note at a time. The correlation of a band is 1 for the same sound on both sides, -1 for one side turned over and 0 for unrelated sounds.

Surround from LCR to 9.1.6: Loudness, True Peak and K-Meter use every speaker. The other modules show the mix to stereo, or one group of speakers.

Left to do:

- Try it in hosts and on slow graphics cards. Drawing was only timed without one: 0.2 to 7 ms for each module at full size
- Settings of the scenes, such as sensitivity, to be judged with real music

## Openwork Monitor

The six seats come from published recordings of real rooms, with left and right chosen so that both speakers stand at the same angle, about 30 degrees, and matched in tone and level. Some single positions in the recordings were faulty and are left out. The small studio is also corrected for the tone of its dummy head. The way to the ears stays as recorded.

Measured: a room uses about 2 to 4 % of one core at 48 kHz, a codec about 1 %. The rooms add no delay. Same loudness is within 0.1 dB after eight seconds of steady sound, and within 0.5 dB in the first second. An export with it switched on is the same as the input, sample for sample. The very quiet check follows the equal-loudness curves between 80 and 50 phon to within 0.3 dB from 50 Hz to 8 kHz.

Peaks after the codec: of six recordings, five passed 0 dBTP after at least one codec, in 24 cases with MP3, AAC and Opus. Lowered as advised, they had at most 0.17 dB left over before the margin of 0.2 dB. Filtered noise turned up into clipping is harder: with AAC it still passed by 0.6 dB and needed a second step.

Left to do:

- Listen to every room and speaker with music. The everyday speakers are set by hand and were not compared with real ones
- A small, dry control room. The recordings used here are livelier than most of them
- Try it in hosts, above all whether each tells it about exports
- Codecs in the browser and on phones differ a little from the ones used here. HE-AAC is left out

## Openwork Stereo

The width curve is a minimum-phase filter on the sides, so it adds no delay and leaves the middle alone.

Measured: at the default setting the output equals the input. The sides follow the curve to within 0.001 dB at 44.1, 48, 96 and 192 kHz. The delay keeps the treble and is right to within 0.03 of a sample up to 8 kHz. Line up found delays of up to 300 samples in test noise to within an eighth of a sample. Centre at -12 dB lowers shared sound by 12 dB and unrelated sound by 0.5 dB. Spread at 100 % makes noise in mono fully wide, with a correlation near 0, and its mono version stays the same. With everything on it uses about 4 % of one core at 48 kHz and 15 % at 192 kHz.

Left to do:

- Listen with music, above all to Centre and surroundings at strong settings
- Listen to Spread with drums and voices
- Try Line up with real pairs of microphones
- A choice of linear phase for the curve

## Openwork Space

Any layout up to 9.1.6 can go in and come out, and what comes out can be heard on headphones or folded down to 5.1, stereo or mono. A track that already has the wanted layout passes unchanged, sample for sample.

Without the added room sound, the centre folded back gives exactly the stereo that went in. A sound that both sides share, or that sits on one side, stays in front. Room sound that has nothing in common left and right comes back about 5 dB below the whole from the sides of 5.1. No two added loudspeakers are alike (0.11 at most, 1 would be the same).

The headphone loudspeakers are recordings in a small studio, each within 1 degree of its place. The sides of 7.1 and the middle tops are the exception: they are 7 to 9 degrees off. Each loudspeaker is as loud as the others within 0.3 dB, weighted for hearing.

From stereo to 9.1.6 on headphones takes about 11 % of one core at 48 kHz and half of one at 192 kHz.

Left to do:

- Listening tests, above all with recordings from a hall, and presets tuned by ear
- A choice of heads, or a file of your own
- A hall of its own for dry recordings
- Less work for the processor at 192 kHz
- A dry instrument on one side with unrelated sound on the other partly counts as room sound
- Trying it in more hosts

## Openwork Rider

One gain for the whole sound, no delay and no limiter. With one volume the readings are exact. The ride is a curve with one point for each tenth of a second. Its limits hold everywhere: speed, most up and down, and no rise while the sound falls.

Measured: what comes out is what was promised, to within 0.03 dB for all four readings, with one volume and with a ride, also in an export. A file gives the same readings as listening. An hour of music is planned in less than 0.1 seconds. On two orchestral recordings the default ride makes at least 95 % of its way down outside the loud places, and 18 to 20 % while the music builds up. Before it chose its moments, that was 32 to 41 %. The loudness range went from 19.0 to 16.8 and from 22.2 to 19.9 LU. Listening to 9.1.6 takes about 9 % of one core.

Dips for single peaks: on six recordings with peaks lowered by 2 and 3 dB, all ended at the ceiling. What the dip adds above 1.5 kHz stays at least 39 dB below the music there, and 33 dB on a synthetic piano tone. Dips of 3 ms added 10 to 20 dB more.

Left to do:

- Listening tests with whole pieces, and starting values tuned by ear
- Trying it in hosts, above all whether each tells the song position in an export, and on single items
- Loudness that changes within less than about ten seconds is left to a compressor
- Postponed: saving finished files as louder or quieter copies, leaving the originals alone

## Openwork Align

One fixed delay, rounded to a whole sample, so nothing else about the sound changes. The finder compares both microphones only at the moments and frequencies where the close one stands out, and adds up when the energy arrives instead of looking for one perfect match.

Measured: it found the right delay to within 0.4 ms in a made-up group of five players, at 44.1 to 192 kHz. The method behind it, tried first in a simulated orchestra made with measured responses of a real room, was right for all 26 microphones. In a recorded Bach cantata, all three close microphones came out within the distances the engineer had measured. In a recorded piano concerto the first violins and the piano were clear. The second violins, violas, cellos, double bass and woodwinds were not, and it says so. The hall pair was recognised as a room microphone.

Left to do:

- Listen with music
- Recordings with a tape measure for every microphone, to know how often a clear answer is right
- A warning when two pairs are nearly equally loud, since they can colour each other
- A place for the close microphone from left to right, found in the main pair

## Openwork Analog Channel Strip

The harmonics of Op-amp, Discrete and FET are within 0.2 dB of the console plugin they were fitted to, for a 1 kHz tone at -18 dBFS with 20 and 30 dB of drive. Other levels and drives were not compared.

The desk styles, Valve, Tape, Iron, the output stages and the vintage filters are our own settings, not matched to any hardware. The gate and compressor were not compared with a reference.

Surround from LCR to 9.1.6, with the same Speakers panel as the gate. It sets how the gate and the compressor work together across speakers. The console, equaliser and output stage are the same for all, but with a channel chosen each pair gets a desk channel of its own, and each speaker its own hiss. The LFE passes unchanged, sample for sample, until it is switched on; then it goes through the whole strip. Width works within each pair, and balance leaves the centre alone. In stereo nothing changes. 16 speakers with the compressor on take about 18 % of one core.

A new circuit, output stage, kind of detection or order takes over while the old one still plays, so there is no gap: the level of a steady tone moves by 0.05 dB at most. A new order or detection is heard after about a fifth of a second.

Iron is a core that Drive pushes too. On ten recordings with Drive at 0, full Iron changes the sound by 26 to 40 dB under the music, most where there is bass. Full hum is at -32 dBFS and full hiss at -41 dBFS.

The needles reach 99 % in about 300 ms and go 1 to 1.5 % too far, as the VU standard asks.

Left to do:

- Listening tests, and presets tuned by ear
- Trying the surround layouts in a host
- Checks with independent plugin validators and in more hosts

## The whole suite

MIDI links reach every knob, value and stage. In the EQ, the compressor's sidechain and the multiband a link follows the chosen band, or stays with one band.

Each plugin has its own version number, from 0.1 to 0.9, that says how close to finished it is. None becomes 1.0 before people have used it and said what is wrong. The suite carries the year and month of its release.

- Installers and automatic builds for Linux, Windows and macOS
- Manual and web page
