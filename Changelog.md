# Radiance Changelog

## v0.1.30 — Kick Enhance and retained FX page

- Add original three-band PRESSURE, linked broadband COMP, transient PUNCH, soft-knee CLIP and bass-protected bipolar WIDTH after Shape and Tone. All default to neutral; no additional latency or oversampling.
- Add independent unipolar KICK MIX (100% factory default) for the complete engine; its output is reflected by the measured spectrum. Preserve all earlier engine algorithms and FIND input.
- Keep the compact Shape row and FIND visible. Switch only the lower six-knob row between Tone and Enhance; all stages remain active independently of visibility.
- Remember the selected FX page and KICK lower row per processor instance, including PHI editor recreation and DAW project state; sound presets and shared themes cannot override navigation.
- Append six sequencer targets (schema 24, 127 targets); retain previous choices and automation/MIDI Learn IDs.
- Keep the complete v0.1.29 shared global theme implementation unchanged.
- Verify Enhance standalone DSP at 32–192 kHz and exact neutral compatibility with Shape/Tone. Full Windows build and host testing remain pending.

## v0.1.29 — Global complete theme and Kick Tone

- Port the exact shared theme store from Template v0.1.81 / Simulant v1.34.2, including the XML persistence and editor integration. All Radiance instances share the complete last-used theme (all 53 colours, THEME knob and Hide Bar), restore it on host restart, and refresh upon edits and named-theme loads. Remove the old per-instance palette and separate THEME setting; named themes remain independent and host/preset state cannot override the active theme.
- Add a second compact KICK row: LO CUT (OFF–120 Hz), LOW/MID/AIR (bipolar −12 to 12 dB), DEPTH and HEAT (0–100%). Retain the six Shape controls and FIND on the same page. No changed Shape DSP.
- Implement input-driven tuned upper-harmonic depth, broad low/high shelves and mid bell, optional intentional rounded saturation and final low cut. Neutral Tone bypasses its own DSP; Tone-only and combined processing are supported. Smooth controls and enable transitions, cache coefficients, maintain separate channel states, and capture the actual combined KICK output without changing pitch detection.
- Append six sequencer targets (schema 23, 121 targets), preserving the first 115 and existing automation/MIDI Learn behavior.
- Standalone KICK Shape regression and Tone tests pass at 32–192 kHz; complete shared-theme XML and persistence logic checks pass using local JUCE stand-ins. Windows VST3 compilation, host theme behavior, listening, GUI and full-plugin CPU checks remain pending.

## v0.1.28 — Kick Shape foundation

- Add the independent KICK engine in row six of the left selector column; fit the six evenly pitched rows inside the existing panel, leaving the sixth right slot vacant. KICK uses the existing Main effect LEDs theme colour.
- Add FREQ (25–150 Hz), SUB, bipolar TAIL, DEBOOM, THUMP and CLICK using compact SQ ATT/REL knob and value-box dimensions. Reserve the second row for Tone controls so Shape and Tone can share a page.
- Add original input-driven resonant sub reinforcement, signed low-tail shaping, decay-weighted deboom, linked onset thump and fast click emphasis. Process KICK before EXCITE and keep MAXIMIZE last; no existing DSP algorithm is altered.
- Add a measured INPUT/OUTPUT spectrum, tuned frequency marker, note readout and FIND. Estimate the periodic decay of isolated kick input on the editor thread, favouring the decay after the initial pitch sweep, and confirm consistent estimates from two fresh windows. Timeout leaves manual frequency unchanged.
- Smooth controls and power, skip fully inactive blocks, use cached control-rate filter tuning and fixed, independent channel states. No lookahead, audio-thread allocation or FFT; no internal clipper. Allow up to two seconds of host-reported tail while enabled.
- Append six sequencer targets, without renumbering the existing 109 targets (schema 22, 115 targets). Retain host automation, MIDI Learn, preset defaults and older schema support.
- Standalone checks at 32–192 kHz pass for exact neutral transparency, distinct Shape functions, frequency selectivity, silence, stereo linkage/isolation, finite control sweeps and measured spectrum capture. Verify isolated decaying tone detection and typical descending kick pitch sweep; Windows VST3 build, GUI, listening and full-plugin CPU testing remain pending.

## v0.1.27 — Main effect LED theme colour

- Include the v0.1.26 display colour update and add the independent Main effect LEDs theme entry for all ten enabled engine-button LEDs, with the original amber factory colour.
- Use the dedicated semantic role for active fill, ring and glow, preserving existing hover/press shading, off states, hit areas, dimensions and other LED colours. Save/load the extra colour with the existing XML palette; older themes receive factory amber for the missing key.
- No DSP, parameter schema or control functionality changes. Source and palette logic checks passed; Windows build/live theme verification remain pending.

## v0.1.26 — Display theme colours

- Add eleven independent Theme Editor palette entries: display background, outline, grid, text/scales, input, added signal, output, phase magnitude, phase angle, generated side and gain reduction.
- Wire the dedicated roles to all ten displays, including the spectrum renderer's distinct ADDED/OUTPUT traces, stereo vectorscope and correlation meters, phase magnitude/angle/wrap/generated-side paths, and MAXIMIZE peak and gain-reduction history.
- Keep existing palette roles and keys intact. Exclude new display roles from the legacy factory-colour mapper so changing a display colour cannot recolour controls. Retain original factory trace colours and separate the gain-reduction caption/readout from the general display text.
- New roles use the existing XML theme save/load/reset/copy/paste/default workflow; older themes with missing display entries use factory defaults. No DSP, parameter schema, MIDI Learn, sequencer, or sound preset changes.
- Source-level role coverage, palette logic (local JUCE stand-ins), old-theme fallback and all-new-role XML roundtrip logic verified. Windows VST3 build and visual verification of the theme window and live swatches remain pending.

## v0.1.25 — Advanced MAXIMIZE and Stereo heading fix

- Retain Clean, Density and Soft Clip; add Adaptive (programme-dependent release) and Hard Clip (linked hard peak clipping). Preserve existing stored mode IDs and alphabetical menu presentation.
- Add REL, HOLD, and context-specific KNEE, DENS, RESP, ADAPT and CLIP. CLIP blends held limiting with clipping, not dry audio; the fully wet module retains its selected sample-peak ceiling through mode and control changes. Preserve original algorithms at neutral new-control defaults, linked stereo gain, zero lookahead and no added latency.
- Add live input/output peak history and measured gain-reduction history/readout, using visible-only fixed-capacity SPSC capture over approximately 1.28 seconds in 5 ms buckets. Maintain aligned MODE and 80 px knob grid.
- Remove the obsolete engine information heading altogether, fixing the reported Stereo label overlap and blocked controls. All ten engines now have their own displays.
- Append seven sequencer targets (schema 21, 109 targets), enable automation and MIDI Learn, maintain existing parameter and sequencer target IDs. Existing normalized MAXIMIZE mode automation may require adjustment for the expanded choices.
- Standalone tests at 32–192 kHz passed for exact original-mode equality, ceiling compliance, every new control and relevance, distinct hard clipping, adaptive neutral behaviour, linked stereo, mono support, silence, finite sweeps and rolling gain-reduction/peak capture. Offline recording replay confirms strong loudness gain in all five modes with sample ceiling respected. Windows VST3 build, GUI, listening and full-plugin CPU testing remain pending.

## v0.1.24 — Advanced STEREO

- Retain Full Band, High Band, Low Band and Spatial; add Focus (frequency-selective side width with variable Q) and Dynamic (adaptive width based on relative mid/side activity). Preserve original stored mode IDs and alphabetical menu presentation.
- Add LO CUT (protects bass from the modification), GUARD (restrains extra positive widening), RESP, and context-specific Q, DIFF, SPREAD and TARGET. Original four modes remain identical at neutral new-control defaults. Smooth controls and mode weights, cache crossover/response coefficients, and skip inactive filter/detector paths.
- Add measured input/output vectorscope with common automatic scale and full-rate input/output correlation, using a visible-only fixed-capacity SPSC snapshot. Maintain side-only modifications, summed mono, mono-bus bypass, direct undelayed mid path and existing zero-latency design.
- Integrate seven sequencer targets (schema 20, 102 targets), automation and MIDI Learn. Use the approved 80 px knob grid and aligned MODE caption; keep previous parameter and sequencer target IDs. Existing normalized mode automation may require adjustment for the expanded mode choices.
- Standalone tests passed at 32–192 kHz for exact original-mode sample equality including mode crossfades, Focus selectivity, Dynamic adaptation, control extremes and relevance, mono-sum preservation, neutral transparency, finite sweeps, capture and correlation test signals including mono and silence. Dry recording replay confirms strong width changes; trim OUT as required. Windows VST3 build, GUI, listening and full-plugin CPU testing remain pending.

## v0.1.23 — Advanced TRANSIENT

- Retain Classic, Punch and Tail; add Snap (high-mid onset emphasis) and Body (held-note shaping versus falling tails). Preserve existing stored mode IDs and alphabetical menu presentation.
- Add SENS, AT TIME, SU TIME, SOFT, and contextual FREQ (Punch/Snap), DECAY (Tail) or BODY (Body). Preserve the original algorithms at neutral new-control defaults, including mode crossfades. Keep rounded two-stage gain transitions, stereo-linked peak detection and the v0.1.10 slow programme reserve; do not reintroduce instantaneous waveform-level limiting.
- Add the left-hand actual INPUT/OUTPUT peak envelope, using 5 ms buckets and approximately 1.28 seconds of rolling history, measured before subsequent engines and global MIX/OUT. Capture only while visible, with a fixed-capacity lock-free SPSC queue. Use the approved 80 px knob pitch and aligned MODE label.
- Add seven sequencer targets (schema 19, 95 targets), with MIDI Learn and host automation, preserving prior parameter and sequencer target IDs. Existing normalized mode automation may require adjustment for the expanded mode choices.
- Standalone checks at 32–192 kHz passed for exact original-mode sample equality, all seven added controls and their mode relevance, Body/Tail contrast, neutral transparency, stereo linkage, channel isolation, finite sweeps, and rolling envelope capture and overflow recovery. Offline replay of the dry user recording confirmed distinct processing at both input levels; Body can exceed full scale at maximum settings, so use OUT trim as required. Windows VST3 build, GUI, listening and full-plugin CPU verification remain pending.

## v0.1.22 — Advanced SPECTRAL

- Preserve Balance, Contrast and Detail; add Reveal (upward enhancement of quieter active bands) and Smooth (downward dynamic restraint of dominant bands and per-band peaks). Keep original stored mode IDs and alphabetical menu presentation.
- Add RANGE, bipolar TILT, FOCUS, WIDTH, and context-specific LIFT, CUT or ATTACK. Neutral new-control defaults preserve the original algorithms, including mode crossfades. Apply advanced settings at the existing ~3 kHz stereo-linked band-control rate and keep smoothly ramped gains.
- Add left-hand 20 Hz–20 kHz INPUT/OUTPUT spectrum to show both actual boost and attenuation. Use overlapping sample-rate-adaptive 8192–32768-point windows and visible-only capture, with FFT on the editor thread. Retain the approved 80 px knob grid and MODE alignment.
- Append seven sequencer targets (schema 18, 88 targets), enable automation and MIDI Learn, preserve prior parameter/target IDs. Existing normalized SPECTRAL mode automation may need adjustment for the expanded choice range.
- Standalone tests at 32–192 kHz passed for sample equality of the original modes, control extremes and relevance, tonal changes, zero-amount/zero-range transparency, channel isolation and stereo linkage, silence, stability, rolling capture and measured input/output FFT bins. Dry-recording replay confirms strong spectral changes; trim OUT when required. Windows VST3 build, GUI, listening and full-plugin CPU verification remain pending.

## v0.1.21 — Advanced PRESENCE

- Retain Articulation, Clarity and Forward; add Focus (narrow, guarded frequency-centred enhancement) and Edge (band-limited harmonic enhancement). Preserve stored mode IDs and alphabetical presentation.
- Add bipolar SHAPE, TONE and DYN, adjustable RESP, and contextual ATTACK, MASK, GUARD or HARM. Preserve the original modes at neutral settings. Smooth controls and mode weights, cache tuning and response coefficients and skip irrelevant generator/detector paths.
- Add the 100 Hz–16 kHz INPUT/ADDED spectrum with overlapping, sample-rate-adaptive 2048–8192-point editor-thread FFT windows; suspend capture when hidden. Keep the approved aligned MODE label and 80 px knob grid.
- Append eight sequencer targets (schema 17, 81 targets), enable MIDI Learn and host automation and retain the previous parameter/target IDs. Existing normalized PRESENCE mode automation may need adjustment for the expanded choices.
- Standalone checks at 32–192 kHz passed for original-mode equality, every added control, mode relevance, frequency selectivity, transient enhancement, harmonic generation, silence, independent channels, stability, rolling capture and measured FFT bins. Offline replay of the previous dry recording confirmed audible-strength residuals at both tested input levels. Windows VST3 compilation, GUI, listening and full-plugin CPU verification remain pending.

## v0.1.20 — Advanced WARMTH

- Retain Tape, Transformer and Tube; add Bloom (programme-adaptive body and decay enhancement) and Console (smooth compression with mixed harmonic colour). Keep original choice IDs and alphabetical menu presentation.
- Add DRIVE, bipolar SHAPE, TONE and DYN, and mode-specific COMP, BIAS or BODY. Retain the original three modes at neutral new-control defaults. Smooth all continuous settings and mode weights, keep shared filter/detector states and skip unused nonlinear paths.
- Add a left 30 Hz–10 kHz INPUT/ADDED spectrum with overlapping, sample-rate-adaptive 4096–16384-point editor-thread FFT windows. Capture pauses when hidden; preserve existing EXCITE, BASS and AIR analysers.
- Keep the approved 80 px knob grid and aligned MODE label. Append seven sequencer targets (schema 16, 73 targets), enable automation and MIDI Learn, and preserve original parameter and target IDs. Existing normalized WARMTH mode automation may need adjustment for the expanded choice range.
- Standalone checks across 32–192 kHz passed for original-mode equality, new control extremes, selectivity, harmonic signatures, DC rejection, stability, silence, stereo channel isolation and rolling spectrum capture/FFT. Offline dry-recording replay confirmed strong enhancement at both input levels; compensate increased peaks with OUT. Windows VST3 build, visual and full-plugin CPU/listening verification remain pending.

## v0.1.19 — Advanced AIR and MODE alignment

- Align all ten MODE captions with their associated top-row knob captions and centre each dropdown vertically with the rotary bodies. Use the same 80 px knob pitch for the additional BASS controls, rather than centring the fourth knob under the menu. Maintain existing fonts, selector layout, theme and MIX/OUT.
- Preserve Dynamic Brilliance, Harmonic Air and Spectral Lift; add Focused Air (frequency-centred enhancement) and Sibilance Guard (sibilance-aware air lift). The additional guard reduces the added contribution rather than de-essing the dry input.
- Add bipolar SHAPE, TONE and DYN, RESP, and context-specific HARM or GUARD. Smooth all controls/mode weights, cache response/tuning coefficients and skip unused generator/detector paths. Preserve the original three algorithms at neutral new-control defaults.
- Add left-hand 500 Hz–20 kHz INPUT/ADDED spectrum, reusing the existing high-band 1024-point editor-thread FFT and visible-only capture. Retain BASS's overlapping low-frequency analyser.
- Append six sequencer targets (schema 15, 66 targets) while retaining previous IDs and default values. Existing normalized AIR mode automation may need adjustment for the expanded choice range.
- Standalone tests at five sample rates verify original-mode equality, audibility, mode/control sweeps, harmonic and focused response, sibilance guard, channel isolation and neutral behavior. Recorded pattern and synthetic sibilant-tone tests passed; Windows host build, visual and full-plugin CPU verification remain pending.

## v0.1.18 — Responsive BASS spectrum

- Retain the sample-rate-adaptive 8192–32768-point FFT and deep-bass frequency resolution, but replace disjoint captures with continuous, overlapping windows. The message thread consumes small contiguous audio chunks and analyses the most recent full window at up to the existing 30 Hz editor timer rate.
- Replace the slow per-frame BASS peak decay with a time-based fall rate of approximately 120 dB/s, matching the EXCITE display's nominal rate. Clear stale display state on page changes or stopped audio.
- Use a fixed-size single-producer/single-consumer chunk queue with no audio-thread per-sample atomics, allocations or waits. Suspend capture when hidden; if the editor stalls, drop samples and reset contiguous history rather than block audio. EXCITE capture, all DSP, UI layout, parameter IDs, preset schema and processing latency are unchanged.
- Tested continuous history, timing at five sample rates and four host block sizes, concurrent capture, overflow recovery, and source/session resets. Windows host visual verification still pending.

## v0.1.17 — Advanced BASS

- Retain Bass Punch, Dynamic Bass, Harmonics, Resonant and Subharmonic; add Tight Bass (upper bass and dynamic impact with reduced rumble) and Virtual Bass (smooth second/third harmonics with low-band attenuation). Stable prior choice IDs, alphabetical display order.
- Add SHAPE, LO CUT, DYN and RESP; HARM, SUB and BODY appear only for relevant modes. Smooth all controls and mode weights, cache tuning/cut/detector coefficients, avoid unused nonlinear calculations, preserve original modes at defaults.
- Add left-hand 10 Hz–2 kHz input/added spectrum with sample-rate-adaptive 8192–32768-point Hann FFT and editor-only analysis. Share the existing spectrum implementation while retaining EXCITE's 1024-point window. Capture only while visible using the preallocated lock-free mailbox.
- Append seven sequencer targets (schema 14, 60 targets); retain prior IDs and defaults; support MIDI Learn and automation. Existing normalized BASS mode automation may require adjustment for the expanded choice range.
- Standalone tests at five sample rates verify original-mode equality, quiet-source strength, distinct processing, channel isolation, octave tracking, harmonic generation, parameter sweeps, low cut, FFT amplitude and concurrent mailbox integrity. Recorded pattern tests verify all seven modes and new controls. EXCITE regression and shared capture/FFT tests passed; Windows build, UI/listening and full-plugin CPU measurements remain pending.

## v0.1.16 — Advanced EXCITE

- Retain Balanced, Even and Odd; add Adaptive (programme-dependent harmonic balance) and Silk (smooth squared-rectifier and controlled odd harmonics). Present the five choices alphabetically with stable existing choice IDs.
- Add DRIVE (0–100%, neutral 50%), ORDER (0–100%), bipolar TONE and bipolar DYN controls, smoothed across automation and all-mode crossfades. At new-control defaults, the original three algorithms match v0.1.15.
- Add a left-hand real-time input/added spectrum and compact two-row six-knob layout, preserving the selector, phase, sequencer/Gate and MIX/OUT layout. Capture audio only when the spectrum is visible via a preallocated lock-free mailbox; use a 1024-point Hann FFT on the editor thread.
- Append four sequencer targets (schema 13, 53 targets); preserve earlier target/mode indices and factory defaults; support MIDI Learn and automation. Existing normalized mode automation may need adjustment for the expanded choice range.
- Standalone tests at five sample rates verify original-mode equality, quiet-source audibility, channel isolation, parameter/mode sweeps and FFT accuracy. The recorded dry pattern confirms substantial changes from all five modes and new controls. Concurrent mailbox integrity passed. Windows build, host UI/listening and total plugin CPU measurements remain pending.

## v0.1.15 — Alphabetical dropdowns and PHASE display fixes

- Sort all engine mode lists and sequencer waveforms alphabetically by display name, retaining existing item IDs, stored parameter values, presets, host automation and MIDI assignments. Direction and user sequences remain alphabetical.
- Preserve editor visibility callbacks independently of choice attachments, including when host automation changes the mode.
- Complete the wrapped phase curve to both ±180° boundaries and mark the reset; increase frequency sampling for steep transitions, and show per-pixel response ranges when long Alignment offsets produce cycles too dense to resolve.
- Move DEG below the lower graph, opposite dB above the upper graph; separate the left-axis labels. All DSP, parameters, audio-thread processing and sequencer/gate signal flow are unchanged.

## v0.1.14 — Advanced PHASE and selector layout

- Distribute the two columns of five engine selectors evenly inside their panel: equal top/bottom/row spaces and left/right/column spaces, retaining independent embedded LED power controls and fixed text size.
- Expand PHASE from three to five modes. Add Dispersion and signed stereo Alignment while preserving existing mode indices. Replace the fixed filters with configurable second-order TPT allpass stages, broad bipolar phase-derived colour (Contour up to 12 dB boost/deep notch), variable Q, stage count, and mono-compatible mid-derived side spread.
- Add five new phase knobs (Q, STAGES, COLOUR, OFFSET, SPREAD) and mode-specific visibility. Preserve existing amount/frequency IDs. Append sequencer targets without disturbing prior assignments; retain host automation and MIDI Learn.
- Add a magnitude/phase response display on the left of the central panel. Preview settings when stopped and show effective recent sequenced settings while active. Calculate curves in the visible editor, publish control values only when needed, and keep the original Template right panel.
- Verify analytical response against standalone DSP at five sample rates, stronger measured programme changes on the user's recorded pattern, mono-sum preservation in Stereo Phase, fractional signed alignment, and neutral/sweep stability. No changes to other nine engine DSP headers. Windows build, UI inspection and host listening/CPU tests remain pending.

## v0.1.13 — MAXIMIZE (all ten engines implemented)

- Add Clean, Density and Soft Clip loudness modes with independent power, AMOUNT (up to 18 dB drive) and CEILING (-18 to 0 dBFS).
- Implement stereo-linked zero-lookahead sample-peak control with held release, programme-sensitive upward levelling, and optional coloured soft clipping. Preserve the fully wet module sample ceiling at settled nonzero amount; do not claim true-peak limiting.
- Renew Clean/Density peak holds for near-equal sampled peaks to avoid release ripple on sustained low tones; keep gain targets smoothed and skip unused mode paths. Cache drive and ceiling conversions, update density targets at approximately 3 kHz, skip fully inactive blocks.
- Append two sequencer targets, support MIDI Learn and host automation, and preserve prior engine DSP and state migration.
- Standalone DSP tests at five sample rates check quiet gain, neutral bypass, steady low-tone limiting, intentional clipping harmonics, stereo linkage, ceiling and mode/control sweep stability. Offline replay of the user's earlier dry recording confirms substantial RMS gain and sample-peak ceiling compliance.
- All ten engine pages now have functional DSP and controls. Windows VST3 build, host listening, CPU usage and combined-module verification remain pending.

## v0.1.12 — PHASE

- Add Rotation, Contour and Stereo Phase modes with independent power, AMOUNT and FREQ controls.
- Implement cascaded allpass waveform phase rotation, a strong broad frequency-centred phase-derived tonal boost (up to approximately 8 dB), and side-only phase adjustment preserving the summed mono signal.
- Smooth amount, power, coefficient and mode changes; avoid unused filters, skip neutral processing and bypass Stereo Phase on mono buses. No audio-thread allocation, lookahead or reported latency.
- Append PHASE Amount and Frequency sequencer targets; support MIDI Learn, automation and state recall without changing existing target assignments.
- Standalone tests at five sample rates verify rotation magnitude, substantial waveform differences, contour strength, side-phase behaviour, linearity, silence/reset, channel isolation and stable control sweeps. Earlier DSP engines remain unchanged. Windows build, full-plugin CPU measurements and host listening verification remain pending.

## v0.1.11 — STEREO

- Add Full Band, High Band, Low Band and Spatial modes, independent power, bipolar Width and crossover/protection Frequency. Full Band disables the unused frequency control.
- Provide strong side enhancement up to fourfold amplitude in Full Band, frequency-selective narrowing/widening and short side-only spatial diffusion from mono material in stereo buses. Preserve the summed mono signal and bypass mono host buses.
- Smooth width, frequency, mode and power changes; skip neutral and inactive sample processing and use shared fixed-state filters and delay buffers without audio-thread allocation or added reported latency.
- Append two sequencer targets, add MIDI Learn and host automation, and preserve all previous parameter IDs and state migrations.
- Standalone tests at five sample rates verify width range, frequency selectivity, mono preservation, balanced spatial spread, bass protection, silence/reset and stable transitions. Retain the approved TRANSIENT correction and earlier engines without DSP changes. Windows build, host listening and CPU verification remain pending.

## v0.1.10 — TRANSIENT raspiness correction

- Analyse the user's recorded bypassed and processed pattern. Offline replay at ATTACK and SUSTAIN 100% reproduces the extra upper harmonics with the v0.1.9 peak-dependent headroom knee.
- Remove that knee and replace it with slow stereo-linked programme-level headroom compensation, avoiding rapid gain changes on waveform peaks. Retain rounded attack envelopes and detector peak holds.
- Preserve attack/sustain contrast and strong quieter-input enhancement. Positive boosts on hot material receive gradual overall gain compensation, not clipping or limiting.
- Offline replay of the recording shows approximately 12–13 dB less normalized 6–12 kHz energy and 27–28 dB less 12–20 kHz energy compared with the previous DSP at both controls fully positive. Replay peaks remain below full scale. Signed attack/sustain, neutrality and stereo DSP tests continue to pass.
- No changes to the interface, parameter IDs, earlier engines or sequencer state. Windows build and host listening verification remain pending.

## v0.1.9 — Cleaner TRANSIENT attacks

- Replace abrupt attack masks with rounded, two-stage gain envelopes in all three modes.
- Add per-mode peak holds to reject bass waveform-cycle ripple and smooth the decay detector in Tail.
- Add a common stereo-linked soft headroom knee for strong positive gains on hot material, preserving the full boost range on quieter signals and preserving cuts. The knee does not hard-clip the waveform or attenuate already-overloaded input.
- Comparative standalone tests at 32–192 kHz show reduced onset gain movement and low-frequency third-harmonic modulation, no over-full-scale output for the hot test burst, and strong Attack/Sustain processing.
- Preserve all parameter IDs, ranges, sequencer targets, UI, latency and earlier engine DSP. Windows VST3 build and listening verification remain pending.

## v0.1.8 — TRANSIENT

- Add TRANSIENT with Classic, Punch and Tail modes, independently bipolar Attack and Sustain controls, and independent power.
- Implement stereo-linked envelope and decay-tail detection with smoothed mode/control changes and no lookahead.
- Add two sequencer targets and MIDI Learn support; preserve earlier IDs and compatible states.
- Skip processing at neutral controls, including correct activation with negative values, and preserve previous DSP and CPU optimisations.
- Standalone tests verify substantial attack/sustain boost and reduction, distinct modes, low-level response, stereo linkage, neutrality and stable transitions. Windows host build, full-plugin CPU and listening verification remain pending.

## v0.1.7 — SPECTRAL

- Add SPECTRAL with Balance, Contrast and Detail modes, independent power, Amount and Response.
- Implement a six-band, stereo-linked adaptive engine with complementary low-cost filters and smoothed control-rate gain updates, without FFT, lookahead or added latency.
- Add two sequencer targets and MIDI Learn support, preserving earlier parameter IDs and compatible states.
- Retain earlier DSP and inactive-engine CPU optimisations.
- Standalone tests verify strong and distinct tonal/dynamic effects, response-time control, linked stereo, neutral amount and stable transitions. Windows host build, CPU and listening verification remain pending.

## v0.1.6 — PRESENCE

- Add PRESENCE with Articulation, Clarity and Forward modes, independent power, Amount and Frequency.
- Articulation responds to upper-mid transients, Clarity adaptively lifts presence and cuts lower-mid masking, and Forward applies direct upper-mid emphasis.
- Add two sequencer targets and MIDI Learn support without changing previous target IDs; retain previous compatible states.
- Preserve the block-level CPU optimisations and earlier DSP. PRESENCE shares its main filter between modes, and only runs the masking filter and detector when Clarity contributes to the output.
- Standalone tests verify strong effects, selective enhancement, attack response, masking reduction and numerical stability. Windows host build, CPU and listening verification remain pending.

## v0.1.5 — WARMTH and processing efficiency

- Add WARMTH with Tape, Transformer and Tube analogue-inspired modes and independent power, Amount and Frequency.
- Add two sequencer targets and MIDI Learn support while preserving existing target IDs and compatible host and preset states.
- Skip inactive engine sample loops after fade-out, advance their control ramps by block, and cache frequency coefficient calculations for all engines.
- WARMTH shares its filter and peak tracker between modes and evaluates only active mode paths.
- Preserve the approved EXCITE, BASS and AIR DSP algorithms. Standalone WARMTH and previous engine DSP tests pass; Windows VST3 build and full-plugin CPU/listening verification remain pending.

## v0.1.4 — AIR

- Add the independent AIR engine with Dynamic Brilliance, Harmonic Air and Spectral Lift modes.
- Add AMOUNT and FREQ controls, MIDI Learn and two new sequencer targets without changing existing target IDs.
- Preserve the approved EXCITE and BASS processing and selector layout.
- Keep neutral settings transparent and smooth AIR power, control and mode changes.
- Standalone DSP tests verify substantial wet-minus-dry residuals, frequency selectivity, harmonic generation and numerical stability. Windows VST3 build and listening verification remain pending.

## v0.1.3 — Stronger enhancement ranges

- Rework EXCITE Even, Odd and Balanced with adaptive harmonic drive so quiet input produces a meaningful harmonic signal.
- Strengthen all five BASS modes: greater transient and dynamic lift, level-adaptive harmonic generation, stronger resonance and more responsive lower-octave tracking with bass reinforcement.
- Preserve AMOUNT ranges, neutral defaults, existing parameter IDs, smoothing, routing and shared sequencer/Gate behavior.
- Standalone before/after measurements show substantially larger wet-minus-dry RMS across all eight algorithms. Windows host listening verification remains pending.

## v0.1.2 — BASS and selector corrections

- Use the same ToggleButton selector class as Simulant, activating the existing fixed-size caption renderer and LED exclusion area.
- Remove duplicate manually prefixed drag markers from EXCITE and guard the renderer against duplicate prefixes. Show units for engine controls.
- Add BASS with Bass Punch, Dynamic Bass, Harmonics, Resonant and Subharmonic modes, Amount and Frequency, zero-latency per-channel processing and smoothed algorithm transitions.
- Add two sequencer targets, preserving previous choice IDs and saved state.
- Standalone DSP checks completed; Windows VST3 build and host UI/listening verification pending.

## v0.1.1 — EXCITE

- Reserve button text space for the embedded power LED; keep the 9 px font and truncate long names with an ellipsis. Fix repeated selector names in the information strip.
- Add EXCITE Balanced, Even and Odd harmonic modes, Amount and Focus controls, per-channel filtering, DC rejection and smoothed changes.
- Expose EXCITE AMOUNT and FOCUS to the existing modulation sequencers and MIDI Learn. Preserve the first release's host and preset states, including the original sequencer target choices.
- Keep the other nine engine slots as explicit placeholders. A Windows VST3 build and host listening test remain pending.

## v0.1.0 — Foundation

- Forked from Template v0.1.80 with Radiance VST3 identity, standalone portable data, preset and sequence formats, and updated build script.
- Added a two-column, five-row selector with independent automatable engine power LEDs and a contextual middle panel; retained Template MIX/OUT geometry.
- Removed the inherited distortion processing, filter placeholder controls, and radio examples. Added a reserved EXCITE Amount control as the first modulation target.
- Kept the shared three-bank sequencer, independent Gate, zoom, presets, theme editor, MIDI Learn and original global parameter gestures.
- Added placeholder artwork required for a fresh build. No enhancer DSP is implemented yet. Host/Windows build validation remains pending.
