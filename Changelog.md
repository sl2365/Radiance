# Radiance Changelog

## v1.58.0 — KICK oversampling and uniform dropdowns

- Standardize every FX dropdown to 20 px height, reducing PRESENCE, PHASE and STEREO to the existing slim style without changing widths or knob positions.
- Add a shared Off/2x/4x radio selector in the KICK SHAPE heading for HEAT and CLIP. Independent preallocated FIR wet branches, smooth quality transitions, no extra host latency, no changes to Shape, DEPTH, EQ or dynamics. Off and neutral processing retain the original behavior. Oversampled CLIP is still peak shaping, not a true-peak ceiling.
- Schema 42 retains 163 sequencer targets and refreshes the Bass Mint pack with KICK OS Off. Standalone tests and GUI source audits passed; Windows build, visual and listening checks pending.

## v1.57.0 — PRESENCE oversampling and quality radios

- Replace AIR and WARMTH OS dropdowns with themed Off/2x/4x radio selectors in a shared rail beside the final large knob. Hide AIR OS outside Harmonic Air without losing the saved setting. Keep all knob positions and mode menu widths.
- Add the same selector to PRESENCE Edge only; oversample its level-tracked quadratic generator with shared preallocated residual FIR, preserving base-rate filters, direct lift, dynamics, tone, dry audio and reported latency. Smooth quality changes; unsupported modes use the original processing.
- Schema 41 retains the 163 sequencer targets; refresh Bass Mint pack with PRESENCE OS Off. Standalone regression and GUI source audits pass; Windows VST3 build and listening checks remain pending.

## v1.56.0 — WARMTH harmonic oversampling

- Add Off/2x/4x quality selection in all five WARMTH modes. Reuse the preallocated minimum-phase residual FIR on the nonlinear curve outputs; preserve base-rate low/band filter, linear body/resonance, envelope dynamics, tape darkening, tone, dry audio and host latency. Rate-correct peak/DC tracking and smooth quality crossfades.
- Stack OS below MODE within the same selector geometry as AIR. Saved non-automatable choice, schema 40 retaining 163 sequencer targets. Update Bass Mint pack with WARMTH OS Off.
- Standalone tests verify exact legacy Off output, harmonic retention, alias reduction, channel isolation, silence/reset and mode/quality switching at 32–192 kHz. Existing regression tests and GUI source audits passed; Windows VST3 build/listening verification pending.

## v1.55.0 — AIR harmonic oversampling

- Add Off/2x/4x quality selection in Harmonic Air only, reusing the preallocated minimum-phase FIR resampler on the level-tracked quadratic generator. Keep the existing host-rate source/output filtering, shelf, dynamics, tone, dry audio and host latency unchanged. Warm the original peak tracker and crossfade quality changes. Other modes retain base-rate processing.
- Stack OS below MODE within the existing AIR selector width and inset; dim it in unsupported modes, retaining its saved choice. Schema 39 keeps all 163 sequencer targets. Update the Bass Mint presets with AIR OS Off.
- Standalone tests verify exact Off/unsupported modes, exact HARM=0 shelf, harmonic retention, alias reduction, independent channels and switching at 32–192 kHz. Existing DSP regression and GUI source audits passed. Windows VST3 build/listening verification pending.

## v1.54.0 — BASS harmonic oversampling

- Add Off/2x/4x BASS quality selection for Harmonics, Virtual Bass, Saturation, Octave Up and Wavefold. Other modes return to base-rate processing; the original engine stays warm during oversampling for seamless mode changes. The dry signal, independent management section, MID/MONO/MIX and host latency remain unchanged. Reuse the EXCITE minimum-phase FIR residual resampler, with rate-correct BASS coefficients and smooth quality crossfades.
- Add OS below MODE within the existing BASS selector width and right inset, dimmed in unsupported modes. Save the non-automatable choice; schema 38 retains all 163 sequencer targets. Update the Bass Mint preset pack with OS Off.
- Standalone tests cover exact Off and unsupported modes, retained processing strength, channel isolation, zero DRIVE, warm tracker handoff, rapid switching and Wavefold alias reduction. Existing regression tests and UI source audits passed; Windows VST3 build and listening tests pending.

## v1.53.0 — EXCITE harmonic oversampling

- Add Off/2x/4x quality selection in all EXCITE modes, with the original generator unchanged when Off. Preallocated minimum-phase FIR interpolation and decimation filter only the generated signal; dry audio and host latency stay unchanged. Crossfade quality changes over approximately 20 ms, and suspend unused paths. Preserve base-rate Selective Nyquist taper.
- Place OS below MODE in the shared compact menu bounds with full Oversampling tooltip. Add the saved non-automatable parameter, advance schema to 37 (163 sequencer targets unchanged), and update the Bass Mint preset pack with OS Off.
- Standalone tests verify exact Off output, harmonic retention, alias reduction, channel isolation, zero harmonic output and rapid switching at 32–192 kHz. Windows host build/listening tests pending.

## v1.52.0 — CPU optimisation and baseline profiling

- Add a neutral block render path only when every engine is inactive, no capture, gate, monitor, pending quality path or latency is required, and final controls are settled. Preserve output gain, mix, bypass, sample sanitation and existing ramps.
- Avoid redundant sequencer modulation lookups when no targets generate frames; clear stale animation markers once on master disable. Cache dial target choices and use a shared ownership snapshot for editor updates.
- Add standalone exact idle-render/ownership tests and a reproducible representative-mode benchmark for all twelve engines. No parameters, schema, effect algorithms, presets, theme or layout changed. Windows host profiling remains pending.

## v1.51.1 — Compact dropdown inset

- Move EXCITE and SPECTRAL MODE and TRANSIENT MODE/AUDITION labels and dropdowns exactly 7 design pixels left. Share a fixed right-inset placement helper; the 90 px boxes now finish 8 px inside the middle FX panel. Keep all knob positions, value windows, font sizes, theme, DSP, README and preset schema 36 unchanged. Record the minimum dropdown inset in AGENTS.md.

## v1.51.0 — SPECTRAL expansion

- Append Resonance (local adjacent-band prominence reduction) and Dynamics (signed per-band attack and sustain shaping), keeping the original five selections and DSP. Add sensitivity, bipolar attack/sustain and an optional boost floor; FLOOR OFF restores the original calculations.
- Keep the complementary six-band split, stereo-linked gain, control-rate adaptation, no additional latency, standard display and shared compact grid. All relevant parameters fit in fixed cells without text compression.
- Append targets 160–163 and advance schema to 36; older host-state migration retained. Update the development Bass Mint pack and regenerate INIT.
- Standalone resonance sensitivity, onset/body separation, quiet-band floor, neutral transparency, parameter stability, channel isolation and legacy sample-exact tests passed at 32–192 kHz. Windows/PHI build and visual/listening verification pending.

## v1.50.0 — EXCITE expansion

- Append Selective with independent second-, third- and fourth-order generation, tunable source band, nominal bandwidth, Drive, Tone and Dynamics. Preserve the five original mode IDs and their sample-exact DSP. Add only the generated signal; taper nominal harmonics near Nyquist without claiming oversampling or complete alias rejection.
- Place all EXCITE controls on the shared compact grid with TRANSIENT and DRUMS, retaining natural typography, full value windows, tooltips and standard display dimensions. Show contextual controls in their fixed cells.
- Use visible-only rolling spectrum capture, retaining 1024-point windows in original modes and extending to 8192–32768 in Selective.
- Append sequencer targets 155–159; schema 35, previous host-state migration retained. Update the Bass Mint preset pack and regenerate development INIT.
- Standalone harmonic isolation, band selectivity, neutral output, channel isolation, stability, spectrum capture, and sample-exact original-mode tests passed at 32–192 kHz. Windows/PHI build and visual/listening verification pending.

## v1.49.1 — Shared compact FX knob grid

- Align TRANSIENT and DRUMS on the same fixed five-column, 72 px pitch grid with identical row heights and full 72 px value windows. Move the TRANSIENT selectors clear of the fourth knob without narrowing them. Preserve all font sizes, rotary body dimensions, displays, tooltips, theme settings, DSP and preset schema 34.
- Record the two-grid standard in AGENTS.md; dense legacy layouts are unchanged pending a separate rearrangement.

## v1.49.0 — TRANSIENT expansion

- Append Adaptive and Multiband to the five existing transient modes. Adaptive adjusts sensitivity and recovery to programme activity. Multiband applies independent, stereo-linked low/high-band attack and sustain gain through a complementary crossover, without additional latency.
- Add HI ATT, HI SUS and AUDITION (All, Attack, Sustain). Audition uses complementary detector masks, also at neutral shaping; All retains normal processing. Compact knobs keep relevant controls on one page with naturally sized headers and wide value windows.
- Append sequencer targets 153–154; advance preset schema to 34 while retaining host migration. Regenerate the development INIT and use the updated Bass Mint preset pack.
- Remove fixed Radiance release-version references from the README; keep release history here and preserve the README layout and dependency requirements.
- Standalone strength, complementary audition, band isolation, neutral transparency, finite sweeps and legacy sample-exact tests pass at 32–192 kHz. Windows/PHI build, visual and listening verification pending.

## v1.48.1 — Full-width rotary value windows

- Widen standard-size rotary slider containers and their editable value windows to 76 design pixels, resolving STEREO FREQ, RESP and DELAY clipping and providing the same room on other standard FX knobs. Preserve knob centres, height, fonts, units, precision, captions, existing compact layouts and all DSP. Schema remains 33; the v1.48.0 presets remain valid.

## v1.48.0 — STEREO expansion

- Append Haas, Decorrelation and Dual Band modes; preserve the six existing selection IDs and DSP. Haas generates complementary mid-derived side through an adjustable short delay, Decorrelation uses paired allpass networks, and Dual Band controls the low and high side bands independently. All modes preserve the summed mono signal before downstream processing.
- Add DELAY and LO WIDTH as contextual knobs on the existing STEREO page. Retain standard display, natural headers, tooltip titles, existing theme and mode navigation.
- Append sequencer targets 151–152 and advance preset schema to 33. Retain older host-project migration; replace the development Bass Mint preset pack with its schema-33 edition and regenerate INIT.
- DSP regression and new-mode tests passed at 32–192 kHz; Windows/PHI build, visual and listening checks pending.

## v1.47.2 — Windows build fix

- Replace the new BASS compression strength comparison with JUCE jmax to avoid the Windows SDK max macro (MSVC C2589). Preserve all DSP, layout, parameters and schema 32.

## v1.47.1 — BASS expansion, stage 2

- Append Resonant Cut and Bass Dynamics, bringing BASS to 13 modes. Add independent crossover, stereo-linked low-band compression, shelf, low-mid clarity, mono bass, mid-only processing, low-band audition and 30 Hz rumble filtering.
- Use KICK-style PROCESS/MANAGE lower-row radios with compact controls; retain the standard display, full tooltip titles and common MIX/COMP. Remember the selected section per instance. Local MIX blends the complete BASS stage, and neutral management settings leave the existing DSP unchanged.
- Append four continuous sequencer targets (147–150), increase schema to 32, and retain host migration. Delete the previous development INIT preset to regenerate it.
- Standalone tests passed at 32–192 kHz, including sample-exact comparison of all 11 v1.47.0 modes at neutral management settings, low-band selectivity and mono compatibility measurements. Windows build and PHI visual/listening checks pending.

## v1.47.0 — BASS expansion, stage 1

- Append Saturation, Octave Up, Synthesis and Wavefold to the original seven BASS modes, retaining existing choice indices and sample-exact legacy processing at default MIX. New modes apply low-band corrections to the original input; the Synthesis sine follows input level and uses FREQ.
- Add DRIVE, SOFT (Softening) and local MIX with smooth automation and sequencer/MIDI Learn support. Use a single six-column compact BASS page with the original 234 × 154 display; no new tab.
- Append three sequencer targets and increment sound preset schema to 31 (146 choices). Existing host state migrates with neutral legacy defaults; development presets must use the current schema. Remove the old generated INIT manually to allow recreation.
- Standalone DSP tests pass at 32–192 kHz, including measured mode strength, octave generation, silence, mono equality, moving parameters and sample-exact comparison of all seven legacy modes against v1.46.5. Windows/PHI listening and build pending.

## v1.46.5 — Standard Maximize display size

- Use the same fixed 234 × 154 design-pixel display rectangle at (220, 70) as the standard FX displays. Do not derive Maximize display width from the knob grid. Internal meter layout remains responsive, with all readouts and MATCH contained within its bounds. Preserve the equidistant knob grid, tooltips, other FX layout and DSP. Standalone meter/caption and tooltip audits passed; Windows/PHI visual check pending.

## v1.46.4 — Consistent control help

- Restore the Template information-strip tooltip format: full local control name followed by a concise functional description, no plug-in/module prefix on individual controls and no duplicate title. Preserve full host/automation names, IDs and the abbreviated visible captions.
- Resolve the owning rotary or dropdown before any internal JUCE value/selected-item child. Share identical help between captions, bodies, numeric readouts and arrows, including sequencer/Gate knobs. Remove generic Radiance/Sequencer fallback titles. Prevent background parameter updates from overwriting hover help.
- Correct stale Randomise help, redundant Delta/preset button help, and startup Template text; preserve all layout, theme and DSP behaviour. Source-level tooltip audit passed; Windows/PHI hover and build verification pending.

## v1.46.3 — Equidistant Maximize knob grid

- Use a single uniform horizontal pitch for all seven Maximize columns, measured from the widest adjacent natural header footprints across all modes. Retain the two aligned rows, knob dimensions, full-size inline captions, quality controls and responsive meter. Other FX layouts, DSP and parameters are unchanged. Standalone caption and meter geometry tests passed; Windows/PHI visual verification pending.

## v1.46.2 — Maximize display and cursor

- Shorten only the Maximize AMOUNT caption to AMT, retaining the full parameter and tooltip name. The measured caption grid releases space for a wider display.
- Fit both graphs, MATCH, gain reduction, crest, estimated true peak and loudness/reset readouts to the actual display bounds, without reducing text size. Recalculate geometry on resize.
- Use the standard arrow on the display surface; preserve the hand cursor on MATCH. Integrated loudness reset remains functional. No DSP or parameter changes. Standalone layout and DSP regression tests passed; Windows/PHI visual validation pending.

## v1.46.1 — Build warning fix

- Rename the local font variable in ParameterDragLabel::naturalInlineExtents to captionFont, avoiding MSVC warning C4458 (shadowing juce::Label::font). No layout, font, DSP, parameter or behaviour changes.

## v1.46.0 — Restore standard single-line knob headers

- Begin v1.46.x version series. Restore inline double-colon markers on every FX and sequencer header. Keep the exact caption, font size, natural glyph proportions and knob-centred alignment.
- Reserve asymmetric measured text extents and pack MAXIMIZE/KICK columns without overlaps, preserving their row positions and rotary dimensions. Restore the shared sequencer vertical knob/header geometry.
- No DSP, parameter, state, theme, or latency changes. Standalone layout geometry and DSP regression tests pass; Windows/PHI rendering pending.

## v0.1.46 — Natural typography and room for full captions

- Remove horizontal font scaling across Radiance. Size MAXIMIZE columns from normal font advances (at least 58 px), slightly reduce the meter width and put the full-size :: markers on their own row. Preserve the rotary sizes, centres and quality control positions. Give other FX captions more room, use separate marker rows where necessary, and reserve space in the sequencer.
- Remove the special smaller TARGET readout font; show its full numeric value at normal size with LUFS identified by the full tooltip. Retain unchanged continuous parameters, DSP, latency, theme and preset state.
- Add mandatory typography rule to project AGENTS.md and separately deliver updated Template v0.1.81 AGENTS.md. Standalone caption and regression tests passed; Windows build and PHI rendering pending.

## v0.1.45 — Centre FX captions and align MAXIMIZE selectors

- Keep all draggable knob captions centred on the knob, independently of the double-colon marker. Horizontally fit the caption and marker only when necessary without shifting the caption or reducing font height.
- Rename the KICK Pressure caption to PRESS; retain the full parameter name, tooltip, IDs and DSP.
- Align LOOK and MODE at x=684 with matching 76×20 dropdowns; align LOOK/OS headers with the lower knob headers. Match OS width (58 px) to the two square buttons and their 6 px gap.
- No engine, parameter, latency, theme or preset changes. Standalone caption geometry and DSP tests pass; Windows/PHI visual confirmation pending.

## v0.1.44 — FX header and MAXIMIZE layout refinement

- Correct whole-Hz value formatting (including TRANSIENT FREQ) without changing continuous knob travel, and tidy compact MAXIMIZE TARGET text so the LUFS unit fits.
- Enlarge FX knob captions by 1 px; fit the full double-colon drag marker and caption together whenever a centred caption would clip the marker.
- Remove the MAXIMIZE PROTECT view/button and its obsolete navigation state. Keep mode-specific controls at lower left and place TRANS/BASS directly beneath REL/HOLD in every mode. Stack LOOK/OS above MODE/TP/Δ on the lower right, retaining 6 px horizontal spacing, 76×20 MODE and 26×26 toggles.
- No DSP, parameter IDs, defaults, schema or theme-persistence changes. Standalone regression and static layout checks pass; Windows/PHI visual confirmation pending.

## v0.1.43 — Free knob travel and stronger TRANSIENT

- Remove all non-bipolar detents and continuous knob interval rounding, including FX, sequencer, Gate and THEME controls. Keep only genuine bipolar neutral detents and integral discrete selections. Use smooth offset-exponential GUI travel for skewed unipolar knobs; retain parameter endpoints, defaults and host-normalised mapping. Update sequencer animation to follow the actual knob travel.
- Strengthen the dedicated TRANSIENT effect in all five modes with more sensitive onset recognition and increased attack/sustain boost, while keeping stereo-linked control, two-stage smoothing, slow programme reserve and exact neutral response. Strong settings may require OUT trim.
- Standalone control-map and DSP tests pass at 32–192 kHz, including previous MAXIMIZE live and quality tests. No changes to MAXIMIZE DSP, global theme persistence, layout or parameter schema. Windows VST3/PHI GUI and listening test pending.

## v0.1.42 — Live MAXIMIZE quality switching

- Remove the stop/restart audio requirement for LOOK, OS and TP. Build a replacement path on the message thread, warm it with actual input, crossfade over 8 ms, retire the old path off the audio thread and notify host PDC of the new latency. Apply directly when callbacks are idle. No allocated memory or host notifications in processBlock.
- Keep the entire output branch aligned per path, including global dry, local DELTA, downstream Gate, MIX, OUT and bypass. Preserve original zero-latency DSP when all quality settings are Off. Short overlap may cause a timing/phase artifact; host dynamic PDC behaviour is host-dependent.
- Standalone regression tests verify the zero-delay original core/final mix bit-exactly, all 48 quality configurations at 32–192 kHz, repeated live transitions without a silent gap on constant audio, and parallel bypass/dry alignment. Windows VST3 and PHI dynamic PDC testing remain pending. Parameter schema and theme settings unchanged.

## v0.1.41 — MAXIMIZE protection and monitoring

- Full Lookahead, Oversampling and True Peak tooltip titles; LOOK choices are Off, 1, 2, 5, 10 and 20 ms in numeric order, with unchanged IDs. TP is now a 26×26 themed toggle just left of Δ; 6 px between all quality/mode dropdowns and both buttons. Maintain 76×20 MODE.
- Add neutral-by-default TRANS and BASS protection (0–100%) using stereo-linked attack and low-band energy detection to reduce added drive without bypassing the ceiling. PROTECT switches the contextual lower two knobs; Clean shows protection directly. Per-instance page recall. Append two sequencer/MIDI/automation targets (schema 30, 143 targets).
- Add temporary MATCH audition (400 ms RMS estimate, attenuation only, smooth transitions, mutually exclusive with Δ); measure crest factor and estimated 4× true peak before MATCH/global mix. Display measurements run only while visible and powered. Keep original TARGET and LUFS feedback unchanged.
- Standalone protection, gain-match, crest and estimated true-peak tests pass at 32–192 kHz; previous quality and mastering tests pass. Windows VST3 compilation and listening/GUI checks remain pending.

## v0.1.40 — MAXIMIZE quality stage

- Add optional LOOK (Off/1/2/5/10/20 ms), OS (Off/2×/4×/8×) and TP (Off/On). Predictive linked lookahead, polyphase FIR oversampling and 4× estimated reconstructed-peak protection with a 0.5 dB safety reserve. TP is not certified. All Off retains the existing zero-latency sound and core.
- Report the combined integer latency to the host. Align global dry/wet, local DELTA, final controls and internal/host bypass. Quality choices are saved but non-automatable; apply when transport stops or audio is idle, otherwise at host re-prepare. A star indicates pending settings. Keep latency stable through FX power changes.
- Contextual lower knob slots, 20 px MODE and quality dropdowns, unchanged MODE width and DELTA styling. Schema 29 (141 sequencer targets unchanged). Existing host projects migrate; old development INIT must be removed manually to regenerate.
- Standalone tests passed dry/impulse alignment across 160 configurations, 4/8× reconstructed-peak stress tests, alias reduction and previous mastering regression at 32–192 kHz. Windows VST3 compilation, host PDC/transport and visual/listening verification remain pending.

## v0.1.39 — MAXIMIZE layout and Delta styling

- Replace the DELTA text button with a 26×26 uppercase Greek delta icon, using the exact shared THEME/BROWSER toggle renderer and themed yellow active/standard inactive ink.
- Place all twelve MAXIMIZE knobs on a fixed seven-column grid; inactive mode-specific parameters remain visible and disabled using the shared sequencer dimming renderer. Align MODE caption with the lower knob captions and both dropdown and delta button with the actual rotary centre.
- GUI only; retain monitoring behaviour, parameter schema, DSP, global themes and presets. Source layout and standalone DSP checks passed; actual Windows GUI verification remains pending.

## v0.1.38 — Windows build fix

- Fix MSVC C2589 at PluginProcessor.cpp line 2995: prevent the Windows min macro from expanding the MAXIMIZE PUMP release clamp. Preserve the original calculation, all DSP, parameter schema and features.
- Verify the corrected expression with a Windows-style min macro and rerun standalone mastering tests. Windows VST3 compilation remains pending.

## v0.1.37 — MAXIMIZE mastering controls and loudness metering

- Add PUMP (−100–100%, original release at zero), LINK (0–100%, original full linkage at 100%) and TARGET (OFF or −30 to −6 LUFS). Target uses slow, bounded feedback from the local output and does not chase silence; sample ceiling remains authoritative. Append three targets (schema 28, 141 targets). Retain all five original modes and zero latency.
- Add local-output LUFS M/S/I with 400 ms / 3 s windows and K-weighted absolute/relative gating. Preallocated histogram approximates the relative gate at 0.05 LU. Click the LUFS strip to reset integrated loudness. No meter processing with hidden/inactive panel unless TARGET is enabled; no certification or true-peak claim.
- Add temporary DELTA monitoring of the MAXIMIZE residual; excludes global dry mix, respects OUT and bypass, clears when switching away/closing or powering off. Compact two-row layout with no additional subpage.
- Standalone tests at 32–192 kHz pass mono/stereo 997 Hz reference readings, gated silence/reset, all five modes bit-exact at new defaults, distinct stereo linkage, pump release and steady target convergence with bounded correction. Windows VST3 build, host and visual/listening tests remain pending. Lookahead, oversampling and true-peak limiting are the subsequent latency-managed quality stage.

## v0.1.36 — Display suspension, CPU improvements and DRUMS response

- Suspend capture, FFT, envelope/scopes and analytical display work for powered-off engines and hidden pages. Use static themed OFF panels without hiding controls. KICK FIND may temporarily capture input when the engine is off. Stop automatically when the search completes, times out or its page closes.
- Centralise display activity policy and check the engine power on the audio thread. Clear live view state on power changes; add session rejection to short FFT mailboxes so paused pending frames do not reappear on restart. Preserve existing queue ownership rules.
- Cache logarithmic FFT bin mapping across traces and repaints, rebuilding only when sample rate, window length or display width changes. Preserve peak-bin rendering.
- Align both DRUMS knob rows on the same five-column grid. Make ATT and REL independent signed onset and tail shapers away from 100%, in addition to scaling per-band timing. Start DRUMS processing for either timing control alone; retain exact previous output at 100%. Calculate only the relevant onset or decay division for each band.
- Pass standalone tests at 32–192 kHz: bit-exact prior defaults, independent ATT/REL, signed shaping, stable sweeps, stereo, exact neutral/dry endpoints and silence/reset. Capture pause/resume tests reject stale windows. Standalone stereo DRUMS microbenchmark (48 kHz input, default timing, 1.44M samples, median of five) improved from 69.6 ms to 55.7 ms on the test machine; full Windows/PHI CPU, GUI and listening tests remain pending. Preserve schema 27, 138 targets, presets, INIT, other engines and global theme.

## v0.1.35 — Expanded DRUMS and current-format presets

- Add ATT (25–400%), REL (25–400%) and SENS (25–200%) detector controls. Timing scales the independent fast/slow envelope time constants per band; sensitivity adjusts onset and tail contrast and the detector floor. Defaults of 100% preserve the previous response exactly. Cache timing at control rate and smooth controls without resetting filter or detector histories.
- Arrange nine compact knobs in two rows; retain the existing measured INPUT/OUTPUT display and all five signed shaping controls, plus local MIX. Append three sequencer/automation/MIDI targets (schema 27, 138 targets).
- Reject outdated sound preset schemas and require a complete, valid current .radpreset parameter set; no obsolete preset extension or migration support. Retain host-project migration separately so existing PHI development sessions can still load. Preserve exact Template factory INIT creation and never overwrite existing INIT; remove an earlier generated INIT manually if present after a schema update.
- Verify previous DRUMS regression tests and exact v0.1.34 output with detector defaults at 32–192 kHz. Verify distinct ATT/REL/SENS response, linked stereo, finite sweeps, exact neutral/dry endpoints and silence. Strict preset validation tests with local JUCE stand-ins pass current presets, obsolete schema rejection, invalid/missing/unknown/duplicate fields, instance isolation and host migration. Windows VST3 compilation, live preset validation and GUI/listening tests remain pending.

## v0.1.34 — Factory INIT and preset extension

- Adopt the exact Template v0.1.81 factory INIT creation mechanism with Radiance identity. Create Presets/Default/INIT.radpreset from the immutable factory state when missing; never overwrite existing INIT or automatically load it.
- Use .radpreset for sound preset browsing, saving, loading and copying; do not change user sequence extensions or preset XML/state schema. Old development presets can be renamed manually.
- Extend the build preflight to cover all current source headers, including KICK and DRUMS. Preserve all DSP, GUI, global theme persistence, MIDI Learn, sequencer/Gate and per-instance page recall.
- Verify exact INIT method parity, source-header checklist and unchanged DSP/shared theme headers. DRUMS standalone regression passes at 32–192 kHz; Windows VST3 build and preset filesystem tests in host remain pending.

## v0.1.33 — Drums Shape

- Add the twelfth engine, DRUMS, in the sixth right selector slot with an independent automatable power LED and per-instance page recall. Process after KICK and before EXCITE.
- Add complementary four-band linked envelope processing: bipolar PUNCH, BODY, SNAP, SIZZLE and ROOM, plus local unipolar MIX. Neutral controls preserve input exactly; smoothed enable and parameters, inactive block skip, no lookahead or hidden limiting.
- Add a separate measured input/output peak envelope using the existing preallocated capture and theme colours. Six compact controls in two rows, with no mode switch.
- Append six sequencer target choices (schema 26, 135 targets); preserve existing indices, DSP and theme persistence.
- Pass standalone frequency selectivity, dynamics, mix, stereo and capture tests at 32–192 kHz, plus recorded programme residual checks.

## v0.1.32 — Phase refinement and kick note

- Move the musical note below the KICK magnifier, without a NOTE: prefix.
- Add Dispersion SPACING (0–200%, original 100%); adjust the separation of the allpass stage tunings without an extra processing path.
- Add Stereo Phase LO CUT (OFF–600 Hz), a smoothed first-order high-pass on the side correction and generated side only, preserving the mono sum and original stereo bass path.
- Include both controls in the analytical response, automation, MIDI Learn and sequencer (schema 25, 129 targets; previous 127 indices unchanged).
- Verify exact original defaults across all five modes and response/mono-sum tests at 32–192 kHz. No other engine or theme changes.

## v0.1.31 — Kick layout refinement

- Replace FIND with a 20×20 magnifier button aligned to the FREQ rotary control; highlight during listening and report a timeout in its tooltip and information strip.
- Replace the lower-row page button with two unlabelled, linked compact amber radio buttons; preserve per-instance page recall and all processing regardless of selection.
- Shift both six-knob rows 10 px right, lift Shape 5 px, leave section titles and value boxes unchanged, and enlarge all Kick knob captions from 9 to 10 px. Keep long caption drag markers visible.
- GUI-only change; preserve DSP, parameters, sequencer and global theme persistence.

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
