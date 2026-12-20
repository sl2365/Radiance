#pragma once

#include <JuceHeader.h>
#include "SequencerTargetOwnership.h"
#include <array>
#include <algorithm>
#include <cmath>

namespace radiancefx::sequencer
{
constexpr int bankCount = 3;
constexpr int stepCount = 32;
// Gate parameters are deliberately shared; all other sequence IDs are bank-local.
inline juce::String bankId(const juce::String& id, int bank)
{
    return bank == 0 || id.startsWith("sequencerGate") ? id : id + "_b" + juce::String(bank + 1);
}
inline int bankForId(const juce::String& id)
{
    return id.endsWith("_b2") ? 1 : id.endsWith("_b3") ? 2 : 0;
}
inline juce::String baseId(const juce::String& id)
{
    return bankForId(id) == 0 ? id : id.dropLastCharacters(3);
}

constexpr int targetSlotCount = 16;
constexpr int rateChoiceCount = 14;

enum class Direction
{
    loop = 0,
    bounce,
    reverse,
    played,
    random,
    once
};

enum class GateStepMode
{
    off = 0,
    shortStep,
    longStep,
    rest
};

enum class Waveform
{
    saw = 0,
    sawDouble,
    sawDown,
    sawDownDouble,
    sine,
    sineDouble,
    triangle,
    triangleDouble,
    pulse25,
    pulse25Double,
    square,
    squareDouble,
    pulse75,
    pulse75Double
};

struct TargetInfo
{
    const char* parameterId;
    const char* displayName;
};

inline constexpr std::array<TargetInfo, 163> targets
{{
    { "mix", "Dry / Wet" },
    { "output", "Output" },
    { "exciteAmount", "Excite Amount" },
    { "sequencerAttack", "Seq Attack" },
    { "sequencerRelease", "Seq Release" },
    { "sequencerPeak", "Seq Depth" },
    { "sequencerMove", "Seq Offset" },
    { "sequencerStart", "Seq Start" },
    { "sequencerEnd", "Seq End" },
    { "sequencerGateShortLength", "Gate Short" },
    { "sequencerGateLongLength", "Gate Long" },
    { "sequencerAttack_b2", "S2 Att" },
    { "sequencerRelease_b2", "S2 Rel" },
    { "sequencerPeak_b2", "S2 Depth" },
    { "sequencerMove_b2", "S2 Offset" },
    { "sequencerStart_b2", "S2 Start" },
    { "sequencerEnd_b2", "S2 End" },
    { "sequencerAttack_b3", "S3 Att" },
    { "sequencerRelease_b3", "S3 Rel" },
    { "sequencerPeak_b3", "S3 Depth" },
    { "sequencerMove_b3", "S3 Offset" },
    { "sequencerStart_b3", "S3 Start" },
    { "sequencerEnd_b3", "S3 End" },
    { "sequencerGateAttack", "Gate Att" },
    { "sequencerGateRelease", "Gate Rel" },
    { "exciteFocus", "Excite Focus" },
    { "bassAmount", "Bass Amount" },
    { "bassFrequency", "Bass Freq" },
    { "airAmount", "Air Amount" },
    { "airFrequency", "Air Freq" },
    { "warmthAmount", "Warmth Amount" },
    { "warmthFrequency", "Warmth Freq" },
    { "presenceAmount", "Presence Amount" },
    { "presenceFrequency", "Presence Freq" },
    { "spectralAmount", "Spectral Amount" },
    { "spectralResponse", "Spectral Resp" },
    { "transientAttack", "Transient Attack" },
    { "transientSustain", "Transient Sustain" },
    { "stereoWidth", "Stereo Width" },
    { "stereoFrequency", "Stereo Freq" },
    { "phaseAmount", "Phase Amount" },
    { "phaseFrequency", "Phase Freq" },
    { "maximizeAmount", "Maximize Amount" },
    { "maximizeCeiling", "Maximize Ceiling" },
    { "phaseQ", "Phase Q" },
    { "phaseStages", "Phase Stages" },
    { "phaseColour", "Phase Colour" },
    { "phaseOffset", "Phase Offset" },
    { "phaseSpread", "Phase Spread" },
    { "exciteDrive", "Excite Drive" },
    { "exciteOrder", "Excite Order" },
    { "exciteTone", "Excite Tone" },
    { "exciteDynamics", "Excite Dyn" },
    { "bassShape", "Bass Shape" },
    { "bassLowCut", "Bass Low Cut" },
    { "bassDynamics", "Bass Dyn" },
    { "bassResponse", "Bass Resp" },
    { "bassHarmonic", "Bass Harm" },
    { "bassSubBlend", "Bass Sub" },
    { "bassBody", "Bass Body" },
    { "airShape", "Air Shape" },
    { "airTone", "Air Tone" },
    { "airDynamics", "Air Dyn" },
    { "airResponse", "Air Resp" },
    { "airHarmonic", "Air Harm" },
    { "airGuard", "Air Guard" },
    { "warmthDrive", "Warmth Drive" },
    { "warmthShape", "Warmth Shape" },
    { "warmthTone", "Warmth Tone" },
    { "warmthDynamics", "Warmth Dyn" },
    { "warmthComp", "Warmth Comp" },
    { "warmthBias", "Warmth Bias" },
    { "warmthBody", "Warmth Body" },
    { "presenceShape", "Presence Shape" },
    { "presenceTone", "Presence Tone" },
    { "presenceDynamics", "Presence Dyn" },
    { "presenceResponse", "Presence Resp" },
    { "presenceAttack", "Presence Attack" },
    { "presenceMask", "Presence Mask" },
    { "presenceGuard", "Presence Guard" },
    { "presenceHarmonic", "Presence Harm" },
    { "spectralTilt", "Spectral Tilt" },
    { "spectralFocus", "Spectral Focus" },
    { "spectralWidth", "Spectral Width" },
    { "spectralRange", "Spectral Range" },
    { "spectralLift", "Spectral Lift" },
    { "spectralCut", "Spectral Cut" },
    { "spectralAttack", "Spectral Attack" },
    { "transientSensitivity", "Transient Sens" },
    { "transientAttackTime", "Transient At Time" },
    { "transientSustainTime", "Transient Su Time" },
    { "transientSoftness", "Transient Soft" },
    { "transientDetectorFrequency", "Transient Freq" },
    { "transientDecayTime", "Transient Decay" },
    { "transientBodyWeight", "Transient Body" },
    { "stereoLowCut", "Stereo Lo Cut" },
    { "stereoGuard", "Stereo Guard" },
    { "stereoResponse", "Stereo Resp" },
    { "stereoFocusQ", "Stereo Q" },
    { "stereoDiffusion", "Stereo Diff" },
    { "stereoSpread", "Stereo Spread" },
    { "stereoTarget", "Stereo Target" },
    { "maximizeRelease", "Maximize Release" },
    { "maximizeHold", "Maximize Hold" },
    { "maximizeKnee", "Maximize Knee" },
    { "maximizeDensity", "Maximize Density" },
    { "maximizeResponse", "Maximize Resp" },
    { "maximizeAdapt", "Maximize Adapt" },
    { "maximizeClipMix", "Maximize Clip" },
    { "kickFrequency", "Kick Freq" },
    { "kickSub", "Kick Sub" },
    { "kickTail", "Kick Tail" },
    { "kickDeboom", "Kick Deboom" },
    { "kickThump", "Kick Thump" },
    { "kickClick", "Kick Click" },
    { "kickLowCut", "Kick Low Cut" },
    { "kickLow", "Kick Low" },
    { "kickMid", "Kick Mid" },
    { "kickAir", "Kick Air" },
    { "kickDepth", "Kick Depth" },
    { "kickHeat", "Kick Heat" },
    { "kickPressure", "Kick Pressure" },
    { "kickComp", "Kick Comp" },
    { "kickPunch", "Kick Punch" },
    { "kickClip", "Kick Clip" },
    { "kickWidth", "Kick Width" },
    { "kickMix", "Kick Mix" },
    { "phaseSpacing", "Phase Spacing" },
    { "phaseLowCut", "Phase Low Cut" },
    { "drumsPunch", "Drums Punch" },
    { "drumsBody", "Drums Body" },
    { "drumsSnap", "Drums Snap" },
    { "drumsSizzle", "Drums Sizzle" },
    { "drumsRoom", "Drums Room" },
    { "drumsMix", "Drums Mix" },
    { "drumsAttack", "Drums Attack" },
    { "drumsRelease", "Drums Release" },
    { "drumsSensitivity", "Drums Sensitivity" },
    { "maximizePump", "Maximize Pump" },
    { "maximizeLink", "Maximize Link" },
    { "maximizeTarget", "Maximize Target" },
    { "maximizeTransientProtect", "Maximize Transient Protection" },
    { "maximizeBassProtect", "Maximize Bass Protection" },
    { "bassDrive", "Bass Drive" },
    { "bassSoften", "Bass Softening" },
    { "bassMix", "Bass Mix" },
    { "bassCross", "Bass Crossover" },
    { "bassComp", "Bass Compression" },
    { "bassShelf", "Bass Shelf" },
    { "bassClarity", "Bass Clarity" },
    { "stereoDelay", "Stereo Delay" },
    { "stereoLowWidth", "Stereo Low Width" },
    { "transientHighAttack", "Transient High Attack" },
    { "transientHighSustain", "Transient High Sustain" },
    { "exciteBandFrequency", "Excite Band Frequency" },
    { "exciteBandwidth", "Excite Bandwidth" },
    { "exciteSecond", "Excite Second Harmonic" },
    { "exciteThird", "Excite Third Harmonic" },
    { "exciteFourth", "Excite Fourth Harmonic" },
    { "spectralSensitivity", "Spectral Sensitivity" },
    { "spectralDynamicAttack", "Spectral Dynamic Attack" },
    { "spectralSustain", "Spectral Sustain" },
    { "spectralBoostFloor", "Spectral Boost Floor" }
}};

inline constexpr int mixTargetChoice = 1;
inline constexpr int outputTargetChoice = 2;
inline constexpr int exciteAmountTargetChoice = 3;
inline constexpr int sequencerAttackTargetChoice = 4;
inline constexpr int sequencerReleaseTargetChoice = 5;
inline constexpr int sequencerDepthTargetChoice = 6;
inline constexpr int sequencerOffsetTargetChoice = 7;
inline constexpr int sequencerStartTargetChoice = 8;
inline constexpr int sequencerEndTargetChoice = 9;
inline constexpr int sequencerGateShortTargetChoice = 10;
inline constexpr int sequencerGateLongTargetChoice = 11;
inline constexpr int sequencerGateAttackTargetChoice = 24;
inline constexpr int sequencerGateReleaseTargetChoice = 25;
inline constexpr int exciteFocusTargetChoice = 26;
inline constexpr int bassAmountTargetChoice = 27;
inline constexpr int bassFrequencyTargetChoice = 28;
inline constexpr int airAmountTargetChoice = 29;
inline constexpr int airFrequencyTargetChoice = 30;
inline constexpr int warmthAmountTargetChoice = 31;
inline constexpr int warmthFrequencyTargetChoice = 32;
inline constexpr int presenceAmountTargetChoice = 33;
inline constexpr int presenceFrequencyTargetChoice = 34;
inline constexpr int spectralAmountTargetChoice = 35;
inline constexpr int spectralResponseTargetChoice = 36;
inline constexpr int transientAttackTargetChoice = 37;
inline constexpr int transientSustainTargetChoice = 38;
inline constexpr int stereoWidthTargetChoice = 39;
inline constexpr int stereoFrequencyTargetChoice = 40;
inline constexpr int phaseAmountTargetChoice = 41;
inline constexpr int phaseFrequencyTargetChoice = 42;
inline constexpr int maximizeAmountTargetChoice = 43;
inline constexpr int maximizeCeilingTargetChoice = 44;
inline constexpr int phaseQTargetChoice = 45;
inline constexpr int phaseStagesTargetChoice = 46;
inline constexpr int phaseColourTargetChoice = 47;
inline constexpr int phaseOffsetTargetChoice = 48;
inline constexpr int phaseSpreadTargetChoice = 49;
inline constexpr int exciteDriveTargetChoice = 50;
inline constexpr int exciteOrderTargetChoice = 51;
inline constexpr int exciteToneTargetChoice = 52;
inline constexpr int exciteDynamicsTargetChoice = 53;
inline constexpr int bassShapeTargetChoice = 54;
inline constexpr int bassLowCutTargetChoice = 55;
inline constexpr int bassDynamicsTargetChoice = 56;
inline constexpr int bassResponseTargetChoice = 57;
inline constexpr int bassHarmonicTargetChoice = 58;
inline constexpr int bassSubBlendTargetChoice = 59;
inline constexpr int bassBodyTargetChoice = 60;
inline constexpr int airShapeTargetChoice = 61;
inline constexpr int airToneTargetChoice = 62;
inline constexpr int airDynamicsTargetChoice = 63;
inline constexpr int airResponseTargetChoice = 64;
inline constexpr int airHarmonicTargetChoice = 65;
inline constexpr int airGuardTargetChoice = 66;
inline constexpr int warmthDriveTargetChoice = 67;
inline constexpr int warmthShapeTargetChoice = 68;
inline constexpr int warmthToneTargetChoice = 69;
inline constexpr int warmthDynamicsTargetChoice = 70;
inline constexpr int warmthCompTargetChoice = 71;
inline constexpr int warmthBiasTargetChoice = 72;
inline constexpr int warmthBodyTargetChoice = 73;
inline constexpr int presenceShapeTargetChoice = 74;
inline constexpr int presenceToneTargetChoice = 75;
inline constexpr int presenceDynamicsTargetChoice = 76;
inline constexpr int presenceResponseTargetChoice = 77;
inline constexpr int presenceAttackTargetChoice = 78;
inline constexpr int presenceMaskTargetChoice = 79;
inline constexpr int presenceGuardTargetChoice = 80;
inline constexpr int presenceHarmonicTargetChoice = 81;
inline constexpr int spectralTiltTargetChoice = 82;
inline constexpr int spectralFocusTargetChoice = 83;
inline constexpr int spectralWidthTargetChoice = 84;
inline constexpr int spectralRangeTargetChoice = 85;
inline constexpr int spectralLiftTargetChoice = 86;
inline constexpr int spectralCutTargetChoice = 87;
inline constexpr int spectralAttackTargetChoice = 88;
inline constexpr int transientSensitivityTargetChoice = 89;
inline constexpr int transientAttackTimeTargetChoice = 90;
inline constexpr int transientSustainTimeTargetChoice = 91;
inline constexpr int transientSoftnessTargetChoice = 92;
inline constexpr int transientDetectorFrequencyTargetChoice = 93;
inline constexpr int transientDecayTimeTargetChoice = 94;
inline constexpr int transientBodyWeightTargetChoice = 95;
inline constexpr int stereoLowCutTargetChoice = 96;
inline constexpr int stereoGuardTargetChoice = 97;
inline constexpr int stereoResponseTargetChoice = 98;
inline constexpr int stereoFocusQTargetChoice = 99;
inline constexpr int stereoDiffusionTargetChoice = 100;
inline constexpr int stereoSpreadTargetChoice = 101;
inline constexpr int stereoTargetTargetChoice = 102;
inline constexpr int maximizeReleaseTargetChoice = 103;
inline constexpr int maximizeHoldTargetChoice = 104;
inline constexpr int maximizeKneeTargetChoice = 105;
inline constexpr int maximizeDensityTargetChoice = 106;
inline constexpr int maximizeResponseTargetChoice = 107;
inline constexpr int maximizeAdaptTargetChoice = 108;
inline constexpr int maximizeClipMixTargetChoice = 109;
inline constexpr int kickFrequencyTargetChoice = 110;
inline constexpr int kickSubTargetChoice = 111;
inline constexpr int kickTailTargetChoice = 112;
inline constexpr int kickDeboomTargetChoice = 113;
inline constexpr int kickThumpTargetChoice = 114;
inline constexpr int kickClickTargetChoice = 115;
inline constexpr int kickLowCutTargetChoice = 116;
inline constexpr int kickLowTargetChoice = 117;
inline constexpr int kickMidTargetChoice = 118;
inline constexpr int kickAirTargetChoice = 119;
inline constexpr int kickDepthTargetChoice = 120;
inline constexpr int kickHeatTargetChoice = 121;
inline constexpr int kickPressureTargetChoice = 122;
inline constexpr int kickCompTargetChoice = 123;
inline constexpr int kickPunchTargetChoice = 124;
inline constexpr int kickClipTargetChoice = 125;
inline constexpr int kickWidthTargetChoice = 126;
inline constexpr int kickMixTargetChoice = 127;
inline constexpr int phaseSpacingTargetChoice = 128;
inline constexpr int phaseLowCutTargetChoice = 129;
inline constexpr int drumsPunchTargetChoice = 130;
inline constexpr int drumsBodyTargetChoice = 131;
inline constexpr int drumsSnapTargetChoice = 132;
inline constexpr int drumsSizzleTargetChoice = 133;
inline constexpr int drumsRoomTargetChoice = 134;
inline constexpr int drumsMixTargetChoice = 135;
inline constexpr int drumsAttackTargetChoice = 136;
inline constexpr int drumsReleaseTargetChoice = 137;
inline constexpr int drumsSensitivityTargetChoice = 138;
inline constexpr int maximizePumpTargetChoice = 139;
inline constexpr int maximizeLinkTargetChoice = 140;
inline constexpr int maximizeTargetTargetChoice = 141;
inline constexpr int maximizeTransientProtectTargetChoice = 142;
inline constexpr int maximizeBassProtectTargetChoice = 143;
inline constexpr int bassDriveTargetChoice = 144;
inline constexpr int bassSoftenTargetChoice = 145;
inline constexpr int bassMixTargetChoice = 146;
inline constexpr int bassCrossTargetChoice = 147;
inline constexpr int bassCompTargetChoice = 148;
inline constexpr int bassShelfTargetChoice = 149;
inline constexpr int bassClarityTargetChoice = 150;
inline constexpr int stereoDelayTargetChoice = 151;
inline constexpr int stereoLowWidthTargetChoice = 152;
inline constexpr int transientHighAttackTargetChoice = 153;
inline constexpr int transientHighSustainTargetChoice = 154;
inline constexpr int exciteBandFrequencyTargetChoice = 155;
inline constexpr int exciteBandwidthTargetChoice = 156;
inline constexpr int exciteSecondTargetChoice = 157;
inline constexpr int exciteThirdTargetChoice = 158;
inline constexpr int exciteFourthTargetChoice = 159;
inline constexpr int spectralSensitivityTargetChoice = 160;
inline constexpr int spectralDynamicAttackTargetChoice = 161;
inline constexpr int spectralSustainTargetChoice = 162;
inline constexpr int spectralBoostFloorTargetChoice = 163;

inline constexpr int bankControlChoice(int baseChoice, int bank) noexcept
{
    return bank == 0 ? baseChoice : 12 + (bank - 1) * 6 + baseChoice - sequencerAttackTargetChoice;
}

inline int targetChoiceForParameter(const juce::String& parameterId)
{
    for (size_t index = 0; index < targets.size(); ++index)
        if (parameterId == targets[index].parameterId)
            return static_cast<int>(index) + 1;
    return 0;
}

inline juce::String targetName(int choice)
{
    if (choice <= 0 || choice > static_cast<int>(targets.size()))
        return {};
    return targets[static_cast<size_t>(choice - 1)].displayName;
}

inline juce::String stepParameterId(int step, int bank = 0)
{
    return bankId("seqStep" + juce::String(step + 1), bank);
}

inline juce::String gateStepParameterId(int step)
{
    return "sequencerGateStep" + juce::String(step + 1);
}

inline GateStepMode gateStepModeFromChoice(float choice) noexcept
{
    return static_cast<GateStepMode>(juce::jlimit(
        static_cast<int>(GateStepMode::off),
        static_cast<int>(GateStepMode::rest),
        static_cast<int>(std::lround(choice))));
}

// Two cascaded one-poles give an S-shaped step response, with a soft start
// and tail. Keep both states across interrupted pulses and routing changes.
inline double gateSmoothingCoefficient(float milliseconds, double sampleRate) noexcept
{
    const double seconds = 0.001 * std::clamp(static_cast<double>(milliseconds), 1.0, 100.0);
    return -std::expm1(-1.0 / (seconds * std::max(1.0, sampleRate)));
}

class GateEnvelope
{
public:
    void reset() noexcept { stage = gain = 1.0; }
    bool open() const noexcept { return stage == 1.0 && gain == 1.0; }

    float advance(float target, double attack, double release) noexcept
    {
        const double end = static_cast<double>(target);
        if (stage == end && gain == end)
            return target;
        stage += (end - stage) * (end > stage ? attack : release);
        // Choose the second stage's time by its own direction: when the
        // target reverses, it can finish its current motion before turning.
        gain += (stage - gain) * (stage > gain ? attack : release);
        // Snap only below -140 dB of remaining gain error, avoiding tails
        // that never reach exact unity/silence and allowing idle paths to sleep.
        if (std::abs(end - stage) < 1.0e-7 && std::abs(end - gain) < 1.0e-7)
            stage = gain = end;
        return static_cast<float>(gain);
    }
private:
    double stage = 1.0, gain = 1.0;
};

// Independent envelopes at the three existing insertion points. A mode change
// releases the outgoing route to unity instead of abruptly disconnecting it.
class GateRouteEnvelopes
{
public:
    void reset() noexcept { for (auto& envelope : routes) envelope.reset(); }
    bool open() const noexcept { return routes[0].open() && routes[1].open() && routes[2].open(); }
    std::array<float, 3> advance(int mode, float target, double attack, double release) noexcept
    {
        std::array<float, 3> gains { 1.0f, 1.0f, 1.0f };
        for (size_t route = 0; route < routes.size(); ++route)
        {
            const bool selected = mode == static_cast<int>(route);
            if (selected || !routes[route].open())
                gains[route] = routes[route].advance(selected ? target : 1.0f, attack, release);
        }
        return gains;
    }
private:
    std::array<GateEnvelope, 3> routes {};
};

inline float gateStepTarget(GateStepMode mode, float position,
                            float shortLength, float longLength) noexcept
{
    position = juce::jlimit(0.0f, 1.0f, position);
    shortLength = juce::jlimit(0.10f, 0.60f, shortLength);
    longLength = juce::jlimit(0.65f, 0.95f, longLength);

    switch (mode)
    {
        case GateStepMode::shortStep:
            return position < shortLength ? 1.0f : 0.0f;
        case GateStepMode::longStep:
            return position < longLength ? 1.0f : 0.0f;
        case GateStepMode::rest:
            return 1.0f;
        case GateStepMode::off:
        default:
            return 0.0f;
    }
}

inline juce::String targetParameterId(int slot, int bank = 0)
{
    return bankId("seqTarget" + juce::String(slot + 1), bank);
}

using TargetLayout = dca::targetOwnership::Layout<bankCount, targetSlotCount, targets.size()>;

inline bool isTargetAssignmentId(const juce::String& id)
{
    const auto base = baseId(id);
    if (!base.startsWith("seqTarget")) return false;
    const auto number = base.substring(9);
    return number.isNotEmpty() && number.containsOnly("0123456789");
}

inline juce::String targetEnabledParameterId(int slot, int bank = 0)
{
    return bankId("seqTargetEnabled" + juce::String(slot + 1), bank);
}

inline juce::String targetDepthParameterId(int slot, int bank = 0)
{
    return bankId(targetParameterId(slot) + "_depth", bank);
}

inline juce::String targetPhaseParameterId(int slot, int bank = 0)
{
    return bankId(targetParameterId(slot) + "_phase", bank);
}

inline double phaseWithTargetOffset(double phase, int length, Direction direction,
                                    float phaseFraction) noexcept
{
    // A full turn is identical to zero. ONCE never wraps or retriggers.
    phaseFraction = juce::jlimit(0.0f, 1.0f, phaseFraction);
    if (phaseFraction <= 0.0f || phaseFraction >= 1.0f)
        return phase;
    length = juce::jmax(1, length);
    const int cycleLength = direction == Direction::bounce && length > 1
                          ? 2 * (length - 1)
                          : direction == Direction::random ? length * 8 : length;
    return phase + static_cast<double>(phaseFraction) * cycleLength;
}

inline float applyTargetDepth(float canonicalSequenceValue, bool,
                              float depth) noexcept
{
    // Both sequence displays share one canonical domain: 0.5 is
    // neutral, Unipolar uses 0.5-1.0 and Bipolar uses 0.0-1.0. Moving towards
    // that neutral point makes 0% hold the saved destination and 100% retain
    // the established modulation exactly.
    canonicalSequenceValue = juce::jlimit(
        0.0f, 1.0f, canonicalSequenceValue);
    depth = juce::jlimit(0.0f, 1.0f, depth);
    return 0.5f + (canonicalSequenceValue - 0.5f) * depth;
}

// Only the owning bank/slot may publish modulation for a destination.
struct ModulationSample
{
    float canonical = 0.5f, depth = 0.0f;
    bool assigned = false, bipolar = false, negative = false;
};
using ModulationFrame = std::array<ModulationSample, targets.size() + 1>;
inline float modulatedNormalised(float base, const ModulationSample& sample) noexcept
{
    const float canonical = applyTargetDepth(sample.canonical, sample.bipolar, sample.depth);
    if (sample.bipolar)
        return base + (2.0f * canonical - 1.0f) * juce::jmin(base, 1.0f - base);
    const float amount = juce::jlimit(0.0f, 1.0f, 2.0f * canonical - 1.0f);
    return sample.negative ? base - amount * base : base + amount * (1.0f - base);
}
inline float combineModulation(float base, const std::array<ModulationFrame, bankCount>& frames,
                               int target) noexcept
{
    for (const auto& frame : frames)
    {
        const auto& sample = frame[static_cast<size_t>(target)];
        if (sample.assigned)
            return juce::jlimit(0.0f, 1.0f, modulatedNormalised(base, sample));
    }
    return juce::jlimit(0.0f, 1.0f, base);
}
inline double beatsForRate(int rateIndex) noexcept
{
    constexpr std::array<double, rateChoiceCount> beats
    {
        1.0 / 32.0, 1.0 / 24.0, 1.0 / 16.0, 1.0 / 12.0,
        1.0 / 8.0, 1.0 / 6.0, 1.0 / 4.0, 1.0 / 3.0,
        1.0 / 2.0, 2.0 / 3.0, 1.0, 4.0 / 3.0, 2.0, 4.0
    };
    return beats[static_cast<size_t>(juce::jlimit(
        0, rateChoiceCount - 1, rateIndex))];
}

inline unsigned hash(unsigned value) noexcept
{
    value ^= value >> 16;
    value *= 0x7feb352dU;
    value ^= value >> 15;
    value *= 0x846ca68bU;
    value ^= value >> 16;
    return value;
}

inline int greatestCommonDivisor(int left, int right) noexcept
{
    while (right != 0)
    {
        const int remainder = left % right;
        left = right;
        right = remainder;
    }
    return left;
}

inline int randomOffset(int tick, int length) noexcept
{
    if (length <= 1)
        return 0;
    const int shuffle = tick / length;
    const int position = tick % length;
    const unsigned seed = hash(static_cast<unsigned>(length * 131
                                                     + shuffle * 977));
    int stride = 1 + static_cast<int>(seed
        % static_cast<unsigned>(length - 1));
    while (greatestCommonDivisor(stride, length) != 1)
        stride = stride % (length - 1) + 1;
    const int offset = static_cast<int>(
        hash(static_cast<unsigned>(length) ^ 0x9e3779b9U)
        % static_cast<unsigned>(length));
    return (offset + (shuffle & 1) + position * stride) % length;
}

struct Position
{
    int current = 0;
    int previous = 0;
    float fraction = 0.0f;
};

// One-shot playback has a half-open range. Never wrap the gate or modulation.
inline bool oncePhaseActive(double phase, int length) noexcept
{
    return phase >= 0.0 && phase < static_cast<double>(length);
}

inline Position positionForPhase(double phase, int length,
                                 Direction direction) noexcept
{
    length = juce::jmax(1, length);
    if (direction == Direction::once)
    {
        phase = juce::jlimit(0.0, static_cast<double>(length), phase);
        const int tick = juce::jmin(length - 1, static_cast<int>(std::floor(phase)));
        return { tick, juce::jmax(0, tick - 1),
                 static_cast<float>(phase - static_cast<double>(tick)) };
    }
    const int cycleLength = direction == Direction::bounce && length > 1
                          ? 2 * (length - 1)
                          : direction == Direction::random ? length * 8
                          : length;
    phase = std::fmod(phase, static_cast<double>(cycleLength));
    if (phase < 0.0)
        phase += static_cast<double>(cycleLength);
    const int tick = juce::jlimit(
        0, cycleLength - 1, static_cast<int>(std::floor(phase)));
    const auto offsetAt = [=](int value)
    {
        value = (value % cycleLength + cycleLength) % cycleLength;
        if (direction == Direction::reverse)
            return length - 1 - value;
        if (direction == Direction::bounce && value >= length)
            return cycleLength - value;
        if (direction == Direction::random)
            return randomOffset(value, length);
        return value;
    };
    return { offsetAt(tick), offsetAt(tick - 1),
             static_cast<float>(phase - std::floor(phase)) };
}

inline float transition(float previous, float current, float position,
                        float attack, float release) noexcept
{
    previous = juce::jlimit(0.0f, 1.0f, previous);
    current = juce::jlimit(0.0f, 1.0f, current);
    if (std::abs(current - previous) <= 0.0001f)
        return current;
    const float amount = juce::jlimit(
        0.0f, 1.0f, current >= previous ? attack : release);
    if (amount <= 0.000001f)
        return current;
    const float progress = juce::jlimit(0.0f, 1.0f, position / amount);
    const float eased = 1.0f - (1.0f - progress) * (1.0f - progress);
    return previous + eased * (current - previous);
}

inline float applyDepthOffset(float value, float minimum, float maximum,
                              float depth, float offsetAmount,
                              bool bipolar) noexcept
{
    value = juce::jlimit(0.0f, 1.0f, value);
    minimum = juce::jlimit(0.0f, 1.0f, minimum);
    maximum = juce::jlimit(minimum, 1.0f, maximum);
    depth = juce::jlimit(-1.0f, 1.0f, depth);
    offsetAmount = juce::jlimit(-1.0f, 1.0f, offsetAmount);
    const float lowerLimit = bipolar ? -1.0f : 0.0f;
    const auto toWorking = [lowerLimit](float input)
    {
        return juce::jlimit(lowerLimit, 1.0f, 2.0f * input - 1.0f);
    };
    const auto fromWorking = [](float input)
    {
        return juce::jlimit(0.0f, 1.0f, 0.5f * (input + 1.0f));
    };
    float workingValue = toWorking(value);
    float workingMinimum = toWorking(minimum);
    float workingMaximum = toWorking(maximum);
    if (depth <= 0.0f)
    {
        // Preserve the original contraction and neutral arithmetic exactly.
        const float scale = 1.0f + depth;
        workingValue *= scale;
        workingMinimum *= scale;
        workingMaximum *= scale;
    }
    else
    {
        // Positive DEPTH is the inverse of contraction: every step travels
        // linearly toward its full-scale endpoint, including silent steps.
        // Both unipolar modes share a positive magnitude; the negative mode's
        // sign is applied later. Bipolar retains the original sign (zero ties
        // go toward positive full scale). The original steps are never edited.
        const auto expand = [depth, bipolar](float input)
        {
            const float endpoint = bipolar && input < 0.0f ? -1.0f : 1.0f;
            return input * (1.0f - depth) + endpoint * depth;
        };
        workingValue = expand(workingValue);
        workingMinimum = expand(workingMinimum);
        workingMaximum = expand(workingMaximum);
    }
    const float offset = offsetAmount >= 0.0f
        ? offsetAmount * (1.0f - workingMaximum)
        : (-offsetAmount) * (lowerLimit - workingMinimum);
    return fromWorking(workingValue + offset);
}

inline float evaluate(
    const std::array<float, stepCount>& steps,
    double phase, int firstStep, int lastStep, Direction direction,
    float attack, float release, int* activeStep = nullptr) noexcept
{
    firstStep = juce::jlimit(0, stepCount - 1, firstStep);
    lastStep = juce::jlimit(firstStep, stepCount - 1, lastStep);
    const auto position = positionForPhase(
        phase, lastStep - firstStep + 1, direction);
    const int currentStep = firstStep + position.current;
    const int previousStep = firstStep + position.previous;
    if (activeStep != nullptr)
        *activeStep = currentStep;
    return transition(steps[static_cast<size_t>(previousStep)],
                      steps[static_cast<size_t>(currentStep)],
                      position.fraction, attack, release);
}

inline std::array<float, stepCount> makeWaveform(Waveform waveform,
                                                 bool bipolar) noexcept
{
    std::array<float, stepCount> result {};
    const int preset = static_cast<int>(waveform);
    const bool doubled = (preset & 1) != 0;
    const int shape = preset / 2;
    const int period = doubled ? stepCount / 2 : stepCount;
    for (int step = 0; step < stepCount; ++step)
    {
        const int local = step % period;
        const float phase = static_cast<float>(local)
                          / static_cast<float>(period);
        float value = 0.0f;
        if (shape == 0)
            value = static_cast<float>(local) / static_cast<float>(period - 1);
        else if (shape == 1)
            value = 1.0f - static_cast<float>(local)
                          / static_cast<float>(period - 1);
        else if (shape == 2)
            value = 0.5f + 0.5f * std::sin(
                juce::MathConstants<float>::twoPi * phase);
        else if (shape == 3)
            value = 1.0f - std::abs(2.0f * phase - 1.0f);
        else if (shape == 4)
            value = phase < 0.25f ? 1.0f : 0.0f;
        else if (shape == 5)
            value = phase < 0.50f ? 1.0f : 0.0f;
        else
            value = phase < 0.75f ? 1.0f : 0.0f;
        result[static_cast<size_t>(step)] = bipolar
            ? juce::jlimit(0.0f, 1.0f, value)
            : 0.5f + 0.5f * juce::jlimit(0.0f, 1.0f, value);
    }
    return result;
}
}
