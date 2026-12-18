# Radiance

<div align="center">

[![Release](https://img.shields.io/github/v/release/sl2365/Radiance?style=for-the-badge-square&logo=github&logoColor=white&color=orange)](https://github.com/sl2365/Radiance/releases/latest/download/Radiance.rar)
[![Release Date](https://img.shields.io/github/release-date/sl2365/Radiance?style=for-the-badge-square&logo=github&logoColor=white&color=yellow)](https://github.com/sl2365/Radiance/releases)
[![Latest Asset Downloads](https://img.shields.io/github/downloads/sl2365/Radiance/latest/Radiance.rar?style=for-the-badge-square&logo=github&logoColor=white&label=downloads-latest&displayAssetName=false&color=blue)](https://github.com/sl2365/Radiance/releases/latest)
[![Total Downloads](https://img.shields.io/github/downloads/sl2365/Radiance/total?style=for-the-badge-square&logo=github&logoColor=white&label=downloads-total&color=blue)](https://github.com/sl2365/Radiance/releases)

</div>

![Radiance](Resources/Radiance1.jpg)

![Radiance](Resources/Radiance2.jpg)

# Introduction

**Radiance** is a Windows x64 VST3 plugin by Dead Channel Audio. Version 0.1.27 features ten independently switchable enhancement engines: EXCITE, BASS, AIR, WARMTH, PRESENCE, SPECTRAL, TRANSIENT, STEREO, PHASE and MAXIMIZE, alongside the shared Template foundation.

Credits: Many thanks to Artvera for the logo and background graphics.

## Requirements

- Windows x64 and a 64-bit VST3 host.
- Visual Studio Community 2026 with the C++ desktop workload.
- `_Projects\_Tools\cmake\_4.5.1` and `_Projects\_Tools\JUCE\_9.0.4`.

## Usage

Dropdown choices are presented alphabetically, including engine modes and sequencer waveforms; saved mode and waveform indices remain unchanged.

The ten engine buttons occupy two columns on the left. Click a button to select its control page; click its separate LED to save an independent engine enable state. EXCITE provides five harmonic generation modes, AMOUNT (0–100%), FOCUS (800 Hz–10 kHz), DRIVE, ORDER, TONE and DYN. Its spectrum compares the input with the actual EXCITE contribution. Power, continuous controls and mode changes are smoothed. BASS provides seven algorithms with AMOUNT (0–100%), FREQ (30–240 Hz), SHAPE, LO CUT, DYN, RESP and mode-specific HARM, SUB or BODY controls. Its left-hand spectrum focuses on the bass band. AIR provides five modes with AMOUNT (0–100%), FREQ (2–16 kHz), SHAPE, TONE, DYN, RESP and mode-specific HARM or GUARD. Its left-hand spectrum focuses on upper frequencies. WARMTH provides five modes with AMOUNT (0–100%), FREQ (150–2400 Hz), DRIVE, SHAPE, TONE, DYN and context-specific COMP, BIAS or BODY. Its left-hand spectrum measures the low-mid input and the added harmonic content. PRESENCE provides five modes with AMOUNT (0–100%), FREQ (800 Hz–6 kHz), SHAPE, TONE, DYN, RESP and mode-specific ATTACK, MASK, GUARD or HARM. Its left-hand spectrum measures the original input and the added upper-mid content. SPECTRAL provides five adaptive six-band modes with AMOUNT (0–100%), RESP (10–250 ms), RANGE, TILT, FOCUS, WIDTH and mode-specific LIFT, CUT or ATTACK controls. Its left-hand INPUT/OUTPUT spectrum shows the actual tonal changes. TRANSIENT provides five modes with independent bipolar ATTACK and SUSTAIN (−100% to 100%), SENS, AT TIME, SU TIME, SOFT and contextual FREQ, DECAY or BODY controls. Its rolling envelope compares actual input and output peaks. STEREO provides six modes with bipolar WIDTH (−100% to 100%), LO CUT, GUARD, RESP, FREQ, and contextual Q, SPREAD, DIFF or TARGET. Its vectorscope and correlation meters compare measured input and output. PHASE provides five modes, AMOUNT (0–100%), FREQ (40 Hz–6 kHz), Q, STAGES, COLOUR, OFFSET and SPREAD, with relevant controls displayed per mode. MAXIMIZE provides five modes with AMOUNT (0–100%), CEILING (-18 to 0 dBFS), REL, HOLD and contextual KNEE, DENS, RESP, ADAPT or CLIP. Its live display compares measured input/output peaks and gain reduction. MIX and OUT remain in the original Template right panel. With the Gate set to OFF, all engines off and OUT at 0 dB, sound passes through unchanged. If the Gate is enabled, it processes audio independently of the engines. The three sequencers, preset browser, MIDI Learn, theme editor and zoom are inherited from Template v0.1.80. EXCITE AMOUNT, FOCUS, DRIVE, ORDER, TONE and DYN, BASS AMOUNT, FREQ, SHAPE, LO CUT, DYN, RESP, HARM, SUB and BODY, AIR AMOUNT, FREQ, SHAPE, TONE, DYN, RESP, HARM and GUARD, WARMTH AMOUNT, FREQ, DRIVE, SHAPE, TONE, DYN, COMP, BIAS and BODY, PRESENCE AMOUNT, FREQ, SHAPE, TONE, DYN, RESP, ATTACK, MASK, GUARD and HARM, SPECTRAL AMOUNT, RESP, RANGE, TILT, FOCUS, WIDTH, LIFT, CUT and ATTACK, TRANSIENT ATTACK, SUSTAIN, SENS, AT TIME, SU TIME, SOFT, FREQ, DECAY and BODY, STEREO WIDTH, FREQ, LO CUT, GUARD, RESP, Q, DIFF, SPREAD and TARGET, PHASE AMOUNT, FREQ, Q, STAGES, COLOUR, OFFSET and SPREAD, and MAXIMIZE AMOUNT, CEILING, REL, HOLD, KNEE, DENS, RESP, ADAPT and CLIP can be assigned as sequencer targets.

### Display colours

The Theme Editor (gear button) includes dedicated display colours at the end of the component list. These do not change knob, panel or sequencer colours.

- **Display background, outline, grid, text / scales:** shared by all ten engine displays.
- **Display input:** input spectrum, envelope, vectorscope and input correlation/level traces and matching legends.
- **Display added signal:** the added-signal spectra in EXCITE, BASS, AIR, WARMTH and PRESENCE.
- **Display output:** measured output in SPECTRAL, TRANSIENT, STEREO and MAXIMIZE, including the corresponding correlation meters and legends.
- **Display phase magnitude, phase angle, generated side:** the dedicated PHASE response curves and associated phase-wrap markers.
- **Display gain reduction:** the MAXIMIZE gain-reduction trace, caption and numerical readout.

The new colours can be edited using the existing picker or hex input; reset, copy/paste, Save, Save As, Load and Save Default operate on them just like other palette entries. The default colours retain the existing teal and gold trace scheme. Named themes saved in older versions without these attributes use the new factory display colours; save the theme to include all eleven display attributes. The separate **Main effect LEDs** entry sets the enabled colour (including glow and ring) of all ten engine-button power LEDs; other radio, sequencer and bypass LEDs remain independent. The default is the original amber. Theme edits are visual only; audio, sound presets and sequencer targets are unchanged.

### Excite modes

- Adaptive: dynamically changes the harmonic balance, with stronger even-rich enhancement in the body of sounds and restrained odd-rich attack emphasis.
- Balanced: the original even/odd harmonic combination.
- Even: the original DC-corrected rectifier-based even harmonics.
- Odd: the original peak-normalised odd-harmonic generator.
- Silk: smoother squared-rectifier excitation, dominated by the second harmonic with an additional controlled odd component.

Enable EXCITE with its LED and raise AMOUNT to blend in the added signal. FOCUS sets its processing region; DRIVE (0–100%, default 50%) changes excitation strength and curve. ORDER (0–100%) emphasises higher-order harmonic content, with a dedicated fifth-order component in the odd generator. TONE (−100% to 100%) softens or brightens only the generated content. DYN (−100% to 100%) shifts excitation toward body/decays (negative) or attack (positive). At DRIVE 50%, ORDER 0%, TONE 0% and DYN 0%, the three original modes retain their previous processing.

The left spectrum shows INPUT (teal) and ADDED (amber), measured immediately at EXCITE, independently of the subsequent engines, global MIX and OUT. The ADDED trace shows the entire generated component, including any spectral content overlapping the source. Stereo channel FFT powers are averaged, so out-of-phase material is not cancelled. The graph uses a Hann-windowed 1024-point FFT; capture pauses while the graph is hidden and all FFT work is on the editor thread. It displays IDLE when audio stops; it is not an EQ curve. At maximum settings the effect can be intentionally strong and exceed 0 dBFS; reduce AMOUNT, DRIVE or OUT as needed. Nonlinear generation is not oversampled.

### Bass modes

- Bass Punch: emphasises low-frequency attacks using fast and slow envelopes.
- Dynamic Bass: adds more bass at lower signal levels.
- Harmonics: generates upper harmonics of the isolated bass to improve perceived bass audibility.
- Resonant: reinforces a band around FREQ.
- Subharmonic: generates a lower octave from consistent bass zero crossings; best suited to single notes.
- Tight Bass: reinforces the upper bass and its attacks while reducing deep rumble, with optional greater low-end body.
- Virtual Bass: creates smooth second- and third-harmonic cues for small speakers and rolls off the deepest portion of the added content.

Enable BASS with its LED, choose a mode and gradually raise AMOUNT. Set FREQ to the intended bass region. SHAPE (−100% to 100%) broadens or focuses the filter; LO CUT (OFF–120 Hz) removes unwanted deep frequencies from the added component without cutting the dry input. DYN (−100% to 100%) favours body/decays or attacks; RESP (10–250 ms, default 90 ms) sets the slow detector speed. HARM (−100% to 100%, Harmonics and Virtual Bass) blends even and odd harmonics. SUB (0–100%, Subharmonic) balances the source low-band contribution against the tracked octave-down signal; 50% retains the original balance. BODY (0–100%, Resonant and Tight Bass) introduces more low-end weight. At neutral SHAPE, LO CUT OFF, DYN 0%, RESP 90 ms, HARM 0%, SUB 50% and BODY 0%, the original five modes retain their previous DSP.

The BASS spectrum displays INPUT and ADDED between 10 Hz and 2 kHz, immediately before and after BASS (including prior EXCITE in its input if enabled). Added content can also represent removal, as in Tight Bass; the spectrum displays magnitude, not sign. A longer Hann FFT uses 8192, 16384 or 32768 samples according to rate, resolving about 6 Hz at 44.1–192 kHz. Captures are only taken while the graph is visible; FFT processing runs on the editor thread. Overlapping analysis windows retain this deep-bass frequency resolution while updating up to 30 times per second after the initial window fills. The peak decay is time-based (approximately 120 dB/s), so it no longer depends on the FFT update interval.

 All implemented engines can run at once, in the order EXCITE, BASS, AIR, WARMTH, PRESENCE, SPECTRAL, TRANSIENT, STEREO, PHASE, MAXIMIZE. Changes in mode and amount are smoothed. AMOUNT is designed to cover subtle results at low settings and pronounced effects at high settings. EXCITE and BASS Harmonics use level-adaptive harmonic generation to remain audible on quieter material. Bass Punch also adds a modest sustained bass lift, and Subharmonic reinforces low frequencies while attempting to follow the lower octave. At high AMOUNT values, use OUT to compensate for increased signal peaks if needed.

### Air modes

- Dynamic Brilliance: adaptive high-frequency lift that responds to the energy already present in the air band.
- Focused Air: a frequency-centred peak that enhances a selected upper band instead of lifting everything above it.
- Harmonic Air: creates additional upper harmonics from the source and reinforces high-frequency detail.
- Sibilance Guard: adds openness while an independent sibilance-band detector restrains excessive added brightness.
- Spectral Lift: applies a direct broad high-frequency lift without harmonic generation.

Enable AIR with its LED, select a mode, and adjust AMOUNT and FREQ. Lower FREQ values reach further into the upper midrange; higher values concentrate on the top end. SHAPE (−100% to 100%) varies transition damping or the focused peak width. TONE (−100% to 100%) softens or brightens the added content; DYN (−100% to 100%) favours body/decays or attacks. RESP (10–250 ms, default 65 ms) sets the slow detector and guard recovery time. HARM (0–100%, Harmonic Air) balances direct shelf lift and generated harmonics, with 50% retaining the original balance. GUARD (0–100%, Dynamic Brilliance and Sibilance Guard) increases protection from excessive added sibilance; Sibilance Guard has inherent protection even at GUARD 0%. It restrains AIR's contribution rather than de-essing the unprocessed signal.

At SHAPE/TONE/DYN/GUARD 0%, RESP 65 ms and HARM 50%, the original three modes retain their previous processing. All five modes have a neutral AMOUNT of 0% and use smoothed continuous controls and mode transitions. The left INPUT/ADDED spectrum covers 500 Hz–20 kHz (limited by sample rate), using the existing 1024-point Hann FFT on the editor thread. It measures AIR's contribution immediately before and after the engine, including earlier effects in its input when active. Capture pauses when the display is hidden. Strong settings may raise output peaks; adjust OUT when necessary.

### Warmth modes

- **Bloom:** programme-adaptive low-mid lift, emphasising body and decays while restraining attacks, with smooth mixed harmonic colour.
- **Console:** smooth symmetric compression with adjustable even/odd harmonic balance, without Tape's upper-band softening.
- **Tape:** low-band soft compression and odd harmonic colour, with gentle high-frequency softening.
- **Transformer:** broad resonant low-mid body and third-harmonic enrichment.
- **Tube:** asymmetric even-harmonic generation with added low-mid body.

Enable WARMTH independently with its LED. AMOUNT determines effect depth (0% is neutral), and FREQ sets the processing region (150–2400 Hz; default 700 Hz). Lower values concentrate the colour on the bass and lower mids; higher values extend it into the midrange. The five modes are analogue-inspired rather than exact equipment models.

- **DRIVE:** adjusts the harmonic and saturation curve intensity (50% neutral).
- **SHAPE:** broadens (negative) or focuses (positive) the filter around FREQ.
- **TONE:** darkens or brightens the added signal and adjusts Tape's high-frequency softening.
- **DYN:** negative values favour body and decays; positive values favour attacks.
- **COMP:** adjusts added-signal compression in Tape and Bloom (50% neutral).
- **BIAS:** adjusts the even/odd balance in Console and Tube (0% neutral; positive favours even harmonics).
- **BODY:** balances deep weight and focused resonance in Transformer (50% neutral).

The original Tape, Transformer and Tube processing remains unchanged when DRIVE, COMP and BODY are at 50% and SHAPE, TONE, DYN and BIAS are at 0%. Only the mode-relevant extra control is displayed. All continuous controls and mode transitions are smoothed; all seven new knobs support sequencer modulation, host automation and MIDI Learn. The visible-only INPUT/ADDED spectrum uses a sample-rate-adaptive 4096–16384-point Hann FFT on the editor thread, covering 30 Hz–10 kHz. It measures WARMTH's actual contribution immediately before and after processing, including any attenuation from Tape, rather than the final plugin mix. Overlapping windows keep the display responsive. At maximum AMOUNT the effect is deliberately pronounced, so use OUT to compensate for peaks as necessary.

### Presence modes

- **Articulation:** reinforces upper-mid attacks such as consonants, plucks and drum detail, with additional sustained presence.
- **Clarity:** adapts upper-mid lift and lower-mid masking reduction to the relative energy in the two frequency bands.
- **Edge:** combines direct presence with filtered second harmonics generated from a band about an octave below FREQ.
- **Focus:** narrower upper-mid lift with an adaptive guard when the focused region is already prominent.
- **Forward:** directly boosts a broad, centred presence band without harmonic generation or automatic dynamics at neutral DYN.

Enable PRESENCE independently with its LED. Set FREQ (800–6000 Hz; default 2500 Hz) to the region of the voice or instrument that needs definition. AMOUNT controls the depth and is neutral at 0%. In Clarity, the masking band follows FREQ at approximately 23% of the selected centre.

- **SHAPE:** broadens (negative) or focuses (positive) the presence filter.
- **TONE:** softens or brightens the added component.
- **DYN:** negative favours body and decay; positive favours attacks.
- **RESP:** 10–250 ms, default 45 ms; changes detector response (also affects Forward and Edge when DYN is nonzero).
- **ATTACK:** Articulation only; adjusts transient enhancement.
- **MASK:** Clarity only; scales the low-mid masking reduction, with 0% retaining the adaptive boost without subtraction.
- **GUARD:** Focus only; restrains the *added* contribution when the centred band is already prominent.
- **HARM:** Edge only; balances direct lift against the generated second-harmonic component.

The original three modes match their previous response when SHAPE/TONE/DYN are 0%, RESP is 45 ms, and ATTACK/MASK are 50%. All continuous controls and mode weights are smoothed, and all eight new controls support sequencer modulation, MIDI Learn and host automation. The 100 Hz–16 kHz INPUT/ADDED spectrum uses overlapping sample-rate-adaptive 2048–8192-point windows and runs its FFT only in the visible editor. It shows the actual PRESENCE contribution, before later engines and master MIX/OUT. At high AMOUNT the effect is intentionally strong; use OUT to accommodate peaks when necessary.

### Spectral modes

- **Balance:** reduces dominant bands and lifts weaker bands towards a more even spectral balance.
- **Contrast:** enhances dominant bands and reduces weaker bands, exaggerating the existing tonal character.
- **Detail:** follows the dynamics of each band separately, reinforcing evolving spectral content and attacks with additional sustained upper-band definition.
- **Reveal:** upward-only adaptive enhancement of relatively quiet but active bands, with an activity factor that reduces enhancement of near-empty bands.
- **Smooth:** downward-only dynamic restraint of dominant bands and excessive per-band attacks, without automatically lifting the remaining bands.

Enable SPECTRAL with its LED. AMOUNT controls the depth; RESP (10–250 ms, default 70 ms) controls how quickly its main spectral detector adapts. Short times follow quick tonal changes; longer settings adapt more gradually. The six broad bands are split at approximately 120 Hz, 360 Hz, 1.08 kHz, 3.24 kHz and 9.72 kHz, limited to safe frequencies at lower sample rates. The gains are linked between stereo channels while the filter states are independent, so neither channel receives the other's audio.

- **RANGE:** limits the maximum individual band correction (100% retains the original range; 0% suppresses the correction). Unlike AMOUNT, this limits the per-band targets rather than scaling the wet contribution.
- **TILT:** negative favours lower-band gain; positive favours upper-band gain.
- **FOCUS:** sets the centre of the selected frequency region (60–14580 Hz). Narrow WIDTH below 100% to hear its effect.
- **WIDTH:** narrows the processing around FOCUS without moving the crossovers; 100% includes all six bands.
- **LIFT:** Balance/Reveal only; adjusts upward gain.
- **CUT:** Contrast/Smooth only; adjusts downward gain.
- **ATTACK:** Detail only; adjusts per-band transient enhancement.

The original modes are unchanged at TILT 0%, WIDTH/RANGE 100% and contextual controls 50%. With WIDTH 100%, FOCUS has no effect. All seven new controls support sequencing, host automation and MIDI Learn. The 20 Hz–20 kHz INPUT/OUTPUT spectrum uses overlapping sample-rate-adaptive 8192–32768-point windows, limited to the usable sample-rate range, with FFTs only in the visible editor. Its output trace is immediately after SPECTRAL, before later engines and master MIX/OUT. Unlike the other harmonic spectra, this comparison directly shows both boosted and attenuated spectral regions. Balance and Contrast can make substantial tonal changes at maximum amount; Detail can produce strong transients. Use OUT to compensate for peaks when necessary.

### Transient modes

- Body: favours the held part of a note or hit rather than its falling tail, for more weight or tighter sustained sounds.
- Classic: broadband transient shaping for drums, instruments and general-purpose attack and sustain control.
- Punch: a longer, low-mid-weighted onset detector adds or reduces impact, particularly on kicks, bass and percussion.
- Snap: emphasises high-mid onsets for crisp percussion and articulation, while applying stereo-linked broadband gain shaping.
- Tail: a slower peak-history detector favours decaying sound over sustained body, allowing longer or shorter tails.

Enable TRANSIENT independently with its LED. ATTACK and SUSTAIN each range from -100% to 100%, with neutral 0% at the centre. Raise ATTACK for sharper onsets, or reduce it for softer hits; raise SUSTAIN for more body/decay, or reduce it to tighten the sound. Try positive ATTACK with negative SUSTAIN for punch and separation, or negative ATTACK with positive SUSTAIN for a softer, fuller sound. Both controls are independently modulatable. Detectors are stereo-linked, preserving left/right balance without crossfeeding audio. No lookahead is used, so the initial response follows the incoming signal rather than anticipating it. Held peak detection and a two-stage, rounded gain envelope reduce waveform-cycle ripple and harsh attack modulation. A slow programme-level headroom reserve replaces the earlier sample-dependent boost knee. It scales the entire shaped signal when high positive gains are requested, preserving attack/sustain contrast rather than compressing the waveform near peaks. Loud signals can therefore be quieter than with the old knee, particularly with both controls fully positive; quieter signals recover their full boost as the reserve settles. Negative-only settings retain their direct reduction. This is gain compensation, not a limiter, so sudden level increases, other engines and OUT can still produce over-full-scale peaks. Adjust OUT as necessary.

Additional controls:

- SENS (0–100%, default 50%): relative onset sensitivity, without a fixed signal-level threshold.
- AT TIME (8–100 ms, default 22 ms): changes the attack-recognition duration, retaining the minimum rounded gain-envelope times.
- SU TIME (15–250 ms, default 45 ms): changes recovery of the body detector between transients. The effective time constants vary by mode.
- SOFT (0–100%, default 0%): further rounds the gain transitions; it does not apply a low-pass filter to the audio.
- FREQ (150–4000 Hz, default 650 Hz; Punch and Snap): adjusts the low-mid or high-mid onset detector crossover.
- DECAY (60–600 ms, default 180 ms; Tail): adjusts the peak history used to recognise falling tails.
- BODY (0–100%, default 50%; Body): increases the preference for held sound over falling tails.

At the new-control defaults, the original three modes retain their previous sound. All nine knobs are sequencer targets and support MIDI Learn and host automation; the mode also supports automation and MIDI Learn. ATTACK and SUSTAIN must be nonzero to apply shaping. The time-domain graph scrolls the last approximately 1.28 seconds of input and output peak levels before downstream engines and global MIX/OUT, capturing maximum channel peaks every 5 ms. The graph shows actual gain changes, not a synthetic waveform or a detector prediction. Capture pauses while hidden.

### Stereo modes

- Dynamic: adapts the width modification to the existing mid/side balance. Positive WIDTH is stronger on narrow stereo material and restrained on wide material; negative WIDTH narrows wider material more strongly. TARGET controls the adaptive reference.
- Focus: changes width in a band centred at FREQ. Q sets the width of that band. Positive WIDTH boosts the selected side region and negative WIDTH can remove that region from the side at its centre.
- Full Band: widens or narrows the whole stereo image; at WIDTH 100% the side signal is four times its original amplitude with LO CUT and GUARD off. At -100% the output is mono with LO CUT off. FREQ is hidden.
- High Band: changes the width predominantly above FREQ, leaving the low frequencies closer to their original stereo image.
- Low Band: changes the width predominantly below FREQ, useful for centring the bass without collapsing the upper stereo image.
- Spatial: widens high-frequency stereo information and generates additional decorrelated side information from the mid signal, including when stereo input contains identical left and right audio. FREQ protects the low frequencies from the generated spread. Negative WIDTH narrows the full image.

Enable STEREO using its LED. WIDTH has a centre detent at its neutral 0% setting. Raise WIDTH to widen and lower it to narrow; FREQ (40–4000 Hz) sets the crossover, Focus centre frequency or Spatial low-frequency protection. FREQ is hidden in Full Band and Dynamic. The seven additional controls are:

- LO CUT (OFF–600 Hz, default OFF): protects low frequencies by high-pass filtering only the width modification. This leaves the existing bass stereo image rather than forcing it to mono.
- GUARD (0–100%, default 0%): restrains positive widening when the input already has substantial side energy. Not a limiter or a guarantee of positive correlation.
- RESP (10–250 ms, default 65 ms): adjusts the response of GUARD and Dynamic detection. Has no effect when neither detector is in use.
- Q (0.35–4, default 0.71; Focus): increasing Q narrows the frequency region shaped by WIDTH.
- SPREAD (0–100%, default 50%; Spatial): controls the amount of generated side audio, independently of existing-side widening.
- DIFF (0–100%, default 50%; Spatial): adjusts the short allpass diffusion on the generated side. SPREAD and DIFF act during positive WIDTH.
- TARGET (0–100%, default 50%; Dynamic): adjusts the adaptive reference for existing stereo activity.

All nine knobs are sequencer targets and support MIDI Learn and host automation; the mode supports MIDI Learn and automation. All six modes modify only the side signal, so the summed mono signal is retained (before any downstream clipping or other processing). Full Band, High Band, Low Band, Focus and Dynamic act on existing stereo differences; Spatial can also create width from mono material in a stereo bus. A mono host bus remains unchanged. Spatial uses a short internal side delay and allpass diffusion without delaying the dry/mid path or adding plugin latency. The original four modes retain their sound at the additional controls' defaults. At strong positive widths, peaks can increase and stereo correlation can decrease; use OUT to trim and check the stereo image on the intended material.

The left-hand measured vectorscope overlays INPUT and OUTPUT with one shared automatic scale; vertical represents mid (mono) and horizontal represents side. Correlation is calculated from all audio samples over each approximately 40–50 ms capture, separately before and after STEREO. A correlation of 1 means the channels are in phase, 0 means no linear correlation, and -1 means opposite polarity; silence or an inactive channel has undefined correlation and shows dashes. The display captures only while visible, before subsequent engines and global MIX/OUT.

### Phase modes

- Rotation: one to four cascaded second-order allpasses rotate the waveform around FREQ. Q changes the bandwidth. COLOUR adds phase-derived tonal emphasis at positive settings or cancellation at negative settings. Set COLOUR to 0%, AMOUNT and global MIX fully wet, and STAGES to an integer for pure unity-magnitude rotation.
- Contour: blends the phase difference for broad boost or cut, controlled by bipolar COLOUR. Positive COLOUR reaches up to 12 dB of centred boost at 100% AMOUNT; negative COLOUR can produce a deep, phase-derived notch. Q controls the bandwidth.
- Stereo Phase: rotates the side signal and, with SPREAD raised, creates additional frequency-selective side information from the mid signal. This can widen identical left/right input in a stereo bus while exactly retaining the summed mono signal before downstream processing. COLOUR can emphasise or attenuate the existing side signal; FREQ and Q set the area affected.
- Dispersion: uses multiple staggered allpass sections for wider phase shaping, with adjustable stage count, Q, FREQ and COLOUR. The default coloured setting produces substantial tonal and transient changes; zero COLOUR provides pure allpass dispersion at full AMOUNT/MIX.
- Alignment: manually offsets either stereo channel by up to 10 ms. Negative OFFSET delays the left channel; positive delays the right. AMOUNT blends the delay with the original. This is an intentionally differential delay, not automatic alignment; summing to mono can create cancellation, so audition the result. A zero OFFSET is neutral.

Enable PHASE via its independent LED. AMOUNT is 0–100%, FREQ 40–6000 Hz, Q 0.25–4, STAGES 1–4 (smoothly crossfaded during changes), COLOUR -100% to 100%, OFFSET -10 to 10 ms, and SPREAD 0–100%. Default settings include COLOUR 80%, two stages, Q 0.65, OFFSET 2 ms and SPREAD 65%; AMOUNT starts at neutral 0%. All seven knobs support sequencer modulation, MIDI Learn and host automation. Only the relevant controls for the selected mode appear. Stereo Phase and Alignment pass mono host buses unchanged.

The analytical response display occupies the left side of the middle panel, with knobs and MODE on its right. It displays magnitude (amber) and wrapped phase in degrees (teal); Stereo Phase also displays generated side magnitude. Both sides of a ±180° wrap reach the plot edges, with a dim vertical reset marker. At long Alignment offsets, the graph displays the range of values within each pixel when individual cycles become too narrow to resolve. The dB and DEG unit labels sit above and below their respective plots. For Alignment, the response represents the delayed channel. With the transport active and PHASE enabled, it follows recent effective sequenced control values; otherwise it previews the selected settings. It is not a spectrum analyser or a measurement of the incoming audio. The response represents the selected module, not the combined chain. Mono buses are identified for stereo-only modes. The graph is updated only while its page is visible, and while audio is running the processor publishes settings once per block for the display. All-pass filters alter group delay intentionally; Alignment delays one channel as an effect. There is no extra lookahead or reported plugin latency. Use OUT trim if the strong colour/contour settings or other engines increase peaks, and use global MIX fully wet when auditioning phase manipulation.

### Maximize modes

- Adaptive: uses programme-dependent recovery. A peak-to-average detector accelerates release after sparse peaks or restrains it on sustained dense material, while instantaneous linked peak protection preserves the sample ceiling.
- Clean: increases drive into a stereo-linked sample-peak limiter. Immediate peak reduction, a 30 ms peak hold and gradual 150 ms release are used to retain steady bass waveforms and minimise release ripple.
- Density: averages programme energy and applies more of the available gain to quieter passages and less to sustained louder passages. A smoothed gain envelope and the peak limiter provide dynamic levelling without intentionally clipping waveforms.
- Hard Clip: sharply caps driven sample peaks for deliberate clipping colour and strong loudness.
- Soft Clip: rounds strong peaks through a continuous-slope soft knee. This deliberately adds harmonic colour on driven material and can introduce aliasing at high drive because oversampling is not used.

Enable MAXIMIZE with its LED. AMOUNT adjusts input drive from 0 to 18 dB; at 0% the module fades to neutral bypass. CEILING sets the maximum sample peak at the module output, from -18 to 0 dBFS (default -1 dBFS). The seven additional controls are:

- REL (10–600 ms, default 150 ms): peak limiter release time.
- HOLD (0–120 ms, default 30 ms): holds peak reduction before recovery. REL and HOLD affect the held limiter in Clean, Density and Adaptive, and the limiting part of the CLIP blend.
- KNEE (0–100%, default 50%; Soft Clip): adjusts the width of the smooth clipping knee. Zero changes to hard clipping.
- DENS (0–100%, default 50%; Density): adjusts the amount of available drive retained in sustained louder material.
- RESP (25–250 ms, default 100 ms; Density/Adaptive): scales the programme detector and Density gain response relative to their original time constants.
- ADAPT (0–100%, default 75%; Adaptive): controls how strongly the release time adapts to the recent peak-to-average ratio. Zero makes Adaptive operate like Clean.
- CLIP (0–100%, default 100%; Soft Clip/Hard Clip): blends the held limiter with the chosen clip curve. Zero uses only held limiting and 100% uses only clipping. Both paths obey the selected ceiling; this is not a dry/wet mix.

All nine knobs can be sequenced, MIDI learned and automated; MODE supports MIDI Learn and host automation. The original three modes retain their previous sound at the added controls' defaults. MAXIMIZE is the last engine in the internal effect chain. All modes use a shared gain for left and right to retain stereo balance. With the engine enabled, a nonzero amount, completed enable fade, MIX fully wet and OUT at 0 dB, the selected sample-peak ceiling is respected by all five modes. This is a zero-lookahead sample-peak maximizer, not an oversampled true-peak mastering limiter. Heavy peak reduction can alter attacks; clipping intentionally introduces distortion and can alias. Short hold/release settings can increase bass-cycle modulation. Global MIX, OUT, internal bypass and subsequent processing in the host can raise peaks beyond the module ceiling. During enable/disable fades the dry signal is also blended. Start with modest AMOUNT and leave sufficient output headroom.

The left-hand display scrolls approximately 1.28 seconds of measured pre- and post-MAXIMIZE peak levels and gain reduction. Gain reduction is the strongest reduction in each 5 ms bucket relative to the applied requested drive (including programme levelling, peak limiting and clipping). The lower graph spans 0 to -36 dB; the numerical readout can show greater reduction. Capture occurs only while the page is visible and before the downstream Gate, global MIX, OUT and global bypass.

### Processing efficiency

Inactive engines skip their sample-level DSP and control interpolation after the enable or amount fade reaches zero. Their control ramps still advance in block-sized steps; frequency coefficients are recalculated only when the effective frequency changes. WARMTH uses a shared low-mid filter, peak tracker, dynamics detectors and tone state; it calculates only the selected or transitioning nonlinear paths. Frequency tuning is cached and the spectrum uses visible-only overlapping capture with editor-thread FFT analysis. PRESENCE shares an upper-mid filter between modes and runs the masking detector, focused filter/guard and harmonic generator only for the relevant or transitioning modes. It caches response and tuning coefficients and uses visible-only rolling spectrum capture. SPECTRAL splits the signal using five complementary one-pole filters per channel, evaluates the linked band gain targets at approximately 3 kHz and ramps the gains smoothly between updates. Response and focus conversions are cached, advanced band weighting and target limiting occur at the existing control rate, and muted engines skip sample-level processing after their fade-out. TRANSIENT runs only the selected detector (or transitioning detectors), uses precomputed envelope coefficients with smoothed time/sensitivity/softness scaling, caches the detector crossover coefficient, shares a slow linked programme-level detector, and skips shaping when both bipolar controls have reached neutral. Peak-envelope capture uses a preallocated SPSC queue only while its page is visible. STEREO skips neutral width and mono buses, uses a single shared crossover for the band modes and only runs its short fixed-buffer delay/allpass and mid filter in Spatial widening. Focus uses a normalized TPT side bandpass; Dynamic/GUARD use relative mid/side envelopes only when needed. LO CUT filters only the width modification and is skipped at OFF. Full Band at neutral new-control settings needs no filtering or diffusion. Cache tuning/response coefficients; the vectorscope uses visible-only fixed-capacity SPSC capture. PHASE caches second-order TPT allpass coefficients, shares the central cascade between Rotation and Contour, and only runs the relevant or transitioning paths. Stage changes interpolate adjacent cascade outputs. Stereo Phase uses side/mid allpasses and Alignment uses preallocated fractional delay buffers. Stereo-only modes bypass mono buses; disabled/neutral PHASE skips sample-level processing. The response graph calculates its curves only in the visible editor, without FFT or audio-thread allocation. MAXIMIZE caches drive, ceiling and release conversions, runs linked programme detectors only in Density/Adaptive, updates their targets at approximately 3 kHz, and skips fully inactive blocks and unused mode paths. The held clip blend runs only when required. The measured peak/GR display uses preallocated visible-only SPSC capture. The audio-processing paths of WARMTH, PRESENCE, SPECTRAL, TRANSIENT, STEREO, PHASE and MAXIMIZE require no oversampling, FFT, lookahead, reported latency or audio-thread heap allocation; the WARMTH, PRESENCE and SPECTRAL spectrum FFTs run only in the editor.

New hosts save Radiance state with the `RadianceParameters` tag. Radiance uses `.radiancepreset` presets and `.radianceseq` user sequences in `Radiance_Data`. Existing Template presets are deliberately separate. MIDI CC assignments live only in individual host project state.

Replace `Resources/logo.png` and `Resources/background.png` in place with final artwork, then rebuild. The two numbered README screenshots are references for artwork to be supplied later.

## Build

Put the Radiance folder beside `_Projects\_Tools` and double-click `- Build.bat`. The script closes PHI if it is running, configures a Windows x64 Release VST3, writes `Results.log`, and places the portable binary in `dist\Radiance.vst3`. It does not install the plugin.

## Testing

Build in Visual Studio 2026, scan Radiance in PHI or another VST3 host, confirm its unique identity and transparent output with Gate OFF and OUT 0 dB, test EXCITE on low and high content at each mode and FOCUS setting, then toggle its LED and automate Amount and Focus. Verify the label/LED spacing and single-name information strip at every selector. Test independent LED state, project and preset recall, all three sequencer banks and independent Gate. For BASS, audition each mode with bass tones, drums and complex material; test modal changes, neutral amount, power and sequencer modulation. Standalone DSP tests measured the improvement in wet-minus-dry RMS for all eight modes at two signal levels and three sample rates, and checked bass octave tracking, finite output, silence and channel separation. AIR standalone DSP tests checked strong wet-minus-dry residuals at two input levels, high-frequency selectivity, harmonic generation, silence, independent channel state, reset and finite output during control sweeps. Audition all five AIR modes in the host and verify modulation and preset recall. Advanced WARMTH standalone tests cover five sample rates (32–192 kHz), two input levels, original-mode sample equality at neutral settings, distinct harmonic generation, low-mid selectivity, every new control at both extremes, correct mode-dependent controls, DC rejection, silence, channel isolation and tuning/mode transitions. Spectrum tests verify contiguous rolling capture, overflow recovery and measured harmonic bins. Offline replay of the dry user recording at full AMOUNT showed a strong wet-minus-dry residual in all five modes, including at reduced input level; several modes exceed full scale on the unattenuated clip and need OUT trim. Audition the five WARMTH modes and verify the contextual controls, MIDI Learn, sequencer modulation, preset recall, spectrum and idle-engine optimization in a Windows host. Advanced PRESENCE standalone tests cover five sample rates (32–192 kHz), two signal levels, original-mode sample equality, control extremes and mode relevance, frequency selectivity, attack/sustain contrast, Clarity masking-band attenuation, moving centre frequency, silence, independent channel state and stable transitions. Spectrum tests verify overlapping capture, overflow recovery and measured Edge harmonic bins. Offline replay of the previous dry user recording confirmed strong wet-minus-dry differences in all five modes, including reduced input level. Audition PRESENCE and verify the new GUI, modulation, spectrum, recall and CPU usage in the host. Advanced SPECTRAL standalone tests cover five sample rates (32–192 kHz), two signal levels, exact original-mode equality (including crossfades), opposite Balance/Contrast tonal changes, Detail attack/sustain contrast, Reveal and Smooth behaviour, every new control and mode-dependent relevance, exact zero-range/zero-amount transparency, response time changes, silence/reset, linked stereo and stable parameter/mode transitions. Spectrum tests verify rolling capture, overload recovery and measured boost/cut bins. Offline replay of the previous dry recording confirmed strong changes at both input levels, with some full-amount modes requiring OUT attenuation. Audition all five modes and verify controls, automation, MIDI Learn, sequencer targets, spectrum, recall and CPU in the host. Advanced TRANSIENT standalone checks at 32–192 kHz passed for exact original-mode sample equality including crossfades, all seven new control extremes and mode relevance, opposing Body/Tail response to steady and decaying material, neutral transparency, linked stereo, channel isolation, finite control sweeps and rolling peak capture with overload recovery. Offline replay of the dry recording at full ATTACK and SUSTAIN confirmed distinct processing in all five modes at two input levels; Body can exceed full scale on the unattenuated recording, so adjust OUT. Windows build, GUI, listening and CPU verification remain pending. Earlier TRANSIENT standalone tests cover five sample rates (32–192 kHz), two signal levels, positive and negative Attack/Sustain controls, distinct punch and tail emphasis, zero-control transparency, stereo linkage, channel isolation, silence/reset and parameter/mode transitions. Comparative v0.1.9 tests verified reduced onset gain motion and steady bass ripple, but a user recording exposed a remaining artifact from the sample-dependent headroom knee. In v0.1.10, offline replay of the bypassed portion of that recording at ATTACK and SUSTAIN both 100% confirms that the replacement slow reserve reduces normalized 6–12 kHz energy by about 12–13 dB and 12–20 kHz energy by about 27–28 dB compared with v0.1.9, bringing both close to the dry recording. Replay peaks remain below full scale. Standalone signed attack/sustain, neutral state and stereo tests also pass at all five test sample rates. Earlier standalone tests pass. Audition TRANSIENT with percussion, bass, instruments and full mixes; verify negative and positive sequencer modulation, both centre detents and preset recall. Advanced STEREO standalone checks at 32–192 kHz verify exact original-mode sample equality including crossfades, frequency-selective Focus peak/notch, Dynamic response to narrow/wide input, every new control and mode relevance, neutral transparency, linked mono sum, stable sweeps and measured vectorscope/correlation capture (including mono buses, silence and hidden-frame discard). Offline replay of the previous dry recording shows distinct processing; strong widening can exceed full scale, so adjust OUT. Windows build, GUI, listening and full-plugin CPU remain pending. Earlier STEREO standalone DSP checks at five sample rates (32–192 kHz) verify exact neutral transparency, up to fourfold full-band side amplitude, band selectivity, complete Full Band and Spatial narrowing at -100%, strongly audible generated side information from stereo-bus mono material, bass protection, balanced broadband spread, summed mono preservation, silence/reset and finite output through signed width, frequency and mode sweeps. Audition all six modes, test a mono bus and identical L/R material in a stereo bus, verify WIDTH centre detent, contextual visibility, the vectorscope and correlation, modulation and preset recall. PHASE standalone tests at five sample rates (32–192 kHz) and multiple input levels verify unity steady-tone magnitude with Rotation at full amount, up to 7.96 dB centred Contour enhancement, substantial transient waveform differences and stereo-side phase changes, exact neutral amount, mono-sum preservation in Stereo Phase, channel isolation in Rotation and Contour, silence/reset, frequency/mode sweeps and finite output. Pure sine tests show no measurable newly generated harmonic energy within the test tolerance. Audition all three modes with MIX fully wet, sweep FREQ, try both sustained and percussive material and adjust OUT when Contour increases peaks. Verify the sequencer targets, mode automation, MIDI Learn and recall. Advanced MAXIMIZE standalone checks at 32–192 kHz confirm exact original-mode equality including crossfades, all seven added controls and contextual relevance, ceiling compliance at full blend even during mode and parameter sweeps, linked stereo gain, mono support, neutral bypass, silence/reset, distinct hard clipping, Adaptive at zero ADAPT matching Clean, and measured rolling peak/GR capture with overflow recovery. Replay of the dry recording at full AMOUNT and -1 dBFS gave approximately 5.9 dB RMS gain for Adaptive and 9.4 dB for Hard Clip, both sample-ceiling compliant; Windows VST3 compilation, listening, GUI and full-plugin CPU verification remain pending. Earlier MAXIMIZE standalone checks at five sample rates (32–192 kHz) verify neutral bypass, up to 18 dB quiet-signal gain, ceiling compliance in each mode and during mode/control sweeps, strong RMS gain on real audio, linked stereo, mono support, silence/reset, stable clean limiting of 20–1000 Hz tones, and intentional Soft Clip harmonics. Replay of the dry section of the user recording at full AMOUNT and -1 dBFS ceiling gives approximately 6.0 dB, 3.9 dB and 9.4 dB RMS increase for Clean, Density and Soft Clip, respectively; all three meet the selected sample ceiling. Check heavy peaks and listen for onset changes, compare full-wet modes, verify the nine sequencer targets, peak/GR display, automation, recall, and test all ten engines together in the Windows host. Expanded PHASE standalone tests at five sample rates (32–192 kHz) check exact correspondence between analytical complex response and audio processing, pure allpass response, approximately 12 dB contour peak and deep notch, mono-to-side generation and stereo mono-sum preservation, signed integer/fractional alignment, stable control sweeps, and exact neutral bypass. Offline replay of the user recording at maximum Amount with default coloured settings measured approximately 5.7 dB, 9.3 dB and 4.7 dB RMS gain for Rotation, Contour and Dispersion, respectively; Stereo Phase generated substantial side energy and Alignment changed stereo timing while retaining channel magnitude. Confirm the contextual controls, response graph, selector/LED spacing, new modulation targets and audible results in the Windows host. Full-plugin CPU measurements and Windows build/listening verification for this version remain pending.
