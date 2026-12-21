# Standalone performance baseline

Compile the benchmark from the project root (GCC/Clang example):

```sh
g++ -std=c++17 -O3 -Isource tests/PerformanceBenchmark.cpp -o performance-benchmark
./performance-benchmark
```

Representative modes, fixed controls, stereo input, 512 frames per block;
best of three runs of 1000 blocks. On x86/x64, flush-to-zero and
denormals-are-zero match the audio callback. All timings include input copies
and a checksum. The host, editor, automation, display capture and complete
processor chain are not included. The idle reference measures the existing
zero-latency path, not the whole original processor. As this is a shared
execution environment, absolute timings can vary substantially.

| Engine / mode | 48 kHz (ns/stereo frame) | 96 kHz (ns/stereo frame) |
| --- | ---: | ---: |
| Neutral reference | 12.55 | 5.77 |
| Neutral fast path | 4.90 | 2.52 |
| Excite Selective | 77.76 | 64.38 |
| Bass Harmonics | 49.86 | 74.77 |
| Bass Manage | 33.48 | 46.96 |
| Air Harmonic | 50.35 | 79.37 |
| Warmth Tube | 29.40 | 49.61 |
| Presence Edge | 41.82 | 60.05 |
| Spectral Dynamics | 18.75 | 16.97 |
| Transient Multiband | 30.46 | 30.75 |
| Stereo Decorrelate | 8.30 | 9.97 |
| Phase Rotation | 18.85 | 36.64 |
| Maximize Adaptive | 14.59 | 26.31 |
| Maximize 2 ms / 4x / TP | 366.86 | 509.94 |
| Kick Shape | 26.88 | 28.01 |
| Kick Tone | 51.91 | 52.32 |
| Kick Enhance | 43.59 | 43.25 |
| Drums | 45.75 | 45.53 |

The isolated neutral render was approximately 56–61% faster in processing
time. This is not an estimate of full-plugin savings. For enabled engines the
benchmark is a starting baseline, not a before/after improvement claim.
Quality-enabled Maximize costs substantially more than the zero-latency
configuration, as expected. Use real Windows host measurements with the same
buffer size, sample rate, signal, effect settings and editor visibility
before making host CPU claims. The exact neutral-render and owner-map
comparisons and the existing standalone DSP and UI-source audits passed.

## EXCITE oversampling follow-up

The Selective-mode benchmark additionally measures the quality wrapper at
Off, 2x and 4x (same input and settings). A separate run gave:

| EXCITE quality | 48 kHz (ns/stereo frame) | 96 kHz (ns/stereo frame) |
| --- | ---: | ---: |
| Direct original generator | 67.83 | 68.29 |
| Quality Off | 71.94 | 74.54 |
| 2x | 287.87 | 283.58 |
| 4x | 571.35 | 577.71 |

This measures isolated cost only; the optional filtering and nonlinear
processing increase CPU usage. Off continues to skip both resamplers.

The separate `ExciteOversamplingTests.cpp` measures the folded third harmonic
for a sine at 0.225 times the input sample rate, using Odd mode and ORDER
60%. The measured alias reduction relative to Off was approximately:

| Sample rate | 2x | 4x |
| --- | ---: | ---: |
| 32 kHz | 38.6 dB | 40.9 dB |
| 44.1 kHz | 42.0 dB | 45.2 dB |
| 48 kHz | 40.1 dB | 50.2 dB |
| 96 kHz | 44.9 dB | 46.0 dB |
| 192 kHz | 45.8 dB | 45.7 dB |

These are signal-specific measurements, not universal alias rejection.
The tests also verify retention of an in-band third harmonic, exact Off
output, independent channels, zero-level Selective output and finite output
during rapid quality changes. Full-host visual/audio verification remains
necessary.

## BASS oversampling follow-up

The same benchmark includes Wavefold with DRIVE at 100%. The base-rate
generator remains warm during oversampling to preserve period tracking and
immediate return to base-rate processing when a non-harmonic mode is chosen.

| BASS Wavefold quality | 48 kHz (ns/stereo frame) | 96 kHz (ns/stereo frame) |
| --- | ---: | ---: |
| Off | 125.75 | 68.32 |
| 2x | 513.28 | 334.33 |
| 4x | 631.22 | 578.60 |

These are isolated timings and vary with shared-machine load; they are not
host CPU percentages.

The separate `BassOversamplingTests.cpp` measures low-band aliases folded
from odd high-order harmonics of a 239 Hz, 1.6 peak-amplitude sine, using
Wavefold at DRIVE 100%, on a coherent one-second window. The measured RMS
of the selected alias bins was reduced by:

| Sample rate | 2x | 4x |
| --- | ---: | ---: |
| 32 kHz | 64.1 dB | 64.6 dB |
| 44.1 kHz | 63.9 dB | 64.1 dB |
| 48 kHz | 64.5 dB | 64.5 dB |

This particular test shows comparable rejection at 2x and 4x; 2x is a
reasonable initial quality/cost choice. It does not establish universal
alias rejection, or 4x superiority. Additional tests at 32–192 kHz verify
exact Off and unsupported-mode output, audible retention of correction
strength, equal-channel stereo processing, channel isolation, zero DRIVE
for the three drive-based shaping modes, stable quality/mode changes and
exact return to the warm original engine. Windows host checks are pending.

## AIR oversampling follow-up

The harmonic benchmark was repeated with the quality wrapper. Only the
filtered source's quadratic generator is oversampled; its shelf, source
and output filters, detectors and tone remain at the original rate.

| Harmonic Air quality | 48 kHz (ns/stereo frame) | 96 kHz (ns/stereo frame) |
| --- | ---: | ---: |
| Direct original generator | 53.73 | 81.15 |
| Off | 54.81 | 90.12 |
| 2x | 186.75 | 228.35 |
| 4x | 304.83 | 298.81 |

These are isolated timings from a shared execution environment, not
host CPU percentages; run-to-run variation is expected.

`AirOversamplingTests.cpp` uses a 0.34 Fs sine, FREQ 16 kHz,
HARM 100%, and measures the folded second harmonic at 0.32 Fs.

| Sample rate | 2x reduction | 4x reduction |
| --- | ---: | ---: |
| 32 kHz | 64.8 dB | 54.8 dB |
| 44.1 kHz | 66.5 dB | 55.8 dB |
| 48 kHz | 65.3 dB | 54.9 dB |
| 96 kHz | 66.5 dB | 56.2 dB |
| 192 kHz | 70.1 dB | 56.1 dB |

These measurements are signal-specific; 4x is not uniformly better than
2x. At 192 kHz the original alias was already much smaller. In a separate
in-band test (0.1 Fs input, second harmonic at 0.2 Fs) harmonic amplitude
remained within 3% of Off. The original AIR implementation was compared
directly against the refactored native path and matched sample-exactly
at all five test rates; HARM=0 shelf and other modes remained exact.
Host checks are pending.

## WARMTH oversampling follow-up

Tube quality timings, with source filtering/detectors/linear lift/tone
at the host rate and only the nonlinear curve outputs oversampled:

| Tube quality | 48 kHz (ns/stereo frame) | 96 kHz (ns/stereo frame) |
| --- | ---: | ---: |
| Direct original generator | 25.39 | 42.16 |
| Off | 28.46 | 48.24 |
| 2x | 194.24 | 251.97 |
| 4x | 326.83 | 440.47 |

These are isolated timings, not host CPU percentages. Shared-machine
timings vary between runs.

`WarmthOversamplingTests.cpp` uses a 0.34 Fs sine, FREQ 2400 Hz, DRIVE
100%, BIAS 0%, and measures the folded second harmonic at 0.32 Fs in Tube.

| Sample rate | 2x reduction | 4x reduction |
| --- | ---: | ---: |
| 32 kHz | 65.2 dB | 56.2 dB |
| 44.1 kHz | 64.7 dB | 56.0 dB |
| 48 kHz | 64.9 dB | 55.7 dB |
| 96 kHz | 65.2 dB | 56.4 dB |
| 192 kHz | 66.3 dB | 55.9 dB |

Both quality modes reduced representative folded products in all five
WARMTH modes; the measurements are stimulus-specific, and 4x does not
always outperform 2x. A separate in-band test used a sine at 0.02 Fs,
measuring the third harmonic for Tape/Transformer and second for
Tube/Bloom/Console: amplitudes remained within 0.4% of Off. The original
WARMTH implementation was compared directly against the native refactor
at all five sample rates and matched sample-exactly. The tests also
cover stereo identity, channel isolation, silence/reset and repeated mode
and quality changes. Host checks are pending.

## PRESENCE oversampling follow-up

| Edge quality | 48 kHz (ns/stereo frame) | 96 kHz (ns/stereo frame) |
| --- | ---: | ---: |
| Direct original generator | 44.07 | 45.58 |
| Off | 44.71 | 45.35 |
| 2x | 172.00 | 172.41 |
| 4x | 288.01 | 284.98 |

These are isolated best-of-three timings, not plugin/host CPU percentages.
At FREQ 6000 Hz, a 0.34 Fs sine with HARM 100% produced the following
folded second harmonic reductions at 0.32 Fs:

| Sample rate | 2x reduction | 4x reduction |
| --- | ---: | ---: |
| 32 kHz | 65.5 dB | 55.0 dB |
| 44.1 kHz | 64.0 dB | 55.2 dB |
| 48 kHz | 63.5 dB | 54.7 dB |

At higher rates the original folded product is already tiny due to source
filtering, so a reduction figure is not useful. Results are specific to
this stimulus; 4x does not necessarily beat 2x. A separate in-band
measurement at 0.025 Fs retained the second harmonic within 10% of Off.
The native refactor was compared directly with v1.56.0 through all five
modes at 32–192 kHz and matched sample-exactly. Standalone tests also cover
Off, unsupported modes, HARM=0, stereo independence, silence, reset and
quality switching. Windows host listening/CPU and GUI build checks pending.

## KICK oversampling follow-up

| Active stage and OS | 48 kHz (ns/stereo frame) | 96 kHz (ns/stereo frame) |
| --- | ---: | ---: |
| Tone Off | 51.50 | 52.34 |
| HEAT 2x | 169.74 | 168.34 |
| HEAT 4x | 287.43 | 288.20 |
| Enhance Off | 46.58 | 46.34 |
| CLIP 2x | 163.35 | 163.54 |
| CLIP 4x | 259.03 | 257.15 |

These timings are for complete standalone Tone/Enhance stages, not VST host
CPU. The quality choices cost extra only on their active nonlinear curves.
A 0.8-amplitude sine at 0.23 Fs with HEAT or CLIP at 100% produced the
following third-harmonic folded component reductions, measured at 0.31 Fs:

| Curve | 2x | 4x |
| --- | ---: | ---: |
| HEAT | 57.5 dB | 71.4 dB |
| CLIP | 58.0 dB | 62.2 dB |

These stimulus-specific results held at all five tested sample rates
(32, 44.1, 48, 96 and 192 kHz); they do not imply alias-free audio.
In-band fundamental and third-harmonic amplitudes were within 10% of
native at 0.01 Fs. A 55 Hz isolated sine with CLIP 100% retained peak
levels close to the nominal 0.2 ceiling; the causal wet FIR can overshoot,
so this is not a true-peak ceiling. Randomized comparisons against the
v1.57.0 Tone and Enhance headers matched sample-exactly at OS Off.
Tests additionally cover neutral HEAT/CLIP, mono/stereo, channel isolation,
silence/reset and rapid quality changes. Full host tests remain pending.
