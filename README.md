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

**Radiance** is a Windows x64 VST3 enhancement plugin by Dead Channel Audio. Version 0.1.30 includes eleven independently switchable engines that provide harmonic excitation, bass and air enhancement, tonal shaping, transient control, stereo and phase processing, loudness maximisation, and dedicated kick enhancement.

Use individual engines for subtle correction or combine them for more creative sound shaping. Three sequencers and an independent Gate provide rhythmic modulation and processing.

Credits: Many thanks to Artvera for the logo and background graphics.

## Requirements

- Windows x64.
- A 64-bit VST3 host, such as PHI.
- A writable folder alongside the VST3 for portable presets, sequences and settings.

## Usage

### Getting started

1. Insert Radiance on a track or bus.
2. Click an engine button to open its control page. Click its separate LED to enable or disable processing.
3. Select a MODE and gradually increase AMOUNT (or use the dedicated controls on TRANSIENT, STEREO and KICK).
4. Combine engines as needed. Use global MIX to blend the result and OUT to compensate for level changes.

All eleven engines can run simultaneously in a fixed order. KICK occupies the sixth left selector position. Selecting a control page does not change which engines are active. Each instance remembers its last FX page and KICK lower-row selection across editor closure and host project recall; sound presets and themes do not change those selections. Only controls relevant to the selected mode are displayed.

### Signal flow

```mermaid
flowchart TD
    IN[Audio input] --> GI["Input Gate position"] --> A["KICK → EXCITE → BASS → AIR → WARMTH → PRESENCE"]
    A --> B["SPECTRAL → TRANSIENT → STEREO → PHASE → MAXIMIZE"]
    B --> GE["Effect Gate position"] --> MIX[Global MIX] --> O[OUT] --> GO["Output Gate position"] --> OUTPUT[Audio output]
    IN -. Dry signal .-> MIX
```

The independent Gate can operate at one of the three indicated positions (Input, Effect or Output), or be switched off. With all engines and the Gate off, and OUT at 0 dB, audio passes through unchanged. Mode changes, enable transitions and continuous controls are smoothed. High settings can produce peaks above 0 dBFS; compensate with OUT where necessary.

### Engine guide

| Engine | Use it for | Display |
| --- | --- | --- |
| [EXCITE](#excite) | Harmonic detail and colour | Input / added spectrum |
| [BASS](#bass) | Low-end weight, impact and audibility | Input / added bass spectrum |
| [AIR](#air) | Openness and high-frequency detail | Input / added spectrum |
| [WARMTH](#warmth) | Analogue-inspired body and saturation | Input / added spectrum |
| [PRESENCE](#presence) | Definition, articulation and clarity | Input / added spectrum |
| [SPECTRAL](#spectral) | Adaptive tonal balance and contrast | Input / output spectrum |
| [TRANSIENT](#transient) | Attack, sustain and tail shaping | Input / output peak envelope |
| [STEREO](#stereo) | Width, focus and spatial spread | Vectorscope and correlation |
| [PHASE](#phase) | Phase rotation, contour and alignment | Analytical magnitude / phase |
| [MAXIMIZE](#maximize) | Loudness, limiting and clipping | Peaks and gain reduction |
| [KICK](#kick) | Tuned kick weight, decay, punch and click | Input / output spectrum and frequency finder |

### EXCITE

Adds harmonics to improve definition and brightness. Level-adaptive generation keeps the effect audible on quieter material.

| Mode | Description |
| --- | --- |
| Adaptive | Automatically balances even-rich body and restrained odd-rich attacks. |
| Balanced | Combines the original even and odd generators. |
| Even | DC-corrected rectifier-based even harmonics. |
| Odd | Peak-normalised odd harmonics. |
| Silk | Smooth, predominantly second-harmonic colour with controlled odd harmonics. |

| Control | Function |
| --- | --- |
| AMOUNT | 0–100%; blends the generated signal into the original. |
| FOCUS | 800 Hz–10 kHz; selects the processing region. |
| DRIVE | 0–100%; excitation strength and curve (50% neutral). |
| ORDER | 0–100%; emphasises higher harmonics, including fifth-order content in Odd. |
| TONE | −100% to 100%; darkens or brightens only the added signal. |
| DYN | −100% to 100%; favours body/decays when negative or attacks when positive. |

**Try:** Silk for smooth brightness, or Odd with higher ORDER for a stronger edge. The nonlinear processing is not oversampled.

*Original-mode settings:* DRIVE 50%; ORDER, TONE and DYN 0%.

### BASS

Enhances bass weight, attack or perceived low-frequency detail. FREQ determines the region of interest.

| Mode | Description |
| --- | --- |
| Bass Punch | Reinforces bass attacks with a modest sustained lift. |
| Dynamic Bass | Adds more bass at lower signal levels. |
| Harmonics | Generates upper bass harmonics for better audibility. |
| Resonant | Reinforces a band around FREQ. |
| Subharmonic | Tracks a lower octave from bass zero crossings; best on single notes. |
| Tight Bass | Strengthens upper bass and attacks while reducing deep rumble. |
| Virtual Bass | Generates smooth second/third harmonics for smaller speakers, with less deep added bass. |

| Control | Function |
| --- | --- |
| AMOUNT | 0–100%; enhancement depth. |
| FREQ | 30–240 Hz; selects the bass region. |
| SHAPE | −100% to 100%; broadens or focuses the filter. |
| LO CUT | OFF–120 Hz; removes deep frequencies from the added component only. |
| DYN | −100% to 100%; body/decay emphasis or attack emphasis. |
| RESP | 10–250 ms; slow detector speed (default 90 ms). |
| HARM | Harmonics / Virtual Bass: −100% to 100%; even/odd balance. |
| SUB | Subharmonic: 0–100%; source bass versus octave-down signal (50% original balance). |
| BODY | Resonant / Tight Bass: 0–100%; adds low-end weight. |

**Try:** Bass Punch on kicks, Tight Bass on muddy loops or Virtual Bass on material intended for small speakers. The added spectrum can include removed content; it shows magnitude, not sign.

*Original-mode settings:* SHAPE, DYN, HARM and BODY 0%; LO CUT OFF; RESP 90 ms; SUB 50%.

### AIR

Adds openness and high-frequency detail without necessarily boosting the whole upper spectrum.

| Mode | Description |
| --- | --- |
| Dynamic Brilliance | Adaptive lift based on existing high-frequency energy. |
| Focused Air | A peak centred on the selected upper band. |
| Harmonic Air | Generates upper harmonics and reinforces high-frequency detail. |
| Sibilance Guard | Adds openness while restraining added sibilance. |
| Spectral Lift | Broad high-frequency lift without harmonic generation. |

| Control | Function |
| --- | --- |
| AMOUNT | 0–100%; depth (0% neutral). |
| FREQ | 2–16 kHz; lower settings reach into the upper mids. |
| SHAPE | −100% to 100%; transition damping or focused peak width. |
| TONE | −100% to 100%; added-signal brightness. |
| DYN | −100% to 100%; body/decays or attacks. |
| RESP | 10–250 ms; detector and guard recovery (default 65 ms). |
| HARM | Harmonic Air: 0–100%; shelf lift versus generated harmonics. |
| GUARD | Dynamic Brilliance / Sibilance Guard: 0–100%; restrains added sibilance. |

**Try:** Sibilance Guard on bright vocals. It has inherent protection even at GUARD 0%, but restrains AIR's contribution rather than de-essing the original signal.

*Original-mode settings:* SHAPE, TONE, DYN and GUARD 0%; RESP 65 ms; HARM 50%.

### WARMTH

Adds low-mid body and analogue-inspired harmonic colour. These modes are not models of specific hardware.

| Mode | Description |
| --- | --- |
| Bloom | Adaptive body and decay enhancement with smooth mixed harmonics. |
| Console | Symmetric compression with adjustable harmonic balance. |
| Tape | Soft low-band compression, odd harmonics and gentle top-end softening. |
| Transformer | Broad resonant body and third-harmonic enrichment. |
| Tube | Asymmetric even-harmonic generation and low-mid body. |

| Control | Function |
| --- | --- |
| AMOUNT | 0–100%; depth (0% neutral). |
| FREQ | 150–2400 Hz; processing region (default 700 Hz). |
| DRIVE | Saturation intensity (50% neutral). |
| SHAPE | Broadens (negative) or focuses (positive) the filter. |
| TONE | Added-signal brightness; also adjusts Tape's high-frequency softening. |
| DYN | Body and decays (negative) or attacks (positive). |
| COMP | Tape / Bloom: added-signal compression (50% neutral). |
| BIAS | Console / Tube: even/odd balance (0% neutral; positive favours even). |
| BODY | Transformer: deep weight versus focused resonance (50% neutral). |

**Try:** Tube for body, Tape for softer high frequencies, or Bloom for smoother sustained sounds. The added spectrum includes any attenuation caused by Tape.

*Original-mode settings:* DRIVE, COMP and BODY 50%; SHAPE, TONE, DYN and BIAS 0%.

### PRESENCE

Improves upper-mid definition without having to brighten the entire signal.

| Mode | Description |
| --- | --- |
| Articulation | Reinforces consonants, plucks and drum attacks with sustained presence. |
| Clarity | Adapts upper-mid lift and lower-mid masking reduction to the signal. |
| Edge | Direct lift plus filtered second harmonics from about an octave below FREQ. |
| Focus | Narrow lift with adaptive restraint when the selected band is already prominent. |
| Forward | Broad, centred lift without harmonics or automatic dynamics at neutral DYN. |

| Control | Function |
| --- | --- |
| AMOUNT | 0–100%; depth (0% neutral). |
| FREQ | 800 Hz–6 kHz; centre frequency (default 2.5 kHz). |
| SHAPE | Broadens (negative) or focuses (positive) the filter. |
| TONE | Softens or brightens added content. |
| DYN | Body and decay (negative) or attacks (positive). |
| RESP | 10–250 ms; detector response (default 45 ms). Also affects Forward and Edge with nonzero DYN. |
| ATTACK | Articulation: transient enhancement. |
| MASK | Clarity: low-mid masking reduction; 0% keeps the adaptive lift without subtraction. The masking band follows FREQ at about 23% of its centre. |
| GUARD | Focus: restrains added lift when the centred band is already prominent. |
| HARM | Edge: direct lift versus second-harmonic enrichment. |

**Try:** Clarity for a crowded vocal or Articulation for percussion. Focus is useful when only a narrow frequency region needs attention.

*Original-mode settings:* SHAPE, TONE and DYN 0%; RESP 45 ms; ATTACK and MASK 50%.

### SPECTRAL

Uses six broad, adaptive frequency bands to rebalance the signal. Stereo-linked band gains preserve channel separation; the filter states themselves are independent.

| Mode | Description |
| --- | --- |
| Balance | Reduces dominant bands and lifts weaker bands. |
| Contrast | Exaggerates the existing tonal balance by boosting dominant bands and reducing weaker ones. |
| Detail | Follows each band's dynamics, reinforcing attacks and sustained upper-band detail. |
| Reveal | Upward-only enhancement of quieter active bands, avoiding near-empty bands. |
| Smooth | Downward-only restraint of dominant bands and excessive attacks. |

| Control | Function |
| --- | --- |
| AMOUNT | 0–100%; scales the wet contribution. |
| RESP | 10–250 ms; adaptation speed (default 70 ms). |
| RANGE | Maximum individual band correction; 100% original range, 0% no correction. |
| TILT | Favours lower-band gain when negative or upper-band gain when positive. |
| FOCUS | 60–14580 Hz; centre of the processing region. |
| WIDTH | Narrows processing around FOCUS; 100% includes all bands and makes FOCUS inactive. |
| LIFT | Balance / Reveal: upward gain. |
| CUT | Contrast / Smooth: downward gain. |
| ATTACK | Detail: per-band transient enhancement. |

The six bands are separated at approximately 120 Hz, 360 Hz, 1.08 kHz, 3.24 kHz and 9.72 kHz (adjusted for lower sample rates). WIDTH changes the weighting without moving these crossovers.

**Try:** Balance on uneven mixes, Reveal for buried detail or Smooth for excessive resonances. The INPUT/OUTPUT spectrum shows both boosts and cuts.

*Original-mode settings:* TILT 0%; WIDTH and RANGE 100%; contextual controls 50%.

### TRANSIENT

Shapes the attack, body and decay of sounds with two independent bipolar controls. The gain envelope is rounded to reduce harsh modulation, and stereo-linked detection preserves left/right balance without crossfeeding audio.

| Mode | Description |
| --- | --- |
| Body | Favours held sound over falling tails. |
| Classic | General-purpose broadband transient shaping. |
| Punch | Longer, low-mid-weighted onset detection for kicks and percussion. |
| Snap | High-mid onset detection for crisp articulation; applies broadband gain. |
| Tail | Peak-history detection favours falling tails over body. |

| Control | Function |
| --- | --- |
| ATTACK | −100% to 100%; softens or sharpens onsets. |
| SUSTAIN | −100% to 100%; tightens or extends body/decay. |
| SENS | 0–100%; relative onset sensitivity, not a fixed threshold (default 50%). |
| AT TIME | 8–100 ms; attack recognition duration (default 22 ms). |
| SU TIME | 15–250 ms; body detector recovery, varying by mode (default 45 ms). |
| SOFT | 0–100%; rounds gain transitions without low-pass filtering (default 0%). |
| FREQ | Punch / Snap: 150–4000 Hz; onset detector crossover (default 650 Hz). |
| DECAY | Tail: 60–600 ms; peak history duration (default 180 ms). |
| BODY | Body: 0–100%; preference for held sound over falling tails (default 50%). |

**Try:** Positive ATTACK and negative SUSTAIN for punch and separation, or the opposite for a softer, fuller sound. Both controls at 0% are neutral.

A slow programme-level headroom reserve scales strong positive gains to preserve attack/sustain contrast and reduce harshness on loud material. Quieter signals recover their full boost as it settles; negative-only shaping retains its direct reduction.

This is gain compensation, not limiting. There is no lookahead, and sudden peaks may exceed full scale. Use OUT to compensate. The original modes retain their response at the additional controls' defaults.

### STEREO

Adjusts existing left/right differences and, in Spatial mode, can generate new side information.

| Mode | Description |
| --- | --- |
| Dynamic | Adapts widening/narrowing to existing stereo activity. |
| Focus | Changes width around FREQ; Q sets the bandwidth. |
| Full Band | Entire stereo image; with LO CUT and GUARD off, 100% gives four times the side amplitude, and −100% gives mono. |
| High Band | Changes width mostly above FREQ. |
| Low Band | Changes width mostly below FREQ. |
| Spatial | Widens high-frequency content and generates decorrelated side audio from mid; negative WIDTH narrows the whole image. |

| Control | Function |
| --- | --- |
| WIDTH | −100% to 100%; narrow or widen (0% neutral, centre detent). |
| FREQ | 40–4000 Hz; crossover, Focus centre or Spatial bass protection. Hidden in Full Band and Dynamic. |
| LO CUT | OFF–600 Hz; high-pass filters only the width modification, preserving the original bass image (default OFF). |
| GUARD | 0–100%; restrains widening when side energy is already substantial (default 0%). |
| RESP | 10–250 ms; GUARD/Dynamic response (default 65 ms); inactive when neither detector is used. |
| Q | Focus: 0.35–4; higher values narrow the affected band (default 0.71). |
| SPREAD | Spatial: 0–100%; generated side amount (default 50%). |
| DIFF | Spatial: 0–100%; diffusion of generated side (default 50%). |
| TARGET | Dynamic: 0–100%; adaptive stereo reference (default 50%). |

SPREAD and DIFF act with positive WIDTH. All six modes modify only the side signal, preserving the summed mono signal before downstream processing. Spatial can create width from identical L/R audio in a stereo bus; a mono host bus remains unchanged.

**Try:** Low Band with negative WIDTH to centre bass, or Spatial to widen narrow sounds. Check the correlation meter and mono compatibility when widening heavily. GUARD cannot guarantee positive correlation.

Spatial uses a short internal side delay/diffusion without delaying the dry/mid path or adding reported latency. Original modes retain their sound at the additional controls' defaults.

### PHASE

Controls phase relationships, waveform shape and stereo timing. Unlike the other displays, its graph calculates the module's response rather than analysing the audio.

| Mode | Description |
| --- | --- |
| Alignment | Intentionally delays one stereo channel by up to 10 ms; not automatic alignment. |
| Contour | Phase-derived boost or cut using bipolar COLOUR; up to 12 dB boost or a deep notch. |
| Dispersion | Staggered allpass sections for wider phase and transient shaping. |
| Rotation | Cascaded second-order allpasses rotate the waveform around FREQ. |
| Stereo Phase | Rotates side and optionally generates frequency-selective side from mid, preserving mono sum. |

| Control | Function |
| --- | --- |
| AMOUNT | 0–100%; effect blend (default 0%). |
| FREQ | 40 Hz–6 kHz; affected frequency region. |
| Q | 0.25–4; bandwidth (default 0.65). |
| STAGES | 1–4; allpass stages, smoothly crossfaded between values (default 2). |
| COLOUR | −100% to 100%; phase-derived cancellation or emphasis (default 80%). |
| OFFSET | −10 to 10 ms; negative delays left, positive delays right (default 2 ms). Zero is neutral. |
| SPREAD | 0–100%; generated side in Stereo Phase (default 65%). |

**Pure phase rotation:** Set COLOUR to 0%, AMOUNT and global MIX fully wet, and STAGES to an integer for unity-magnitude Rotation. Dispersion also provides pure allpass processing at zero COLOUR and full AMOUNT/MIX, intentionally altering group delay.

**Stereo processing:** Stereo Phase can widen identical L/R signals on a stereo bus. Stereo Phase and Alignment bypass mono host buses. Alignment can cause cancellation when summed to mono, so audition the result.

There is no lookahead or reported plugin latency. Use fully wet MIX when auditioning phase manipulation, and trim OUT if colour or contour raises peaks.

### MAXIMIZE

The last engine in the enhancement chain. It provides linked sample-peak limiting, dynamic levelling and clipping.

| Mode | Description |
| --- | --- |
| Adaptive | Programme-dependent release, faster after sparse peaks and slower on dense material. |
| Clean | Immediate peak reduction with held, gradual recovery to minimise bass-cycle ripple. |
| Density | Smoothed programme levelling, adding more gain to quieter material. |
| Hard Clip | Sharply caps peaks for deliberate clipping and loudness. |
| Soft Clip | Continuous-slope clipping knee for rounded peaks and harmonic colour. |

| Control | Function |
| --- | --- |
| AMOUNT | 0–100%; 0–18 dB input drive (0% fades to neutral bypass). |
| CEILING | −18 to 0 dBFS; maximum module sample peak (default −1 dBFS). |
| REL | 10–600 ms; limiter release (default 150 ms). |
| HOLD | 0–120 ms; hold before recovery (default 30 ms). |
| KNEE | Soft Clip: 0–100%; smooth clipping knee width, 0% hard clips (default 50%). |
| DENS | Density: 0–100%; drive retained in sustained louder material (default 50%). |
| RESP | Density / Adaptive: 25–250 ms; programme detector and levelling response (default 100 ms). |
| ADAPT | Adaptive: 0–100%; release adaptation strength, 0% matches Clean (default 75%). |
| CLIP | Soft / Hard Clip: 0–100%; held limiter to chosen clip curve, not dry/wet (default 100%). Both paths obey CEILING. |

REL and HOLD also control the limiter portion of the CLIP blend. All modes use stereo-linked gain. The original modes retain their response at the additional controls' defaults.

> **Ceiling:** All five modes respect the selected sample ceiling with MAXIMIZE enabled, nonzero AMOUNT, the enable fade complete, MIX fully wet and OUT at 0 dB. This is not a true-peak mastering limiter: global MIX, OUT, bypass/fades and later host processing can raise peaks above the ceiling.

**Try:** Start with modest AMOUNT and use Clean for transparent peak control or Density for levelling. Short HOLD/REL may increase bass-cycle modulation; heavy reduction may alter attacks. Clipping intentionally adds distortion and may alias because it is not oversampled.

### KICK

Shapes isolated kick drums and samples before the other enhancement engines. Shape, Tone and Enhance run in series and share the KICK power LED. Their neutral factory settings leave the input unchanged. Shape and FIND are always accessible; the ENHANCE/TONE button switches only the lower row.

**Shape**

| Control | Function |
| --- | --- |
| FREQ | 25–150 Hz; tuned reinforcement frequency (default 55 Hz). |
| SUB | 0–100%; adds input-driven low-frequency resonance at FREQ, not a free-running oscillator. |
| TAIL | −100% to 100%; negative shortens the low-frequency decay, positive extends it using a longer-decaying tuned resonator. |
| DEBOOM | 0–100%; reduces low-mid boom with extra emphasis during decay. |
| THUMP | 0–100%; reinforces low-frequency punch during onset. |
| CLICK | 0–100%; enhances the high-frequency onset. |

**FIND:** Play an isolated kick and click FIND to estimate the fundamental. The detector favours the more periodic decay after the pitch sweep and requires two consistent measurement windows. The note readout shows the musical note nearest the base FREQ. If no stable estimate is found within five seconds, TRY AGAIN appears, retaining the current frequency. Manual tuning is always available.

**Try:** Set FREQ to the kick's fundamental, raise SUB and THUMP for weight and punch, use negative TAIL to tighten decay or positive TAIL to reinforce it, and use DEBOOM to reduce excess low-mid energy. Add CLICK if the attack needs definition. Trim OUT if strong settings raise peaks. Shape has no internal clipper or free-running oscillator.

**Tone**

| Control | Function |
| --- | --- |
| LO CUT | OFF–120 Hz; removes low-frequency rumble with a second-order high-pass. OFF is transparent. |
| LOW | −12 to 12 dB; broad low shelf around 110 Hz. |
| MID | −12 to 12 dB; broad bell around 420 Hz for body and boxiness. |
| AIR | −12 to 12 dB; broad high shelf around 3.5 kHz. |
| DEPTH | 0–100%; adds an input-driven upper bass harmonic tuned by FREQ for body and translation on smaller speakers, rather than duplicating SUB. |
| HEAT | 0–100%; rounded, level-compensated saturation for density and harmonic colour. |

**Try:** Use LO CUT conservatively to keep the fundamental intact, adjust LOW/MID/AIR for tonal balance, then add DEPTH or HEAT to taste. HEAT intentionally introduces harmonics; processing is not oversampled. All three tone EQ controls are neutral at 0 dB and the others at OFF or 0%. Tone at neutral preserves the original Shape result exactly.

**Enhance**

| Control | Function |
| --- | --- |
| PRESSURE | 0–100%; independent linked low, mid and high-band compression with moderate makeup, using complementary splits around 130 Hz and 2.2 kHz. |
| COMP | 0–100%; linked broadband compression with makeup for more consistent kick levels. |
| PUNCH | 0–100%; emphasises the onset using fast and slow linked envelopes. |
| CLIP | 0–100%; progressively lowers the soft-knee sample-peak clipping threshold; fades into clipping near OFF. |
| WIDTH | −100% to 100%; negative narrows the whole image to mono at −100%, positive widens existing upper-band side energy while protecting low frequencies. Mono input does not acquire artificial stereo. |
| MIX | 0–100%; blends the entire KICK stage with its input before Shape. Defaults to 100%; 0% is dry, independent of global MIX. |

**Try:** Raise PRESSURE for band-specific density, COMP for overall consistency, PUNCH to restore attack, and CLIP to round off peaks. Reduce WIDTH for centred kicks or increase it for stereo upper-frequency detail. Blend with the local MIX. CLIP is intentional non-oversampled peak shaping, not a true-peak limiter; subsequent stages and parallel mixing may raise peaks.

All eighteen knobs use the compact SQ ATT/REL dimensions, with six controls per row. Shape remains visible while the lower row switches between Tone and Enhance. Both rows process regardless of which is displayed. The input/output spectrum compares the entire locally mixed KICK stage; FIND analyses the input before Shape. All eighteen knobs support sequencer assignment, host automation and MIDI Learn.

### Understanding the displays

Each display describes its own engine, including any processing applied by earlier engines or the Input Gate but excluding later engines, downstream Gate positions, global MIX and OUT.

| Display | What it shows | Range / analysis |
| --- | --- | --- |
| EXCITE | INPUT and generated ADDED signal, including overlapping source frequencies | 1024-point FFT |
| BASS | INPUT and ADDED; magnitude of both added and removed content | 10 Hz–2 kHz; 8192–32768 samples, about 6 Hz resolution at 44.1–192 kHz |
| AIR | INPUT and ADDED | 500 Hz–20 kHz; 1024 samples |
| WARMTH | INPUT and ADDED, including Tape attenuation | 30 Hz–10 kHz; 4096–16384 samples |
| PRESENCE | INPUT and ADDED | 100 Hz–16 kHz; 2048–8192 samples |
| SPECTRAL | Actual INPUT and OUTPUT, including boosts and cuts | 20 Hz–20 kHz; 8192–32768 samples |
| TRANSIENT | Measured input and output peak envelopes | Approximately 1.28 seconds, 5 ms peak capture |
| STEREO | Measured input/output vectorscope and correlation | Shared automatic scale; correlation over approximately 40–50 ms |
| PHASE | Calculated magnitude, wrapped phase and generated side in Stereo Phase | dB and degrees; follows effective sequenced settings during processing |
| MAXIMIZE | Measured input/output peaks and gain reduction | Approximately 1.28 seconds, 5 ms capture; graph down to −36 dB, numerical reading may go lower |
| KICK | Measured INPUT and OUTPUT, base-frequency marker and note readout | 20 Hz–20 kHz; 8192–32768 samples; FIND analyses isolated input on request |

Spectrum analysers use Hann windows and editor-thread FFTs, limited by sample rate. Stereo FFT powers are averaged so out-of-phase content does not disappear. The longer analysis windows retain frequency resolution while overlapping capture keeps the displays responsive (BASS updates up to 30 times per second, with time-based peak decay of approximately 120 dB/s).

- **Vectorscope:** vertical is mid (mono), horizontal is side. Correlation of 1 indicates in-phase channels, 0 no linear correlation, −1 opposite polarity. Silence or an inactive channel displays dashes.
- **PHASE:** a dim vertical marker identifies each ±180° phase wrap. At long Alignment offsets, the plot shows the range within each pixel rather than unresolved individual cycles; the response represents the delayed channel. When inactive, the graph previews the controls; stereo-only modes identify mono buses.
- **MAXIMIZE:** gain reduction is measured relative to requested drive, including levelling, limiting and clipping; the strongest reduction per capture interval is displayed.

Displays capture or calculate data only while their page is visible. EXCITE shows IDLE when audio stops. These are local engine measurements or responses, not the final plugin output.

### Sequencers, Gate and automation

Radiance includes the shared Template v0.1.80 controls.

| Feature | Operation |
| --- | --- |
| Three sequencers | Assign the engine knobs listed above to sequencer targets for rhythmic modulation. Bipolar controls can be modulated in either direction. |
| Gate | Independent audio gate; processes the signal even when all eleven engines are disabled. |
| Host automation / MIDI Learn | Control engine parameters from the host or MIDI hardware. Contextual knobs remain associated with their respective modes. All TRANSIENT, STEREO, PHASE, MAXIMIZE and KICK knobs and relevant mode selections support automation/MIDI Learn. |
| Global MIX / OUT | Blend dry/processed sound and adjust final output level. |
| Preset browser | Save and recall sound settings and independent engine enable states. |

Dropdowns are alphabetical, including engine modes and sequencer waveforms. Stored indices are unchanged. MIDI CC mappings are saved only in the individual host project state, not in sound presets or global settings.

### Themes and display colours

Open the Theme Editor using the gear button. The display palette is independent of the knob, panel and sequencer colours:

| Theme entry | Affects |
| --- | --- |
| Display background, outline, grid, text / scales | All eleven displays |
| Display input | Input traces, legends, levels and correlation |
| Display added signal | EXCITE, BASS, AIR, WARMTH and PRESENCE |
| Display output | SPECTRAL, TRANSIENT, STEREO, MAXIMIZE and KICK |
| Display phase magnitude, phase angle, generated side | PHASE curves and wrap markers |
| Display gain reduction | MAXIMIZE trace, caption and readout |
| Main effect LEDs | Enabled colour, ring and glow of all eleven engine buttons; independent of other LEDs |

The factory palette uses teal and gold traces and amber engine LEDs. Edit colours using the picker or hex input; reset, copy/paste, Save, Save As, Load and Save Default work as with the other theme entries.

Theme handling follows the shared Simulant / Template implementation. Component colours, the THEME knob position and Hide Bar are a single global theme for Radiance, not per-instance or project settings. Changing or loading a theme updates all open Radiance instances; newly opened instances inherit it. The complete last-used theme is saved automatically in `Radiance_Data/Settings/ActiveTheme.xml` and restored when the host restarts. Named themes are not overwritten by live edits; use Save or Save As to update them explicitly. Save Default writes `Theme.xml`, which is used when no valid active snapshot exists.

Older themes use factory values for missing colours, 50% for a missing THEME knob position and a visible bar when Hide Bar is missing. Save the theme to include all fields. Theme changes affect appearance only, not audio, DAW project state, sound presets or sequencer targets. GUI zoom remains independent and is available through the shared Template controls.

### Portable data and performance

Radiance stores its portable data in `Radiance_Data` alongside the plugin.

| Item | Description |
| --- | --- |
| `.radiancepreset` | Sound presets |
| `.radianceseq` | User sequences |
| `RadianceParameters` | Radiance host-state tag |
| MIDI CC assignments | Individual host project state only |
| `Settings/ActiveTheme.xml` | Complete globally active theme, including THEME and Hide Bar |

Template presets are deliberately separate from Radiance presets.

Disabled engines skip sample-level DSP once their fades complete. Neutral settings also skip unnecessary processing; unused mode paths and coefficient calculations are avoided. SPECTRAL and the MAXIMIZE programme detectors update targets at approximately 3 kHz and smooth the results.

Display FFTs run on the editor thread, while rolling peak and vectorscope captures use preallocated queues. WARMTH through MAXIMIZE and KICK require no oversampling, audio-thread FFT or heap allocation, extra lookahead or reported latency. KICK uses cached control-rate filter tuning and reports up to two seconds of resonance tail while enabled.

## Build

### Prerequisites

- Visual Studio Community 2026 with the C++ desktop workload.
- CMake 4.5.1 in `_Projects\_Tools\cmake\_4.5.1`.
- JUCE 9.0.4 in `_Projects\_Tools\JUCE_9.0.4`.

Place the Radiance project folder alongside `_Projects\_Tools`, then double-click **`- Build.bat`**.

The script closes PHI if running, configures a Windows x64 Release VST3 build, writes `Results.log` and places the portable binary in `dist\Radiance.vst3`. It does not install the plugin.

To replace the artwork, update `Resources/logo.png` and `Resources/background.png` in place and rebuild. The two numbered README screenshot references are reserved for the supplied artwork.

## Testing

### Host checks

- Build, scan in PHI or another VST3 host and confirm Radiance appears under its own identity.
- With Gate off, all engines off and OUT at 0 dB, confirm transparent audio.
- Verify mode changes, LED independence, contextual controls, tooltips, selector spacing and the single-name information strip.
- Test preset and project recall, all three sequencer banks, host automation, MIDI Learn, the independent Gate, theme colours and GUI zoom.
- Change the THEME knob, Hide Bar and colours; open a second instance, load a named theme, recall a sound preset and restart PHI. Both instances should retain the same complete last-used theme, independently of presets and project recall.
- Confirm displays follow the selected module, stop capturing while hidden and recover correctly after reopening.
- Test silence, mono/stereo input, quiet/loud material and control sweeps. Check headroom and CPU with all eleven engines enabled.

### Engine checks

| Engine | Test and expected result |
| --- | --- |
| EXCITE | Compare all five modes and sweep FOCUS/DRIVE on quiet and loud material; audible, distinct harmonic colour. Check the added spectrum and neutral AMOUNT. |
| BASS | Use tones, single bass notes, drums and complex input. Confirm band selectivity, octave tracking, contextual controls and neutral bypass. |
| AIR | Audition all five modes; compare upper-band lift, harmonic generation and guard action without cutting dry sibilance. |
| WARMTH | Check low-mid selectivity, compression, bias and body controls; verify the spectrum measures actual added content. |
| PRESENCE | Check masking reduction, centre-frequency changes, attack/decay contrast and mode-specific controls. |
| SPECTRAL | Compare opposite Balance/Contrast responses, Reveal lift, Smooth restraint and Detail attacks; zero RANGE or AMOUNT should be transparent. |
| TRANSIENT | Use drums, bass and sustained sounds; check signed ATTACK/SUSTAIN, Body/Tail distinction, softened envelopes, centre detents and rolling peak display. |
| STEREO | Test identical L/R input, narrow/wide stereo and a mono bus. Verify side generation, mono-sum preservation, frequency focus, correlation and neutral width. |
| PHASE | Audition all five modes fully wet; verify pure allpass rotation, contour boost/notch, side generation, signed alignment and analytical response. |
| MAXIMIZE | Check every mode and CLIP blend at full wet and OUT 0 dB; confirm sample-ceiling compliance, gain reduction, stereo linkage and neutral amount. |
| KICK | Use isolated kick samples; try FIND and manual FREQ, both signs of TAIL, SUB, DEBOOM, THUMP and CLICK. Check the six Tone controls, neutral Tone preserving Shape, low-cut and EQ response, DEPTH harmonics and HEAT saturation. Check PRESSURE, COMP, PUNCH, CLIP and both signs of WIDTH; test local MIX at 0%, 50% and 100%. Compare input/output spectrum and check mono/stereo response, switching the lower row and restoring the selected FX page across editor reopen and host recall. |

### Validation status

The supplied development validation includes standalone DSP tests at multiple input levels and sample rates from 32–192 kHz, covering neutral settings, mode differences, parameter extremes, silence/reset, stable transitions and channel behaviour. Additional checks covered measured display captures and overflow recovery, original-mode equivalence at neutral expanded-control settings, and offline audio replay.

Strong enhancement settings can exceed full scale; replay tests confirmed that OUT trim may be needed. MAXIMIZE met its sample ceiling under the full-wet test conditions. PHASE tests confirmed correspondence between the analytical response and audio processing, and TRANSIENT tests verified reduced high-frequency artifacts with its slow headroom reserve.

KICK standalone tests at 32–192 kHz verified exact zero-shaping transparency, distinct control effects, frequency selectivity, linked stereo and channel isolation, stable parameter sweeps, silence/reset, measured input/output spectrum capture and decaying-tone estimates. Pitch-sweep testing at 48 kHz confirmed the detector can favour the stable tail after the initial sweep. Tone tests at the same five sample rates passed for exact neutral transparency, low-cut/EQ response, distinct DEPTH and HEAT harmonics, channel isolation, mono/stereo linkage, silence/reset and combined parameter sweeps. The exact shared-theme store and complete 53-role XML round-trip, active/default precedence, disk polling, named-theme isolation and legacy fallback were checked with local JUCE stand-ins. Enhance standalone tests at the same five sample rates passed for exact neutral Shape/Tone preservation, multiband and broadband dynamics, onset emphasis, clip ceiling and smooth OFF transition, width mono compatibility, local MIX endpoints, linked mono/stereo response, finite sweeps and silence/reset. Source checks confirmed host-only page persistence, stable existing target indices and byte-identical shared theme and previous DSP headers. Windows VST3 compilation, host/editor recall testing, GUI/listening verification and full-plugin CPU measurements remain pending.

See [Changelog.md](Changelog.md) for development history.
