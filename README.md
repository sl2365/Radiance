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

**Radiance** is a Windows x64 VST3 enhancement plugin by Dead Channel Audio. It includes twelve independently switchable engines that provide harmonic excitation, bass and air enhancement, tonal shaping, transient control, stereo and phase processing, loudness maximisation, and dedicated kick and drum enhancement.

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
3. Select a MODE and gradually increase AMOUNT (or use the dedicated controls on TRANSIENT, STEREO, KICK and DRUMS).
4. Combine engines as needed. Use global MIX to blend the result and OUT to compensate for level changes.

All twelve engines can run simultaneously in a fixed order. KICK and DRUMS occupy the sixth left and right selector positions. Selecting a control page does not change which engines are active. Each instance remembers its last FX page and KICK lower-row selection across editor closure and host project recall; sound presets and themes do not change those selections. Only controls relevant to the selected mode are displayed.

### Signal flow

```mermaid
flowchart TD
    IN[Audio input] --> GI["Input Gate position"] --> A["KICK → DRUMS → EXCITE → BASS → AIR → WARMTH → PRESENCE"]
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
| [DRUMS](#drums) | Frequency-selective percussion attack, body and tail shaping | Input / output peak envelope |

### EXCITE

Adds harmonics to improve definition and brightness. Level-adaptive generation keeps the effect audible on quieter material.

| Mode | Description |
| --- | --- |
| Adaptive | Automatically balances even-rich body and restrained odd-rich attacks. |
| Balanced | Combines the original even and odd generators. |
| Even | DC-corrected rectifier-based even harmonics. |
| Odd | Peak-normalised odd harmonics. |
| Selective | Generates independently adjustable second-, third- and fourth-order harmonics from a selected source band. |
| Silk | Smooth, predominantly second-harmonic colour with controlled odd harmonics. |

| Control | Function |
| --- | --- |
| AMOUNT | 0–100%; blends the generated signal into the original. |
| FOCUS | 800 Hz–10 kHz; selects the processing region in the original modes. |
| DRIVE | 0–100%; excitation strength and curve (50% neutral). In Selective, changes the generated harmonic level. |
| ORDER | 0–100%; emphasises higher harmonics in the original modes, including fifth-order content in Odd. |
| FREQ | Selective: 80–4000 Hz; centre of the source band (default 1000 Hz). |
| WIDTH | Selective: 0.5–3 octaves; nominal source band width (default 1.5 octaves). The cascaded filters concentrate excitation. |
| 2ND | Selective: 0–100%; second-order harmonic level (default 50%). |
| 3RD | Selective: 0–100%; third-order harmonic level (default 0%). |
| 4TH | Selective: 0–100%; fourth-order harmonic level (default 0%). |
| TONE | −100% to 100%; darkens or brightens only the added signal. |
| DYN | −100% to 100%; favours body/decays when negative or attacks when positive. |
| OS | Off, 2x or 4x; optional oversampling of the generated harmonic signal in every mode. Off retains the original processing. |

**Try:** Silk for smooth brightness, or Odd with higher ORDER for a stronger edge. In Selective, tune FREQ to the source region, adjust WIDTH to isolate it, then raise 2ND, 3RD or 4TH independently. The generated content is added to the unfiltered original; all three harmonic levels at zero give no added signal.

Selective uses level-tracked polynomial excitation. Higher orders are tapered as their nominal centre approaches Nyquist. OS 2x/4x runs the harmonic generator at a higher sample rate with interpolation and anti-alias filtering. It reduces, but cannot eliminate, aliasing and adds CPU cost. Only generated harmonics pass through causal minimum-phase filters, which may slightly change their timing and colour relative to dry audio; the dry signal and host latency are unchanged. Quality changes crossfade during playback without resetting the audio device. OS is saved with sound/host state, not a sequencer, automation or MIDI Learn target.

*Original-mode settings:* DRIVE 50%; ORDER, TONE and DYN 0%.

### BASS

Enhances bass weight, attack or perceived low-frequency detail, and can transform the selected low band. FREQ determines the region of interest unless CROSS overrides it. The two radio buttons select PROCESS or MANAGE controls below the common top row. MIX and COMP are available in both sections; switching sections does not change the sound.

| Mode | Description |
| --- | --- |
| Bass Dynamics | Stereo-linked low-band dynamics with DYN controlling onset emphasis. |
| Bass Punch | Reinforces bass attacks with a modest sustained lift. |
| Dynamic Bass | Adds more bass at lower signal levels. |
| Harmonics | Generates upper bass harmonics for better audibility. |
| Octave Up | Blends the isolated low-frequency component towards a smooth octave-up harmonic. |
| Resonant | Reinforces a band around FREQ. |
| Resonant Cut | Resonant high-pass shaping; AMOUNT blends towards the filtered signal and SHAPE adjusts resonance. |
| Saturation | Progressive soft saturation of the low-band component. |
| Subharmonic | Tracks a lower octave from bass zero crossings; best on single notes. |
| Synthesis | Input-envelope-controlled sine reinforcement at FREQ; especially useful for percussion. |
| Tight Bass | Strengthens upper bass and attacks while reducing deep rumble. |
| Virtual Bass | Generates smooth second/third harmonics for smaller speakers, with less deep added bass. |
| Wavefold | More aggressive folding of the low-frequency component for sound design. |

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
| DRIVE | Saturation / Octave Up / Synthesis / Wavefold: 0–100%; sets the strength of the transformation (default 50%). |
| SOFT | 0–100%; smooths the added correction and, in Synthesis, slows envelope response (default 0%). |
| OS | Off, 2x or 4x; optional oversampling for Harmonics, Virtual Bass, Saturation, Octave Up and Wavefold. Other modes automatically use base-rate processing. |
| MIX | 0–100%; local dry/wet blend of the entire BASS stage (default 100%). |
| COMP | 0–100%; independent stereo-linked low-band compression in every mode; RESP sets detector/recovery speed. |
| CROSS | FOLLOW (0) or up to 400 Hz; overrides the working bass-band frequency. In Synthesis, FREQ still sets oscillator pitch. |
| SHELF | −12 to 12 dB; low-band cut or boost. |
| CLARITY | 0–100%; reduces low-mid buildup above the chosen bass band. |
| MONO | Progressively centres low-frequency side content without changing the mid signal. |
| MID | Restricts generated enhancement and tone/dynamics corrections to the mid channel, retaining the original side signal. |
| SOLO | Auditions the resulting low band; turn off for normal playback. |
| RUMBLE | Two-pole 30 Hz high-pass to remove extreme lows. |

The independent management controls operate with AMOUNT at zero and stay active when PROCESS is selected. BASS power and MIX affect the complete stage. The bass-band filters have overlapping, gradual slopes rather than brick-wall separation.

**Try:** Bass Punch on kicks, Tight Bass on muddy loops or Virtual Bass on material intended for small speakers. Try Synthesis on isolated kicks with FREQ tuned to the desired fundamental, Saturation for warmth, or Wavefold for exaggerated colour. Octave Up is waveshaping, not general-purpose pitch shifting. Synthesis follows the input level and uses a fixed oscillator frequency, not note tracking. Enhancement modes retain the dry upper band, but nonlinear corrections may contain upper harmonics and intermodulation. Management controls such as SOLO and RUMBLE may change the complete signal. OS is off by default and preserves the original processing exactly. In supported modes it processes only the added correction at a higher sample rate, reducing aliasing at increased CPU cost. Minimum-phase filters can slightly change the timing and colour of that correction, but dry audio and host latency remain unchanged. Quality changes crossfade during playback; the original bass tracker stays warm and the independent MANAGE section, MID, MONO and MIX retain their existing behaviour. The saved OS choice is dimmed in unsupported modes and restored when a supported mode is selected. OS is not a sequencer, automation or MIDI Learn target. Use OUT trim if needed. The added spectrum can include removed content; it shows magnitude, not sign.

*Original-mode settings:* SHAPE, DYN, HARM and BODY 0%; LO CUT OFF; RESP 90 ms; SUB 50%; MIX 100%. DRIVE and SOFT are inactive in the original seven modes. COMP, SHELF and CLARITY default to zero, CROSS follows FREQ, and all management switches default to off.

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
| OS | Off, 2x or 4x; optional oversampling of the Harmonic Air nonlinear generator. Other modes automatically use base-rate processing. |

OS is Off by default. In Harmonic Air, it oversamples only the level-tracked quadratic generator; the source band, generated-signal filter, shelf, dynamics, tone and dry signal remain at their original rate. Quality changes crossfade during playback without adding host latency. The filters may slightly change the generated harmonics’ phase and level, and oversampling increases CPU cost. The OS radio selector appears to the right of HARM in Harmonic Air only; its saved choice is restored when returning to this mode. OS is not a sequencer, automation or MIDI Learn target.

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
| OS | Off, 2x or 4x; optional oversampling of nonlinear curves in every WARMTH mode. |

Use the OS radio selector to the right of the mode-specific knob. Off is the default. It oversamples the nonlinear curve outputs while retaining the original low/band filter, linear body and resonance, level detectors, tape darkening, tone and dry path at the host rate. Quality changes crossfade during playback without additional host latency. Oversampling reduces aliasing, may slightly change the generated signal’s phase and level, and increases CPU cost. OS is saved with sound and host state, not a sequencer, automation or MIDI Learn target.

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
| OS | Off, 2x or 4x; oversamples the Edge harmonic generator only. |

OS appears to the right of HARM in Edge mode, and is hidden in other modes without losing its saved setting. Off retains the original processing; 2x and 4x reduce aliasing at additional CPU cost. Quality changes crossfade without additional host latency. Source/output filtering, direct presence lift, dynamics and dry signal remain at the host rate. OS is not a sequencer, automation or MIDI Learn target.

**Try:** Clarity for a crowded vocal or Articulation for percussion. Focus is useful when only a narrow frequency region needs attention.

*Original-mode settings:* SHAPE, TONE and DYN 0%; RESP 45 ms; ATTACK and MASK 50%.

### SPECTRAL

Uses six broad, adaptive frequency bands to rebalance the signal. Stereo-linked band gains preserve channel separation; the filter states themselves are independent.

| Mode | Description |
| --- | --- |
| Balance | Reduces dominant bands and lifts weaker bands. |
| Contrast | Exaggerates the existing tonal balance by boosting dominant bands and reducing weaker ones. |
| Detail | Follows each band's dynamics, reinforcing attacks and sustained upper-band detail. |
| Dynamics | Independent bipolar attack and sustain shaping in each of the six bands. |
| Resonance | Reduces broad peaks that dominate neighbouring bands rather than comparing every band with the global average. |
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
| CUT | Contrast / Smooth / Resonance: downward gain. |
| ATTACK | Detail: per-band transient enhancement (0–100%). Dynamics: signed onset shaping (−100% to 100%, default 50%). |
| SUSTAIN | Dynamics: signed body and decay shaping (−100% to 100%, default 0%). |
| SENS | Resonance: 0–100%; sensitivity to local band prominence (default 50%). |
| FLOOR | OFF or approximately −90 to −24 dB; the per-band mean-absolute level below which upward correction is suppressed. Above the threshold, upward correction returns smoothly. No effect on downward corrections (default OFF). |

The six bands are separated at approximately 120 Hz, 360 Hz, 1.08 kHz, 3.24 kHz and 9.72 kHz (adjusted for lower sample rates). WIDTH changes the weighting without moving these crossovers.

**Try:** Balance on uneven mixes, Reveal for buried detail or Smooth for broad tonal restraint. Resonance targets prominent broad bands relative to their neighbours; it is not a narrow-band resonance remover. Dynamics can tighten tails or soften/reinforce onsets within the FOCUS/WIDTH region. Use FLOOR to avoid boosting very quiet material. The INPUT/OUTPUT spectrum shows both boosts and cuts.

*Original-mode settings:* TILT 0%; WIDTH and RANGE 100%; contextual controls 50%.

### TRANSIENT

Shapes the attack, body and decay of sounds with independent bipolar controls, including separate low/high-band shaping in Multiband. The gain envelope is rounded to reduce harsh modulation, and stereo-linked detection preserves left/right balance without crossfeeding audio.

| Mode | Description |
| --- | --- |
| Adaptive | Adjusts onset sensitivity and recovery to programme activity. |
| Body | Favours held sound over falling tails. |
| Classic | General-purpose broadband transient shaping. |
| Multiband | Complementary low/high split, with independent stereo-linked attack and sustain shaping for each band. |
| Punch | Longer, low-mid-weighted onset detection for kicks and percussion. |
| Snap | High-mid onset detection for crisp articulation; applies broadband gain. |
| Tail | Peak-history detection favours falling tails over body. |

| Control | Function |
| --- | --- |
| ATTACK | −100% to 100%; softens or sharpens onsets. Controls the low band in Multiband. |
| SUSTAIN | −100% to 100%; tightens or extends body/decay. Controls the low band in Multiband. |
| SENS | 0–100%; relative onset sensitivity, not a fixed threshold (default 50%). |
| AT TIME | 8–100 ms; attack recognition duration (default 22 ms). |
| SU TIME | 15–250 ms; body detector recovery, varying by mode (default 45 ms). |
| SOFT | 0–100%; rounds gain transitions without low-pass filtering (default 0%). |
| FREQ | 150–4000 Hz; detector crossover in Punch/Snap, audio crossover in Multiband (default 650 Hz). |
| DECAY | Tail: 60–600 ms; peak history duration (default 180 ms). |
| BODY | Body: 0–100%; preference for held sound over falling tails (default 50%). |
| HI ATT | Multiband: −100% to 100%; independent high-band attack (default 0%). |
| HI SUS | Multiband: −100% to 100%; independent high-band sustain (default 0%). |
| AUDITION | All, Attack or Sustain. Complementary detected onset/body masks isolate portions of the shaped signal, even at neutral shaping; this is not source separation. Select All for ordinary processing. |

**Try:** Positive ATTACK and negative SUSTAIN for punch and separation, or the opposite for a softer, fuller sound. All shaping controls at 0% with AUDITION set to All are neutral.

A stronger onset detector and wider attack/sustain boost range make shaping more pronounced in every mode. A slow programme-level headroom reserve retains more of the intended boost at normal levels and increases compensation near full scale; negative-only shaping retains its direct reduction.

This is gain compensation, not limiting. There is no lookahead, and sudden peaks may exceed full scale. Use OUT to compensate. The two-stage rounded gain envelope and detector peak holds are retained to avoid waveform-level limiting.

### STEREO

Adjusts existing left/right differences and creates artificial stereo from mono material in Spatial, Haas and Decorrelation modes.

| Mode | Description |
| --- | --- |
| Decorrelation | Creates complementary side audio using two short allpass networks; DIFF controls their diffusion. |
| Dual Band | Independent bipolar low- and high-band width around FREQ; WIDTH controls highs, LO WIDTH controls lows. |
| Dynamic | Adapts widening/narrowing to existing stereo activity. |
| Focus | Changes width around FREQ; Q sets the bandwidth. |
| Full Band | Entire stereo image; with LO CUT and GUARD off, 100% gives four times the side amplitude, and −100% gives mono. |
| Haas | Creates complementary stereo with an adjustable short delay; SPREAD controls the generated side level. |
| High Band | Changes width mostly above FREQ. |
| Low Band | Changes width mostly below FREQ. |
| Spatial | Widens high-frequency content and generates decorrelated side audio from mid; negative WIDTH narrows the whole image. |

| Control | Function |
| --- | --- |
| WIDTH | −100% to 100%; narrow or widen (0% neutral, centre detent). |
| FREQ | 40–4000 Hz; crossover, Focus centre or bass protection for artificial stereo. Hidden in Full Band and Dynamic. |
| LO CUT | OFF–600 Hz; high-pass filters only the width modification, preserving the original bass image (default OFF). |
| GUARD | 0–100%; restrains widening when side energy is already substantial (default 0%). |
| RESP | 10–250 ms; GUARD/Dynamic response (default 65 ms); inactive when neither detector is used. |
| Q | Focus: 0.35–4; higher values narrow the affected band (default 0.71). |
| SPREAD | Spatial, Haas and Decorrelation: 0–100%; generated side amount (default 50%). |
| DIFF | Spatial and Decorrelation: 0–100%; diffusion of generated side (default 50%). |
| TARGET | Dynamic: 0–100%; adaptive stereo reference (default 50%). |
| DELAY | Haas: 0.2–20 ms; complementary side delay (default 8 ms). |
| LO WIDTH | Dual Band: −100% to 100%; independently adjusts low-band width (default 0%). |

SPREAD, DIFF and DELAY act with positive WIDTH in the relevant artificial stereo modes. All nine modes modify only the side signal, preserving the summed mono signal before downstream processing. Spatial, Haas and Decorrelation can create width from identical L/R audio in a stereo bus; a mono host bus remains unchanged. Dual Band with both widths at −100%, GUARD and LO CUT off, gives mono.

**Try:** Low Band with negative WIDTH to centre bass, or Spatial to widen narrow sounds. Check the correlation meter and mono compatibility when widening heavily. GUARD cannot guarantee positive correlation.

Spatial, Haas and Decorrelation use internal delays or diffusion without delaying the dry/mid path or adding reported latency. Haas is a complementary side-only implementation, rather than delaying one entire channel. Each stereo channel may have differing frequency response; summed mono remains unchanged, but stronger settings can sound phasey or reduce correlation. Original modes retain their sound at the additional controls' defaults.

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
| SPACING | 0–200%; Dispersion only. 0% coalesces the stage frequencies, 100% retains the original spread, and 200% increases their separation. |
| LO CUT | OFF–600 Hz; Stereo Phase only. Filters the phase-induced side change, not the original stereo signal. OFF is the original response. |

**Pure phase rotation:** Set COLOUR to 0%, AMOUNT and global MIX fully wet, and STAGES to an integer for unity-magnitude Rotation. Dispersion also provides pure allpass processing at zero COLOUR and full AMOUNT/MIX with integer STAGES, intentionally altering group delay. Adjust SPACING to concentrate or distribute the phase transitions; the display follows the actual selected stage tuning.

**Stereo processing:** Stereo Phase can widen identical L/R signals on a stereo bus. LO CUT progressively removes low frequencies from the side correction and generated side without filtering the original mid or side. Stereo Phase and Alignment bypass mono host buses. Alignment can cause cancellation when summed to mono, so audition the result.

There is no lookahead or reported plugin latency. Use fully wet MIX when auditioning phase manipulation, and trim OUT if colour or contour raises peaks.

### MAXIMIZE

The last engine in the enhancement chain. It provides sample-peak limiting, dynamic levelling, clipping, optional loudness targeting, latency-managed quality controls, transient/bass protection and gain-matched monitoring.

| Mode | Description |
| --- | --- |
| Adaptive | Programme-dependent release, faster after sparse peaks and slower on dense material. |
| Clean | Immediate peak reduction with held, gradual recovery to minimise bass-cycle ripple. |
| Density | Smoothed programme levelling, adding more gain to quieter material. |
| Hard Clip | Sharply caps peaks for deliberate clipping and loudness. |
| Soft Clip | Continuous-slope clipping knee for rounded peaks and harmonic colour. |

| Control | Function |
| --- | --- |
| AMT (Amount) | 0–100%; 0–18 dB manual input drive (0% fades to neutral bypass when TARGET is OFF). |
| CEILING | −18 to 0 dBFS; maximum module sample peak (default −1 dBFS). |
| REL | 10–600 ms; limiter release (default 150 ms). |
| HOLD | 0–120 ms; hold before recovery (default 30 ms). |
| KNEE | Soft Clip: 0–100%; smooth clipping knee width, 0% hard clips (default 50%). |
| DENS | Density: 0–100%; drive retained in sustained louder material (default 50%). |
| RESP | Density / Adaptive: 25–250 ms; programme detector and levelling response (default 100 ms). |
| ADAPT | Adaptive: 0–100%; release adaptation strength, 0% matches Clean (default 75%). |
| CLIP | Soft / Hard Clip: 0–100%; held limiter to chosen clip curve, not dry/wet (default 100%). Both paths obey CEILING. |
| PUMP | −100% to 100%; scales the limiter recovery speed from ¼× to 4×. 0% preserves the original release; clip-only paths do not use release. |
| LINK | 0–100%; crossfades independent channel control with stereo-linked processing. 100% preserves the original stereo response. |
| TARGET | Value in LUFS (unit identified in tooltip); OFF or continuously adjustable from just above −31 to −6 LUFS; slow, bounded automatic drive optimisation based on the local output's short-term loudness. OFF preserves manual AMT. |
| LOOK | Off, 1, 2, 5, 10 or 20 ms; anticipatory stereo-linked peak attenuation before the chosen mode. Longer settings can soften attacks. |
| OS | Off, 2×, 4× or 8×; finite-impulse-response oversampling of the MAXIMIZE engine, reducing nonlinear aliasing. Adds 24 base-rate samples of delay. |
| TP | Off / On button; separate 4× reconstructed-peak estimate and predictive linked guard after resampling, with 0.5 dB safety reserve. Adds about 3 ms plus 12 samples of delay. |

**Quality settings:** Defaults are Off, preserving the original zero-latency engine. These are saved with sound and host state but are not automation, MIDI Learn or sequencer targets. Change LOOK, OS or TP during playback or while stopped; Radiance no longer requires restarting audio. A star beside the caption or on TP indicates that a transition is in progress. The replacement path is prepared outside the audio callback, filled using live input, and crossfaded over 8 ms after a brief warmup. Rapid choices are coalesced to the latest selection. Radiance reports the new combined latency to the host after the handoff. Hosts differ in how they apply dynamic PDC, and a timing or phase artifact can occur when crossfading different delay lengths; the transition is not guaranteed inaudible. The global dry, wet, DELTA, final gate, MIX, OUT and bypass paths are aligned to this delay, which remains constant when MAXIMIZE power is switched off. The selected resampling pipeline stays warm while powered off, but the nonlinear core skips processing. Disable all three quality options for the original low-CPU, zero-latency path.

The common knobs stay on aligned rows, with natural-size single-line captions centred over their rotaries and inline sequencer drag markers. The meter and spacing provide room for the full headers. Mode-specific controls occupy the two lower-left slots. TRANS and BASS are directly accessible in every mode, beneath REL and HOLD. LOOK and OS are arranged above MODE, TP and Δ in the lower-right corner. LOOK and MODE share a 76 px width and left edge; OS matches the combined TP and Δ width. All three dropdowns use the same height as the Sequencer dropdowns. LOOK is sorted numerically. The TP button shares the themed styling of Δ.

| Protection | Function |
| --- | --- |
| TRANS | 0–100%; detects attacks in both channels and smoothly reduces added drive during the onset to retain the transient's waveform. |
| BASS | 0–100%; reduces added drive in proportion to low-frequency energy estimated by two cascaded 180 Hz low-pass poles, reducing bass-driven clipping and pumping. |

Both protection knobs default to 0%, preserve the original algorithms at zero and support automation, MIDI Learn and sequencing. Neither boosts around the limiter or bypasses the ceiling. Strong protection can trade loudness for reduced distortion; increasing AMT or TARGET may counteract some of this effect. REL, HOLD and PUMP also control the held-limiter portion of the CLIP blend. All modes retain their original response at the additional controls' defaults.

**Δ (DELTA):** Auditions MAXIMIZE output minus its local input, replacing the normal global wet/dry mix during monitoring. It respects global OUT and bypass, is not saved in presets/projects, and turns off when leaving MAXIMIZE, disabling the engine or closing the editor.

**MATCH:** Temporary, attenuation-only RMS gain matching from the aligned local input/output over 400 ms, with smooth gain changes. It never boosts quieter output, changes the TARGET feedback, or alters displayed levels. Disable MATCH for delivery; it turns off when leaving MAXIMIZE, powering off, closing the editor or selecting Δ. It is not stored in presets/projects.

**CREST / TRUE PEAK:** Local output sample-peak-to-RMS ratio in dB and a 4× reconstructed-peak estimate in dBTP over 400 ms. Both are measured before MATCH, global MIX/OUT and downstream gate. The peak estimate is available even when TP protection is off; it is not certified. Measurements run only while MAXIMIZE is visible and powered.

**LUFS:** M (400 ms), S (3 s) and I (gated integrated) measure the local MAXIMIZE output before global MIX/OUT and downstream gate. Click the I LUFS / RESET area to reset integrated measurement. The meter follows ITU-R BS.1770 K-weighting and gating, with a 0.05 LU histogram approximation for the relative gate; it is not a certified meter. Reference: [ITU-R BS.1770-5](https://www.itu.int/rec/R-REC-BS.1770-5/en). Measurement stops when the display is hidden or disabled unless TARGET is active. The target controller waits for short-term history, avoids chasing silence and bounds its correction to ±12 dB; the ceiling takes precedence and not every target is attainable. For final-output loudness use global MIX fully wet, OUT at 0 dB and no downstream attenuation. With all quality options Off, the plugin remains zero latency and sample-peak only.

> **Ceiling:** All five modes respect the selected sample ceiling with MAXIMIZE enabled, nonzero AMT or active TARGET, the enable fade complete, MIX fully wet and OUT at 0 dB. With TP On, the guard estimates inter-sample peaks and reduces them with a safety reserve; it is not a certified true-peak limiter or a mathematical guarantee for every waveform. Global MIX, OUT, bypass/fades and later host processing can raise peaks above the ceiling.

**Try:** Start with modest AMT and use Clean for transparent peak control or Density for levelling. Short HOLD/REL may increase bass-cycle modulation; heavy reduction may alter attacks. Clipping intentionally adds distortion. Use OS to reduce aliasing and TP for additional inter-sample peak protection.

### KICK

Shapes isolated kick drums and samples before the other enhancement engines. Shape, Tone and Enhance run in series and share the KICK power LED. Their neutral factory settings leave the input unchanged. Shape and FIND are always accessible; the two unlabelled radio buttons to the left of the lower row select Tone (upper radio) or Enhance (lower radio). The active section heading identifies the displayed controls.

**Shape**

| Control | Function |
| --- | --- |
| FREQ | 25–150 Hz; tuned reinforcement frequency (default 55 Hz). |
| SUB | 0–100%; adds input-driven low-frequency resonance at FREQ, not a free-running oscillator. |
| TAIL | −100% to 100%; negative shortens the low-frequency decay, positive extends it using a longer-decaying tuned resonator. |
| DEBOOM | 0–100%; reduces low-mid boom with extra emphasis during decay. |
| THUMP | 0–100%; reinforces low-frequency punch during onset. |
| CLICK | 0–100%; enhances the high-frequency onset. |

**FIND:** Click the magnifying-glass button beside FREQ and play an isolated kick to estimate the fundamental. The button lights while listening. The detector favours the more periodic decay after the pitch sweep and requires two consistent measurement windows. The note beneath the magnifier shows the musical note nearest the base FREQ. If no stable estimate is found within five seconds, the button returns to its idle appearance, the tooltip and information strip invite you to try again, and the current frequency is retained. Manual tuning is always available.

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

**Try:** Use LO CUT conservatively to keep the fundamental intact, adjust LOW/MID/AIR for tonal balance, then add DEPTH or HEAT to taste. HEAT intentionally introduces harmonics; use OS to reduce aliasing. All three tone EQ controls are neutral at 0 dB and the others at OFF or 0%. Tone at neutral preserves the original Shape result exactly.

**Enhance**

| Control | Function |
| --- | --- |
| PRESS (Pressure) | 0–100%; independent linked low, mid and high-band compression with moderate makeup, using complementary splits around 130 Hz and 2.2 kHz. |
| COMP | 0–100%; linked broadband compression with makeup for more consistent kick levels. |
| PUNCH | 0–100%; emphasises the onset using fast and slow linked envelopes. |
| CLIP | 0–100%; progressively lowers the soft-knee sample-peak clipping threshold; fades into clipping near OFF. |
| WIDTH | −100% to 100%; negative narrows the whole image to mono at −100%, positive widens existing upper-band side energy while protecting low frequencies. Mono input does not acquire artificial stereo. |
| MIX | 0–100%; blends the entire KICK stage with its input before Shape. Defaults to 100%; 0% is dry, independent of global MIX. |

**Try:** Raise PRESS for band-specific density, COMP for overall consistency, PUNCH to restore attack, and CLIP to round off peaks. Reduce WIDTH for centred kicks or increase it for stereo upper-frequency detail. Blend with the local MIX. CLIP is intentional peak shaping, not a true-peak limiter; oversampling filters, subsequent stages and parallel mixing may raise peaks.

**OS:** The Off/2x/4x radio selector beside the SHAPE heading applies to both HEAT and CLIP, regardless of the displayed lower row. Off retains the original sound. Higher quality reduces aliasing in these nonlinear curves at additional CPU cost; the filtered shaped signal may change phase and peak levels. DEPTH, Shape, EQ and dynamics stay at the host rate. Quality changes crossfade with no additional reported latency. OS is saved with presets and host state, not available for automation, sequencing or MIDI Learn.

All eighteen knobs use the compact SQ ATT/REL dimensions, with six controls per row. Shape remains visible while the lower row switches between Tone and Enhance. Both rows process regardless of which is displayed. The input/output spectrum compares the entire locally mixed KICK stage; FIND analyses the input before Shape. All eighteen knobs support sequencer assignment, host automation and MIDI Learn.

### DRUMS

Shapes percussion sounds, drum loops and drum buses with four complementary frequency bands, each using its own stereo-linked onset and decay detectors. The bands overlap smoothly around 140 Hz, 650 Hz and 3.2 kHz; they are not isolated drum stems. DRUMS processes after KICK and before EXCITE, with its own power LED and local MIX.

| Control | Function |
| --- | --- |
| PUNCH | −100% to 100%; shapes low-frequency attacks. |
| BODY | −100% to 100%; adjusts low-mid body, favouring held rather than initial attack energy. |
| SNAP | −100% to 100%; emphasises or softens mid/high-band attacks. |
| SIZZLE | −100% to 100%; adjusts upper-band definition, with extra onset emphasis. |
| ROOM | −100% to 100%; increases or restrains falling mid/high-band energy, including audible drum tails. Does not synthesize reverb or isolate a room microphone. |
| ATT | 25–400%; scales attack times in all four bands and independently sharpens onsets below 100% or softens them above 100%. |
| REL | 25–400%; scales release times in all four bands and independently restrains tails below 100% or enhances them above 100%. |
| SENS | 25–200%; adjusts sensitivity to both onsets and falling tails, including quieter hits. |
| MIX | 0–100%; dry/wet blend of the whole DRUMS stage (default 100%). |

**Try:** On a drum bus, raise PUNCH and SNAP to bring out kick and snare attacks, adjust BODY for weight, use negative SIZZLE to tame sharp hats, and reduce ROOM to tighten tails or increase it for more decay. Lower ATT for sharper, faster attacks; raise it for softer attacks. Lower REL to tighten tails between closely spaced hits, or raise it for longer audible decay. Raise SENS for quiet material. Use local MIX for parallel shaping. Strong boosts may raise peaks, so trim global OUT as needed. DRUMS has no hidden limiter or added latency. Its five shaping controls default to 0% (exactly neutral); ATT, REL and SENS default to 100% to preserve the original response. All nine compact knobs support sequencer assignment, host automation and MIDI Learn.

### Understanding the displays

Each display describes its own engine, including any processing applied by earlier engines or the Input Gate but excluding later engines, downstream Gate positions, global MIX and OUT.

| Display | What it shows | Range / analysis |
| --- | --- | --- |
| EXCITE | INPUT and generated ADDED signal, including overlapping source frequencies | 1024-point FFT; Selective uses 8192–32768 points for lower-frequency detail |
| BASS | INPUT and ADDED; magnitude of both added and removed content | 10 Hz–2 kHz; 8192–32768 samples, about 6 Hz resolution at 44.1–192 kHz |
| AIR | INPUT and ADDED | 500 Hz–20 kHz; 1024 samples |
| WARMTH | INPUT and ADDED, including Tape attenuation | 30 Hz–10 kHz; 4096–16384 samples |
| PRESENCE | INPUT and ADDED | 100 Hz–16 kHz; 2048–8192 samples |
| SPECTRAL | Actual INPUT and OUTPUT, including boosts and cuts | 20 Hz–20 kHz; 8192–32768 samples |
| TRANSIENT | Measured input and output peak envelopes | Approximately 1.28 seconds, 5 ms peak capture |
| STEREO | Measured input/output vectorscope and correlation | Shared automatic scale; correlation over approximately 40–50 ms |
| PHASE | Calculated magnitude, wrapped phase and generated side in Stereo Phase | dB and degrees; follows effective sequenced settings during processing |
| MAXIMIZE | Measured input/output peaks, gain reduction, crest factor, estimated true peak and local M/S/I LUFS | Approximately 1.28 seconds of peak/GR history, 5 ms capture; 400 ms / 3 s / gated integrated loudness |
| KICK | Measured INPUT and OUTPUT, base-frequency marker and note readout | 20 Hz–20 kHz; 8192–32768 samples; FIND analyses isolated input on request |
| DRUMS | Measured INPUT and OUTPUT peak envelope, after local MIX | Approximately 1.28 seconds, 5 ms capture |

Spectrum analysers use Hann windows and editor-thread FFTs, limited by sample rate. Stereo FFT powers are averaged so out-of-phase content does not disappear. The longer analysis windows retain frequency resolution while overlapping capture keeps the displays responsive (BASS updates up to 30 times per second, with time-based peak decay of approximately 120 dB/s).

- **Vectorscope:** vertical is mid (mono), horizontal is side. Correlation of 1 indicates in-phase channels, 0 no linear correlation, −1 opposite polarity. Silence or an inactive channel displays dashes.
- **PHASE:** a dim vertical marker identifies each ±180° phase wrap. At long Alignment offsets, the plot shows the range within each pixel rather than unresolved individual cycles; the response represents the delayed channel. When inactive, the graph previews the controls; stereo-only modes identify mono buses.
- **MAXIMIZE:** gain reduction is measured relative to requested drive, including levelling, limiting and clipping; the strongest reduction per capture interval is displayed.

Displays capture or calculate data only while their page is visible and their FX power LED is enabled. Switched-off effects show a static OFF panel. KICK FIND temporarily captures input on request even if the engine is off; it returns to OFF after the search. MAXIMIZE TARGET keeps its lightweight loudness detector running when the panel is hidden, but not when disabled. EXCITE shows IDLE when audio stops. These are local engine measurements or responses, not the final plugin output.

### Sequencers, Gate and automation

Radiance includes the shared Template controls.

| Feature | Operation |
| --- | --- |
| Three sequencers | Assign the engine knobs listed above to sequencer targets for rhythmic modulation. Bipolar controls can be modulated in either direction. |
| Gate | Independent audio gate; processes the signal even when all twelve engines are disabled. |
| Host automation / MIDI Learn | Control engine parameters from the host or MIDI hardware. Contextual knobs remain associated with their respective modes. All TRANSIENT, STEREO, PHASE, MAXIMIZE, KICK and DRUMS knobs and relevant mode selections support automation/MIDI Learn. MAXIMIZE quality selectors are structural exceptions. |
| Global MIX / OUT | Blend dry/processed sound and adjust final output level. |
| Preset browser | Save and recall sound settings and independent engine enable states. |

Continuous knobs move freely without centre or default-value snapping. Only genuine bipolar controls snap to their neutral position; discrete rate, stage and step-index controls retain whole choices. Hold Shift for fine adjustment. Frequency and timing knobs use smoothly curved travel with resolution at the minimum.

Dropdowns are alphabetical, including engine modes and sequencer waveforms. Stored indices are unchanged. MIDI CC mappings are saved only in the individual host project state, not in sound presets or global settings.

### Themes and display colours

Open the Theme Editor using the gear button. The display palette is independent of the knob, panel and sequencer colours:

| Theme entry | Affects |
| --- | --- |
| Display background, outline, grid, text / scales | All twelve displays |
| Display input | Input traces, legends, levels and correlation |
| Display added signal | EXCITE, BASS, AIR, WARMTH and PRESENCE |
| Display output | SPECTRAL, TRANSIENT, STEREO, MAXIMIZE, KICK and DRUMS |
| Display phase magnitude, phase angle, generated side | PHASE curves and wrap markers |
| Display gain reduction | MAXIMIZE trace, caption and readout |
| Main effect LEDs | Enabled colour, ring and glow of all twelve engine buttons; independent of other LEDs |

The factory palette uses teal and gold traces and amber engine LEDs. Edit colours using the picker or hex input; reset, copy/paste, Save, Save As, Load and Save Default work as with the other theme entries.

Theme handling follows the shared Simulant / Template implementation. Component colours, the THEME knob position and Hide Bar are a single global theme for Radiance, not per-instance or project settings. Changing or loading a theme updates all open Radiance instances; newly opened instances inherit it. The complete last-used theme is saved automatically in `Radiance_Data/Settings/ActiveTheme.xml` and restored when the host restarts. Named themes are not overwritten by live edits; use Save or Save As to update them explicitly. Save Default writes `Theme.xml`, which is used when no valid active snapshot exists.

Older themes use factory values for missing colours, 50% for a missing THEME knob position and a visible bar when Hide Bar is missing. Save the theme to include all fields. Theme changes affect appearance only, not audio, DAW project state, sound presets or sequencer targets. GUI zoom remains independent and is available through the shared Template controls.

### Portable data and performance

Radiance stores its portable data in `Radiance_Data` alongside the plugin.

| Item | Description |
| --- | --- |
| `.radpreset` | Sound presets |
| `Presets/Default/INIT.radpreset` | Automatically created factory sound preset; existing INIT files are never overwritten |
| `.radianceseq` | User sequences |
| `RadianceParameters` | Radiance host-state tag |
| MIDI CC assignments | Individual host project state only |
| `Settings/ActiveTheme.xml` | Complete globally active theme, including THEME and Hide Bar |

Template presets are deliberately separate from Radiance presets. Radiance creates the Default folder and INIT preset when missing, using factory parameter values rather than the current sound. Select Default → INIT in the preset browser to return to factory sound settings. This does not reset global theme, instance zoom, MIDI assignments or FX page. Sound presets use only the current .radpreset format.

Disabled engines skip sample-level DSP once their fades complete. Their measured displays also suspend audio capture, FFT analysis and live painting. Spectrum display bin mapping is cached until sample rate, FFT window or width changes. Neutral settings also skip unnecessary processing; unused mode paths and coefficient calculations are avoided. SPECTRAL and the MAXIMIZE programme detectors update targets at approximately 3 kHz and smooth the results.

Display FFTs run on the editor thread, while rolling peak and vectorscope captures use preallocated queues. WARMTH through MAXIMIZE, KICK and DRUMS require no audio-thread FFT or heap allocation. MAXIMIZE uses optional oversampling and lookahead with reported latency; its default quality settings use neither. KICK uses cached control-rate filter tuning and reports up to two seconds of resonance tail while enabled.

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
- Test silence, mono/stereo input, quiet/loud material and control sweeps. Check headroom and CPU with all twelve engines enabled.
- For an isolated DSP cost baseline, compile and run `tests/PerformanceBenchmark.cpp` with optimisation enabled and the `source` include path. It measures representative stereo modes at 48 and 96 kHz, not full VST3/host CPU.
- When all engines are inactive, settled output controls use a neutral block shortcut only if no capture, monitoring, gate or latency processing is needed.

### Engine checks

| Engine | Test and expected result |
| --- | --- |
| EXCITE | Compare the modes, sweep FOCUS/DRIVE, and isolate each Selective harmonic while adjusting FREQ/WIDTH. Check the added spectrum and neutral AMOUNT or all-zero harmonic levels. Compare OS Off/2x/4x at high ORDER and confirm smooth switching during playback. |
| BASS | Use tones, single bass notes, drums and complex input. Confirm band selectivity, octave tracking, contextual controls and neutral bypass. |
| AIR | Audition all five modes; compare upper-band lift, harmonic generation and guard action without cutting dry sibilance. |
| WARMTH | Check low-mid selectivity, compression, bias and body controls; verify the spectrum measures actual added content. |
| PRESENCE | Check masking reduction, centre-frequency changes, attack/decay contrast and mode-specific controls. |
| SPECTRAL | Compare opposite Balance/Contrast responses, Reveal lift, Smooth restraint, Detail attacks, Resonance sensitivity, Dynamics attack/sustain and FLOOR. Zero RANGE or AMOUNT should be transparent. |
| TRANSIENT | Use drums, bass and sustained sounds; check signed ATTACK/SUSTAIN, Body/Tail distinction, Adaptive recovery, independent Multiband shaping, complementary AUDITION modes, softened envelopes, centre detents and rolling peak display. |
| STEREO | Test identical L/R input, narrow/wide stereo and a mono bus. Verify side generation, mono-sum preservation, frequency focus, correlation and neutral width. |
| PHASE | Audition all five modes fully wet; verify pure allpass rotation, contour boost/notch, side generation, signed alignment and analytical response; check SPACING at 0%, 100% and 200%, and Stereo Phase LO CUT on bass and high-frequency material. |
| MAXIMIZE | Check every mode and CLIP blend at full wet and OUT 0 dB; confirm sample-ceiling compliance, gain reduction, LINK and PUMP at minimum/default/maximum, LUFS meter/reset, TARGET convergence/silence and temporary DELTA monitoring. Test quality selectors repeatedly during playback and while stopped, reported dynamic PDC/impulse alignment, bypass, OS aliasing and TP estimates. Test transient/bass protection at both extremes, protection page recall, MATCH against level-matched bypass, and crest/true-peak readings. |
| KICK | Use isolated kick samples; try FIND and manual FREQ, both signs of TAIL, SUB, DEBOOM, THUMP and CLICK. Check the six Tone controls, neutral Tone preserving Shape, low-cut and EQ response, DEPTH harmonics and HEAT saturation. Check PRESS, COMP, PUNCH, CLIP and both signs of WIDTH; test local MIX at 0%, 50% and 100%. Compare input/output spectrum and check mono/stereo response, switching the lower row and restoring the selected FX page across editor reopen and host recall. |
| DRUMS | Test individual percussion, loops and drum buses. Check both signs of each shaping control, ATT/REL/SENS at minimum/default/maximum, local MIX at 0/50/100%, band selectivity, neutral transparency, stereo linkage and the measured envelope. |

### Validation status

SPECTRAL standalone tests at 32–192 kHz confirm sample-exact original modes with FLOOR off, independently audible Resonance sensitivity and Dynamics attack/sustain, floor-controlled quiet-band boost, zero RANGE/AMOUNT transparency, stereo linkage, channel isolation and finite control sweeps.

EXCITE standalone tests at 32–192 kHz verify the original five modes sample-exact during parameter sweeps, distinguish each selected harmonic order, check source-band selectivity, neutral generation, stereo channel isolation, Nyquist tapering, stable sweeps and capture window changes.

The supplied development validation includes standalone DSP tests at multiple input levels and sample rates from 32–192 kHz, covering neutral settings, mode differences, parameter extremes, silence/reset, stable transitions and channel behaviour. Additional checks covered measured display captures and overflow recovery, original-mode equivalence at neutral expanded-control settings, and offline audio replay.

Strong enhancement settings can exceed full scale; replay tests confirmed that OUT trim may be needed. MAXIMIZE met its sample ceiling under the full-wet test conditions. PHASE tests confirmed correspondence between the analytical response and audio processing; tests at 32–192 kHz verified sample-exact original defaults, new dispersion and guard response, pure integer allpass magnitude, mono sum preservation and stable sweeps, and TRANSIENT tests verified reduced high-frequency artifacts with its slow headroom reserve, unchanged original-mode output, neutral transparency, complementary audition, independent low/high-band shaping and stable parameter sweeps.

KICK standalone tests at 32–192 kHz verified exact zero-shaping transparency, distinct control effects, frequency selectivity, linked stereo and channel isolation, stable parameter sweeps, silence/reset, measured input/output spectrum capture and decaying-tone estimates. Pitch-sweep testing at 48 kHz confirmed the detector can favour the stable tail after the initial sweep. Tone tests at the same five sample rates passed for exact neutral transparency, low-cut/EQ response, distinct DEPTH and HEAT harmonics, channel isolation, mono/stereo linkage, silence/reset and combined parameter sweeps. The exact shared-theme store and complete 53-role XML round-trip, active/default precedence, disk polling, named-theme isolation and legacy fallback were checked with local JUCE stand-ins. Enhance standalone tests at the same five sample rates passed for exact neutral Shape/Tone preservation, multiband and broadband dynamics, onset emphasis, clip ceiling and smooth OFF transition, width mono compatibility, local MIX endpoints, linked mono/stereo response, finite sweeps and silence/reset. Source checks confirmed host-only page persistence, stable existing target indices and byte-identical shared theme and previous DSP headers. DRUMS standalone tests at 32–192 kHz verified exact neutral/dry endpoints, band selectivity, signed changes, linked stereo, channel isolation, measured capture, sweeps and reset. Previous recorded programme material also produced distinct residuals for each shaping control at full settings. Expanded DRUMS tests at the same five rates confirm bit-exact original output at default detector scales even with non-neutral shaping, distinct ATT/REL/SENS settings, stable sweeps, dry and neutral transparency, equal-channel stereo linkage and silence/reset. Further tests verify independently audible ATT/REL contributions, capture session suspension and fresh-frame restart. A standalone stereo DRUMS benchmark on the test machine measured approximately 20% lower processing time at default timing controls; this is not a full-plugin host CPU measurement. Windows VST3 compilation, host/editor recall testing, GUI/listening verification and full-plugin CPU measurements remain pending.

See [Changelog.md](Changelog.md) for development history.
