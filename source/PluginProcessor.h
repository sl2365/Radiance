#pragma once

#include <JuceHeader.h>
#include "RadianceSequencer.h"
#include "RadianceExciter.h"
#include "RadianceExciteQuality.h"
#include "RadianceExciteSpectrum.h"
#include "RadianceBass.h"
#include "RadianceBassQuality.h"
#include "RadianceAir.h"
#include "RadianceAirQuality.h"
#include "RadianceWarmth.h"
#include "RadianceWarmthQuality.h"
#include "RadiancePresenceQuality.h"
#include "RadianceSpectral.h"
#include "RadianceTransient.h"
#include "RadianceTransientDisplay.h"
#include "RadianceStereo.h"
#include "RadianceStereoDisplay.h"
#include "RadiancePhase.h"
#include "RadianceMaximize.h"
#include "RadianceMasteringDynamics.h"
#include "RadianceMaximizeQuality.h"
#include "RadianceMaximizeLive.h"
#include "RadianceMaximizeRefinement.h"
#include "RadianceLoudness.h"
#include "RadianceMaximizeDisplay.h"
#include "RadianceKick.h"
#include "RadianceKickTone.h"
#include "RadianceKickEnhance.h"
#include "RadianceDrums.h"
#include "SharedThemeStore.h"
#include <array>
#include <cstdint>
#include <optional>
#include <memory>

class RadianceAudioProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    RadianceAudioProcessor();
    ~RadianceAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    using juce::AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlockBypassed;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // Internal power is an ordinary automatable parameter, not the VST3
    // host bypass flag. JUCE supplies the separate native bypass parameter.
    // Keep CC capture in both audio callbacks, including host bypass.
    // Allow hosts to flush the low-frequency resonance after the source
    // stops. Two seconds covers the longest KICK decay at 25 Hz.
    double getTailLengthSeconds() const override
    { return load(modulePower[10]) >= 0.5f ? 2.0 : 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // MIDI learn is independent of preset state. All mapping edits and host
    // notifications run on the message thread; audio only captures CC bytes.
    bool isModulePowered(std::size_t index) const noexcept
    { return index < modulePower.size() && load(modulePower[index]) >= 0.5f; }
    void setKickFindCaptureRequested(bool requested) noexcept
    { kickFindCaptureRequested.store(requested, std::memory_order_relaxed); }
    void setExciteDisplayEnabled(bool enabled) noexcept
    { exciteDisplayEnabled.store(enabled, std::memory_order_relaxed); }
    bool readExciteDisplay(radiancefx::excitedisplay::ExciteFrame& frame) noexcept
    { return exciteDisplayCapture.read(frame); }
    void setBassDisplayEnabled(bool enabled) noexcept
    { bassDisplayEnabled.store(enabled, std::memory_order_relaxed); }
    bool readBassDisplay(radiancefx::excitedisplay::BassFrame& frame) noexcept
    { return bassDisplayCapture.read(frame); }
    void setAirDisplayEnabled(bool enabled) noexcept
    { airDisplayEnabled.store(enabled, std::memory_order_relaxed); }
    bool readAirDisplay(radiancefx::excitedisplay::Frame& frame) noexcept
    { return airDisplayCapture.read(frame); }
    void setWarmthDisplayEnabled(bool enabled) noexcept
    { warmthDisplayEnabled.store(enabled, std::memory_order_relaxed); }
    bool readWarmthDisplay(radiancefx::excitedisplay::WarmthFrame& frame) noexcept
    { return warmthDisplayCapture.read(frame); }
    void setPresenceDisplayEnabled(bool enabled) noexcept
    { presenceDisplayEnabled.store(enabled, std::memory_order_relaxed); }
    bool readPresenceDisplay(radiancefx::excitedisplay::PresenceFrame& frame) noexcept
    { return presenceDisplayCapture.read(frame); }
    void setSpectralDisplayEnabled(bool enabled) noexcept
    { spectralDisplayEnabled.store(enabled, std::memory_order_relaxed); }
    bool readSpectralDisplay(radiancefx::excitedisplay::SpectralFrame& frame) noexcept
    { return spectralDisplayCapture.read(frame); }
    void setTransientDisplayEnabled(bool enabled) noexcept
    { transientDisplayEnabled.store(enabled, std::memory_order_relaxed); }
    bool readTransientDisplay(radiancefx::transientdisplay::Frame& frame) noexcept
    { return transientDisplayCapture.read(frame); }
    void setStereoDisplayEnabled(bool enabled) noexcept
    { stereoDisplayEnabled.store(enabled, std::memory_order_relaxed); }
    bool readStereoDisplay(radiancefx::stereodisplay::Frame& frame) noexcept
    { return stereoDisplayCapture.read(frame); }
    void serviceMaximizeQuality();
    int getAppliedMaximizeQuality() const noexcept { return appliedMaximizeQuality.load(std::memory_order_relaxed); }
    void setMaximizeDisplayEnabled(bool enabled) noexcept
    { maximizeDisplayEnabled.store(enabled, std::memory_order_relaxed); }
    void setMaximizeDeltaMonitor(bool enabled) noexcept
    { maximizeDeltaRequested.store(enabled, std::memory_order_relaxed);
      if (enabled) maximizeMatchRequested.store(false, std::memory_order_relaxed); }
    void setMaximizeMatchMonitor(bool enabled) noexcept
    { maximizeMatchRequested.store(enabled,std::memory_order_relaxed);
      if(enabled) maximizeDeltaRequested.store(false,std::memory_order_relaxed); }
    bool getMaximizeMatchMonitor() const noexcept { return maximizeMatchRequested.load(std::memory_order_relaxed); }
    radiancefx::maximizerefine::Reading getMaximizeMonitoring() const noexcept
    { return { maximizeTruePeakReading.load(std::memory_order_relaxed), maximizeCrestReading.load(std::memory_order_relaxed), maximizeMatchReading.load(std::memory_order_relaxed) }; }
    bool getMaximizeDeltaMonitor() const noexcept
    { return maximizeDeltaRequested.load(std::memory_order_relaxed); }
    void requestMaximizeLoudnessReset() noexcept
    { maximizeLoudnessReset.store(true, std::memory_order_relaxed); }
    radiancefx::loudness::Reading getMaximizeLoudness() const noexcept
    {
        return { maximizeMomentary.load(std::memory_order_relaxed),
                 maximizeShortTerm.load(std::memory_order_relaxed),
                 maximizeIntegrated.load(std::memory_order_relaxed) };
    }
    bool readMaximizeDisplay(radiancefx::maximizedisplay::Frame& frame) noexcept
    { return maximizeDisplayCapture.read(frame); }
    void setKickDisplayEnabled(bool enabled) noexcept
    { kickDisplayEnabled.store(enabled, std::memory_order_relaxed); }
    bool readKickDisplay(radiancefx::excitedisplay::BassFrame& frame) noexcept
    { return kickDisplayCapture.read(frame); }
    void setDrumsDisplayEnabled(bool enabled) noexcept
    { drumsDisplayEnabled.store(enabled, std::memory_order_relaxed); }
    bool readDrumsDisplay(radiancefx::transientdisplay::Frame& frame) noexcept
    { return drumsDisplayCapture.read(frame); }
    void setPhaseDisplayEnabled(bool enabled) noexcept
    { phaseDisplayEnabled.store(enabled, std::memory_order_relaxed); }
    bool readPhaseDisplay(std::array<float, 11>& values, std::uint32_t& generation) const noexcept
    {
        const auto before = phaseDisplayGeneration.load(std::memory_order_acquire);
        if (before == 0 || (before & 1u) != 0) return false;
        for (std::size_t i = 0; i < values.size(); ++i)
            values[i] = phaseDisplayValues[i].load(std::memory_order_relaxed);
        const auto after = phaseDisplayGeneration.load(std::memory_order_acquire);
        if (before != after) return false;
        generation = after;
        return true;
    }
    int getInstanceZoom() const noexcept { return instanceZoom.load(); }
    void setInstanceZoom(int value) noexcept { instanceZoom.store(juce::jlimit(75, 300, value)); }
    void saveDefaultZoom() const;
    // GUI navigation belongs to the processor instance, not the editor or theme.
    int getInstanceEffectPage() const noexcept { return instanceEffectPage.load(); }
    void setInstanceEffectPage(int value) noexcept
    { instanceEffectPage.store(juce::jlimit(0, static_cast<int>(modulePower.size()) - 1, value)); }
    bool getInstanceBassManagePage() const noexcept { return instanceBassManagePage.load(); }
    void setInstanceBassManagePage(bool value) noexcept { instanceBassManagePage.store(value); }
    bool getInstanceKickEnhancePage() const noexcept { return instanceKickEnhancePage.load(); }
    void setInstanceKickEnhancePage(bool value) noexcept { instanceKickEnhancePage.store(value); }
    // Global live theme, shared by every editor, independent of host/preset state.
    templateTheme::Palette& componentPalette() noexcept { return sharedTheme().palette; }
    juce::File& componentThemeFile() noexcept { return sharedTheme().association; }
    const juce::File& componentThemeSettings() const noexcept { return sharedTheme().settings; }
    void componentThemeChanged() { sharedTheme().changed(); }
    void flushComponentTheme() { sharedTheme().flush(); }
    void serviceComponentTheme(bool forcePoll=false) { sharedTheme().service(forcePoll); }
    std::uint64_t componentThemeRevision() const noexcept { return sharedTheme().revision(); }
    bool isMidiLearnTarget(const juce::String& id) const;
    void nudgeSequencerPattern(bool gates, int displacement, int bank = 0);
    static juce::Array<juce::File> listUserSequences();
    int getSelectedWaveform(int bank = 0) const { const juce::ScopedLock lock(midiStateLock); return selectedWaveforms[static_cast<size_t>(bank)]; }
    juce::File getSelectedUserSequence(int bank = 0) const { const juce::ScopedLock lock(midiStateLock); return selectedUserSequences[static_cast<size_t>(bank)]; }
    void selectWaveform(int index, bool force = false, int bank = 0);
    bool selectUserSequence(const juce::File&, bool force = false, int bank = 0);
    void armMidiLearn(const juce::String& id);
    void cancelMidiLearn();
    void clearMidiLearn(const juce::String& id);
    int getMidiLearnCC(const juce::String& id) const;
    juce::String getArmedMidiLearn() const
    {
        const juce::ScopedLock lock(midiStateLock);
        return midiArmedId;
    }
    juce::AudioProcessorValueTreeState parameters;
    static juce::AudioProcessorValueTreeState::ParameterLayout
        createParameterLayout();
    static juce::File getDataDirectory();
    static juce::File getSettingsDirectory();
    static juce::File getPresetsDirectory();
    static juce::File getSequencesDirectory();
    juce::Result savePresetToFile(const juce::File&);
    juce::Result loadPresetFromFile(const juce::File&);
    juce::File getCurrentPresetFile() const;
    std::optional<float> getSavedParameterValue(
        const juce::String& parameterId) const;
    struct SequencerDisplaySteps { int sequence; int gate; };
    SequencerDisplaySteps getSequencerDisplaySteps(int bank) const noexcept
    {
        const auto snapshot = sequencerDisplaySteps.load(std::memory_order_relaxed);
        return { static_cast<int>((snapshot >> (6 * bank)) & 63u) - 1,
                 static_cast<int>((snapshot >> 18) & 63u) - 1 };
    }
    int assignedSequencerBank(int targetChoice) const noexcept;
    radiancefx::sequencer::TargetLayout::Owners sequencerTargetOwners() const noexcept;
    std::optional<float> getSequencerAnimatedNormalised(int choice, bool assigned) const noexcept;
    dca::targetOwnership::DropPlan planSequencerTargetDrop(int targetChoice, int bank) const noexcept;
    bool commitSequencerTargetDrop(int targetChoice, int bank, dca::targetOwnership::Location expectedOwner);
    void randomiseSequencerTargets(int bank);
    void removeSequencerTarget(int bank, int slot);
    juce::Colour sequencerColour(int bank) const noexcept
    { return templateTheme::colour(sharedTheme().palette, templateTheme::sequencerRole(bank)); }
    std::optional<float> getSequencerAnimatedNormalised(
        const juce::String& parameterId) const noexcept;

private:
    static templateTheme::SharedThemeStore& sharedTheme();
    std::atomic<int> instanceZoom { 100 };
    std::atomic<int> instanceEffectPage { 0 };
    std::atomic<bool> instanceKickEnhancePage { false }, instanceBassManagePage { false };
    void initialiseInterfaceState();
    void stripInstanceProperties(juce::ValueTree&);
    void dispatchMidiValue(const juce::String&, int);
    std::array<int, radiancefx::sequencer::bankCount> selectedWaveforms { 4, 4, 4 };
    std::array<juce::File, radiancefx::sequencer::bankCount> selectedUserSequences;
    static constexpr int midiCCCount = 120; // Channel-mode CCs 120–127 are reserved.
    std::array<std::atomic<std::uint64_t>, midiCCCount> midiIncoming {};
    // First captured position for a restored mapping, even if several CCs
    // arrive before the first timer update. Published before midiIncoming.
    static_assert(std::atomic<int>::is_always_lock_free, "MIDI capture must be lock-free");
    std::array<std::atomic<int>, midiCCCount> midiFirstValue {};
    std::array<std::uint64_t, midiCCCount> midiConsumed {};
    // Mapping state is per processor instance, never shared on disk. Host state
    // callbacks can run outside the message thread; capture never takes this lock.
    mutable juce::CriticalSection midiStateLock;
    std::array<juce::String, midiCCCount> midiMapping {};
    // The audio producer acknowledges a restore before publishing fresh CCs.
    // Old pending events must not reach newly restored assignments.
    std::atomic<unsigned int> midiCaptureGeneration { 0 };
    std::atomic<unsigned int> midiCaptureAcknowledged { 0 };
    static_assert(std::atomic<unsigned int>::is_always_lock_free, "MIDI capture must be lock-free");
    std::atomic<std::uint64_t> midiLatest { 0 };
    std::atomic<bool> midiCaptureEnabled { false };
    std::uint64_t midiSerial = 0; // Audio thread only.
    std::uint64_t midiArmAfter = 0;
    std::uint64_t midiLastDrained = 0;
    juce::String midiArmedId;
    void captureMidiCC(const juce::MidiBuffer&) noexcept;
    void timerCallback() override;
    void updateMidiCapture();
    void writeMidiMappingsToState(juce::ValueTree&) const;
    void restoreMidiMappingsFromState(juce::ValueTree&);
    void notifyMidiMappingChanged();
    static constexpr int stateSchemaVersion = 42;
    static constexpr int channelCount = 2;
    using LinearSmoother = juce::SmoothedValue<
        float, juce::ValueSmoothingTypes::Linear>;

    struct ParameterPointers
    {
        std::atomic<float>* exciteAmount = nullptr;
        std::atomic<float>* exciteFocus = nullptr;
        std::atomic<float>* exciteMode = nullptr;
        std::atomic<float>* exciteOversampling = nullptr;
        std::atomic<float>* exciteDrive = nullptr;
        std::atomic<float>* exciteOrder = nullptr;
        std::atomic<float>* exciteTone = nullptr;
        std::atomic<float>* exciteDynamics = nullptr;
        std::atomic<float>* exciteBandFrequency = nullptr;
        std::atomic<float>* exciteBandwidth = nullptr;
        std::atomic<float>* exciteSecond = nullptr;
        std::atomic<float>* exciteThird = nullptr;
        std::atomic<float>* exciteFourth = nullptr;
        std::atomic<float>* bassAmount = nullptr;
        std::atomic<float>* bassFrequency = nullptr;
        std::atomic<float>* bassMode = nullptr;
        std::atomic<float>* bassOversampling = nullptr;
        std::atomic<float>* bassShape = nullptr;
        std::atomic<float>* bassLowCut = nullptr;
        std::atomic<float>* bassDynamics = nullptr;
        std::atomic<float>* bassResponse = nullptr;
        std::atomic<float>* bassHarmonic = nullptr;
        std::atomic<float>* bassSubBlend = nullptr;
        std::atomic<float>* bassBody = nullptr;
        std::atomic<float>* bassDrive = nullptr;
        std::atomic<float>* bassSoften = nullptr;
        std::atomic<float>* bassMix = nullptr;
        std::atomic<float>* bassCross = nullptr;
        std::atomic<float>* bassComp = nullptr;
        std::atomic<float>* bassShelf = nullptr;
        std::atomic<float>* bassClarity = nullptr;
        std::atomic<float>* bassMono = nullptr;
        std::atomic<float>* bassMid = nullptr;
        std::atomic<float>* bassSolo = nullptr;
        std::atomic<float>* bassRumble = nullptr;
        std::atomic<float>* airAmount = nullptr;
        std::atomic<float>* airFrequency = nullptr;
        std::atomic<float>* airMode = nullptr;
        std::atomic<float>* airOversampling = nullptr;
        std::atomic<float>* airShape = nullptr;
        std::atomic<float>* airTone = nullptr;
        std::atomic<float>* airDynamics = nullptr;
        std::atomic<float>* airResponse = nullptr;
        std::atomic<float>* airHarmonic = nullptr;
        std::atomic<float>* airGuard = nullptr;
        std::atomic<float>* warmthAmount = nullptr;
        std::atomic<float>* warmthFrequency = nullptr;
        std::atomic<float>* warmthMode = nullptr;
        std::atomic<float>* warmthOversampling = nullptr;
        std::atomic<float>* warmthDrive = nullptr;
        std::atomic<float>* warmthShape = nullptr;
        std::atomic<float>* warmthTone = nullptr;
        std::atomic<float>* warmthDynamics = nullptr;
        std::atomic<float>* warmthComp = nullptr;
        std::atomic<float>* warmthBias = nullptr;
        std::atomic<float>* warmthBody = nullptr;
        std::atomic<float>* presenceAmount = nullptr;
        std::atomic<float>* presenceFrequency = nullptr;
        std::atomic<float>* presenceMode = nullptr;
        std::atomic<float>* presenceOversampling = nullptr;
        std::atomic<float>* presenceShape = nullptr;
        std::atomic<float>* presenceTone = nullptr;
        std::atomic<float>* presenceDynamics = nullptr;
        std::atomic<float>* presenceResponse = nullptr;
        std::atomic<float>* presenceAttack = nullptr;
        std::atomic<float>* presenceMask = nullptr;
        std::atomic<float>* presenceGuard = nullptr;
        std::atomic<float>* presenceHarmonic = nullptr;
        std::atomic<float>* spectralAmount = nullptr;
        std::atomic<float>* spectralResponse = nullptr;
        std::atomic<float>* spectralMode = nullptr;
        std::atomic<float>* spectralTilt = nullptr;
        std::atomic<float>* spectralFocus = nullptr;
        std::atomic<float>* spectralWidth = nullptr;
        std::atomic<float>* spectralRange = nullptr;
        std::atomic<float>* spectralLift = nullptr;
        std::atomic<float>* spectralCut = nullptr;
        std::atomic<float>* spectralAttack = nullptr;
        std::atomic<float>* spectralSensitivity = nullptr;
        std::atomic<float>* spectralDynamicAttack = nullptr;
        std::atomic<float>* spectralSustain = nullptr;
        std::atomic<float>* spectralBoostFloor = nullptr;
        std::atomic<float>* transientAttack = nullptr;
        std::atomic<float>* transientSustain = nullptr;
        std::atomic<float>* transientMode = nullptr;
        std::atomic<float>* transientSensitivity = nullptr;
        std::atomic<float>* transientAttackTime = nullptr;
        std::atomic<float>* transientSustainTime = nullptr;
        std::atomic<float>* transientSoftness = nullptr;
        std::atomic<float>* transientDetectorFrequency = nullptr;
        std::atomic<float>* transientDecayTime = nullptr;
        std::atomic<float>* transientBodyWeight = nullptr;
        std::atomic<float>* transientHighAttack = nullptr;
        std::atomic<float>* transientHighSustain = nullptr;
        std::atomic<float>* transientAudition = nullptr;
        std::atomic<float>* stereoWidth = nullptr;
        std::atomic<float>* stereoFrequency = nullptr;
        std::atomic<float>* stereoMode = nullptr;
        std::atomic<float>* stereoLowCut = nullptr;
        std::atomic<float>* stereoGuard = nullptr;
        std::atomic<float>* stereoResponse = nullptr;
        std::atomic<float>* stereoFocusQ = nullptr;
        std::atomic<float>* stereoDiffusion = nullptr;
        std::atomic<float>* stereoSpread = nullptr;
        std::atomic<float>* stereoTarget = nullptr;
        std::atomic<float>* stereoDelay = nullptr;
        std::atomic<float>* stereoLowWidth = nullptr;
        std::atomic<float>* phaseAmount = nullptr;
        std::atomic<float>* phaseFrequency = nullptr;
        std::atomic<float>* phaseQ = nullptr;
        std::atomic<float>* phaseStages = nullptr;
        std::atomic<float>* phaseColour = nullptr;
        std::atomic<float>* phaseOffset = nullptr;
        std::atomic<float>* phaseSpread = nullptr;
        std::atomic<float>* phaseSpacing = nullptr;
        std::atomic<float>* phaseLowCut = nullptr;
        std::atomic<float>* phaseMode = nullptr;
        std::atomic<float>* maximizeAmount = nullptr;
        std::atomic<float>* maximizeCeiling = nullptr;
        std::atomic<float>* maximizeMode = nullptr;
        std::atomic<float>* maximizeRelease = nullptr;
        std::atomic<float>* maximizeHold = nullptr;
        std::atomic<float>* maximizeKnee = nullptr;
        std::atomic<float>* maximizeDensity = nullptr;
        std::atomic<float>* maximizeResponse = nullptr;
        std::atomic<float>* maximizeAdapt = nullptr;
        std::atomic<float>* maximizeClipMix = nullptr;
        std::atomic<float>* maximizePump = nullptr;
        std::atomic<float>* maximizeLink = nullptr;
        std::atomic<float>* maximizeTarget = nullptr;
        std::atomic<float>* maximizeLook = nullptr;
        std::atomic<float>* maximizeOversampling = nullptr;
        std::atomic<float>* maximizeTruePeak = nullptr;
        std::atomic<float>* maximizeTransientProtect = nullptr;
        std::atomic<float>* maximizeBassProtect = nullptr;
        std::atomic<float>* kickFrequency = nullptr;
        std::atomic<float>* kickSub = nullptr;
        std::atomic<float>* kickTail = nullptr;
        std::atomic<float>* kickDeboom = nullptr;
        std::atomic<float>* kickThump = nullptr;
        std::atomic<float>* kickClick = nullptr;
        std::atomic<float>* kickLowCut = nullptr;
        std::atomic<float>* kickLow = nullptr;
        std::atomic<float>* kickMid = nullptr;
        std::atomic<float>* kickAir = nullptr;
        std::atomic<float>* kickDepth = nullptr;
        std::atomic<float>* kickHeat = nullptr;
        std::atomic<float>* kickPressure = nullptr;
        std::atomic<float>* kickComp = nullptr;
        std::atomic<float>* kickPunch = nullptr;
        std::atomic<float>* kickClip = nullptr;
        std::atomic<float>* kickOversampling = nullptr;
        std::atomic<float>* kickWidth = nullptr;
        std::atomic<float>* kickMix = nullptr;
        std::atomic<float>* drumsPunch = nullptr;
        std::atomic<float>* drumsBody = nullptr;
        std::atomic<float>* drumsSnap = nullptr;
        std::atomic<float>* drumsSizzle = nullptr;
        std::atomic<float>* drumsRoom = nullptr;
        std::atomic<float>* drumsMix = nullptr;
        std::atomic<float>* drumsAttack = nullptr;
        std::atomic<float>* drumsRelease = nullptr;
        std::atomic<float>* drumsSensitivity = nullptr;
        std::atomic<float>* mix = nullptr;
        std::atomic<float>* output = nullptr;
        std::atomic<float>* bypass = nullptr;
        std::atomic<float>* sequencerEnabled = nullptr;
        std::atomic<float>* sequencerHostSync = nullptr;
        std::atomic<float>* sequencerRate = nullptr;
        std::atomic<float>* sequencerStart = nullptr;
        std::atomic<float>* sequencerEnd = nullptr;
        std::atomic<float>* sequencerDirection = nullptr;
        std::atomic<float>* sequencerBipolar = nullptr;
        std::atomic<float>* sequencerUnipolarNegative = nullptr;
        std::atomic<float>* sequencerAttack = nullptr;
        std::atomic<float>* sequencerRelease = nullptr;
        std::atomic<float>* sequencerPeak = nullptr;
        std::atomic<float>* sequencerMove = nullptr;
        std::atomic<float>* sequencerGateShortLength = nullptr;
        std::atomic<float>* sequencerGateLongLength = nullptr;
        std::atomic<float>* sequencerGateAttack = nullptr;
        std::atomic<float>* sequencerGateRelease = nullptr;
        std::atomic<float>* sequencerGateMode = nullptr;
        std::array<std::atomic<float>*, radiancefx::sequencer::stepCount>
            sequencerSteps {};
        std::array<std::atomic<float>*, radiancefx::sequencer::stepCount>
            sequencerGateSteps {};
        std::array<std::atomic<float>*, radiancefx::sequencer::targetSlotCount>
            sequencerTargets {};
        std::array<std::atomic<float>*, radiancefx::sequencer::targetSlotCount>
            sequencerTargetEnabled {};
        std::array<std::atomic<float>*, radiancefx::sequencer::targetSlotCount>
            sequencerTargetDepth {};
        std::array<std::atomic<float>*, radiancefx::sequencer::targetSlotCount> sequencerTargetPhase {};
    } raw;
    std::array<ParameterPointers, radiancefx::sequencer::bankCount - 1> extraBanks {};
    std::atomic<float>* masterSequencerEnabled = nullptr;
    const ParameterPointers& bankPointers(int bank) const noexcept
    { return bank == 0 ? raw : extraBanks[static_cast<size_t>(bank - 1)]; }

    void bindParameterPointers();
    radiancefx::sequencer::TargetLayout sequencerTargetLayout() const noexcept;
    static bool validateSequencerTargetState(const juce::ValueTree&);
    void setSequencerTargetValue(const juce::String& id, float value);
    void setSavedParameterState(const juce::ValueTree&);
    static float load(const std::atomic<float>*) noexcept;
    bool isSequencerTargetAssigned(int targetChoice) const noexcept;
    float applySequencerFrames(int targetChoice, float baseValue,
        const std::array<radiancefx::sequencer::ModulationFrame, radiancefx::sequencer::bankCount>& frames) const noexcept;

    static float sanitiseSample(float sample, float limit) noexcept;

    struct BankClock { double freePhase = 0.0; int heldNotes = 0; bool onceRunning = false; };
    std::array<BankClock, radiancefx::sequencer::bankCount> bankClocks {};
    // Four six-bit fields (three banks and Gate); zero denotes no active step.
    std::atomic<std::uint32_t> sequencerDisplaySteps { 0 };
    std::array<radiancefx::sequencer::ModulationFrame, radiancefx::sequencer::bankCount> previousFrames {};
    bool sequencerAnimationWasEnabled = true;
    radiancefx::sequencer::GateRouteEnvelopes sequencerGateEnvelopes;
    std::array<juce::RangedAudioParameter*, radiancefx::sequencer::targets.size()>
        sequencerTargetParameters {};
    mutable std::array<std::atomic<float>, radiancefx::sequencer::targets.size()>
        sequencerAnimatedNormalised {};

    double currentSampleRate = 44100.0;
    std::array<std::atomic<float>*, 12> modulePower {};
    LinearSmoother mixValue;
    LinearSmoother outputGainValue;
    LinearSmoother bypassValue;
    LinearSmoother exciteLevel;
    LinearSmoother excitePole;
    LinearSmoother exciteDrive, exciteOrder, exciteTone, exciteDynamics;
    LinearSmoother exciteBandG, exciteBandK, exciteSecond, exciteThird, exciteFourth;
    std::array<LinearSmoother, radiancefx::Exciter::count> exciteModeWeights;
    std::atomic<bool> exciteDisplayEnabled { false };
    radiancefx::excitedisplay::ExciteCapture exciteDisplayCapture;
    radiancefx::harmonic::ExciteQuality exciter;
    radiancefx::harmonic::BassQuality bass;
    radiancefx::BassManagement bassManager;
    LinearSmoother bassLevel, bassLocalMix, bassTuning, bassShape, bassCutCoefficient, bassCutMix;
    LinearSmoother bassResponseCoefficient, bassDynamics, bassHarmonic, bassSubBlend, bassBody;
    LinearSmoother bassDrive, bassSoften, bassCrossTuning, bassComp, bassShelf, bassClarity, bassMono, bassMid, bassSolo, bassRumble;
    float lastBassCross = 0.0f;
    float lastBassLowCut = 0.0f, lastBassResponse = 0.0f;
    std::atomic<bool> bassDisplayEnabled { false };
    radiancefx::excitedisplay::BassCapture bassDisplayCapture;
    std::array<LinearSmoother, radiancefx::Bass::count> bassModeWeights;
    radiancefx::harmonic::AirQuality air;
    LinearSmoother airLevel, airShape, airTone, airDynamics, airResponseCoefficient, airHarmonic, airGuard;
    float lastAirResponse = 0.0f;
    std::atomic<bool> airDisplayEnabled { false };
    radiancefx::excitedisplay::Capture airDisplayCapture;
    std::array<LinearSmoother, radiancefx::Air::coefficientCount> airCoefficients;
    std::array<LinearSmoother, radiancefx::Air::count> airModeWeights;
    radiancefx::harmonic::WarmthQuality warmth;
    LinearSmoother warmthLevel, warmthTuning;
    LinearSmoother warmthDrive, warmthShape, warmthTone, warmthDynamics;
    LinearSmoother warmthComp, warmthBias, warmthBody;
    std::atomic<bool> warmthDisplayEnabled { false };
    radiancefx::excitedisplay::WarmthCapture warmthDisplayCapture;
    std::array<LinearSmoother, radiancefx::Warmth::count> warmthModeWeights;
    radiancefx::harmonic::PresenceQuality presence;
    LinearSmoother presenceLevel;
    LinearSmoother presenceShape, presenceTone, presenceDynamics;
    LinearSmoother presenceAttack, presenceMask, presenceGuard, presenceHarmonic;
    std::array<LinearSmoother, radiancefx::Presence::responseCount> presenceResponseCoefficients;
    float lastPresenceResponse = 0.0f;
    std::atomic<bool> presenceDisplayEnabled { false };
    radiancefx::excitedisplay::PresenceCapture presenceDisplayCapture;
    std::array<LinearSmoother, radiancefx::Presence::coefficientCount> presenceCoefficients;
    std::array<LinearSmoother, radiancefx::Presence::count> presenceModeWeights;
    radiancefx::Spectral spectral;
    LinearSmoother spectralLevel, spectralResponseCoefficient;
    LinearSmoother spectralTilt, spectralFocusPosition, spectralWidth, spectralRange;
    LinearSmoother spectralLift, spectralCut, spectralAttack;
    LinearSmoother spectralSensitivity, spectralDynamicAttack, spectralSustain, spectralBoostFloor;
    float lastSpectralBoostFloor = -90.0f;
    float lastSpectralFocus = 0.0f;
    std::atomic<bool> spectralDisplayEnabled { false };
    radiancefx::excitedisplay::SpectralCapture spectralDisplayCapture;
    std::array<LinearSmoother, radiancefx::Spectral::count> spectralModeWeights;
    float lastSpectralResponse = 0.0f;
    radiancefx::Transient transient;
    LinearSmoother transientAttack, transientSustain;
    LinearSmoother transientSensitivity, transientAttackTime, transientSustainTime, transientSoftness;
    LinearSmoother transientDetectorCoefficient, transientDecayTime, transientBodyWeight;
    LinearSmoother transientHighAttack, transientHighSustain, transientAuditionAttack, transientAuditionSustain;
    float lastTransientDetectorFrequency = 0.0f;
    std::atomic<bool> transientDisplayEnabled { false };
    radiancefx::transientdisplay::Capture transientDisplayCapture;
    std::array<LinearSmoother, radiancefx::Transient::count> transientModeWeights;
    radiancefx::Stereo stereo;
    LinearSmoother stereoWidth, stereoTuning;
    LinearSmoother stereoLowCutCoefficient, stereoGuard, stereoResponseCoefficient;
    LinearSmoother stereoFocusQ, stereoDiffusion, stereoSpread, stereoTarget, stereoDelay, stereoLowWidth;
    float lastStereoLowCut = 0.0f, lastStereoResponse = 0.0f;
    std::atomic<bool> stereoDisplayEnabled { false };
    radiancefx::stereodisplay::Capture stereoDisplayCapture;
    std::array<LinearSmoother, radiancefx::Stereo::count> stereoModeWeights;
    float lastStereoFrequency = 0.0f;
    radiancefx::Phase phaseFx;
    LinearSmoother phaseLevel, phaseTuning, phaseDamping, phaseStages, phaseColour, phaseOffset, phaseSpread;
    LinearSmoother phaseSpacing, phaseGuardPole, phaseGuardMix;
    float lastPhaseLowCut = 0.0f;
    std::array<LinearSmoother, radiancefx::Phase::count> phaseModeWeights;
    float lastPhaseFrequency = 0.0f;
    std::atomic<bool> phaseDisplayEnabled { false };
    std::atomic<std::uint32_t> phaseDisplayGeneration { 0 };
    std::array<std::atomic<float>, 11> phaseDisplayValues {};
    radiancefx::Kick kick;
    radiancefx::KickTone kickTone;
    radiancefx::KickEnhance kickEnhance;
    LinearSmoother kickEnhanceBlend, kickPressure, kickComp, kickPunch, kickClip, kickWidth, kickMix;
    LinearSmoother kickToneBlend, kickToneFrequency, kickLowCut, kickLow, kickMid, kickAir, kickDepth, kickHeat;
    LinearSmoother kickBlend, kickFrequency, kickSub, kickTail, kickDeboom, kickThump, kickClick;
    std::atomic<bool> kickDisplayEnabled { false }, kickFindCaptureRequested { false };
    radiancefx::excitedisplay::BassCapture kickDisplayCapture;
    radiancefx::Drums drums;
    LinearSmoother drumsBlend, drumsPunch, drumsBody, drumsSnap, drumsSizzle, drumsRoom, drumsMix, drumsAttack, drumsRelease, drumsSensitivity;
    std::atomic<bool> drumsDisplayEnabled { false };
    radiancefx::transientdisplay::Capture drumsDisplayCapture;
    radiancefx::maximizerefine::Protection maximizeProtection;
    radiancefx::maximizerefine::Monitor maximizeMonitor;
    std::atomic<bool> maximizeMatchRequested {false};
    std::atomic<float> maximizeTruePeakReading {-120},maximizeCrestReading {-120},maximizeMatchReading {1};
    bool maximizeMonitorRunning=false, maximizeProtectionRunning=false;
    LinearSmoother maximizeTransientProtect, maximizeBassProtect;
    std::unique_ptr<radiancefx::quality::Path> maximizePath, pendingMaximizePath;
    radiancefx::quality::Transition maximizeTransition;
    std::atomic<int> appliedMaximizeQuality {0}, pendingMaximizeQuality {-1};
    std::atomic<bool> maximizeQualityPrepared {false};
    std::atomic<unsigned> maximizeQualityGeneration {0};
    std::atomic<juce::uint32> lastQualityAudioMs {0};
    int requestedMaximizeQuality() const noexcept;
    radiancefx::quality::MixedOutput processMaximizePaths(const radiancefx::quality::PathInput&) noexcept;
    radiancefx::loudness::Meter maximizeLoudness;
    radiancefx::loudness::Target maximizeLoudnessTarget;
    std::atomic<float> maximizeMomentary { radiancefx::loudness::unavailable },
        maximizeShortTerm { radiancefx::loudness::unavailable },
        maximizeIntegrated { radiancefx::loudness::unavailable };
    std::atomic<bool> maximizeLoudnessReset { false }, maximizeDeltaRequested { false };
    bool maximizeMeterRunning = false, maximizeTargetRunning = false;
    LinearSmoother maximizePump, maximizeLink, maximizeAutoGain, maximizeDelta;
    LinearSmoother maximizeLevel, maximizeDrive, maximizeCeiling;
    LinearSmoother maximizeReleaseCoefficient, maximizeHoldSamples, maximizeKnee, maximizeDensity;
    LinearSmoother maximizeResponse, maximizeAdapt, maximizeClipMix;
    float lastMaximizeRelease = 0.0f;
    std::atomic<bool> maximizeDisplayEnabled { false };
    radiancefx::maximizedisplay::Capture maximizeDisplayCapture;
    std::array<LinearSmoother, radiancefx::Maximize::count> maximizeModeWeights;
    float lastMaximizeAmount = 0.0f, lastMaximizeCeiling = 0.0f;
    // Remember the effective (including sequencer modulation) frequency so
    // expensive coefficient calculations run only when it actually changes.
    float lastExciteFocus = 0.0f, lastBassFrequency = 0.0f;
    float lastExciteBandFrequency = 0.0f, lastExciteBandwidth = 0.0f;
    float lastAirFrequency = 0.0f, lastWarmthFrequency = 0.0f, lastPresenceFrequency = 0.0f;
    float exciteDcPole = 0.0f, exciteTonePole = 0.0f;

    mutable juce::CriticalSection savedParameterStateLock;
    juce::ValueTree savedParameterState;
    void ensureInitPreset() const;
    juce::ValueTree factoryParameterState; // Immutable after construction.
    juce::Result validateAndPrepareState(juce::ValueTree&, bool hostState);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RadianceAudioProcessor)
};
