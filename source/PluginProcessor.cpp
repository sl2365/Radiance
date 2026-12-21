#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "InterfaceStateLogic.h"
#include "PresetStateCompatibility.h"
#include "RadianceIdleRender.h"
#include <cmath>
#include <algorithm>
#include <charconv>

#if JUCE_WINDOWS
 #include <windows.h>
#endif

namespace
{
namespace ParameterIds
{
constexpr auto mix = "mix";
constexpr auto output = "output";
constexpr auto bypass = "bypass";
}

constexpr float smoothingSeconds = 0.020f;

}

RadianceAudioProcessor::RadianceAudioProcessor()
    : AudioProcessor(BusesProperties()
          .withInput("Input", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "RadianceParameters", createParameterLayout())
{
    bindParameterPointers();
    sequencerDisplaySteps.store(0, std::memory_order_relaxed);
    for (auto& value : sequencerAnimatedNormalised)
        value.store(-1.0f, std::memory_order_relaxed);
    parameters.state.setProperty("schemaVersion", stateSchemaVersion, nullptr);
    for (int bank = 0; bank < radiancefx::sequencer::bankCount; ++bank)
        parameters.state.setProperty("waveform" + juce::String(bank + 1),
            static_cast<int>(radiancefx::sequencer::Waveform::sine), nullptr);
    factoryParameterState = parameters.copyState();
    setSavedParameterState(parameters.copyState());
    getSettingsDirectory().createDirectory();
    (void) sharedTheme();
    initialiseInterfaceState();
    setSavedParameterState(parameters.copyState());
    getPresetsDirectory().createDirectory();
    ensureInitPreset();
    getSequencesDirectory().createDirectory();
    for (auto& event : midiIncoming) event.store(0, std::memory_order_relaxed);
    for (auto& first : midiFirstValue) first.store(0, std::memory_order_relaxed);
    updateMidiCapture();
}

RadianceAudioProcessor::~RadianceAudioProcessor()
{
    midiCaptureEnabled.store(false, std::memory_order_release);
    stopTimer();
}


templateTheme::SharedThemeStore& RadianceAudioProcessor::sharedTheme()
{
    static templateTheme::SharedThemeStore theme([] {
        auto directory = getSettingsDirectory();
        if (directory.createDirectory().failed() || !directory.hasWriteAccess())
            directory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                .getChildFile("Dead Channel Audio").getChildFile(juce::String(JucePlugin_Name) + "_Data")
                .getChildFile("Settings");
        directory.createDirectory();
        return directory;
    }());
    return theme;
}

void RadianceAudioProcessor::initialiseInterfaceState()
{
    const auto settings = getSettingsDirectory();
    const auto zoomFile = settings.getChildFile("ZoomDefault.txt");
    if (zoomFile.existsAsFile())
    {
        const auto text = zoomFile.loadFileAsString().trim();
        if (text.containsOnly("0123456789") && text.isNotEmpty())
        {
            const int value = text.getIntValue();
            if (value >= 75 && value <= 300) setInstanceZoom(value);
        }
    }

}

void RadianceAudioProcessor::saveDefaultZoom() const
{
    getSettingsDirectory().getChildFile("ZoomDefault.txt").replaceWithText(juce::String(getInstanceZoom()));
}

void RadianceAudioProcessor::stripInstanceProperties(juce::ValueTree& state)
{
    // Presets never carry instance-only UI state, even if externally edited.
    state.removeProperty("instanceZoom", nullptr);
    state.removeProperty("instanceEffectPage", nullptr);
    state.removeProperty("instanceKickEnhancePage", nullptr);
    state.removeProperty("instanceBassManagePage", nullptr);
    state.removeProperty("instanceMaximizeProtectPage", nullptr);
}

namespace
{
bool isSequencerNudge(const juce::String& id)
{
    return radiancefx::sequencer::baseId(id) == "sequencerStepNudge" || id == "sequencerGateNudge";
}
}

bool RadianceAudioProcessor::isMidiLearnTarget(const juce::String& id) const
{
    if (radiancefx::sequencer::isTargetAssignmentId(id) || id == "maximizeLook" || id == "maximizeOversampling" || id == "maximizeTruePeak" || id == "exciteOversampling" || id == "bassOversampling" || id == "airOversampling" || id == "warmthOversampling" || id == "presenceOversampling" || id == "kickOversampling") return false;
    return radiancefx::sequencer::baseId(id) == "sequencerWaveform" || radiancefx::sequencer::baseId(id) == "sequencerUserSequence"
        || isSequencerNudge(id) || parameters.getParameter(id) != nullptr;
}

// Called only on the message thread, by either the editor arrows or MIDI.
void RadianceAudioProcessor::nudgeSequencerPattern(bool gates, int displacement, int bank)
{
    constexpr int count = radiancefx::sequencer::stepCount;
    if (displacement % count == 0) return;
    std::array<juce::RangedAudioParameter*, count> cells {};
    std::array<float, count> values {};
    for (int i = 0; i < count; ++i)
    {
        const auto index = static_cast<std::size_t>(i);
        cells[index] = parameters.getParameter(gates
            ? radiancefx::sequencer::gateStepParameterId(i)
            : radiancefx::sequencer::stepParameterId(i, bank));
        if (cells[index] == nullptr) return;
        values[index] = cells[index]->convertFrom0to1(cells[index]->getValue());
    }
    for (int i = 0; i < count; ++i)
    {
        auto* p = cells[static_cast<std::size_t>(i)];
        const auto source = static_cast<std::size_t>(
            dca::interfaceState::nudgeSourceIndex(i, displacement, count));
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(values[source]));
        p->endChangeGesture();
    }
}

juce::Array<juce::File> RadianceAudioProcessor::listUserSequences()
{
    juce::Array<juce::File> files;
    getSequencesDirectory().findChildFiles(files, juce::File::findFiles, false, "*.radianceseq");
    std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b)
    { return a.getFileNameWithoutExtension().compareNatural(b.getFileNameWithoutExtension(), true) < 0; });
    return files;
}

void RadianceAudioProcessor::selectWaveform(int index, bool force, int bank)
{
    const juce::ScopedLock lock(midiStateLock);
    if (!juce::isPositiveAndBelow(index, 14) || (!force && selectedWaveforms[static_cast<size_t>(bank)] == index)) return;
    const bool bipolar = parameters.getRawParameterValue(radiancefx::sequencer::bankId("sequencerBipolar", bank))->load() >= 0.5f;
    const auto values = radiancefx::sequencer::makeWaveform(static_cast<radiancefx::sequencer::Waveform>(index), bipolar);
    for (int step = 0; step < radiancefx::sequencer::stepCount; ++step)
        if (auto* p = parameters.getParameter(radiancefx::sequencer::stepParameterId(step, bank)))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost(p->convertTo0to1(values[static_cast<size_t>(step)]));
            p->endChangeGesture();
        }
    selectedWaveforms[static_cast<size_t>(bank)] = index;
    selectedUserSequences[static_cast<size_t>(bank)] = juce::File();
    parameters.state.setProperty("waveform" + juce::String(bank + 1), index, nullptr);
}

bool RadianceAudioProcessor::selectUserSequence(const juce::File& file, bool force, int bank)
{
    const juce::ScopedLock lock(midiStateLock);
    if (!force && file == selectedUserSequences[static_cast<size_t>(bank)]) return true;
    if (!file.existsAsFile() || file.getParentDirectory() != getSequencesDirectory()) return false;
    const auto xml = juce::XmlDocument::parse(file);
    if (xml == nullptr || !xml->hasTagName("RadianceSequence")) return false;
    const auto set = [this](const juce::String& id, double value)
    {
        if (auto* p = parameters.getParameter(id); p != nullptr && std::isfinite(value))
        {
            const auto& range = p->getNormalisableRange();
            p->beginChangeGesture();
            p->setValueNotifyingHost(p->convertTo0to1(juce::jlimit(range.start, range.end, static_cast<float>(value))));
            p->endChangeGesture();
        }
    };
    if (xml->hasAttribute("gateShort")) set("sequencerGateShortLength", xml->getDoubleAttribute("gateShort", 0.5));
    if (xml->hasAttribute("gateLong")) set("sequencerGateLongLength", xml->getDoubleAttribute("gateLong", 0.9));
    if (xml->hasAttribute("gateAttack")) set("sequencerGateAttack", xml->getDoubleAttribute("gateAttack", 2.0));
    if (xml->hasAttribute("gateRelease")) set("sequencerGateRelease", xml->getDoubleAttribute("gateRelease", 2.0));
    for (auto* stepElement : xml->getChildWithTagNameIterator("Step"))
    {
        const int step = stepElement->getIntAttribute("index", -1);
        if (!juce::isPositiveAndBelow(step, radiancefx::sequencer::stepCount)) continue;
        set(radiancefx::sequencer::stepParameterId(step, bank), stepElement->getDoubleAttribute("value", 1.0));
        if (stepElement->hasAttribute("gate")) set(radiancefx::sequencer::gateStepParameterId(step), stepElement->getDoubleAttribute("gate", static_cast<int>(radiancefx::sequencer::GateStepMode::rest)));
    }
    selectedUserSequences[static_cast<size_t>(bank)] = file;
    selectedWaveforms[static_cast<size_t>(bank)] = -1;
    parameters.state.setProperty("waveform" + juce::String(bank + 1), -1, nullptr);
    return true;
}

void RadianceAudioProcessor::dispatchMidiValue(const juce::String& id, int value)
{
    if (radiancefx::sequencer::isTargetAssignmentId(id)) return;
    const int bank = radiancefx::sequencer::bankForId(id);
    const auto base = radiancefx::sequencer::baseId(id);
    if (base == "sequencerWaveform") { selectWaveform(dca::interfaceState::ccIndex(value, 14), false, bank); return; }
    if (base == "sequencerUserSequence")
    {
        const auto files = listUserSequences();
        if (!files.isEmpty()) selectUserSequence(files[dca::interfaceState::ccIndex(value, files.size())], false, bank);
        else selectedUserSequences[static_cast<size_t>(bank)] = juce::File();
        return;
    }
    if (auto* p = parameters.getParameter(id))
    {
        const auto snapped = p->convertTo0to1(p->convertFrom0to1(static_cast<float>(value) / 127.0f));
        if (p->getValue() != snapped) p->setValueNotifyingHost(snapped);
    }
}

void RadianceAudioProcessor::writeMidiMappingsToState(juce::ValueTree& state) const
{
    const juce::ScopedLock lock(midiStateLock);
    // Only the DAW state copy receives this child; it never enters APVTS.
    juce::ValueTree mappings { "MidiLearnMappings" };
    for (int cc = 0; cc < midiCCCount; ++cc)
    {
        const auto& id = midiMapping[static_cast<std::size_t>(cc)];
        if (id.isEmpty()) continue;
        juce::ValueTree entry { "Mapping" };
        entry.setProperty("cc", cc, nullptr);
        entry.setProperty("target", id, nullptr);
        mappings.appendChild(entry, nullptr);
    }
    state.appendChild(mappings, nullptr);
}

void RadianceAudioProcessor::restoreMidiMappingsFromState(juce::ValueTree& state)
{
    const juce::ScopedLock lock(midiStateLock);
    const auto mappings = state.getChildWithName("MidiLearnMappings");
    // Replace, never merge. A project saved before this feature has no map.
    midiMapping.fill(juce::String());
    if (mappings.isValid())
    {
        for (int i = 0; i < mappings.getNumChildren(); ++i)
        {
            const auto entry = mappings.getChild(i);
            if (!entry.hasType("Mapping")) continue;
            const auto id = entry.getProperty("target").toString();
            const auto ccText = entry.getProperty("cc").toString();
            if (id.isEmpty() || !isMidiLearnTarget(id) || ccText.isEmpty()
                || ccText.length() > 3 || !ccText.containsOnly("0123456789")) continue;
            const int cc = ccText.getIntValue();
            if (cc < 0 || cc >= midiCCCount) continue;
            for (auto& mapped : midiMapping) if (mapped == id) mapped.clear();
            midiMapping[static_cast<std::size_t>(cc)] = id;
        }
    }
    // Strip all instance-only children before replacing the parameter tree.
    for (int i = state.getNumChildren(); --i >= 0;)
        if (state.getChild(i).hasType("MidiLearnMappings"))
            state.removeChild(i, nullptr);
    midiArmedId.clear();
    midiArmAfter = 0;
    midiLastDrained = 0;
    midiConsumed.fill(0);
    midiCaptureGeneration.fetch_add(1, std::memory_order_release);
    updateMidiCapture();
}

void RadianceAudioProcessor::notifyMidiMappingChanged()
{
    // Mapping edits are non-parameter project changes, even when the learned
    // control value itself does not change. Let the host mark its state dirty.
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
}

int RadianceAudioProcessor::getMidiLearnCC(const juce::String& id) const
{
    const juce::ScopedLock lock(midiStateLock);
    if (id.isEmpty()) return -1;
    for (int cc = 0; cc < midiCCCount; ++cc)
        if (midiMapping[static_cast<std::size_t>(cc)] == id) return cc;
    return -1;
}

void RadianceAudioProcessor::updateMidiCapture()
{
    const bool needed = midiArmedId.isNotEmpty() || std::any_of(midiMapping.begin(), midiMapping.end(),
        [](const juce::String& id) { return id.isNotEmpty(); });
    midiCaptureEnabled.store(needed, std::memory_order_release);
    // A slow timer observes quality settings with the editor closed; switch
    // to the fast timer while a path transition is pending.
    if (needed || pendingMaximizeQuality.load(std::memory_order_relaxed)>=0) { if (!isTimerRunning() || getTimerInterval() > 17) startTimerHz(60); }
    else if (!isTimerRunning() || getTimerInterval() != 250) startTimer(250);
}

void RadianceAudioProcessor::armMidiLearn(const juce::String& id)
{
    const juce::ScopedLock lock(midiStateLock);
    if (!isMidiLearnTarget(id)) return;
    midiArmAfter = midiLatest.load(std::memory_order_acquire) >> 14;
    midiArmedId = id;
    updateMidiCapture();
}

void RadianceAudioProcessor::cancelMidiLearn()
{
    const juce::ScopedLock lock(midiStateLock);
    midiArmedId.clear();
    updateMidiCapture();
}

void RadianceAudioProcessor::clearMidiLearn(const juce::String& id)
{
    bool changed = false;
    {
        const juce::ScopedLock lock(midiStateLock);
        if (midiArmedId == id) midiArmedId.clear();
        const int cc = getMidiLearnCC(id);
        if (cc >= 0)
        {
            midiMapping[static_cast<std::size_t>(cc)].clear();
            changed = true;
        }
        updateMidiCapture();
    }
    if (changed) notifyMidiMappingChanged();
}

void RadianceAudioProcessor::captureMidiCC(const juce::MidiBuffer& midi) noexcept
{
    if (!midiCaptureEnabled.load(std::memory_order_acquire)) return;
    const auto generation = midiCaptureGeneration.load(std::memory_order_acquire);
    if (midiCaptureAcknowledged.load(std::memory_order_relaxed) != generation)
    {
        // Only the producer resets its own mailboxes. Preserve the monotonic
        // serial so arming during a state restore also remains well defined.
        for (auto& event : midiIncoming) event.store(0, std::memory_order_relaxed);
        for (auto& first : midiFirstValue) first.store(0, std::memory_order_relaxed);
        midiLatest.store(0, std::memory_order_relaxed);
        midiCaptureAcknowledged.store(generation, std::memory_order_release);
    }
    for (const auto event : midi)
    {
        if (event.numBytes != 3 || (event.data[0] & 0xf0) != 0xb0) continue;
        const int cc = event.data[1] & 0x7f;
        if (cc >= midiCCCount) continue;
        const int value = event.data[2] & 0x7f;
        const auto index = static_cast<std::size_t>(cc);
        if (midiIncoming[index].load(std::memory_order_relaxed) == 0)
            midiFirstValue[index].store(value, std::memory_order_relaxed);
        const auto packed = (++midiSerial << 14) | (static_cast<std::uint64_t>(cc) << 7)
            | static_cast<std::uint64_t>(value);
        midiIncoming[static_cast<std::size_t>(cc)].store(packed, std::memory_order_release);
        midiLatest.store(packed, std::memory_order_release);
    }
}

void RadianceAudioProcessor::timerCallback()
{
    serviceMaximizeQuality();
    if (!midiCaptureEnabled.load(std::memory_order_acquire)) return;
    bool mappingChanged = false;
    {
        const juce::ScopedLock lock(midiStateLock);
        if (midiCaptureAcknowledged.load(std::memory_order_acquire)
            != midiCaptureGeneration.load(std::memory_order_acquire)) return;
        const auto latest = midiLatest.load(std::memory_order_acquire);
        if (latest == midiLastDrained) return;
        midiLastDrained = latest;
        if (midiArmedId.isNotEmpty() && (latest >> 14) > midiArmAfter)
        {
            const auto cc = static_cast<std::size_t>((latest >> 7) & 0x7f);
            if (cc < midiMapping.size())
            {
                for (std::size_t i = 0; i < midiMapping.size(); ++i)
                {
                    if (midiMapping[i] != midiArmedId) continue;
                    midiMapping[i].clear();
                }
                mappingChanged = true;
                midiMapping[cc] = midiArmedId;
                midiArmedId.clear();
                // The learning gesture sets the starting position without moving
                // the pattern. Subsequent messages use their exact signed change.
                if (isSequencerNudge(midiMapping[cc]))
                    midiConsumed[cc] = latest;
                else
                    // Preserve the existing behaviour for absolute controls.
                    dispatchMidiValue(midiMapping[cc], static_cast<int>(latest & 0x7f));
            }
        }
        for (std::size_t cc = 0; cc < midiIncoming.size(); ++cc)
        {
            const auto event = midiIncoming[cc].load(std::memory_order_acquire);
            const auto previous = midiConsumed[cc];
            if (event == previous) continue;
            midiConsumed[cc] = event;
            if (isSequencerNudge(midiMapping[cc]))
            {
                // Absolute differences telescope: intermediate positions can be
                // coalesced without losing any net circular displacement.
                const int before = previous == 0
                    ? midiFirstValue[cc].load(std::memory_order_relaxed)
                    : static_cast<int>(previous & 0x7f);
                const int shift = dca::interfaceState::absoluteNudgeDelta(
                    before, static_cast<int>(event & 0x7f));
                if (shift != 0)
                    nudgeSequencerPattern(midiMapping[cc] == "sequencerGateNudge", shift, radiancefx::sequencer::bankForId(midiMapping[cc]));
                continue;
            }
            if (midiMapping[cc].isEmpty()) continue;
            dispatchMidiValue(midiMapping[cc], static_cast<int>(event & 0x7f));
        }
    }
    if (mappingChanged) notifyMidiMappingChanged();
}
juce::File RadianceAudioProcessor::getDataDirectory()
{
#if JUCE_WINDOWS
    std::array<wchar_t, 32768> modulePath {};
    const auto moduleHandle = static_cast<HMODULE>(
        juce::Process::getCurrentModuleInstanceHandle());
    if (moduleHandle != nullptr)
    {
        const auto pathLength = ::GetModuleFileNameW(
            moduleHandle, modulePath.data(),
            static_cast<DWORD>(modulePath.size()));
        if (pathLength > 0 && pathLength < modulePath.size() - 1)
        {
            const juce::File moduleFile(juce::String(modulePath.data()));
            auto folder = moduleFile.getParentDirectory();
            for (int depth = 0; depth < 6; ++depth)
            {
                if (folder.hasFileExtension(".vst3"))
                    return folder.getParentDirectory().getChildFile(juce::String(JucePlugin_Name) + "_Data");
                const auto parent = folder.getParentDirectory();
                if (parent == folder)
                    break;
                folder = parent;
            }
            return moduleFile.getParentDirectory().getChildFile(juce::String(JucePlugin_Name) + "_Data");
        }
    }
#endif
    return juce::File::getSpecialLocation(juce::File::currentApplicationFile)
        .getParentDirectory().getChildFile(juce::String(JucePlugin_Name) + "_Data");
}

juce::File RadianceAudioProcessor::getSettingsDirectory()
{
    return getDataDirectory().getChildFile("Settings");
}

juce::File RadianceAudioProcessor::getPresetsDirectory()
{
    return getDataDirectory().getChildFile("Presets");
}

juce::File RadianceAudioProcessor::getSequencesDirectory()
{
    return getDataDirectory().getChildFile("Sequences");
}

// Construct INIT from the immutable factory snapshot, not the current patch.
void RadianceAudioProcessor::ensureInitPreset() const
{
    static juce::CriticalSection creationLock;
    const juce::ScopedLock lock(creationLock);
    const auto folder = getPresetsDirectory().getChildFile("Default");
    if (folder.createDirectory().failed()) return;
    const auto target = folder.getChildFile("INIT.radpreset");
    if (target.exists()) return;
    auto state = factoryParameterState.createCopy();
    if (auto xml = state.createXml())
    {
        const juce::TemporaryFile temp(target);
        if (temp.getFile().replaceWithText(xml->toString()) && !target.exists())
        {
#if JUCE_WINDOWS
            // Do not replace an INIT created concurrently by a different host.
            ::MoveFileW(temp.getFile().getFullPathName().toWideCharPointer(),
                        target.getFullPathName().toWideCharPointer());
#else
            temp.overwriteTargetFileWithTemporary();
#endif
        }
    }
}

juce::Result RadianceAudioProcessor::savePresetToFile(
    const juce::File& presetFile)
{
    if (presetFile == juce::File())
        return juce::Result::fail("No preset file was selected.");
    if (!presetFile.hasFileExtension(".radpreset"))
        return juce::Result::fail("Radiance presets must use the .radpreset extension.");

    const auto parent = presetFile.getParentDirectory();
    const auto root = getPresetsDirectory();
    if (parent != root && ! parent.isAChildOf(root))
        return juce::Result::fail(
            "Presets must be saved inside the Radiance Presets folder.");
    if (! parent.isDirectory() && parent.createDirectory().failed())
        return juce::Result::fail("The preset folder could not be created.");

    const juce::ScopedLock lock(midiStateLock);
    auto state = parameters.copyState();
    if (!validateSequencerTargetState(state))
        return juce::Result::fail("Invalid sequencer targets: each parameter may be assigned only once.");
    state.setProperty("schemaVersion", stateSchemaVersion, nullptr);
    state.removeProperty("currentPresetPath", nullptr);
    stripInstanceProperties(state);
    const auto xml = state.createXml();
    if (xml == nullptr)
        return juce::Result::fail("The plugin state could not be encoded.");

    const juce::TemporaryFile temporaryFile(presetFile);
    if (! temporaryFile.getFile().replaceWithText(xml->toString())
        || ! temporaryFile.overwriteTargetFileWithTemporary())
        return juce::Result::fail("The preset could not be written safely.");

    parameters.state.setProperty(
        "currentPresetPath", presetFile.getFullPathName(), nullptr);
    setSavedParameterState(state);
    return juce::Result::ok();
}

juce::Result RadianceAudioProcessor::validateAndPrepareState(juce::ValueTree& state, bool hostState)
{
    using namespace radiancefx::sequencer;
    return dca::presetState::complete(state, factoryParameterState, parameters,
        stateSchemaVersion, bankCount, targetSlotCount, static_cast<int>(Waveform::sine),
        [](int schema)
        {
            if (schema == stateSchemaVersion) return static_cast<int>(targets.size());
            if (schema == 41) return 163; // Host project migration only.
            if (schema == 40) return 163; // Host project migration only.
            if (schema == 39) return 163; // Host project migration only.
            if (schema == 38) return 163; // Host project migration only.
            if (schema == 37) return 163; // Host project migration only.
            if (schema == 36) return 163; // Host project migration only.
            if (schema == 35) return 159; // Host project migration only.
            if (schema == 34) return 154; // Host project migration only.
            if (schema == 33) return 152; // Host project migration only.
            if (schema == 32) return 150; // Host project migration only.
            if (schema == 31) return 146; // Host project migration only.
            if (schema == 30) return 143; // Host project migration only.
            if (schema == 29) return 141; // Host project migration only.
            if (schema == 28) return 141; // Host project migration only.
            if (schema == 27) return 138; // Host project migration only.
            if (schema == 26) return 135; // Earlier host projects only.
            if (schema == 25) return 129;
            if (schema == 24) return 127;
            if (schema == 23) return 121;
            if (schema == 22) return 115;
            if (schema == 21) return 109;
            if (schema == 20) return 102;
            if (schema == 19) return 95;
            if (schema == 18) return 88;
            if (schema == 17) return 81;
            if (schema == 16) return 73;
            if (schema == 15) return 66;
            if (schema == 14) return 60;
            if (schema == 13) return 53;
            if (schema == 12) return 49;
            if (schema == 11) return 44;
            if (schema == 10) return 42;
            if (schema == 9) return 40;
            if (schema == 8) return 38;
            if (schema == 7) return 36;
            if (schema == 6) return 34;
            if (schema == 5) return 32;
            if (schema == 4) return 30;
            if (schema == 3) return 28;
            if (schema == 2) return 26;
            if (schema == 1) return 25; // Original Radiance target choices.
            return -1;
        },
        isTargetAssignmentId, targetParameterId, juce::Identifier("instanceZoom"), hostState);
}

juce::Result RadianceAudioProcessor::loadPresetFromFile(
    const juce::File& presetFile)
{
    if (! presetFile.existsAsFile())
        return juce::Result::fail("The preset file no longer exists.");
    if (!presetFile.hasFileExtension(".radpreset"))
        return juce::Result::fail("Radiance presets must use the .radpreset extension.");
    const auto parent = presetFile.getParentDirectory();
    const auto root = getPresetsDirectory();
    if (parent != root && ! parent.isAChildOf(root))
        return juce::Result::fail(
            "Presets must be loaded from the Radiance Presets folder.");

    const auto xml = juce::XmlDocument::parse(presetFile);
    if (xml == nullptr || ! xml->hasTagName("RadianceParameters"))
        return juce::Result::fail("This is not a Radiance preset.");
    auto restored = juce::ValueTree::fromXml(*xml);
    if (const auto completed = validateAndPrepareState(restored, false); completed.failed())
        return completed;

    if (!validateSequencerTargetState(restored))
        return juce::Result::fail("Invalid sequencer targets: each parameter may be assigned only once.");

    restored.removeProperty("currentPresetPath", nullptr);
    for (int i = restored.getNumChildren(); --i >= 0;)
        if (restored.getChild(i).hasType("MidiLearnMappings"))
            restored.removeChild(i, nullptr);
    stripInstanceProperties(restored);
    const juce::ScopedLock lock(midiStateLock);
    setSavedParameterState(restored);
    parameters.replaceState(restored);
    for (int bank = 0; bank < radiancefx::sequencer::bankCount; ++bank)
    {
        selectedWaveforms[static_cast<size_t>(bank)] = juce::jlimit(-1, 13, static_cast<int>(restored.getProperty("waveform" + juce::String(bank + 1), 4)));
        selectedUserSequences[static_cast<size_t>(bank)] = juce::File();
    }
    parameters.state.setProperty(
        "currentPresetPath", presetFile.getFullPathName(), nullptr);

    return juce::Result::ok();
}

juce::File RadianceAudioProcessor::getCurrentPresetFile() const
{
    const auto path = parameters.state.getProperty(
        "currentPresetPath", juce::String()).toString();
    return path.isEmpty() ? juce::File() : juce::File(path);
}

void RadianceAudioProcessor::setSavedParameterState(const juce::ValueTree& state)
{
    const juce::ScopedLock lock(savedParameterStateLock);
    savedParameterState = state.createCopy();
    savedParameterState.removeProperty("currentPresetPath", nullptr);
}

std::optional<float> RadianceAudioProcessor::getSavedParameterValue(
    const juce::String& parameterId) const
{
    const juce::ScopedLock lock(savedParameterStateLock);
    for (int index = 0; index < savedParameterState.getNumChildren(); ++index)
    {
        const auto child = savedParameterState.getChild(index);
        if (child.getProperty("id").toString() != parameterId)
            continue;
        const float value = child.getProperty("value").toString()
            .getFloatValue();
        return std::isfinite(value) ? std::optional<float>(value)
                                    : std::nullopt;
    }
    return std::nullopt;
}

juce::AudioProcessorValueTreeState::ParameterLayout
RadianceAudioProcessor::createParameterLayout()
{
    using APF = juce::AudioParameterFloat;
    using APB = juce::AudioParameterBool;
    using APC = juce::AudioParameterChoice;
    using API = juce::AudioParameterInt;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> layout;

    const auto percentageAttributes = juce::AudioParameterFloatAttributes()
        .withLabel("%");
    const auto targetDepthAttributes = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float value, int)
        {
            return juce::String(juce::roundToInt(value * 100.0f)) + "%";
        })
        .withValueFromStringFunction([](const juce::String& text)
        {
            return text.getFloatValue() * 0.01f;
        });
    const auto targetPhaseAttributes = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float value, int)
        {
            return juce::String(juce::roundToInt(value * 360.0f)) + juce::String::fromUTF8("\xc2\xb0");
        })
        .withValueFromStringFunction([](const juce::String& text)
        {
            return text.getFloatValue() / 360.0f;
        });
    const auto sequencerDepthOffsetAttributes = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float value, int)
        {
            const auto percent = value * 100.0f;
            return std::abs(percent) < 0.05f
                ? juce::String("0%")
                : juce::String(percent, 1) + "%";
        })
        .withValueFromStringFunction([](const juce::String& text)
        {
            return text.getFloatValue() * 0.01f;
        });
    auto outputRange = juce::NormalisableRange<float>(-24.0f, 12.0f, 0.0f);
    outputRange.setSkewForCentre(0.0f);

    layout.push_back(std::make_unique<APB>(juce::ParameterID("exciteEnabled", 1), "Excite Enabled", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("bassEnabled", 1), "Bass Enabled", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("airEnabled", 1), "Air Enabled", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("warmthEnabled", 1), "Warmth Enabled", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("presenceEnabled", 1), "Presence Enabled", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("spectralEnabled", 1), "Spectral Enabled", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("transientEnabled", 1), "Transient Enabled", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("stereoEnabled", 1), "Stereo Enabled", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("phaseEnabled", 1), "Phase Enabled", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("maximizeEnabled", 1), "Maximize Enabled", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("kickEnabled", 1), "Kick Enabled", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("drumsEnabled", 1), "Drums Enabled", false));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("exciteAmount", 1), "Excite Amount",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    auto focusRange = juce::NormalisableRange<float>(800.0f, 10000.0f, 0.0f);
    focusRange.setSkewForCentre(3500.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("exciteFocus", 1), "Excite Focus",
        focusRange, 3500.0f, juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.push_back(std::make_unique<APC>(juce::ParameterID("exciteMode", 1), "Excite Mode",
        juce::StringArray { "Balanced", "Even", "Odd", "Adaptive", "Silk", "Selective" }, 0));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("exciteDrive", 1), "Excite Drive",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("exciteOrder", 1), "Excite Order",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("exciteTone", 1), "Excite Tone",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("exciteDynamics", 1), "Excite Dynamics",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassAmount", 1), "Bass Amount",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    auto bassFreqRange = juce::NormalisableRange<float>(30.0f, 240.0f, 0.0f);
    bassFreqRange.setSkewForCentre(90.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassFrequency", 1), "Bass Frequency",
        bassFreqRange, 90.0f, juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.push_back(std::make_unique<APC>(juce::ParameterID("bassMode", 1), "Bass Mode",
        juce::StringArray { "Bass Punch", "Dynamic Bass", "Harmonics", "Resonant", "Subharmonic", "Tight Bass", "Virtual Bass", "Saturation", "Octave Up", "Synthesis", "Wavefold", "Resonant Cut", "Bass Dynamics" }, 2));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassShape", 1), "Bass Shape",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassLowCut", 1), "Bass Low Cut",
        juce::NormalisableRange<float>(0.0f, 120.0f, 0.0f), 0.0f, juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassDynamics", 1), "Bass Dynamics",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    auto bassResponseRange = juce::NormalisableRange<float>(10.0f, 250.0f, 0.0f);
    bassResponseRange.setSkewForCentre(90.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassResponse", 1), "Bass Response",
        bassResponseRange, 90.0f, juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassHarmonic", 1), "Bass Harmonics",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassSubBlend", 1), "Bass Sub Blend",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassBody", 1), "Bass Body",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("airAmount", 1), "Air Amount",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    auto airFrequencyRange = juce::NormalisableRange<float>(2000.0f, 16000.0f, 0.0f);
    airFrequencyRange.setSkewForCentre(6000.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("airFrequency", 1), "Air Frequency",
        airFrequencyRange, 6000.0f, juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.push_back(std::make_unique<APC>(juce::ParameterID("airMode", 1), "Air Mode",
        juce::StringArray { "Dynamic Brilliance", "Harmonic Air", "Spectral Lift", "Focused Air", "Sibilance Guard" }, 2));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("airShape", 1), "Air Shape",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("airTone", 1), "Air Tone",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("airDynamics", 1), "Air Dynamics",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    auto airResponseRange = juce::NormalisableRange<float>(10.0f, 250.0f, 0.0f);
    airResponseRange.setSkewForCentre(65.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("airResponse", 1), "Air Response",
        airResponseRange, 65.0f, juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("airHarmonic", 1), "Air Harmonic Blend",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("airGuard", 1), "Air Guard",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("warmthAmount", 1), "Warmth Amount",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    auto warmthFrequencyRange = juce::NormalisableRange<float>(150.0f, 2400.0f, 0.0f);
    warmthFrequencyRange.setSkewForCentre(700.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("warmthFrequency", 1), "Warmth Frequency",
        warmthFrequencyRange, 700.0f, juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.push_back(std::make_unique<APC>(juce::ParameterID("warmthMode", 1), "Warmth Mode",
        juce::StringArray { "Tape", "Transformer", "Tube", "Bloom", "Console" }, 2));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("warmthDrive", 1), "Warmth Drive",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("warmthShape", 1), "Warmth Shape",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("warmthTone", 1), "Warmth Tone",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("warmthDynamics", 1), "Warmth Dynamics",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("warmthComp", 1), "Warmth Compression",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("warmthBias", 1), "Warmth Bias",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("warmthBody", 1), "Warmth Body",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("presenceAmount", 1), "Presence Amount",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    auto presenceFrequencyRange = juce::NormalisableRange<float>(800.0f, 6000.0f, 0.0f);
    presenceFrequencyRange.setSkewForCentre(2500.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("presenceFrequency", 1), "Presence Frequency",
        presenceFrequencyRange, 2500.0f, juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.push_back(std::make_unique<APC>(juce::ParameterID("presenceMode", 1), "Presence Mode",
        juce::StringArray { "Articulation", "Clarity", "Forward", "Focus", "Edge" }, 1));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("presenceShape", 1), "Presence Shape",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("presenceTone", 1), "Presence Tone",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("presenceDynamics", 1), "Presence Dynamics",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    auto presenceResponseRange = juce::NormalisableRange<float>(10.0f, 250.0f, 0.0f);
    presenceResponseRange.setSkewForCentre(45.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("presenceResponse", 1), "Presence Response",
        presenceResponseRange, 45.0f, juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("presenceAttack", 1), "Presence Attack",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("presenceMask", 1), "Presence Mask",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("presenceGuard", 1), "Presence Guard",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("presenceHarmonic", 1), "Presence Harmonics",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("spectralAmount", 1), "Spectral Amount",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    auto spectralResponseRange = juce::NormalisableRange<float>(10.0f, 250.0f, 0.0f);
    spectralResponseRange.setSkewForCentre(70.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("spectralResponse", 1), "Spectral Response",
        spectralResponseRange, 70.0f, juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.push_back(std::make_unique<APC>(juce::ParameterID("spectralMode", 1), "Spectral Mode",
        juce::StringArray { "Balance", "Contrast", "Detail", "Reveal", "Smooth", "Resonance", "Dynamics" }, 0));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("spectralTilt", 1), "Spectral Tilt",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    auto spectralFocusRange = juce::NormalisableRange<float>(60.0f, 14580.0f, 0.0f);
    spectralFocusRange.setSkewForCentre(1080.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("spectralFocus", 1), "Spectral Focus",
        spectralFocusRange, 1080.0f, juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("spectralWidth", 1), "Spectral Width",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 100.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("spectralRange", 1), "Spectral Range",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 100.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("spectralLift", 1), "Spectral Lift",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("spectralCut", 1), "Spectral Cut",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("spectralAttack", 1), "Spectral Attack",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("transientAttack", 1), "Transient Attack",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("transientSustain", 1), "Transient Sustain",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APC>(juce::ParameterID("transientMode", 1), "Transient Mode",
        juce::StringArray { "Classic", "Punch", "Tail", "Snap", "Body", "Adaptive", "Multiband" }, 0));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("transientSensitivity", 1), "Transient Sensitivity",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    auto transientAttackTimeRange = juce::NormalisableRange<float>(8.0f, 100.0f, 0.0f);
    transientAttackTimeRange.setSkewForCentre(22.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("transientAttackTime", 1), "Transient Attack Time",
        transientAttackTimeRange, 22.0f, juce::AudioParameterFloatAttributes().withLabel("ms")));
    auto transientSustainTimeRange = juce::NormalisableRange<float>(15.0f, 250.0f, 0.0f);
    transientSustainTimeRange.setSkewForCentre(45.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("transientSustainTime", 1), "Transient Sustain Time",
        transientSustainTimeRange, 45.0f, juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("transientSoftness", 1), "Transient Softness",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    auto transientDetectorFrequencyRange = juce::NormalisableRange<float>(150.0f, 4000.0f, 0.0f);
    transientDetectorFrequencyRange.setSkewForCentre(650.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("transientDetectorFrequency", 1), "Transient Detector Frequency",
        transientDetectorFrequencyRange, 650.0f, juce::AudioParameterFloatAttributes().withLabel("Hz")
            .withStringFromValueFunction([](float value, int) { return juce::String(juce::roundToInt(value)); })));
    auto transientDecayTimeRange = juce::NormalisableRange<float>(60.0f, 600.0f, 0.0f);
    transientDecayTimeRange.setSkewForCentre(180.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("transientDecayTime", 1), "Transient Decay Time",
        transientDecayTimeRange, 180.0f, juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("transientBodyWeight", 1), "Transient Body Weight",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("stereoWidth", 1), "Stereo Width",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    auto stereoFrequencyRange = juce::NormalisableRange<float>(40.0f, 4000.0f, 0.0f);
    stereoFrequencyRange.setSkewForCentre(300.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("stereoFrequency", 1), "Stereo Frequency",
        stereoFrequencyRange, 200.0f, juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.push_back(std::make_unique<APC>(juce::ParameterID("stereoMode", 1), "Stereo Mode",
        juce::StringArray { "Full Band", "High Band", "Low Band", "Spatial", "Focus", "Dynamic", "Haas", "Decorrelation", "Dual Band" }, 0));
    auto stereoLowCutRange = juce::NormalisableRange<float>(0.0f, 600.0f, 0.0f);
    stereoLowCutRange.setSkewForCentre(100.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("stereoLowCut", 1), "Stereo Low Cut",
        stereoLowCutRange, 0.0f, juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("stereoGuard", 1), "Stereo Guard",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    auto stereoResponseRange = juce::NormalisableRange<float>(10.0f, 250.0f, 0.0f);
    stereoResponseRange.setSkewForCentre(65.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("stereoResponse", 1), "Stereo Response",
        stereoResponseRange, 65.0f, juce::AudioParameterFloatAttributes().withLabel("ms")));
    auto stereoFocusQRange = juce::NormalisableRange<float>(0.35f, 4.0f, 0.0f);
    stereoFocusQRange.setSkewForCentre(1.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("stereoFocusQ", 1), "Stereo Focus Q",
        stereoFocusQRange, 0.71f, juce::AudioParameterFloatAttributes()));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("stereoDiffusion", 1), "Stereo Diffusion",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("stereoSpread", 1), "Stereo Spread",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("stereoTarget", 1), "Stereo Dynamic Target",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("phaseAmount", 1), "Phase Amount",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    auto phaseFrequencyRange = juce::NormalisableRange<float>(40.0f, 6000.0f, 0.0f);
    phaseFrequencyRange.setSkewForCentre(500.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("phaseFrequency", 1), "Phase Frequency",
        phaseFrequencyRange, 800.0f, juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.push_back(std::make_unique<APC>(juce::ParameterID("phaseMode", 1), "Phase Mode",
        juce::StringArray { "Rotation", "Contour", "Stereo Phase", "Dispersion", "Alignment" }, 0));
    auto phaseQRange = juce::NormalisableRange<float>(0.25f, 4.0f, 0.0f);
    phaseQRange.setSkewForCentre(0.7f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("phaseQ", 1), "Phase Q",
        phaseQRange, 0.65f));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("phaseStages", 1), "Phase Stages",
        juce::NormalisableRange<float>(1.0f, 4.0f, 1.0f), 2.0f));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("phaseColour", 1), "Phase Colour",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 80.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("phaseOffset", 1), "Phase Offset",
        juce::NormalisableRange<float>(-10.0f, 10.0f, 0.0f), 2.0f,
        juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("phaseSpread", 1), "Phase Spread",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 65.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("phaseSpacing", 1), "Phase Spacing",
        juce::NormalisableRange<float>(0.0f, 200.0f, 0.0f), 100.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("phaseLowCut", 1), "Phase Low Cut",
        juce::NormalisableRange<float>(0.0f, 600.0f, 0.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")
            .withStringFromValueFunction([](float value, int)
            { return value <= 0.0f ? juce::String("OFF") : juce::String(juce::roundToInt(value)); })));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("maximizeAmount", 1), "Maximize Amount",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("maximizeCeiling", 1), "Maximize Ceiling",
        juce::NormalisableRange<float>(-18.0f, 0.0f, 0.0f), -1.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));
    layout.push_back(std::make_unique<APC>(juce::ParameterID("maximizeMode", 1), "Maximize Mode",
        juce::StringArray { "Clean", "Density", "Soft Clip", "Adaptive", "Hard Clip" }, 0));
    auto maximizeReleaseRange = juce::NormalisableRange<float>(10.0f, 600.0f, 0.0f);
    maximizeReleaseRange.setSkewForCentre(150.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("maximizeRelease", 1), "Maximize Release",
        maximizeReleaseRange, 150.0f, juce::AudioParameterFloatAttributes().withLabel("ms")));
    auto maximizeHoldRange = juce::NormalisableRange<float>(0.0f, 120.0f, 0.0f);
    maximizeHoldRange.setSkewForCentre(30.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("maximizeHold", 1), "Maximize Hold",
        maximizeHoldRange, 30.0f, juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("maximizeKnee", 1), "Maximize Knee",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("maximizeDensity", 1), "Maximize Density",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    auto maximizeResponseRange = juce::NormalisableRange<float>(25.0f, 250.0f, 0.0f);
    maximizeResponseRange.setSkewForCentre(100.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("maximizeResponse", 1), "Maximize Response",
        maximizeResponseRange, 100.0f, juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("maximizeAdapt", 1), "Maximize Adapt",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 75.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("maximizeClipMix", 1), "Maximize Clip Blend",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 100.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("maximizePump", 1), "Maximize Pump",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("maximizeLink", 1), "Maximize Link",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 100.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("maximizeTarget", 1), "Maximize Target",
        juce::NormalisableRange<float>(-31.0f, -6.0f, 0.0f), -31.0f,
        juce::AudioParameterFloatAttributes().withLabel("LUFS")
            .withStringFromValueFunction([](float value, int)
            { return value <= -31.0f ? juce::String("OFF") : juce::String(value, 1); })
            .withValueFromStringFunction([](const juce::String& text)
            { return text.equalsIgnoreCase("OFF") ? -31.0f : text.getFloatValue(); })));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("maximizeTransientProtect", 1), "Maximize Transient Protection",
        juce::NormalisableRange<float>(0.0f,100.0f,0.0f),0.0f,percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("maximizeBassProtect", 1), "Maximize Bass Protection",
        juce::NormalisableRange<float>(0.0f,100.0f,0.0f),0.0f,percentageAttributes));
    // Structural choices are saved and applied with live path transitions.
    // They cannot be sequenced or automated during playback.
    const auto qualityAttributes = juce::AudioParameterChoiceAttributes().withAutomatable(false);
    layout.push_back(std::make_unique<APC>(juce::ParameterID("maximizeLook", 1), "Maximize Lookahead",
        juce::StringArray { "Off", "1 ms", "2 ms", "5 ms", "10 ms", "20 ms" }, 0, qualityAttributes));
    layout.push_back(std::make_unique<APC>(juce::ParameterID("maximizeOversampling", 1), "Maximize Oversampling",
        juce::StringArray { "Off", "2x", "4x", "8x" }, 0, qualityAttributes));
    layout.push_back(std::make_unique<APC>(juce::ParameterID("maximizeTruePeak", 1), "Maximize True Peak",
        juce::StringArray { "Off", "On" }, 0, qualityAttributes));
    auto kickFrequencyRange = juce::NormalisableRange<float>(25.0f, 150.0f, 0.0f);
    kickFrequencyRange.setSkewForCentre(55.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickFrequency", 1), "Kick Frequency",
        kickFrequencyRange, 55.0f, juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickSub", 1), "Kick Sub",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickTail", 1), "Kick Tail",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickDeboom", 1), "Kick DeBoom",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickThump", 1), "Kick Thump",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickClick", 1), "Kick Click",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickLowCut", 1), "Kick Low Cut",
        juce::NormalisableRange<float>(0.0f, 120.0f, 0.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")
            .withStringFromValueFunction([](float value, int)
            { return value <= 0.0f ? juce::String("OFF") : juce::String(juce::roundToInt(value)); })));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickLow", 1), "Kick Low",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.0f), 0.0f, juce::AudioParameterFloatAttributes().withLabel("dB")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickMid", 1), "Kick Mid",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.0f), 0.0f, juce::AudioParameterFloatAttributes().withLabel("dB")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickAir", 1), "Kick Air",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.0f), 0.0f, juce::AudioParameterFloatAttributes().withLabel("dB")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickDepth", 1), "Kick Depth",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickHeat", 1), "Kick Heat",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickPressure", 1), "Kick Pressure",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickComp", 1), "Kick Comp",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickPunch", 1), "Kick Punch",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickClip", 1), "Kick Clip",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickWidth", 1), "Kick Width",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("kickMix", 1), "Kick Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 100.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("drumsPunch", 1), "Drums Punch",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("drumsBody", 1), "Drums Body",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("drumsSnap", 1), "Drums Snap",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("drumsSizzle", 1), "Drums Sizzle",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("drumsRoom", 1), "Drums Room",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("drumsMix", 1), "Drums Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 100.0f, percentageAttributes));
    auto drumsTimingRange = juce::NormalisableRange<float>(25.0f, 400.0f, 0.0f);
    drumsTimingRange.setSkewForCentre(100.0f);
    auto drumsSensitivityRange = juce::NormalisableRange<float>(25.0f, 200.0f, 0.0f);
    drumsSensitivityRange.setSkewForCentre(100.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("drumsAttack", 1), "Drums Attack",
        drumsTimingRange, 100.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("drumsRelease", 1), "Drums Release",
        drumsTimingRange, 100.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("drumsSensitivity", 1), "Drums Sensitivity",
        drumsSensitivityRange, 100.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(
        juce::ParameterID(ParameterIds::mix, 1), "Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 35.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")
            .withStringFromValueFunction([](float value, int)
            { return juce::String(2.0f * value - 100.0f, 1); })
            .withValueFromStringFunction([](const juce::String& text)
            { return juce::jlimit(0.0f, 100.0f, 50.0f + 0.5f * text.getFloatValue()); })));
    layout.push_back(std::make_unique<APF>(
        juce::ParameterID(ParameterIds::output, 1), "Output", outputRange,
        0.0f, juce::AudioParameterFloatAttributes().withLabel("dB")));
    layout.push_back(std::make_unique<APB>(
        juce::ParameterID(ParameterIds::bypass, 1), "Internal Bypass", false));

    layout.push_back(std::make_unique<APB>(juce::ParameterID("sequencerMasterEnabled", 1), "Sequencer Master Enabled", true));
    const auto defaultSteps = radiancefx::sequencer::makeWaveform(radiancefx::sequencer::Waveform::sine, false);
    for (int bank = 0; bank < radiancefx::sequencer::bankCount; ++bank)
    {
        const auto bankName = "SEQ " + juce::String(bank + 1);
        layout.push_back(std::make_unique<APB>(
            juce::ParameterID(radiancefx::sequencer::bankId("sequencerEnabled", bank), 1), bankName + " Enabled", bank == 0));
        layout.push_back(std::make_unique<APB>(
            juce::ParameterID(radiancefx::sequencer::bankId("sequencerHostSync", bank), 1), bankName + " Host Sync", true));
        layout.push_back(std::make_unique<APC>(
            juce::ParameterID(radiancefx::sequencer::bankId("sequencerRate", bank), 1), bankName + " Rate",
            juce::StringArray { "1/128", "1/64T", "1/64", "1/32T", "1/32",
                "1/16T", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2T",
                "1/2", "1/1" }, 6));
        layout.push_back(std::make_unique<API>(
            juce::ParameterID(radiancefx::sequencer::bankId("sequencerStart", bank), 1), bankName + " Start", 1,
            radiancefx::sequencer::stepCount - 1, 1));
        layout.push_back(std::make_unique<API>(
            juce::ParameterID(radiancefx::sequencer::bankId("sequencerEnd", bank), 1), bankName + " End", 2,
            radiancefx::sequencer::stepCount, radiancefx::sequencer::stepCount));
        layout.push_back(std::make_unique<APB>(
            juce::ParameterID(radiancefx::sequencer::bankId("sequencerRangeLink", bank), 1),
            bankName + " Range Link", false));
        layout.push_back(std::make_unique<APC>(
            juce::ParameterID(radiancefx::sequencer::bankId("sequencerDirection", bank), 1), bankName + " Direction",
            juce::StringArray { "Forward", "Bounce", "Reverse", "Played", "Random", "Once" },
            0));
        layout.push_back(std::make_unique<APB>(
            juce::ParameterID(radiancefx::sequencer::bankId("sequencerBipolar", bank), 1), bankName + " Bipolar", false));
        layout.push_back(std::make_unique<APB>(
            juce::ParameterID(radiancefx::sequencer::bankId("sequencerUnipolarNegative", bank), 1),
            bankName + " Unipolar Negative", false));
        layout.push_back(std::make_unique<APF>(
            juce::ParameterID(radiancefx::sequencer::bankId("sequencerAttack", bank), 1), bankName + " Attack",
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.0f), 0.0f,
            targetDepthAttributes));
        layout.push_back(std::make_unique<APF>(
            juce::ParameterID(radiancefx::sequencer::bankId("sequencerRelease", bank), 1), bankName + " Release",
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.0f), 0.0f,
            targetDepthAttributes));
        layout.push_back(std::make_unique<APF>(
            juce::ParameterID(radiancefx::sequencer::bankId("sequencerPeak", bank), 1), bankName + " Depth",
            juce::NormalisableRange<float>(-1.0f, 1.0f, 0.0f), 0.0f,
            sequencerDepthOffsetAttributes));
        layout.push_back(std::make_unique<APF>(
            juce::ParameterID(radiancefx::sequencer::bankId("sequencerMove", bank), 1), bankName + " Offset",
            juce::NormalisableRange<float>(-1.0f, 1.0f, 0.0f), 0.0f,
            sequencerDepthOffsetAttributes));
        for (int step = 0; step < radiancefx::sequencer::stepCount; ++step)
            layout.push_back(std::make_unique<APF>(
                juce::ParameterID(radiancefx::sequencer::stepParameterId(step, bank), 1),
                bankName + " Step " + juce::String(step + 1),
                juce::NormalisableRange<float>(0.0f, 1.0f, 0.0001f), defaultSteps[static_cast<size_t>(step)]));

        juce::StringArray targetNames { "None" };
        for (const auto& target : radiancefx::sequencer::targets)
            targetNames.add(target.displayName);
        for (int slot = 0; slot < radiancefx::sequencer::targetSlotCount; ++slot)
        {
            layout.push_back(std::make_unique<APC>(
                juce::ParameterID(radiancefx::sequencer::targetParameterId(slot, bank), 1),
                bankName + " Target " + juce::String(slot + 1), targetNames, 0,
                juce::AudioParameterChoiceAttributes().withAutomatable(false)));
            layout.push_back(std::make_unique<APB>(
                juce::ParameterID(
                    radiancefx::sequencer::targetEnabledParameterId(slot, bank), 1),
                bankName + " Target " + juce::String(slot + 1) + " Enabled", true));
            layout.push_back(std::make_unique<APF>(
                juce::ParameterID(
                    radiancefx::sequencer::targetDepthParameterId(slot, bank), 1),
                bankName + " Target " + juce::String(slot + 1) + " Depth",
                juce::NormalisableRange<float>(0.0f, 1.0f, 0.0f), 1.0f,
                targetDepthAttributes));
            layout.push_back(std::make_unique<APF>(
                juce::ParameterID(radiancefx::sequencer::targetPhaseParameterId(slot, bank), 1),
                bankName + " Target " + juce::String(slot + 1) + " Phase",
                juce::NormalisableRange<float>(0.0f, 1.0f, 0.0f), 0.0f,
                targetPhaseAttributes));
        }

    }

    layout.push_back(std::make_unique<APF>(
        juce::ParameterID("sequencerGateShortLength", 1),
        "Sequencer Gate Short Length",
        juce::NormalisableRange<float>(0.10f, 0.60f, 0.0f), 0.50f,
        targetDepthAttributes));
    layout.push_back(std::make_unique<APF>(
        juce::ParameterID("sequencerGateLongLength", 1),
        "Sequencer Gate Long Length",
        juce::NormalisableRange<float>(0.65f, 0.95f, 0.0f), 0.90f,
        targetDepthAttributes));
    for (int step = 0; step < radiancefx::sequencer::stepCount; ++step)
        layout.push_back(std::make_unique<APC>(
            juce::ParameterID(radiancefx::sequencer::gateStepParameterId(step), 1),
            "Sequencer Gate Step " + juce::String(step + 1),
            juce::StringArray { "Off", "Short", "Long", "Rest" },
            static_cast<int>(radiancefx::sequencer::GateStepMode::rest)));
    layout.push_back(std::make_unique<APC>(
        juce::ParameterID("sequencerGateMode", 1), "Sequencer Gate Mode",
        juce::StringArray { "Input", "Effect", "Output", "Off" }, 3));

    const auto gateTimeAttributes = juce::AudioParameterFloatAttributes()
        .withLabel("ms")
        .withStringFromValueFunction([](float value, int) { return juce::String(value, 1) + " ms"; })
        .withValueFromStringFunction([](const juce::String& text) { return text.getFloatValue(); });
    for (const auto* id : { "sequencerGateAttack", "sequencerGateRelease" })
        layout.push_back(std::make_unique<APF>(juce::ParameterID(id, 1),
            juce::String(id) == "sequencerGateAttack" ? "Gate Attack" : "Gate Release",
            juce::NormalisableRange<float>(1.0f, 100.0f, 0.0f), 2.0f, gateTimeAttributes));

    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassDrive", 1), "Bass Drive",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassSoften", 1), "Bass Softening",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassMix", 1), "Bass Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 100.0f, percentageAttributes));

    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassCross", 1), "Bass Crossover",
        juce::NormalisableRange<float>(0.0f, 400.0f, 0.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassComp", 1), "Bass Compression",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassShelf", 1), "Bass Shelf",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.0f), 0.0f, juce::AudioParameterFloatAttributes().withLabel("dB")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("bassClarity", 1), "Bass Clarity",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("bassMono", 1), "Bass Mono", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("bassMid", 1), "Bass Mid Only", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("bassSolo", 1), "Bass Solo", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("bassRumble", 1), "Bass Rumble", false));

    layout.push_back(std::make_unique<APF>(juce::ParameterID("stereoDelay", 1), "Stereo Delay",
        juce::NormalisableRange<float>(0.2f, 20.0f, 0.0f), 8.0f, juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("stereoLowWidth", 1), "Stereo Low Width",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));

    layout.push_back(std::make_unique<APF>(juce::ParameterID("transientHighAttack", 1), "Transient High Attack",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("transientHighSustain", 1), "Transient High Sustain",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APC>(juce::ParameterID("transientAudition", 1), "Transient Audition",
        juce::StringArray { "All", "Attack", "Sustain" }, 0));

    auto exciteBandRange = juce::NormalisableRange<float>(80.0f, 4000.0f, 0.0f);
    exciteBandRange.setSkewForCentre(600.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID("exciteBandFrequency", 1), "Excite Band Frequency",
        exciteBandRange, 1000.0f, juce::AudioParameterFloatAttributes().withLabel("Hz")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("exciteBandwidth", 1), "Excite Bandwidth",
        juce::NormalisableRange<float>(0.5f, 3.0f, 0.0f), 1.5f, juce::AudioParameterFloatAttributes().withLabel("oct")));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("exciteSecond", 1), "Excite Second Harmonic",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("exciteThird", 1), "Excite Third Harmonic",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("exciteFourth", 1), "Excite Fourth Harmonic",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));

    layout.push_back(std::make_unique<APF>(juce::ParameterID("spectralSensitivity", 1), "Spectral Sensitivity",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("spectralDynamicAttack", 1), "Spectral Dynamic Attack",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 50.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("spectralSustain", 1), "Spectral Sustain",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.0f), 0.0f, percentageAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("spectralBoostFloor", 1), "Spectral Boost Floor",
        juce::NormalisableRange<float>(-90.0f, -24.0f, 0.0f), -90.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    layout.push_back(std::make_unique<APC>(juce::ParameterID("exciteOversampling", 1), "Excite Oversampling",
        juce::StringArray { "Off", "2x", "4x" }, 0, qualityAttributes));

    layout.push_back(std::make_unique<APC>(juce::ParameterID("bassOversampling", 1), "Bass Oversampling",
        juce::StringArray { "Off", "2x", "4x" }, 0, qualityAttributes));

    layout.push_back(std::make_unique<APC>(juce::ParameterID("airOversampling", 1), "Air Oversampling",
        juce::StringArray { "Off", "2x", "4x" }, 0, qualityAttributes));

    layout.push_back(std::make_unique<APC>(juce::ParameterID("warmthOversampling", 1), "Warmth Oversampling",
        juce::StringArray { "Off", "2x", "4x" }, 0, qualityAttributes));

    layout.push_back(std::make_unique<APC>(juce::ParameterID("presenceOversampling", 1), "Presence Oversampling",
        juce::StringArray { "Off", "2x", "4x" }, 0, qualityAttributes));

    layout.push_back(std::make_unique<APC>(juce::ParameterID("kickOversampling", 1), "Kick Oversampling",
        juce::StringArray { "Off", "2x", "4x" }, 0, qualityAttributes));

    return { layout.begin(), layout.end() };
}

void RadianceAudioProcessor::bindParameterPointers()
{
    const auto bind = [this](const juce::String& id)
    {
        auto* value = parameters.getRawParameterValue(id);
        jassert(value != nullptr);
        return value;
    };
    modulePower[0] = bind("exciteEnabled");
    modulePower[1] = bind("bassEnabled");
    modulePower[2] = bind("airEnabled");
    modulePower[3] = bind("warmthEnabled");
    modulePower[4] = bind("presenceEnabled");
    modulePower[5] = bind("spectralEnabled");
    modulePower[6] = bind("transientEnabled");
    modulePower[7] = bind("stereoEnabled");
    modulePower[8] = bind("phaseEnabled");
    modulePower[9] = bind("maximizeEnabled");
    modulePower[10] = bind("kickEnabled");
    modulePower[11] = bind("drumsEnabled");
    raw.exciteAmount = bind("exciteAmount");
    raw.exciteFocus = bind("exciteFocus");
    raw.exciteMode = bind("exciteMode");
    raw.exciteOversampling = bind("exciteOversampling");
    raw.exciteDrive = bind("exciteDrive");
    raw.exciteOrder = bind("exciteOrder");
    raw.exciteTone = bind("exciteTone");
    raw.exciteDynamics = bind("exciteDynamics");
    raw.exciteBandFrequency = bind("exciteBandFrequency");
    raw.exciteBandwidth = bind("exciteBandwidth");
    raw.exciteSecond = bind("exciteSecond");
    raw.exciteThird = bind("exciteThird");
    raw.exciteFourth = bind("exciteFourth");
    raw.bassAmount = bind("bassAmount");
    raw.bassFrequency = bind("bassFrequency");
    raw.bassMode = bind("bassMode");
    raw.bassOversampling = bind("bassOversampling");
    raw.bassShape = bind("bassShape");
    raw.bassLowCut = bind("bassLowCut");
    raw.bassDynamics = bind("bassDynamics");
    raw.bassResponse = bind("bassResponse");
    raw.bassHarmonic = bind("bassHarmonic");
    raw.bassSubBlend = bind("bassSubBlend");
    raw.bassBody = bind("bassBody");
    raw.bassDrive = bind("bassDrive");
    raw.bassSoften = bind("bassSoften");
    raw.bassMix = bind("bassMix");
    raw.bassCross = bind("bassCross");
    raw.bassComp = bind("bassComp");
    raw.bassShelf = bind("bassShelf");
    raw.bassClarity = bind("bassClarity");
    raw.bassMono = bind("bassMono");
    raw.bassMid = bind("bassMid");
    raw.bassSolo = bind("bassSolo");
    raw.bassRumble = bind("bassRumble");
    raw.airAmount = bind("airAmount");
    raw.airFrequency = bind("airFrequency");
    raw.airMode = bind("airMode");
    raw.airOversampling = bind("airOversampling");
    raw.airShape = bind("airShape");
    raw.airTone = bind("airTone");
    raw.airDynamics = bind("airDynamics");
    raw.airResponse = bind("airResponse");
    raw.airHarmonic = bind("airHarmonic");
    raw.airGuard = bind("airGuard");
    raw.warmthAmount = bind("warmthAmount");
    raw.warmthFrequency = bind("warmthFrequency");
    raw.warmthMode = bind("warmthMode");
    raw.warmthOversampling = bind("warmthOversampling");
    raw.warmthDrive = bind("warmthDrive");
    raw.warmthShape = bind("warmthShape");
    raw.warmthTone = bind("warmthTone");
    raw.warmthDynamics = bind("warmthDynamics");
    raw.warmthComp = bind("warmthComp");
    raw.warmthBias = bind("warmthBias");
    raw.warmthBody = bind("warmthBody");
    raw.presenceAmount = bind("presenceAmount");
    raw.presenceFrequency = bind("presenceFrequency");
    raw.presenceMode = bind("presenceMode");
    raw.presenceOversampling = bind("presenceOversampling");
    raw.presenceShape = bind("presenceShape");
    raw.presenceTone = bind("presenceTone");
    raw.presenceDynamics = bind("presenceDynamics");
    raw.presenceResponse = bind("presenceResponse");
    raw.presenceAttack = bind("presenceAttack");
    raw.presenceMask = bind("presenceMask");
    raw.presenceGuard = bind("presenceGuard");
    raw.presenceHarmonic = bind("presenceHarmonic");
    raw.spectralAmount = bind("spectralAmount");
    raw.spectralResponse = bind("spectralResponse");
    raw.spectralMode = bind("spectralMode");
    raw.spectralTilt = bind("spectralTilt");
    raw.spectralFocus = bind("spectralFocus");
    raw.spectralWidth = bind("spectralWidth");
    raw.spectralRange = bind("spectralRange");
    raw.spectralLift = bind("spectralLift");
    raw.spectralCut = bind("spectralCut");
    raw.spectralAttack = bind("spectralAttack");
    raw.spectralSensitivity = bind("spectralSensitivity");
    raw.spectralDynamicAttack = bind("spectralDynamicAttack");
    raw.spectralSustain = bind("spectralSustain");
    raw.spectralBoostFloor = bind("spectralBoostFloor");
    raw.transientAttack = bind("transientAttack");
    raw.transientSustain = bind("transientSustain");
    raw.transientMode = bind("transientMode");
    raw.transientSensitivity = bind("transientSensitivity");
    raw.transientAttackTime = bind("transientAttackTime");
    raw.transientSustainTime = bind("transientSustainTime");
    raw.transientSoftness = bind("transientSoftness");
    raw.transientDetectorFrequency = bind("transientDetectorFrequency");
    raw.transientDecayTime = bind("transientDecayTime");
    raw.transientBodyWeight = bind("transientBodyWeight");
    raw.transientHighAttack = bind("transientHighAttack");
    raw.transientHighSustain = bind("transientHighSustain");
    raw.transientAudition = bind("transientAudition");
    raw.stereoWidth = bind("stereoWidth");
    raw.stereoFrequency = bind("stereoFrequency");
    raw.stereoMode = bind("stereoMode");
    raw.stereoLowCut = bind("stereoLowCut");
    raw.stereoGuard = bind("stereoGuard");
    raw.stereoResponse = bind("stereoResponse");
    raw.stereoFocusQ = bind("stereoFocusQ");
    raw.stereoDiffusion = bind("stereoDiffusion");
    raw.stereoSpread = bind("stereoSpread");
    raw.stereoTarget = bind("stereoTarget");
    raw.stereoDelay = bind("stereoDelay");
    raw.stereoLowWidth = bind("stereoLowWidth");
    raw.phaseAmount = bind("phaseAmount");
    raw.phaseFrequency = bind("phaseFrequency");
    raw.phaseQ = bind("phaseQ");
    raw.phaseStages = bind("phaseStages");
    raw.phaseColour = bind("phaseColour");
    raw.phaseOffset = bind("phaseOffset");
    raw.phaseSpread = bind("phaseSpread");
    raw.phaseSpacing = bind("phaseSpacing");
    raw.phaseLowCut = bind("phaseLowCut");
    raw.phaseMode = bind("phaseMode");
    raw.maximizeAmount = bind("maximizeAmount");
    raw.maximizeCeiling = bind("maximizeCeiling");
    raw.maximizeMode = bind("maximizeMode");
    raw.maximizeRelease = bind("maximizeRelease");
    raw.maximizeHold = bind("maximizeHold");
    raw.maximizeKnee = bind("maximizeKnee");
    raw.maximizeDensity = bind("maximizeDensity");
    raw.maximizeResponse = bind("maximizeResponse");
    raw.maximizeAdapt = bind("maximizeAdapt");
    raw.maximizeClipMix = bind("maximizeClipMix");
    raw.maximizePump = bind("maximizePump");
    raw.maximizeLink = bind("maximizeLink");
    raw.maximizeTarget = bind("maximizeTarget");
    raw.maximizeLook = bind("maximizeLook");
    raw.maximizeOversampling = bind("maximizeOversampling");
    raw.maximizeTruePeak = bind("maximizeTruePeak");
    raw.maximizeTransientProtect = bind("maximizeTransientProtect");
    raw.maximizeBassProtect = bind("maximizeBassProtect");
    raw.kickFrequency = bind("kickFrequency");
    raw.kickSub = bind("kickSub");
    raw.kickTail = bind("kickTail");
    raw.kickDeboom = bind("kickDeboom");
    raw.kickThump = bind("kickThump");
    raw.kickClick = bind("kickClick");
    raw.kickLowCut = bind("kickLowCut");
    raw.kickLow = bind("kickLow");
    raw.kickMid = bind("kickMid");
    raw.kickAir = bind("kickAir");
    raw.kickDepth = bind("kickDepth");
    raw.kickHeat = bind("kickHeat");
    raw.kickPressure = bind("kickPressure");
    raw.kickComp = bind("kickComp");
    raw.kickPunch = bind("kickPunch");
    raw.kickClip = bind("kickClip");
    raw.kickOversampling = bind("kickOversampling");
    raw.kickWidth = bind("kickWidth");
    raw.kickMix = bind("kickMix");
    raw.drumsPunch = bind("drumsPunch");
    raw.drumsBody = bind("drumsBody");
    raw.drumsSnap = bind("drumsSnap");
    raw.drumsSizzle = bind("drumsSizzle");
    raw.drumsRoom = bind("drumsRoom");
    raw.drumsMix = bind("drumsMix");
    raw.drumsAttack = bind("drumsAttack");
    raw.drumsRelease = bind("drumsRelease");
    raw.drumsSensitivity = bind("drumsSensitivity");
    raw.mix = bind(ParameterIds::mix);
    raw.output = bind(ParameterIds::output);
    raw.bypass = bind(ParameterIds::bypass);
    masterSequencerEnabled = bind("sequencerMasterEnabled");
    for (int bank = 0; bank < radiancefx::sequencer::bankCount; ++bank)
    {
        auto& bankRaw = bank == 0 ? raw : extraBanks[static_cast<size_t>(bank - 1)];
        bankRaw.sequencerEnabled = bind(radiancefx::sequencer::bankId("sequencerEnabled", bank));
        bankRaw.sequencerHostSync = bind(radiancefx::sequencer::bankId("sequencerHostSync", bank));
        bankRaw.sequencerRate = bind(radiancefx::sequencer::bankId("sequencerRate", bank));
        bankRaw.sequencerStart = bind(radiancefx::sequencer::bankId("sequencerStart", bank));
        bankRaw.sequencerEnd = bind(radiancefx::sequencer::bankId("sequencerEnd", bank));
        bankRaw.sequencerDirection = bind(radiancefx::sequencer::bankId("sequencerDirection", bank));
        bankRaw.sequencerBipolar = bind(radiancefx::sequencer::bankId("sequencerBipolar", bank));
        bankRaw.sequencerUnipolarNegative = bind(radiancefx::sequencer::bankId("sequencerUnipolarNegative", bank));
        bankRaw.sequencerAttack = bind(radiancefx::sequencer::bankId("sequencerAttack", bank));
        bankRaw.sequencerRelease = bind(radiancefx::sequencer::bankId("sequencerRelease", bank));
        bankRaw.sequencerPeak = bind(radiancefx::sequencer::bankId("sequencerPeak", bank));
        bankRaw.sequencerMove = bind(radiancefx::sequencer::bankId("sequencerMove", bank));
        for (int step = 0; step < radiancefx::sequencer::stepCount; ++step)
        {
            const auto index = static_cast<size_t>(step);
            bankRaw.sequencerSteps[index] = bind(
                radiancefx::sequencer::stepParameterId(step, bank));
        }
        for (int slot = 0; slot < radiancefx::sequencer::targetSlotCount; ++slot)
        {
            const auto index = static_cast<size_t>(slot);
            bankRaw.sequencerTargets[index] = bind(
                radiancefx::sequencer::targetParameterId(slot, bank));
            bankRaw.sequencerTargetEnabled[index] = bind(
                radiancefx::sequencer::targetEnabledParameterId(slot, bank));
            bankRaw.sequencerTargetDepth[index] = bind(
                radiancefx::sequencer::targetDepthParameterId(slot, bank));
            bankRaw.sequencerTargetPhase[index] = bind(radiancefx::sequencer::targetPhaseParameterId(slot, bank));
        }
    }
    raw.sequencerGateShortLength = bind("sequencerGateShortLength");
    raw.sequencerGateLongLength = bind("sequencerGateLongLength");
    raw.sequencerGateAttack = bind("sequencerGateAttack");
    raw.sequencerGateRelease = bind("sequencerGateRelease");
    raw.sequencerGateMode = bind("sequencerGateMode");
    for (int step = 0; step < radiancefx::sequencer::stepCount; ++step)
        raw.sequencerGateSteps[static_cast<size_t>(step)] = bind(radiancefx::sequencer::gateStepParameterId(step));
    for (size_t target = 0; target < radiancefx::sequencer::targets.size(); ++target)
        sequencerTargetParameters[target] = parameters.getParameter(
            radiancefx::sequencer::targets[target].parameterId);
}

float RadianceAudioProcessor::load(const std::atomic<float>* value) noexcept
{
    const float loaded = value != nullptr
        ? value->load(std::memory_order_relaxed) : 0.0f;
    return std::isfinite(loaded) ? loaded : 0.0f;
}

radiancefx::sequencer::TargetLayout RadianceAudioProcessor::sequencerTargetLayout() const noexcept
{
    radiancefx::sequencer::TargetLayout layout;
    for (int bank = 0; bank < radiancefx::sequencer::bankCount; ++bank)
    {
        const auto& bankRaw = bankPointers(bank);
        for (size_t slot = 0; slot < bankRaw.sequencerTargets.size(); ++slot)
            layout.choices[static_cast<size_t>(bank)][slot] = juce::roundToInt(load(bankRaw.sequencerTargets[slot]));
    }
    return layout;
}

bool RadianceAudioProcessor::validateSequencerTargetState(const juce::ValueTree& state)
{
    using namespace radiancefx::sequencer;
    TargetLayout layout;
    for (int bank = 0; bank < bankCount; ++bank)
        for (int slot = 0; slot < targetSlotCount; ++slot)
        {
            const auto id = targetParameterId(slot, bank);
            int matches = 0;
            for (int i = 0; i < state.getNumChildren(); ++i)
            {
                const auto child = state.getChild(i);
                if (child.getProperty("id").toString() != id) continue;
                if (++matches != 1 || !child.hasProperty("value")) return false;
                const auto valueText = child.getProperty("value").toString();
                const auto* begin = valueText.toRawUTF8();
                const auto* end = begin + valueText.getNumBytesAsUTF8();
                double value = 0.0;
                const auto parsed = std::from_chars(begin, end, value);
                if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(value) || value < 0.0
                    || value > static_cast<double>(targets.size()) || std::floor(value) != value) return false;
                layout.choices[static_cast<size_t>(bank)][static_cast<size_t>(slot)] = static_cast<int>(value);
            }
            if (matches != 1) return false;
        }
    return layout.valid();
}

int RadianceAudioProcessor::assignedSequencerBank(int targetChoice) const noexcept
{
    if (!radiancefx::sequencer::TargetLayout::validChoice(targetChoice)) return -1;
    // Label colour follows ownership, not enabled state.
    for (int bank = 0; bank < radiancefx::sequencer::bankCount; ++bank)
        for (auto* choice : bankPointers(bank).sequencerTargets)
            if (juce::roundToInt(load(choice)) == targetChoice) return bank;
    return -1;
}

radiancefx::sequencer::TargetLayout::Owners RadianceAudioProcessor::sequencerTargetOwners() const noexcept
{
    return sequencerTargetLayout().owners();
}

dca::targetOwnership::DropPlan RadianceAudioProcessor::planSequencerTargetDrop(int choice, int bank) const noexcept
{
    return sequencerTargetLayout().plan(choice, bank);
}

void RadianceAudioProcessor::setSequencerTargetValue(const juce::String& id, float value)
{
    if (auto* parameter = parameters.getParameter(id))
    {
        const auto normalised = parameter->convertTo0to1(value);
        if (parameter->getValue() == normalised) return;
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(normalised);
        parameter->endChangeGesture();
    }
}

bool RadianceAudioProcessor::commitSequencerTargetDrop(int choice, int bank, dca::targetOwnership::Location expectedOwner)
{
    using namespace radiancefx::sequencer;
    using dca::targetOwnership::DropKind;
    {
        const juce::ScopedLock lock(midiStateLock);
        // Recheck ownership and capacity after the asynchronous confirmation.
        const auto plan = sequencerTargetLayout().plan(choice, bank);
        if (!(plan.source == expectedOwner)) return false;
        if (plan.kind == DropKind::unchanged) return true;
        if (plan.kind != DropKind::add && plan.kind != DropKind::move) return false;
        const int slot = plan.destination.slot;
        if (plan.kind == DropKind::move)
        {
            const auto& source = bankPointers(plan.source.bank);
            const auto index = static_cast<size_t>(plan.source.slot);
            const auto depth = load(source.sequencerTargetDepth[index]);
            const auto phase = load(source.sequencerTargetPhase[index]);
            const auto enabled = load(source.sequencerTargetEnabled[index]);
            // Clear source before publishing destination; no duplicate exists during the edit.
            setSequencerTargetValue(targetParameterId(plan.source.slot, plan.source.bank), 0.0f);
            setSequencerTargetValue(targetDepthParameterId(slot, bank), depth);
            setSequencerTargetValue(targetPhaseParameterId(slot, bank), phase);
            setSequencerTargetValue(targetEnabledParameterId(slot, bank), enabled);
        }
        else
        {
            setSequencerTargetValue(targetPhaseParameterId(slot, bank), 0.0f);
            setSequencerTargetValue(targetEnabledParameterId(slot, bank), 1.0f);
        }
        setSequencerTargetValue(targetParameterId(slot, bank), static_cast<float>(choice));
    }
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
    return true;
}

void RadianceAudioProcessor::removeSequencerTarget(int bank, int slot)
{
    using namespace radiancefx::sequencer;
    if (!juce::isPositiveAndBelow(bank, bankCount) || !juce::isPositiveAndBelow(slot, targetSlotCount)) return;
    {
        const juce::ScopedLock lock(midiStateLock);
        setSequencerTargetValue(targetParameterId(slot, bank), 0.0f);
    }
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
}

void RadianceAudioProcessor::randomiseSequencerTargets(int bank)
{
    using namespace radiancefx::sequencer;
    if (!juce::isPositiveAndBelow(bank, bankCount)) return;
    {
        const juce::ScopedLock lock(midiStateLock);
        const auto layout = sequencerTargetLayout();
        if (!layout.valid()) return;
        juce::Random random;
        const auto replacement = layout.randomBank(bank, [&random](int count) { return random.nextInt(count); });
        // Clear the whole edited bank before reassigning, so slot permutations cannot duplicate targets.
        for (int slot = 0; slot < targetSlotCount; ++slot)
            setSequencerTargetValue(targetParameterId(slot, bank), 0.0f);
        for (int slot = 0; slot < targetSlotCount; ++slot)
        {
            setSequencerTargetValue(targetEnabledParameterId(slot, bank), random.nextBool() ? 1.0f : 0.0f);
            setSequencerTargetValue(targetDepthParameterId(slot, bank), random.nextFloat());
            setSequencerTargetValue(targetParameterId(slot, bank), static_cast<float>(replacement[static_cast<size_t>(slot)]));
        }
    }
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
}

bool RadianceAudioProcessor::isSequencerTargetAssigned(int targetChoice) const noexcept
{ return assignedSequencerBank(targetChoice) >= 0; }
float RadianceAudioProcessor::applySequencerFrames(int targetChoice, float baseValue,
    const std::array<radiancefx::sequencer::ModulationFrame, radiancefx::sequencer::bankCount>& frames) const noexcept
{
    if (targetChoice <= 0 || targetChoice > static_cast<int>(sequencerTargetParameters.size())) return baseValue;
    auto* parameter = sequencerTargetParameters[static_cast<size_t>(targetChoice - 1)];
    if (parameter == nullptr) return baseValue;
    bool assigned = false;
    for (const auto& frame : frames) assigned = assigned || frame[static_cast<size_t>(targetChoice)].assigned;
    auto& animated = sequencerAnimatedNormalised[static_cast<size_t>(targetChoice - 1)];
    if (!assigned) { animated.store(-1.0f, std::memory_order_relaxed); return baseValue; }
    const float base = juce::jlimit(0.0f, 1.0f, parameter->convertTo0to1(baseValue));
    const float value = radiancefx::sequencer::combineModulation(base, frames, targetChoice);
    animated.store(value, std::memory_order_relaxed);
    return parameter->convertFrom0to1(value);
}
std::optional<float> RadianceAudioProcessor::getSequencerAnimatedNormalised(const juce::String& parameterId) const noexcept
{
    const int choice = radiancefx::sequencer::targetChoiceForParameter(parameterId);
    return getSequencerAnimatedNormalised(choice, isSequencerTargetAssigned(choice));
}
std::optional<float> RadianceAudioProcessor::getSequencerAnimatedNormalised(int choice, bool assigned) const noexcept
{
    if (choice <= 0 || choice > static_cast<int>(sequencerAnimatedNormalised.size())
        || !assigned || load(masterSequencerEnabled) < 0.5f) return std::nullopt;
    const float value = sequencerAnimatedNormalised[static_cast<size_t>(choice - 1)].load(std::memory_order_relaxed);
    if (!std::isfinite(value) || value < 0.0f) return std::nullopt;
    return juce::jlimit(0.0f, 1.0f, value);
}

bool RadianceAudioProcessor::isBusesLayoutSupported(
    const BusesLayout& layouts) const
{
    const auto input = layouts.getMainInputChannelSet();
    const auto output = layouts.getMainOutputChannelSet();
    return input == output
        && (output == juce::AudioChannelSet::mono()
            || output == juce::AudioChannelSet::stereo());
}

void RadianceAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);
    maximizeQualityPrepared.store(false,std::memory_order_release);
    maximizeQualityGeneration.fetch_add(1,std::memory_order_acq_rel);
    currentSampleRate = juce::jmax(1.0, sampleRate);
    const auto resetSmoother = [this](LinearSmoother& smoother, float value)
    {
        smoother.reset(currentSampleRate, smoothingSeconds);
        smoother.setCurrentAndTargetValue(value);
    };
    resetSmoother(mixValue,
        juce::jlimit(0.0f, 1.0f, load(raw.mix) * 0.01f));
    resetSmoother(outputGainValue,
        juce::Decibels::decibelsToGain(load(raw.output)));
    resetSmoother(bypassValue, load(raw.bypass) >= 0.5f ? 1.0f : 0.0f);
    exciter.prepare(currentSampleRate, juce::roundToInt(load(raw.exciteOversampling)));
    exciteDcPole = radiancefx::Exciter::dcPole(currentSampleRate);
    exciteTonePole = radiancefx::Exciter::colourPole(currentSampleRate);
    lastExciteFocus = load(raw.exciteFocus);
    resetSmoother(excitePole, radiancefx::Exciter::highpassPole(lastExciteFocus, currentSampleRate));
    resetSmoother(exciteLevel, load(modulePower[0]) >= 0.5f
        ? juce::jlimit(0.0f, 1.0f, load(raw.exciteAmount) * 0.01f) : 0.0f);
    resetSmoother(exciteDrive, juce::jlimit(0.0f, 1.0f, load(raw.exciteDrive) * 0.01f));
    resetSmoother(exciteOrder, juce::jlimit(0.0f, 1.0f, load(raw.exciteOrder) * 0.01f));
    resetSmoother(exciteTone, juce::jlimit(-1.0f, 1.0f, load(raw.exciteTone) * 0.01f));
    resetSmoother(exciteDynamics, juce::jlimit(-1.0f, 1.0f, load(raw.exciteDynamics) * 0.01f));
    lastExciteBandFrequency = load(raw.exciteBandFrequency);
    lastExciteBandwidth = load(raw.exciteBandwidth);
    resetSmoother(exciteBandG, radiancefx::Exciter::bandTuning(lastExciteBandFrequency, currentSampleRate));
    resetSmoother(exciteBandK, radiancefx::Exciter::bandDamping(lastExciteBandwidth));
    resetSmoother(exciteSecond, load(raw.exciteSecond) * 0.01f);
    resetSmoother(exciteThird, load(raw.exciteThird) * 0.01f);
    resetSmoother(exciteFourth, load(raw.exciteFourth) * 0.01f);
    const int exciteMode = radiancefx::Exciter::modeFromChoice(
        static_cast<int>(std::lround(load(raw.exciteMode))));
    for (std::size_t i = 0; i < exciteModeWeights.size(); ++i)
        resetSmoother(exciteModeWeights[i], static_cast<int>(i) == exciteMode ? 1.0f : 0.0f);
    bass.prepare(currentSampleRate, juce::roundToInt(load(raw.bassOversampling)),
        juce::roundToInt(load(raw.bassMode)));
    bassManager.prepare(currentSampleRate);
    resetSmoother(bassLevel, load(modulePower[1]) >= 0.5f
        ? juce::jlimit(0.0f, 1.0f, load(raw.bassAmount) * 0.01f) : 0.0f);
    resetSmoother(bassLocalMix, juce::jlimit(0.0f, 1.0f, load(raw.bassMix) * 0.01f));
    lastBassFrequency = load(raw.bassFrequency);
    resetSmoother(bassTuning, radiancefx::Bass::tuning(lastBassFrequency, currentSampleRate));
    resetSmoother(bassShape, juce::jlimit(-1.0f, 1.0f, load(raw.bassShape) * 0.01f));
    lastBassLowCut = load(raw.bassLowCut);
    resetSmoother(bassCutCoefficient, radiancefx::Bass::lowCutCoefficient(lastBassLowCut, currentSampleRate));
    resetSmoother(bassCutMix, radiancefx::Bass::lowCutMix(lastBassLowCut));
    lastBassResponse = load(raw.bassResponse);
    resetSmoother(bassResponseCoefficient, radiancefx::Bass::responseCoefficient(lastBassResponse, currentSampleRate));
    resetSmoother(bassDynamics, juce::jlimit(-1.0f, 1.0f, load(raw.bassDynamics) * 0.01f));
    resetSmoother(bassHarmonic, juce::jlimit(-1.0f, 1.0f, load(raw.bassHarmonic) * 0.01f));
    resetSmoother(bassSubBlend, juce::jlimit(0.0f, 1.0f, load(raw.bassSubBlend) * 0.01f));
    resetSmoother(bassBody, juce::jlimit(0.0f, 1.0f, load(raw.bassBody) * 0.01f));
    resetSmoother(bassDrive, juce::jlimit(0.0f, 1.0f, load(raw.bassDrive) * 0.01f));
    resetSmoother(bassSoften, juce::jlimit(0.0f, 1.0f, load(raw.bassSoften) * 0.01f));
    lastBassCross = load(raw.bassCross)>0.0f ? load(raw.bassCross) : lastBassFrequency;
    resetSmoother(bassCrossTuning, radiancefx::BassManagement::tuning(lastBassCross, currentSampleRate));
    const float bassManageMix = load(modulePower[1]) >= 0.5f ? 1.0f : 0.0f;
    resetSmoother(bassComp, bassManageMix * load(raw.bassComp)*0.01f);
    resetSmoother(bassShelf, bassManageMix * (juce::Decibels::decibelsToGain(load(raw.bassShelf))-1.0f));
    resetSmoother(bassClarity, bassManageMix * load(raw.bassClarity)*0.01f);
    resetSmoother(bassMono, bassManageMix * load(raw.bassMono));
    resetSmoother(bassMid, load(raw.bassMid));
    resetSmoother(bassSolo, bassManageMix * load(raw.bassSolo));
    resetSmoother(bassRumble, bassManageMix * load(raw.bassRumble));
    const int bassMode = juce::jlimit(0, static_cast<int>(radiancefx::Bass::count) - 1,
        static_cast<int>(std::lround(load(raw.bassMode))));
    for (std::size_t i = 0; i < bassModeWeights.size(); ++i)
        resetSmoother(bassModeWeights[i], static_cast<int>(i) == bassMode ? 1.0f : 0.0f);
    air.prepare(currentSampleRate, juce::roundToInt(load(raw.airOversampling)),
        juce::roundToInt(load(raw.airMode)));
    resetSmoother(airLevel, load(modulePower[2]) >= 0.5f
        ? juce::jlimit(0.0f, 1.0f, load(raw.airAmount) * 0.01f) : 0.0f);
    resetSmoother(airShape, juce::jlimit(-1.0f, 1.0f, load(raw.airShape) * 0.01f));
    resetSmoother(airTone, juce::jlimit(-1.0f, 1.0f, load(raw.airTone) * 0.01f));
    resetSmoother(airDynamics, juce::jlimit(-1.0f, 1.0f, load(raw.airDynamics) * 0.01f));
    lastAirResponse = load(raw.airResponse);
    resetSmoother(airResponseCoefficient, radiancefx::Air::responseCoefficient(lastAirResponse, currentSampleRate));
    resetSmoother(airHarmonic, juce::jlimit(0.0f, 1.0f, load(raw.airHarmonic) * 0.01f));
    resetSmoother(airGuard, juce::jlimit(0.0f, 1.0f, load(raw.airGuard) * 0.01f));
    lastAirFrequency = load(raw.airFrequency);
    const auto airTuning = radiancefx::Air::tuning(lastAirFrequency, currentSampleRate);
    for (std::size_t i = 0; i < airCoefficients.size(); ++i)
        resetSmoother(airCoefficients[i], airTuning[i]);
    const int airMode = juce::jlimit(0, static_cast<int>(radiancefx::Air::count) - 1,
        static_cast<int>(std::lround(load(raw.airMode))));
    for (std::size_t i = 0; i < airModeWeights.size(); ++i)
        resetSmoother(airModeWeights[i], static_cast<int>(i) == airMode ? 1.0f : 0.0f);
    warmth.prepare(currentSampleRate, juce::roundToInt(load(raw.warmthOversampling)));
    resetSmoother(warmthLevel, load(modulePower[3]) >= 0.5f
        ? juce::jlimit(0.0f, 1.0f, load(raw.warmthAmount) * 0.01f) : 0.0f);
    lastWarmthFrequency = load(raw.warmthFrequency);
    resetSmoother(warmthTuning, radiancefx::Warmth::tuning(lastWarmthFrequency, currentSampleRate));
    resetSmoother(warmthDrive, juce::jlimit(0.0f, 1.0f, load(raw.warmthDrive) * 0.01f));
    resetSmoother(warmthShape, juce::jlimit(-1.0f, 1.0f, load(raw.warmthShape) * 0.01f));
    resetSmoother(warmthTone, juce::jlimit(-1.0f, 1.0f, load(raw.warmthTone) * 0.01f));
    resetSmoother(warmthDynamics, juce::jlimit(-1.0f, 1.0f, load(raw.warmthDynamics) * 0.01f));
    resetSmoother(warmthComp, juce::jlimit(0.0f, 1.0f, load(raw.warmthComp) * 0.01f));
    resetSmoother(warmthBias, juce::jlimit(-1.0f, 1.0f, load(raw.warmthBias) * 0.01f));
    resetSmoother(warmthBody, juce::jlimit(0.0f, 1.0f, load(raw.warmthBody) * 0.01f));
    const int warmthMode = juce::jlimit(0, static_cast<int>(radiancefx::Warmth::count) - 1,
        static_cast<int>(std::lround(load(raw.warmthMode))));
    for (std::size_t i = 0; i < warmthModeWeights.size(); ++i)
        resetSmoother(warmthModeWeights[i], static_cast<int>(i) == warmthMode ? 1.0f : 0.0f);
    presence.prepare(currentSampleRate, juce::roundToInt(load(raw.presenceOversampling)),
        juce::roundToInt(load(raw.presenceMode)));
    resetSmoother(presenceLevel, load(modulePower[4]) >= 0.5f
        ? juce::jlimit(0.0f, 1.0f, load(raw.presenceAmount) * 0.01f) : 0.0f);
    lastPresenceFrequency = load(raw.presenceFrequency);
    const auto presenceTuning = radiancefx::Presence::tuning(lastPresenceFrequency, currentSampleRate);
    for (std::size_t i = 0; i < presenceCoefficients.size(); ++i)
        resetSmoother(presenceCoefficients[i], presenceTuning[i]);
    resetSmoother(presenceShape, juce::jlimit(-1.0f, 1.0f, load(raw.presenceShape) * 0.01f));
    resetSmoother(presenceTone, juce::jlimit(-1.0f, 1.0f, load(raw.presenceTone) * 0.01f));
    resetSmoother(presenceDynamics, juce::jlimit(-1.0f, 1.0f, load(raw.presenceDynamics) * 0.01f));
    resetSmoother(presenceAttack, juce::jlimit(0.0f, 1.0f, load(raw.presenceAttack) * 0.01f));
    resetSmoother(presenceMask, juce::jlimit(0.0f, 1.0f, load(raw.presenceMask) * 0.01f));
    resetSmoother(presenceGuard, juce::jlimit(0.0f, 1.0f, load(raw.presenceGuard) * 0.01f));
    resetSmoother(presenceHarmonic, juce::jlimit(0.0f, 1.0f, load(raw.presenceHarmonic) * 0.01f));
    lastPresenceResponse = load(raw.presenceResponse);
    const auto presenceResponse = radiancefx::Presence::responseCoefficients(lastPresenceResponse, currentSampleRate);
    for (std::size_t i = 0; i < presenceResponseCoefficients.size(); ++i)
        resetSmoother(presenceResponseCoefficients[i], presenceResponse[i]);
    const int presenceMode = juce::jlimit(0, static_cast<int>(radiancefx::Presence::count) - 1,
        static_cast<int>(std::lround(load(raw.presenceMode))));
    for (std::size_t i = 0; i < presenceModeWeights.size(); ++i)
        resetSmoother(presenceModeWeights[i], static_cast<int>(i) == presenceMode ? 1.0f : 0.0f);
    spectral.prepare(currentSampleRate);
    resetSmoother(spectralLevel, load(modulePower[5]) >= 0.5f
        ? juce::jlimit(0.0f, 1.0f, load(raw.spectralAmount) * 0.01f) : 0.0f);
    lastSpectralResponse = load(raw.spectralResponse);
    resetSmoother(spectralResponseCoefficient,
        radiancefx::Spectral::responseCoefficient(lastSpectralResponse, currentSampleRate));
    resetSmoother(spectralTilt, juce::jlimit(-1.0f, 1.0f, load(raw.spectralTilt) * 0.01f));
    resetSmoother(spectralWidth, juce::jlimit(0.0f, 1.0f, load(raw.spectralWidth) * 0.01f));
    resetSmoother(spectralRange, juce::jlimit(0.0f, 1.0f, load(raw.spectralRange) * 0.01f));
    resetSmoother(spectralLift, juce::jlimit(0.0f, 1.0f, load(raw.spectralLift) * 0.01f));
    resetSmoother(spectralCut, juce::jlimit(0.0f, 1.0f, load(raw.spectralCut) * 0.01f));
    resetSmoother(spectralAttack, juce::jlimit(0.0f, 1.0f, load(raw.spectralAttack) * 0.01f));
    resetSmoother(spectralSensitivity, load(raw.spectralSensitivity) * 0.01f);
    resetSmoother(spectralDynamicAttack, load(raw.spectralDynamicAttack) * 0.01f);
    resetSmoother(spectralSustain, load(raw.spectralSustain) * 0.01f);
    lastSpectralBoostFloor = load(raw.spectralBoostFloor);
    resetSmoother(spectralBoostFloor, juce::Decibels::decibelsToGain(lastSpectralBoostFloor, -90.0f));
    lastSpectralFocus = load(raw.spectralFocus);
    resetSmoother(spectralFocusPosition, radiancefx::Spectral::focusCoordinate(lastSpectralFocus));
    const int spectralMode = juce::jlimit(0, static_cast<int>(radiancefx::Spectral::count) - 1,
        static_cast<int>(std::lround(load(raw.spectralMode))));
    for (std::size_t i = 0; i < spectralModeWeights.size(); ++i)
        resetSmoother(spectralModeWeights[i], static_cast<int>(i) == spectralMode ? 1.0f : 0.0f);
    transient.prepare(currentSampleRate);
    const bool transientEnabled = load(modulePower[6]) >= 0.5f;
    resetSmoother(transientAttack, transientEnabled
        ? juce::jlimit(-1.0f, 1.0f, load(raw.transientAttack) * 0.01f) : 0.0f);
    resetSmoother(transientSustain, transientEnabled
        ? juce::jlimit(-1.0f, 1.0f, load(raw.transientSustain) * 0.01f) : 0.0f);
    resetSmoother(transientSensitivity, juce::jlimit(0.0f, 1.0f, load(raw.transientSensitivity) * 0.01f));
    resetSmoother(transientAttackTime, juce::jlimit(8.0f, 100.0f, load(raw.transientAttackTime)));
    resetSmoother(transientSustainTime, juce::jlimit(15.0f, 250.0f, load(raw.transientSustainTime)));
    resetSmoother(transientSoftness, juce::jlimit(0.0f, 1.0f, load(raw.transientSoftness) * 0.01f));
    resetSmoother(transientDecayTime, juce::jlimit(60.0f, 600.0f, load(raw.transientDecayTime)));
    resetSmoother(transientBodyWeight, juce::jlimit(0.0f, 1.0f, load(raw.transientBodyWeight) * 0.01f));
    lastTransientDetectorFrequency = load(raw.transientDetectorFrequency);
    resetSmoother(transientDetectorCoefficient, radiancefx::Transient::frequencyCoefficient(lastTransientDetectorFrequency, currentSampleRate));
    resetSmoother(transientHighAttack, transientEnabled ? load(raw.transientHighAttack) * 0.01f : 0.0f);
    resetSmoother(transientHighSustain, transientEnabled ? load(raw.transientHighSustain) * 0.01f : 0.0f);
    const int auditionChoice = static_cast<int>(std::lround(load(raw.transientAudition)));
    resetSmoother(transientAuditionAttack, transientEnabled && auditionChoice == 1 ? 1.0f : 0.0f);
    resetSmoother(transientAuditionSustain, transientEnabled && auditionChoice == 2 ? 1.0f : 0.0f);
    const int transientMode = juce::jlimit(0, static_cast<int>(radiancefx::Transient::count) - 1,
        static_cast<int>(std::lround(load(raw.transientMode))));
    for (std::size_t i = 0; i < transientModeWeights.size(); ++i)
        resetSmoother(transientModeWeights[i], static_cast<int>(i) == transientMode ? 1.0f : 0.0f);
    stereo.prepare(currentSampleRate);
    resetSmoother(stereoWidth, load(modulePower[7]) >= 0.5f
        ? juce::jlimit(-1.0f, 1.0f, load(raw.stereoWidth) * 0.01f) : 0.0f);
    lastStereoFrequency = load(raw.stereoFrequency);
    resetSmoother(stereoTuning, radiancefx::Stereo::tuning(lastStereoFrequency, currentSampleRate));
    lastStereoLowCut = load(raw.stereoLowCut);
    resetSmoother(stereoLowCutCoefficient, radiancefx::Stereo::lowCutTuning(lastStereoLowCut, currentSampleRate));
    resetSmoother(stereoGuard, juce::jlimit(0.0f, 1.0f, load(raw.stereoGuard) * 0.01f));
    lastStereoResponse = load(raw.stereoResponse);
    resetSmoother(stereoResponseCoefficient, radiancefx::Stereo::responseTuning(lastStereoResponse, currentSampleRate));
    resetSmoother(stereoFocusQ, juce::jlimit(0.35f, 4.0f, load(raw.stereoFocusQ)));
    resetSmoother(stereoDiffusion, juce::jlimit(0.0f, 1.0f, load(raw.stereoDiffusion) * 0.01f));
    resetSmoother(stereoSpread, juce::jlimit(0.0f, 1.0f, load(raw.stereoSpread) * 0.01f));
    resetSmoother(stereoTarget, juce::jlimit(0.0f, 1.0f, load(raw.stereoTarget) * 0.01f));
    resetSmoother(stereoDelay, load(raw.stereoDelay));
    resetSmoother(stereoLowWidth, load(modulePower[7]) >= 0.5f ? load(raw.stereoLowWidth) * 0.01f : 0.0f);
    const int stereoMode = juce::jlimit(0, static_cast<int>(radiancefx::Stereo::count) - 1,
        static_cast<int>(std::lround(load(raw.stereoMode))));
    for (std::size_t i = 0; i < stereoModeWeights.size(); ++i)
        resetSmoother(stereoModeWeights[i], static_cast<int>(i) == stereoMode ? 1.0f : 0.0f);
    phaseFx.reset();
    resetSmoother(phaseLevel, load(modulePower[8]) >= 0.5f
        ? juce::jlimit(0.0f, 1.0f, load(raw.phaseAmount) * 0.01f) : 0.0f);
    lastPhaseFrequency = load(raw.phaseFrequency);
    resetSmoother(phaseTuning, radiancefx::Phase::tuning(lastPhaseFrequency, currentSampleRate));
    resetSmoother(phaseDamping, radiancefx::Phase::dampingForQ(load(raw.phaseQ)));
    resetSmoother(phaseStages, juce::jlimit(1.0f, 4.0f, load(raw.phaseStages)));
    resetSmoother(phaseColour, juce::jlimit(-1.0f, 1.0f, load(raw.phaseColour) * 0.01f));
    resetSmoother(phaseOffset, juce::jlimit(-10.0f, 10.0f, load(raw.phaseOffset))
        * static_cast<float>(currentSampleRate * 0.001));
    resetSmoother(phaseSpread, juce::jlimit(0.0f, 1.0f, load(raw.phaseSpread) * 0.01f));
    resetSmoother(phaseSpacing, juce::jlimit(0.0f, 2.0f, load(raw.phaseSpacing) * 0.01f));
    lastPhaseLowCut = load(raw.phaseLowCut);
    resetSmoother(phaseGuardPole, radiancefx::Phase::stereoGuardPole(lastPhaseLowCut, currentSampleRate));
    resetSmoother(phaseGuardMix, radiancefx::Phase::stereoGuardMix(lastPhaseLowCut));
    const int phaseMode = juce::jlimit(0, static_cast<int>(radiancefx::Phase::count) - 1,
        static_cast<int>(std::lround(load(raw.phaseMode))));
    for (std::size_t i = 0; i < phaseModeWeights.size(); ++i)
        resetSmoother(phaseModeWeights[i], static_cast<int>(i) == phaseMode ? 1.0f : 0.0f);
    kick.prepare(currentSampleRate);
    resetSmoother(kickFrequency, load(raw.kickFrequency));
    resetSmoother(kickSub, load(raw.kickSub) * 0.01f);
    resetSmoother(kickTail, load(raw.kickTail) * 0.01f);
    resetSmoother(kickDeboom, load(raw.kickDeboom) * 0.01f);
    resetSmoother(kickThump, load(raw.kickThump) * 0.01f);
    resetSmoother(kickClick, load(raw.kickClick) * 0.01f);
    resetSmoother(kickBlend, load(modulePower[10]) >= 0.5f
        && (load(raw.kickSub) != 0.0f || load(raw.kickTail) != 0.0f || load(raw.kickDeboom) != 0.0f
            || load(raw.kickThump) != 0.0f || load(raw.kickClick) != 0.0f) ? 1.0f : 0.0f);
    kickTone.prepare(currentSampleRate, juce::roundToInt(load(raw.kickOversampling)));
    resetSmoother(kickToneFrequency, load(raw.kickFrequency));
    resetSmoother(kickLowCut, load(raw.kickLowCut));
    resetSmoother(kickLow, radiancefx::KickTone::gainDelta(load(raw.kickLow)));
    resetSmoother(kickMid, radiancefx::KickTone::gainDelta(load(raw.kickMid)));
    resetSmoother(kickAir, radiancefx::KickTone::gainDelta(load(raw.kickAir)));
    resetSmoother(kickDepth, load(raw.kickDepth) * 0.01f);
    resetSmoother(kickHeat, load(raw.kickHeat) * 0.01f);
    resetSmoother(kickToneBlend, load(modulePower[10]) >= 0.5f
        && (load(raw.kickLowCut) != 0.0f || load(raw.kickLow) != 0.0f || load(raw.kickMid) != 0.0f
            || load(raw.kickAir) != 0.0f || load(raw.kickDepth) != 0.0f || load(raw.kickHeat) != 0.0f) ? 1.0f : 0.0f);
    kickEnhance.prepare(currentSampleRate, juce::roundToInt(load(raw.kickOversampling)));
    resetSmoother(kickPressure, load(raw.kickPressure) * 0.01f);
    resetSmoother(kickComp, load(raw.kickComp) * 0.01f);
    resetSmoother(kickPunch, load(raw.kickPunch) * 0.01f);
    resetSmoother(kickClip, load(raw.kickClip) * 0.01f);
    resetSmoother(kickWidth, load(raw.kickWidth) * 0.01f);
    resetSmoother(kickMix, load(raw.kickMix) * 0.01f);
    resetSmoother(kickEnhanceBlend, load(modulePower[10]) >= 0.5f
        && (load(raw.kickPressure) != 0.0f || load(raw.kickComp) != 0.0f || load(raw.kickPunch) != 0.0f || load(raw.kickClip) != 0.0f || load(raw.kickWidth) != 0.0f) ? 1.0f : 0.0f);
    drums.prepare(currentSampleRate);
    resetSmoother(drumsPunch, load(raw.drumsPunch) * 0.01f);
    resetSmoother(drumsBody, load(raw.drumsBody) * 0.01f);
    resetSmoother(drumsSnap, load(raw.drumsSnap) * 0.01f);
    resetSmoother(drumsSizzle, load(raw.drumsSizzle) * 0.01f);
    resetSmoother(drumsRoom, load(raw.drumsRoom) * 0.01f);
    resetSmoother(drumsMix, load(raw.drumsMix) * 0.01f);
    resetSmoother(drumsAttack, load(raw.drumsAttack) * 0.01f);
    resetSmoother(drumsRelease, load(raw.drumsRelease) * 0.01f);
    resetSmoother(drumsSensitivity, load(raw.drumsSensitivity) * 0.01f);
    resetSmoother(drumsBlend, load(modulePower[11]) >= 0.5f
        && (load(raw.drumsPunch) != 0.0f || load(raw.drumsBody) != 0.0f || load(raw.drumsSnap) != 0.0f || load(raw.drumsSizzle) != 0.0f || load(raw.drumsRoom) != 0.0f
            || load(raw.drumsAttack) != 100.0f || load(raw.drumsRelease) != 100.0f) ? 1.0f : 0.0f);
    auto initialPath=std::make_unique<radiancefx::quality::Path>();
    initialPath->prepare(currentSampleRate,requestedMaximizeQuality());
    const int initialLatency=initialPath->delay();
    std::unique_ptr<radiancefx::quality::Path> oldPath,oldPendingPath;
    {
        const juce::ScopedLock lock(getCallbackLock());
        oldPath=std::move(maximizePath);
        oldPendingPath=std::move(pendingMaximizePath);
        pendingMaximizeQuality.store(-1,std::memory_order_relaxed);
        maximizePath=std::move(initialPath);
        appliedMaximizeQuality.store(maximizePath->config(),std::memory_order_relaxed);
    }
    oldPath.reset();oldPendingPath.reset();
    setLatencySamples(initialLatency);
    lastQualityAudioMs.store(juce::Time::getMillisecondCounter(),std::memory_order_relaxed);
    maximizeProtection.prepare(currentSampleRate);
    maximizeMonitor.prepare(currentSampleRate);
    maximizeMonitorRunning=maximizeProtectionRunning=false;
    maximizeTruePeakReading.store(-120,std::memory_order_relaxed);
    maximizeCrestReading.store(-120,std::memory_order_relaxed);
    maximizeMatchReading.store(1,std::memory_order_relaxed);
    resetSmoother(maximizeTransientProtect,load(raw.maximizeTransientProtect)*0.01f);
    resetSmoother(maximizeBassProtect,load(raw.maximizeBassProtect)*0.01f);
    maximizeLoudness.prepare(currentSampleRate);
    maximizeLoudnessTarget.reset();
    maximizeMeterRunning = maximizeTargetRunning = false;
    maximizeMomentary.store(radiancefx::loudness::unavailable, std::memory_order_relaxed);
    maximizeShortTerm.store(radiancefx::loudness::unavailable, std::memory_order_relaxed);
    maximizeIntegrated.store(radiancefx::loudness::unavailable, std::memory_order_relaxed);
    resetSmoother(maximizePump, load(raw.maximizePump) * 0.01f);
    resetSmoother(maximizeLink, load(raw.maximizeLink) * 0.01f);
    resetSmoother(maximizeAutoGain, 1.0f);
    resetSmoother(maximizeDelta, 0.0f);
    lastMaximizeAmount = juce::jlimit(0.0f, 1.0f, load(raw.maximizeAmount) * 0.01f);
    lastMaximizeCeiling = load(raw.maximizeCeiling);
    resetSmoother(maximizeLevel, load(modulePower[9]) >= 0.5f && (lastMaximizeAmount > 0.0f || load(raw.maximizeTarget) > -31.0f)
        ? 1.0f : 0.0f);
    resetSmoother(maximizeDrive, radiancefx::Maximize::driveForAmount(lastMaximizeAmount));
    resetSmoother(maximizeCeiling, radiancefx::Maximize::ceilingGain(lastMaximizeCeiling));
    lastMaximizeRelease = load(raw.maximizeRelease);
    resetSmoother(maximizeReleaseCoefficient, radiancefx::Maximize::releaseTuning(lastMaximizeRelease, currentSampleRate));
    resetSmoother(maximizeHoldSamples, juce::jlimit(0.0f, 120.0f, load(raw.maximizeHold)) * static_cast<float>(currentSampleRate * 0.001));
    resetSmoother(maximizeKnee, juce::jlimit(0.0f, 1.0f, load(raw.maximizeKnee) * 0.01f));
    resetSmoother(maximizeDensity, juce::jlimit(0.0f, 1.0f, load(raw.maximizeDensity) * 0.01f));
    resetSmoother(maximizeResponse, juce::jlimit(25.0f, 250.0f, load(raw.maximizeResponse)));
    resetSmoother(maximizeAdapt, juce::jlimit(0.0f, 1.0f, load(raw.maximizeAdapt) * 0.01f));
    resetSmoother(maximizeClipMix, juce::jlimit(0.0f, 1.0f, load(raw.maximizeClipMix) * 0.01f));
    const int maximizeMode = juce::jlimit(0, static_cast<int>(radiancefx::Maximize::count) - 1,
        static_cast<int>(std::lround(load(raw.maximizeMode))));
    for (std::size_t i = 0; i < maximizeModeWeights.size(); ++i)
        resetSmoother(maximizeModeWeights[i], static_cast<int>(i) == maximizeMode ? 1.0f : 0.0f);
    bankClocks = {};
    previousFrames = {};
    sequencerAnimationWasEnabled = true; // Clear stale UI values on the first block.
    sequencerDisplaySteps.store(0, std::memory_order_relaxed);
    sequencerGateEnvelopes.reset();
    maximizeQualityPrepared.store(true,std::memory_order_release);
}

int RadianceAudioProcessor::requestedMaximizeQuality() const noexcept
{
    const int look = juce::jlimit(0,5,static_cast<int>(load(raw.maximizeLook)));
    const int os = juce::jlimit(0,3,static_cast<int>(load(raw.maximizeOversampling)));
    const int tp = juce::jlimit(0,1,static_cast<int>(load(raw.maximizeTruePeak)));
    return look | (os << 3) | (tp << 5);
}

radiancefx::quality::MixedOutput RadianceAudioProcessor::processMaximizePaths(const radiancefx::quality::PathInput& in) noexcept
{
    radiancefx::quality::MixedOutput out;
    if(pendingMaximizePath)
    {
        if(maximizeTransition.done())
        {
            out.a=pendingMaximizePath->process(in);
            return out;
        }
        out.a=maximizePath->process(in);
        out.b=pendingMaximizePath->process(in);
        out.amount=maximizeTransition.next();
    }
    else if(maximizePath) out.a=maximizePath->process(in);
    else
    {
        out.a.wet=out.a.localDry=in.wet;
        out.a.globalDry=in.dry;out.a.final=in.final;
    }
    return out;
}

void RadianceAudioProcessor::serviceMaximizeQuality()
{
    if(!maximizeQualityPrepared.load(std::memory_order_acquire)) return;
    int config=requestedMaximizeQuality();
    const bool pending=pendingMaximizeQuality.load(std::memory_order_relaxed)>=0;
    if(!pending && config==getAppliedMaximizeQuality())
    {
        if(!midiCaptureEnabled.load(std::memory_order_acquire)&&getTimerInterval()!=250)startTimer(250);
        return;
    }

    // The callback lock is only held for small pointer/state hand-offs.
    // FIR preparation and allocations are outside it and off the audio thread.
    const auto idle=[this]
    {
        return juce::Time::getMillisecondCounter()-lastQualityAudioMs.load(std::memory_order_relaxed)>150u;
    };
    std::unique_ptr<radiancefx::quality::Path> retired;
    int notifyLatency=-1;
    unsigned notifyGeneration=0;
    if(pending)
    {
        {
            const juce::ScopedLock lock(getCallbackLock());
            if(!maximizeQualityPrepared.load(std::memory_order_acquire)) return;
            if(pendingMaximizePath && (maximizeTransition.done()||idle()))
            {
                retired=std::move(maximizePath);
                maximizePath=std::move(pendingMaximizePath);
                appliedMaximizeQuality.store(maximizePath->config(),std::memory_order_relaxed);
                pendingMaximizeQuality.store(-1,std::memory_order_relaxed);
                notifyLatency=maximizePath->delay();
                notifyGeneration=maximizeQualityGeneration.load(std::memory_order_acquire);
            }
        }
        // JUCE notifies the host of the new latency; do not hold the audio
        // callback lock during a host notification.
        if(notifyLatency>=0)
        {
            if(notifyGeneration==maximizeQualityGeneration.load(std::memory_order_acquire))setLatencySamples(notifyLatency);
            if(!midiCaptureEnabled.load(std::memory_order_acquire)) startTimer(250);
            retired.reset();
        }
        else return;
    }
    // Coalesce rapid changes: always build the latest requested selection
    // after any prior transition has committed.
    config=requestedMaximizeQuality();
    if(config==getAppliedMaximizeQuality())return;
    double sr=0;
    unsigned generation=0;
    {
        const juce::ScopedLock lock(getCallbackLock());
        if(!maximizeQualityPrepared.load(std::memory_order_acquire)||pendingMaximizePath)return;
        sr=currentSampleRate;
        generation=maximizeQualityGeneration.load(std::memory_order_acquire);
    }
    auto replacement=std::make_unique<radiancefx::quality::Path>();
    replacement->prepare(sr,config);
    notifyLatency=-1;
    {
        const juce::ScopedLock lock(getCallbackLock());
        if(!maximizeQualityPrepared.load(std::memory_order_acquire)||
           generation!=maximizeQualityGeneration.load(std::memory_order_acquire)||pendingMaximizePath)return;
        if(idle())
        {
            retired=std::move(maximizePath);
            maximizePath=std::move(replacement);
            appliedMaximizeQuality.store(config,std::memory_order_relaxed);
            notifyLatency=maximizePath->delay();
        }
        else
        {
            maximizeTransition.begin(sr,replacement->delay());
            pendingMaximizePath=std::move(replacement);
            pendingMaximizeQuality.store(config,std::memory_order_relaxed);
        }
    }
    if(notifyLatency>=0)
    {
        if(generation==maximizeQualityGeneration.load(std::memory_order_acquire))setLatencySamples(notifyLatency);
    }
    else if(!isTimerRunning()||getTimerInterval()>17)startTimerHz(60);
}

void RadianceAudioProcessor::releaseResources()
{
    maximizeQualityPrepared.store(false,std::memory_order_release);
    maximizeQualityGeneration.fetch_add(1,std::memory_order_acq_rel);
    sequencerDisplaySteps.store(0, std::memory_order_relaxed);
}

float RadianceAudioProcessor::sanitiseSample(float sample, float limit) noexcept
{
    return std::isfinite(sample) ? juce::jlimit(-limit, limit, sample) : 0.0f;
}

void RadianceAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    captureMidiCC(midi);
    lastQualityAudioMs.store(juce::Time::getMillisecondCounter(),std::memory_order_relaxed);
    if ((!maximizePath || maximizePath->delay()==0) && !pendingMaximizePath)
    {
        juce::AudioProcessor::processBlockBypassed(buffer,midi);
        return;
    }
    if(buffer.getNumChannels()==0)return;
    auto* l=buffer.getWritePointer(0);
    auto* r=buffer.getNumChannels()>1?buffer.getWritePointer(1):nullptr;
    for(int i=0;i<buffer.getNumSamples();++i)
    {
        radiancefx::quality::PathInput in;
        in.dry=in.wet={l[i],r?r[i]:l[i]};
        in.stereo=r!=nullptr;
        const auto out=processMaximizePaths(in).bypass();
        l[i]=out.l;if(r)r[i]=out.r;
    }
    lastQualityAudioMs.store(juce::Time::getMillisecondCounter(),std::memory_order_relaxed);
}

void RadianceAudioProcessor::processBlock(
    juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    captureMidiCC(midi);
    lastQualityAudioMs.store(juce::Time::getMillisecondCounter(),std::memory_order_relaxed);
    juce::ScopedNoDenormals noDenormals;
    const int sampleCount = buffer.getNumSamples();
    const int hostChannels = buffer.getNumChannels();
    const int activeChannels = juce::jmin(channelCount, hostChannels);
    for (int channel = activeChannels; channel < hostChannels; ++channel)
        buffer.clear(channel, 0, sampleCount);
    if (sampleCount <= 0 || activeChannels <= 0)
        return;
    using namespace radiancefx::sequencer;
    const bool masterEnabled = load(masterSequencerEnabled) >= 0.5f;
    const int gateMode = juce::jlimit(
        0, 3, juce::roundToInt(load(raw.sequencerGateMode)));
    const bool gateEnabled = gateMode != 3;
    struct GateClock { bool enabled = false, once = false, running = false; double phase = 0.0, increment = 0.0; int length = 32, first = 0, last = 31; Direction direction = Direction::loop; } gateClock;
    std::array<int, bankCount> displaySteps { -1, -1, -1 };
    // Snapshot all slot choices once per block, including disabled banks/targets.
    // Even if a host writes a structural choice directly, only one owner may modulate.
    const auto targetLayout = masterEnabled ? sequencerTargetLayout() : TargetLayout {};
    const auto owners = targetLayout.owners();
    auto priorFrames = previousFrames;
    for (int bank = 0; bank < bankCount; ++bank)
        if (!masterEnabled || load(bankPointers(bank).sequencerEnabled) < 0.5f) priorFrames[static_cast<size_t>(bank)] = {};
    // Discard a previous-block modulation sample if its target has moved or been removed.
    if (masterEnabled)
        for (int bank = 0; bank < bankCount; ++bank)
            for (size_t choice = 1; choice < owners.size(); ++choice)
                if (priorFrames[static_cast<size_t>(bank)][choice].assigned && owners[choice].bank != bank)
                    priorFrames[static_cast<size_t>(bank)][choice] = {};
    std::array<ModulationFrame, bankCount> frames {};
    bool anyModulation = false;
    for (int bank = 0; bank < bankCount; ++bank)
    {
        const auto& bankRaw = bankPointers(bank);
        auto& clock = bankClocks[static_cast<size_t>(bank)];
        const bool sequenceEnabled = masterEnabled && load(bankRaw.sequencerEnabled) >= 0.5f;
        // Bank 1 supplies the shared Gate clock even with modulation disabled.
        const bool clockEnabled = sequenceEnabled || (bank == 0 && gateEnabled);
        if (!clockEnabled)
        {
            clock.heldNotes = 0; clock.onceRunning = false;
            continue;
        }
        const bool hostSync = load(bankRaw.sequencerHostSync) >= 0.5f;
        const auto direction = static_cast<radiancefx::sequencer::Direction>(
            juce::jlimit(0, 5, static_cast<int>(std::lround(
                load(bankRaw.sequencerDirection)))));

        juce::Optional<juce::AudioPlayHead::PositionInfo> hostPosition;
        if (clockEnabled && hostSync
            && direction != radiancefx::sequencer::Direction::played)
            if (auto* playhead = getPlayHead())
                hostPosition = playhead->getPosition();
        double bpm = 120.0;
        if (hostPosition.hasValue())
            if (const auto hostBpm = hostPosition->getBpm())
                if (std::isfinite(*hostBpm) && *hostBpm > 0.0)
                    bpm = juce::jlimit(10.0, 1000.0, *hostBpm);

        const bool onceMode = direction == radiancefx::sequencer::Direction::once;
        int onceTriggerOffset = 0;
        bool phraseTriggered = false;
        if (! onceMode)
            clock.onceRunning = false;
        if (clockEnabled && onceMode)
        {
            for (const auto metadata : midi)
                if (metadata.getMessage().isNoteOn())
                {
                    phraseTriggered = true;
                    onceTriggerOffset = juce::jlimit(0, sampleCount - 1, metadata.samplePosition);
                }
            if (phraseTriggered)
            {
                clock.onceRunning = true;
            }
        }
        if (clockEnabled && direction == radiancefx::sequencer::Direction::played)
        {
            for (const auto metadata : midi)
            {
                const auto message = metadata.getMessage();
                if (message.isNoteOn())
                {
                    if (clock.heldNotes == 0)
                        phraseTriggered = true;
                    ++clock.heldNotes;
                }
                else if (message.isNoteOff())
                    clock.heldNotes = juce::jmax(0, clock.heldNotes - 1);
                else if (message.isAllNotesOff() || message.isAllSoundOff())
                    clock.heldNotes = 0;
            }
        }
        else
            clock.heldNotes = 0;

        std::array<float, radiancefx::sequencer::stepCount> steps {};
        const bool bipolar = sequenceEnabled && load(bankRaw.sequencerBipolar) >= 0.5f;
        const bool unipolarNegative = sequenceEnabled && ! bipolar
            && load(bankRaw.sequencerUnipolarNegative) >= 0.5f;
        const bool sequenceModulating = sequenceEnabled && (! onceMode || clock.onceRunning);
        const auto modulatedPrevious = [this, bank, sequenceModulating, &priorFrames](int target, const std::atomic<float>* parameter)
        {
            const float base = load(parameter);
            return sequenceModulating ? applySequencerFrames(radiancefx::sequencer::bankControlChoice(target, bank), base, priorFrames) : base;
        };
        if (sequenceEnabled)
        {
            float sequenceMinimum = 1.0f;
            float sequenceMaximum = 0.0f;
            for (int step = 0; step < radiancefx::sequencer::stepCount; ++step)
            {
                const auto index = static_cast<size_t>(step);
                steps[index] = juce::jlimit(
                    0.0f, 1.0f, load(bankRaw.sequencerSteps[index]));
                sequenceMinimum = juce::jmin(sequenceMinimum, steps[index]);
                sequenceMaximum = juce::jmax(sequenceMaximum, steps[index]);
            }
            const float peak = juce::jlimit(-1.0f, 1.0f, modulatedPrevious(
                radiancefx::sequencer::sequencerDepthTargetChoice, bankRaw.sequencerPeak));
            const float move = juce::jlimit(-1.0f, 1.0f, modulatedPrevious(
                radiancefx::sequencer::sequencerOffsetTargetChoice, bankRaw.sequencerMove));
            if (std::abs(peak) > 0.000001f || std::abs(move) > 0.000001f)
                for (auto& value : steps)
                    value = radiancefx::sequencer::applyDepthOffset(
                        value, sequenceMinimum, sequenceMaximum,
                        peak, move, bipolar);
        }

        const int rate = juce::jlimit(
            0, radiancefx::sequencer::rateChoiceCount - 1,
            static_cast<int>(std::lround(load(bankRaw.sequencerRate))));
        const double beatsPerStep = radiancefx::sequencer::beatsForRate(rate);
        const double phaseIncrement = bpm / (
            60.0 * beatsPerStep * currentSampleRate);
        if (phraseTriggered)
            clock.freePhase = onceMode ? -static_cast<double>(onceTriggerOffset) * phaseIncrement : 0.0;
        double clockPhaseAtBlockStart = clock.freePhase;
        double sequencePhase = clock.freePhase
            + 0.5 * static_cast<double>(sampleCount) * phaseIncrement;
        if (clockEnabled && hostSync
            && direction != radiancefx::sequencer::Direction::played && ! onceMode
            && hostPosition.hasValue())
            if (const auto ppq = hostPosition->getPpqPosition())
                if (std::isfinite(*ppq))
                {
                    sequencePhase = *ppq / beatsPerStep;
                    clockPhaseAtBlockStart = sequencePhase;
                }
        if (clockEnabled && (! onceMode || clock.onceRunning))
            clock.freePhase += static_cast<double>(sampleCount) * phaseIncrement;
        if (! onceMode && clock.freePhase > 1048576.0)
            clock.freePhase = std::fmod(
                clock.freePhase,
                static_cast<double>(radiancefx::sequencer::stepCount * 8));

        const int firstStep = juce::jlimit(
            1, radiancefx::sequencer::stepCount - 1,
            static_cast<int>(std::lround(modulatedPrevious(
                radiancefx::sequencer::sequencerStartTargetChoice,
                bankRaw.sequencerStart)))) - 1;
        const int lastStep = juce::jlimit(
            firstStep + 2, radiancefx::sequencer::stepCount,
            static_cast<int>(std::lround(modulatedPrevious(
                radiancefx::sequencer::sequencerEndTargetChoice,
                bankRaw.sequencerEnd)))) - 1;
        const float attack = juce::jlimit(0.0f, 1.0f, modulatedPrevious(
            radiancefx::sequencer::sequencerAttackTargetChoice, bankRaw.sequencerAttack));
        const float release = juce::jlimit(0.0f, 1.0f, modulatedPrevious(
            radiancefx::sequencer::sequencerReleaseTargetChoice,
            bankRaw.sequencerRelease));
        const int onceLength = lastStep - firstStep + 1;
        const bool onceBlockRunning = onceMode && clock.onceRunning;
        const bool sequenceActive = sequenceEnabled && (! onceMode ||
            (onceBlockRunning && radiancefx::sequencer::oncePhaseActive(sequencePhase, onceLength)));
        if (onceBlockRunning && clock.freePhase >= onceLength)
            clock.onceRunning = false;
        float canonical = onceMode ? 0.5f : 1.0f;
        if (sequenceActive)
            canonical = radiancefx::sequencer::evaluate(steps, sequencePhase, firstStep, lastStep, direction, attack, release);
        auto& frame = frames[static_cast<size_t>(bank)];
        if (sequenceActive)
            for (size_t slot = 0; slot < bankRaw.sequencerTargets.size(); ++slot)
            {
                if (load(bankRaw.sequencerTargetEnabled[slot]) < 0.5f) continue;
                const int choice = targetLayout.choices[static_cast<size_t>(bank)][slot];
                if (!TargetLayout::validChoice(choice)) continue;
                if (!(owners[static_cast<size_t>(choice)] == dca::targetOwnership::Location { bank, static_cast<int>(slot) })) continue;
                auto& destination = frame[static_cast<size_t>(choice)];
                if (destination.assigned) continue;
                float value = canonical;
                const float phase = load(bankRaw.sequencerTargetPhase[slot]);
                if (phase > 0.0f && phase < 1.0f)
                    value = radiancefx::sequencer::evaluate(steps, radiancefx::sequencer::phaseWithTargetOffset(sequencePhase, onceLength, direction, phase), firstStep, lastStep, direction, attack, release);
                destination = { value, load(bankRaw.sequencerTargetDepth[slot]), true, bipolar, unipolarNegative };
                anyModulation = true;
            }
        // Display every bank at the final sample, like Gate, independently of
        // the block-rate modulation evaluation. Each bank retains its own clock.
        const double displayPhase = clockPhaseAtBlockStart
            + static_cast<double>(sampleCount - 1) * phaseIncrement;
        displaySteps[static_cast<size_t>(bank)] = sequenceEnabled && (! onceMode || (onceBlockRunning
            && radiancefx::sequencer::oncePhaseActive(displayPhase, onceLength)))
            ? firstStep + radiancefx::sequencer::positionForPhase(displayPhase, onceLength, direction).current
            : -1;
        if (bank == 0)
            gateClock = { gateEnabled, onceMode, onceBlockRunning, clockPhaseAtBlockStart, phaseIncrement, onceLength, firstStep, lastStep, direction };
    }
    previousFrames = frames;
    // A disabled master has no modulation samples; clear the UI exactly
    // once on the transition (or after preparation), not every idle block.
    if (masterEnabled || sequencerAnimationWasEnabled)
    {
        for (size_t target = 1; target <= sequencerAnimatedNormalised.size(); ++target)
        {
            bool assigned = false;
            for (const auto& frame : frames) assigned = assigned || frame[target].assigned;
            if (!assigned) sequencerAnimatedNormalised[target - 1].store(-1.0f, std::memory_order_relaxed);
        }
    }
    sequencerAnimationWasEnabled = masterEnabled;
    const auto sequenced = [this, &frames, anyModulation](int target, const std::atomic<float>* parameter)
    {
        const float base = load(parameter);
        return anyModulation ? applySequencerFrames(target, base, frames) : base;
    };
    mixValue.setTargetValue(juce::jlimit(
        0.0f, 1.0f, sequenced(radiancefx::sequencer::mixTargetChoice,
            raw.mix) * 0.01f));
    outputGainValue.setTargetValue(juce::Decibels::decibelsToGain(
        sequenced(radiancefx::sequencer::outputTargetChoice, raw.output)));
    bypassValue.setTargetValue(load(raw.bypass) >= 0.5f ? 1.0f : 0.0f);
    exciteLevel.setTargetValue(load(modulePower[0]) >= 0.5f
        ? juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::exciteAmountTargetChoice,
            raw.exciteAmount) * 0.01f) : 0.0f);
    exciteDrive.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::exciteDriveTargetChoice, raw.exciteDrive) * 0.01f));
    exciteOrder.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::exciteOrderTargetChoice, raw.exciteOrder) * 0.01f));
    exciteTone.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::exciteToneTargetChoice, raw.exciteTone) * 0.01f));
    exciteDynamics.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::exciteDynamicsTargetChoice, raw.exciteDynamics) * 0.01f));
    exciteSecond.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::exciteSecondTargetChoice, raw.exciteSecond) * 0.01f));
    exciteThird.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::exciteThirdTargetChoice, raw.exciteThird) * 0.01f));
    exciteFourth.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::exciteFourthTargetChoice, raw.exciteFourth) * 0.01f));
    const float exciteBandHz = sequenced(radiancefx::sequencer::exciteBandFrequencyTargetChoice, raw.exciteBandFrequency);
    if (exciteBandHz != lastExciteBandFrequency)
    {
        lastExciteBandFrequency = exciteBandHz;
        exciteBandG.setTargetValue(radiancefx::Exciter::bandTuning(exciteBandHz, currentSampleRate));
    }
    const float exciteOctaves = sequenced(radiancefx::sequencer::exciteBandwidthTargetChoice, raw.exciteBandwidth);
    if (exciteOctaves != lastExciteBandwidth)
    {
        lastExciteBandwidth = exciteOctaves;
        exciteBandK.setTargetValue(radiancefx::Exciter::bandDamping(exciteOctaves));
    }
    const float focus = sequenced(radiancefx::sequencer::exciteFocusTargetChoice, raw.exciteFocus);
    if (focus != lastExciteFocus)
    {
        lastExciteFocus = focus;
        excitePole.setTargetValue(radiancefx::Exciter::highpassPole(focus, currentSampleRate));
    }
    bassLevel.setTargetValue(load(modulePower[1]) >= 0.5f
        ? juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::bassAmountTargetChoice,
            raw.bassAmount) * 0.01f) : 0.0f);
    bassLocalMix.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::bassMixTargetChoice, raw.bassMix) * 0.01f));
    const float bassFrequency = sequenced(radiancefx::sequencer::bassFrequencyTargetChoice, raw.bassFrequency);
    if (bassFrequency != lastBassFrequency)
    {
        lastBassFrequency = bassFrequency;
        bassTuning.setTargetValue(radiancefx::Bass::tuning(bassFrequency, currentSampleRate));
    }
    bassShape.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::bassShapeTargetChoice, raw.bassShape) * 0.01f));
    const float bassLowCut = sequenced(radiancefx::sequencer::bassLowCutTargetChoice, raw.bassLowCut);
    if (bassLowCut != lastBassLowCut)
    {
        lastBassLowCut = bassLowCut;
        bassCutCoefficient.setTargetValue(radiancefx::Bass::lowCutCoefficient(bassLowCut, currentSampleRate));
        bassCutMix.setTargetValue(radiancefx::Bass::lowCutMix(bassLowCut));
    }
    const float bassResponse = sequenced(radiancefx::sequencer::bassResponseTargetChoice, raw.bassResponse);
    if (bassResponse != lastBassResponse)
    {
        lastBassResponse = bassResponse;
        bassResponseCoefficient.setTargetValue(radiancefx::Bass::responseCoefficient(bassResponse, currentSampleRate));
    }
    bassDynamics.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::bassDynamicsTargetChoice, raw.bassDynamics) * 0.01f));
    bassHarmonic.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::bassHarmonicTargetChoice, raw.bassHarmonic) * 0.01f));
    bassSubBlend.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::bassSubBlendTargetChoice, raw.bassSubBlend) * 0.01f));
    bassBody.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::bassBodyTargetChoice, raw.bassBody) * 0.01f));
    bassDrive.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::bassDriveTargetChoice, raw.bassDrive) * 0.01f));
    bassSoften.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::bassSoftenTargetChoice, raw.bassSoften) * 0.01f));
    const float cross = sequenced(radiancefx::sequencer::bassCrossTargetChoice, raw.bassCross);
    const float effectiveCross = cross > 0.0f ? cross : bassFrequency;
    if(effectiveCross != lastBassCross)
    {
        lastBassCross=effectiveCross;
        bassCrossTuning.setTargetValue(radiancefx::BassManagement::tuning(effectiveCross,currentSampleRate));
    }
    const float bassManageMix = load(modulePower[1]) >= 0.5f ? 1.0f : 0.0f;
    bassComp.setTargetValue(bassManageMix * juce::jlimit(0.0f,1.0f,sequenced(radiancefx::sequencer::bassCompTargetChoice,raw.bassComp)*0.01f));
    bassShelf.setTargetValue(bassManageMix * (juce::Decibels::decibelsToGain(sequenced(radiancefx::sequencer::bassShelfTargetChoice,raw.bassShelf))-1.0f));
    bassClarity.setTargetValue(bassManageMix * juce::jlimit(0.0f,1.0f,sequenced(radiancefx::sequencer::bassClarityTargetChoice,raw.bassClarity)*0.01f));
    bassMono.setTargetValue(bassManageMix * load(raw.bassMono));
    bassMid.setTargetValue(load(raw.bassMid));
    bassSolo.setTargetValue(bassManageMix * load(raw.bassSolo));
    bassRumble.setTargetValue(bassManageMix * load(raw.bassRumble));
    const int bassMode = juce::jlimit(0, static_cast<int>(radiancefx::Bass::count) - 1,
        static_cast<int>(std::lround(load(raw.bassMode))));
    for (std::size_t i = 0; i < bassModeWeights.size(); ++i)
        bassModeWeights[i].setTargetValue(static_cast<int>(i) == bassMode ? 1.0f : 0.0f);
    airLevel.setTargetValue(load(modulePower[2]) >= 0.5f
        ? juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::airAmountTargetChoice,
            raw.airAmount) * 0.01f) : 0.0f);
    const float airFrequency = sequenced(radiancefx::sequencer::airFrequencyTargetChoice, raw.airFrequency);
    if (airFrequency != lastAirFrequency)
    {
        lastAirFrequency = airFrequency;
        const auto airTuning = radiancefx::Air::tuning(airFrequency, currentSampleRate);
        for (std::size_t i = 0; i < airCoefficients.size(); ++i)
            airCoefficients[i].setTargetValue(airTuning[i]);
    }
    airShape.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::airShapeTargetChoice, raw.airShape) * 0.01f));
    airTone.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::airToneTargetChoice, raw.airTone) * 0.01f));
    airDynamics.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::airDynamicsTargetChoice, raw.airDynamics) * 0.01f));
    const float airResponse = sequenced(radiancefx::sequencer::airResponseTargetChoice, raw.airResponse);
    if (airResponse != lastAirResponse)
    {
        lastAirResponse = airResponse;
        airResponseCoefficient.setTargetValue(radiancefx::Air::responseCoefficient(airResponse, currentSampleRate));
    }
    airHarmonic.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::airHarmonicTargetChoice, raw.airHarmonic) * 0.01f));
    airGuard.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::airGuardTargetChoice, raw.airGuard) * 0.01f));
    const int airMode = juce::jlimit(0, static_cast<int>(radiancefx::Air::count) - 1,
        static_cast<int>(std::lround(load(raw.airMode))));
    for (std::size_t i = 0; i < airModeWeights.size(); ++i)
        airModeWeights[i].setTargetValue(static_cast<int>(i) == airMode ? 1.0f : 0.0f);
    warmthLevel.setTargetValue(load(modulePower[3]) >= 0.5f
        ? juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::warmthAmountTargetChoice,
            raw.warmthAmount) * 0.01f) : 0.0f);
    const float warmthFrequency = sequenced(radiancefx::sequencer::warmthFrequencyTargetChoice, raw.warmthFrequency);
    if (warmthFrequency != lastWarmthFrequency)
    {
        lastWarmthFrequency = warmthFrequency;
        warmthTuning.setTargetValue(radiancefx::Warmth::tuning(warmthFrequency, currentSampleRate));
    }
    warmthDrive.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::warmthDriveTargetChoice, raw.warmthDrive) * 0.01f));
    warmthShape.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::warmthShapeTargetChoice, raw.warmthShape) * 0.01f));
    warmthTone.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::warmthToneTargetChoice, raw.warmthTone) * 0.01f));
    warmthDynamics.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::warmthDynamicsTargetChoice, raw.warmthDynamics) * 0.01f));
    warmthComp.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::warmthCompTargetChoice, raw.warmthComp) * 0.01f));
    warmthBias.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::warmthBiasTargetChoice, raw.warmthBias) * 0.01f));
    warmthBody.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::warmthBodyTargetChoice, raw.warmthBody) * 0.01f));
    const int warmthMode = juce::jlimit(0, static_cast<int>(radiancefx::Warmth::count) - 1,
        static_cast<int>(std::lround(load(raw.warmthMode))));
    for (std::size_t i = 0; i < warmthModeWeights.size(); ++i)
        warmthModeWeights[i].setTargetValue(static_cast<int>(i) == warmthMode ? 1.0f : 0.0f);
    presenceLevel.setTargetValue(load(modulePower[4]) >= 0.5f
        ? juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::presenceAmountTargetChoice,
            raw.presenceAmount) * 0.01f) : 0.0f);
    const float presenceFrequency = sequenced(radiancefx::sequencer::presenceFrequencyTargetChoice, raw.presenceFrequency);
    if (presenceFrequency != lastPresenceFrequency)
    {
        lastPresenceFrequency = presenceFrequency;
        const auto presenceTuning = radiancefx::Presence::tuning(presenceFrequency, currentSampleRate);
        for (std::size_t i = 0; i < presenceCoefficients.size(); ++i)
            presenceCoefficients[i].setTargetValue(presenceTuning[i]);
    }
    presenceShape.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::presenceShapeTargetChoice, raw.presenceShape) * 0.01f));
    presenceTone.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::presenceToneTargetChoice, raw.presenceTone) * 0.01f));
    presenceDynamics.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::presenceDynamicsTargetChoice, raw.presenceDynamics) * 0.01f));
    presenceAttack.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::presenceAttackTargetChoice, raw.presenceAttack) * 0.01f));
    presenceMask.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::presenceMaskTargetChoice, raw.presenceMask) * 0.01f));
    presenceGuard.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::presenceGuardTargetChoice, raw.presenceGuard) * 0.01f));
    presenceHarmonic.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::presenceHarmonicTargetChoice, raw.presenceHarmonic) * 0.01f));
    const float presenceResponse = sequenced(radiancefx::sequencer::presenceResponseTargetChoice, raw.presenceResponse);
    if (presenceResponse != lastPresenceResponse)
    {
        lastPresenceResponse = presenceResponse;
        const auto coefficients = radiancefx::Presence::responseCoefficients(presenceResponse, currentSampleRate);
        for (std::size_t i = 0; i < presenceResponseCoefficients.size(); ++i)
            presenceResponseCoefficients[i].setTargetValue(coefficients[i]);
    }
    const int presenceMode = juce::jlimit(0, static_cast<int>(radiancefx::Presence::count) - 1,
        static_cast<int>(std::lround(load(raw.presenceMode))));
    for (std::size_t i = 0; i < presenceModeWeights.size(); ++i)
        presenceModeWeights[i].setTargetValue(static_cast<int>(i) == presenceMode ? 1.0f : 0.0f);
    spectralLevel.setTargetValue(load(modulePower[5]) >= 0.5f
        ? juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::spectralAmountTargetChoice,
            raw.spectralAmount) * 0.01f) : 0.0f);
    const float spectralResponse = sequenced(radiancefx::sequencer::spectralResponseTargetChoice, raw.spectralResponse);
    if (spectralResponse != lastSpectralResponse)
    {
        lastSpectralResponse = spectralResponse;
        spectralResponseCoefficient.setTargetValue(
            radiancefx::Spectral::responseCoefficient(spectralResponse, currentSampleRate));
    }
    spectralTilt.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::spectralTiltTargetChoice, raw.spectralTilt) * 0.01f));
    spectralWidth.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::spectralWidthTargetChoice, raw.spectralWidth) * 0.01f));
    spectralRange.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::spectralRangeTargetChoice, raw.spectralRange) * 0.01f));
    spectralLift.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::spectralLiftTargetChoice, raw.spectralLift) * 0.01f));
    spectralCut.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::spectralCutTargetChoice, raw.spectralCut) * 0.01f));
    spectralAttack.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::spectralAttackTargetChoice, raw.spectralAttack) * 0.01f));
    spectralSensitivity.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::spectralSensitivityTargetChoice, raw.spectralSensitivity) * 0.01f));
    spectralDynamicAttack.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(radiancefx::sequencer::spectralDynamicAttackTargetChoice, raw.spectralDynamicAttack) * 0.01f));
    spectralSustain.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(radiancefx::sequencer::spectralSustainTargetChoice, raw.spectralSustain) * 0.01f));
    const float floorDb = sequenced(radiancefx::sequencer::spectralBoostFloorTargetChoice, raw.spectralBoostFloor);
    if (floorDb != lastSpectralBoostFloor)
    {
        lastSpectralBoostFloor = floorDb;
        spectralBoostFloor.setTargetValue(juce::Decibels::decibelsToGain(floorDb, -90.0f));
    }
    const float spectralFocusHz = sequenced(radiancefx::sequencer::spectralFocusTargetChoice, raw.spectralFocus);
    if (spectralFocusHz != lastSpectralFocus)
    {
        lastSpectralFocus = spectralFocusHz;
        spectralFocusPosition.setTargetValue(radiancefx::Spectral::focusCoordinate(spectralFocusHz));
    }
    const int spectralMode = juce::jlimit(0, static_cast<int>(radiancefx::Spectral::count) - 1,
        static_cast<int>(std::lround(load(raw.spectralMode))));
    for (std::size_t i = 0; i < spectralModeWeights.size(); ++i)
        spectralModeWeights[i].setTargetValue(static_cast<int>(i) == spectralMode ? 1.0f : 0.0f);
    const bool transientEnabled = load(modulePower[6]) >= 0.5f;
    transientAttack.setTargetValue(transientEnabled
        ? juce::jlimit(-1.0f, 1.0f, sequenced(radiancefx::sequencer::transientAttackTargetChoice,
            raw.transientAttack) * 0.01f) : 0.0f);
    transientSustain.setTargetValue(transientEnabled
        ? juce::jlimit(-1.0f, 1.0f, sequenced(radiancefx::sequencer::transientSustainTargetChoice,
            raw.transientSustain) * 0.01f) : 0.0f);
    transientSensitivity.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::transientSensitivityTargetChoice, raw.transientSensitivity) * 0.01f));
    transientAttackTime.setTargetValue(juce::jlimit(8.0f, 100.0f, sequenced(
        radiancefx::sequencer::transientAttackTimeTargetChoice, raw.transientAttackTime)));
    transientSustainTime.setTargetValue(juce::jlimit(15.0f, 250.0f, sequenced(
        radiancefx::sequencer::transientSustainTimeTargetChoice, raw.transientSustainTime)));
    transientSoftness.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::transientSoftnessTargetChoice, raw.transientSoftness) * 0.01f));
    transientDecayTime.setTargetValue(juce::jlimit(60.0f, 600.0f, sequenced(
        radiancefx::sequencer::transientDecayTimeTargetChoice, raw.transientDecayTime)));
    transientBodyWeight.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::transientBodyWeightTargetChoice, raw.transientBodyWeight) * 0.01f));
    const float detectorHz = sequenced(radiancefx::sequencer::transientDetectorFrequencyTargetChoice, raw.transientDetectorFrequency);
    if (detectorHz != lastTransientDetectorFrequency)
    {
        lastTransientDetectorFrequency = detectorHz;
        transientDetectorCoefficient.setTargetValue(radiancefx::Transient::frequencyCoefficient(detectorHz, currentSampleRate));
    }
    transientHighAttack.setTargetValue(transientEnabled
        ? juce::jlimit(-1.0f, 1.0f, sequenced(radiancefx::sequencer::transientHighAttackTargetChoice, raw.transientHighAttack) * 0.01f) : 0.0f);
    transientHighSustain.setTargetValue(transientEnabled
        ? juce::jlimit(-1.0f, 1.0f, sequenced(radiancefx::sequencer::transientHighSustainTargetChoice, raw.transientHighSustain) * 0.01f) : 0.0f);
    const int auditionChoice = static_cast<int>(std::lround(load(raw.transientAudition)));
    transientAuditionAttack.setTargetValue(transientEnabled && auditionChoice == 1 ? 1.0f : 0.0f);
    transientAuditionSustain.setTargetValue(transientEnabled && auditionChoice == 2 ? 1.0f : 0.0f);
    const int transientMode = juce::jlimit(0, static_cast<int>(radiancefx::Transient::count) - 1,
        static_cast<int>(std::lround(load(raw.transientMode))));
    for (std::size_t i = 0; i < transientModeWeights.size(); ++i)
        transientModeWeights[i].setTargetValue(static_cast<int>(i) == transientMode ? 1.0f : 0.0f);
    stereoWidth.setTargetValue(load(modulePower[7]) >= 0.5f
        ? juce::jlimit(-1.0f, 1.0f, sequenced(radiancefx::sequencer::stereoWidthTargetChoice,
            raw.stereoWidth) * 0.01f) : 0.0f);
    const float stereoFrequency = sequenced(radiancefx::sequencer::stereoFrequencyTargetChoice, raw.stereoFrequency);
    if (stereoFrequency != lastStereoFrequency)
    {
        lastStereoFrequency = stereoFrequency;
        stereoTuning.setTargetValue(radiancefx::Stereo::tuning(stereoFrequency, currentSampleRate));
    }
    const float stereoLowCutValue = sequenced(radiancefx::sequencer::stereoLowCutTargetChoice, raw.stereoLowCut);
    if (stereoLowCutValue != lastStereoLowCut)
    {
        lastStereoLowCut = stereoLowCutValue;
        stereoLowCutCoefficient.setTargetValue(radiancefx::Stereo::lowCutTuning(stereoLowCutValue, currentSampleRate));
    }
    stereoGuard.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::stereoGuardTargetChoice, raw.stereoGuard) * 0.01f));
    const float stereoResponseValue = sequenced(radiancefx::sequencer::stereoResponseTargetChoice, raw.stereoResponse);
    if (stereoResponseValue != lastStereoResponse)
    {
        lastStereoResponse = stereoResponseValue;
        stereoResponseCoefficient.setTargetValue(radiancefx::Stereo::responseTuning(stereoResponseValue, currentSampleRate));
    }
    stereoFocusQ.setTargetValue(juce::jlimit(0.35f, 4.0f, sequenced(radiancefx::sequencer::stereoFocusQTargetChoice, raw.stereoFocusQ)));
    stereoDiffusion.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::stereoDiffusionTargetChoice, raw.stereoDiffusion) * 0.01f));
    stereoSpread.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::stereoSpreadTargetChoice, raw.stereoSpread) * 0.01f));
    stereoTarget.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::stereoTargetTargetChoice, raw.stereoTarget) * 0.01f));
    stereoDelay.setTargetValue(juce::jlimit(0.2f, 20.0f, sequenced(radiancefx::sequencer::stereoDelayTargetChoice, raw.stereoDelay)));
    stereoLowWidth.setTargetValue(load(modulePower[7]) >= 0.5f
        ? juce::jlimit(-1.0f, 1.0f, sequenced(radiancefx::sequencer::stereoLowWidthTargetChoice, raw.stereoLowWidth) * 0.01f) : 0.0f);
    const int stereoMode = juce::jlimit(0, static_cast<int>(radiancefx::Stereo::count) - 1,
        static_cast<int>(std::lround(load(raw.stereoMode))));
    for (std::size_t i = 0; i < stereoModeWeights.size(); ++i)
        stereoModeWeights[i].setTargetValue(static_cast<int>(i) == stereoMode ? 1.0f : 0.0f);
    phaseLevel.setTargetValue(load(modulePower[8]) >= 0.5f
        ? juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::phaseAmountTargetChoice,
            raw.phaseAmount) * 0.01f) : 0.0f);
    const float phaseFrequency = sequenced(radiancefx::sequencer::phaseFrequencyTargetChoice, raw.phaseFrequency);
    if (phaseFrequency != lastPhaseFrequency)
    {
        lastPhaseFrequency = phaseFrequency;
        phaseTuning.setTargetValue(radiancefx::Phase::tuning(phaseFrequency, currentSampleRate));
    }
    const int phaseMode = juce::jlimit(0, static_cast<int>(radiancefx::Phase::count) - 1,
        static_cast<int>(std::lround(load(raw.phaseMode))));
    for (std::size_t i = 0; i < phaseModeWeights.size(); ++i)
        phaseModeWeights[i].setTargetValue(static_cast<int>(i) == phaseMode ? 1.0f : 0.0f);
    phaseDamping.setTargetValue(radiancefx::Phase::dampingForQ(
        sequenced(radiancefx::sequencer::phaseQTargetChoice, raw.phaseQ)));
    phaseStages.setTargetValue(juce::jlimit(1.0f, 4.0f, std::round(
        sequenced(radiancefx::sequencer::phaseStagesTargetChoice, raw.phaseStages))));
    phaseColour.setTargetValue(juce::jlimit(-1.0f, 1.0f,
        sequenced(radiancefx::sequencer::phaseColourTargetChoice, raw.phaseColour) * 0.01f));
    phaseOffset.setTargetValue(juce::jlimit(-10.0f, 10.0f,
        sequenced(radiancefx::sequencer::phaseOffsetTargetChoice, raw.phaseOffset))
        * static_cast<float>(currentSampleRate * 0.001));
    phaseSpread.setTargetValue(juce::jlimit(0.0f, 1.0f,
        sequenced(radiancefx::sequencer::phaseSpreadTargetChoice, raw.phaseSpread) * 0.01f));
    phaseSpacing.setTargetValue(juce::jlimit(0.0f, 2.0f,
        sequenced(radiancefx::sequencer::phaseSpacingTargetChoice, raw.phaseSpacing) * 0.01f));
    const float phaseLowCutTarget = juce::jlimit(0.0f, 600.0f,
        sequenced(radiancefx::sequencer::phaseLowCutTargetChoice, raw.phaseLowCut));
    if (phaseLowCutTarget != lastPhaseLowCut)
    {
        lastPhaseLowCut = phaseLowCutTarget;
        phaseGuardPole.setTargetValue(radiancefx::Phase::stereoGuardPole(lastPhaseLowCut, currentSampleRate));
        phaseGuardMix.setTargetValue(radiancefx::Phase::stereoGuardMix(lastPhaseLowCut));
    }
    const float kickFrequencyTarget = juce::jlimit(25.0f, 150.0f,
        sequenced(radiancefx::sequencer::kickFrequencyTargetChoice, raw.kickFrequency));
    kickFrequency.setTargetValue(kickFrequencyTarget);
    kickToneFrequency.setTargetValue(kickFrequencyTarget);
    const float kickSubTarget = juce::jlimit(0.0f, 1.0f,
        sequenced(radiancefx::sequencer::kickSubTargetChoice, raw.kickSub) * 0.01f);
    kickSub.setTargetValue(kickSubTarget);
    const float kickTailTarget = juce::jlimit(-1.0f, 1.0f,
        sequenced(radiancefx::sequencer::kickTailTargetChoice, raw.kickTail) * 0.01f);
    kickTail.setTargetValue(kickTailTarget);
    const float kickDeboomTarget = juce::jlimit(0.0f, 1.0f,
        sequenced(radiancefx::sequencer::kickDeboomTargetChoice, raw.kickDeboom) * 0.01f);
    kickDeboom.setTargetValue(kickDeboomTarget);
    const float kickThumpTarget = juce::jlimit(0.0f, 1.0f,
        sequenced(radiancefx::sequencer::kickThumpTargetChoice, raw.kickThump) * 0.01f);
    kickThump.setTargetValue(kickThumpTarget);
    const float kickClickTarget = juce::jlimit(0.0f, 1.0f,
        sequenced(radiancefx::sequencer::kickClickTargetChoice, raw.kickClick) * 0.01f);
    kickClick.setTargetValue(kickClickTarget);
    kickBlend.setTargetValue(load(modulePower[10]) >= 0.5f
        && (kickSubTarget != 0.0f || kickTailTarget != 0.0f || kickDeboomTarget != 0.0f
            || kickThumpTarget != 0.0f || kickClickTarget != 0.0f) ? 1.0f : 0.0f);
    const float kickLowCutTarget = juce::jlimit(0.0f, 120.0f, sequenced(radiancefx::sequencer::kickLowCutTargetChoice, raw.kickLowCut));
    kickLowCut.setTargetValue(kickLowCutTarget);
    const float kickLowTarget = radiancefx::KickTone::gainDelta(sequenced(radiancefx::sequencer::kickLowTargetChoice, raw.kickLow));
    kickLow.setTargetValue(kickLowTarget);
    const float kickMidTarget = radiancefx::KickTone::gainDelta(sequenced(radiancefx::sequencer::kickMidTargetChoice, raw.kickMid));
    kickMid.setTargetValue(kickMidTarget);
    const float kickAirTarget = radiancefx::KickTone::gainDelta(sequenced(radiancefx::sequencer::kickAirTargetChoice, raw.kickAir));
    kickAir.setTargetValue(kickAirTarget);
    const float kickDepthTarget = juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::kickDepthTargetChoice, raw.kickDepth) * 0.01f);
    kickDepth.setTargetValue(kickDepthTarget);
    const float kickHeatTarget = juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::kickHeatTargetChoice, raw.kickHeat) * 0.01f);
    kickHeat.setTargetValue(kickHeatTarget);
    kickToneBlend.setTargetValue(load(modulePower[10]) >= 0.5f
        && (kickLowCutTarget != 0.0f || kickLowTarget != 0.0f || kickMidTarget != 0.0f
            || kickAirTarget != 0.0f || kickDepthTarget != 0.0f || kickHeatTarget != 0.0f) ? 1.0f : 0.0f);
    const float kickPressureTarget = juce::jlimit(0.0f, 1.0f,
        sequenced(radiancefx::sequencer::kickPressureTargetChoice, raw.kickPressure) * 0.01f);
    kickPressure.setTargetValue(kickPressureTarget);
    const float kickCompTarget = juce::jlimit(0.0f, 1.0f,
        sequenced(radiancefx::sequencer::kickCompTargetChoice, raw.kickComp) * 0.01f);
    kickComp.setTargetValue(kickCompTarget);
    const float kickPunchTarget = juce::jlimit(0.0f, 1.0f,
        sequenced(radiancefx::sequencer::kickPunchTargetChoice, raw.kickPunch) * 0.01f);
    kickPunch.setTargetValue(kickPunchTarget);
    const float kickClipTarget = juce::jlimit(0.0f, 1.0f,
        sequenced(radiancefx::sequencer::kickClipTargetChoice, raw.kickClip) * 0.01f);
    kickClip.setTargetValue(kickClipTarget);
    const float kickWidthTarget = juce::jlimit(-1.0f, 1.0f,
        sequenced(radiancefx::sequencer::kickWidthTargetChoice, raw.kickWidth) * 0.01f);
    kickWidth.setTargetValue(kickWidthTarget);
    const float kickMixTarget = juce::jlimit(0.0f, 1.0f,
        sequenced(radiancefx::sequencer::kickMixTargetChoice, raw.kickMix) * 0.01f);
    kickMix.setTargetValue(kickMixTarget);
    kickEnhanceBlend.setTargetValue(load(modulePower[10]) >= 0.5f
        && (kickPressureTarget != 0.0f || kickCompTarget != 0.0f || kickPunchTarget != 0.0f || kickClipTarget != 0.0f || kickWidthTarget != 0.0f) ? 1.0f : 0.0f);
    const float drumsPunchTarget = juce::jlimit(-1.0f, 1.0f,
        sequenced(radiancefx::sequencer::drumsPunchTargetChoice, raw.drumsPunch) * 0.01f);
    drumsPunch.setTargetValue(drumsPunchTarget);
    const float drumsBodyTarget = juce::jlimit(-1.0f, 1.0f,
        sequenced(radiancefx::sequencer::drumsBodyTargetChoice, raw.drumsBody) * 0.01f);
    drumsBody.setTargetValue(drumsBodyTarget);
    const float drumsSnapTarget = juce::jlimit(-1.0f, 1.0f,
        sequenced(radiancefx::sequencer::drumsSnapTargetChoice, raw.drumsSnap) * 0.01f);
    drumsSnap.setTargetValue(drumsSnapTarget);
    const float drumsSizzleTarget = juce::jlimit(-1.0f, 1.0f,
        sequenced(radiancefx::sequencer::drumsSizzleTargetChoice, raw.drumsSizzle) * 0.01f);
    drumsSizzle.setTargetValue(drumsSizzleTarget);
    const float drumsRoomTarget = juce::jlimit(-1.0f, 1.0f,
        sequenced(radiancefx::sequencer::drumsRoomTargetChoice, raw.drumsRoom) * 0.01f);
    drumsRoom.setTargetValue(drumsRoomTarget);
    const float drumsMixTarget = juce::jlimit(0.0f, 1.0f,
        sequenced(radiancefx::sequencer::drumsMixTargetChoice, raw.drumsMix) * 0.01f);
    drumsMix.setTargetValue(drumsMixTarget);
    const float drumsAttackTarget = juce::jlimit(0.25f, 4.0f,
        sequenced(radiancefx::sequencer::drumsAttackTargetChoice, raw.drumsAttack) * 0.01f);
    const float drumsReleaseTarget = juce::jlimit(0.25f, 4.0f,
        sequenced(radiancefx::sequencer::drumsReleaseTargetChoice, raw.drumsRelease) * 0.01f);
    drumsAttack.setTargetValue(drumsAttackTarget);
    drumsRelease.setTargetValue(drumsReleaseTarget);
    drumsSensitivity.setTargetValue(juce::jlimit(0.25f, 2.0f,
        sequenced(radiancefx::sequencer::drumsSensitivityTargetChoice, raw.drumsSensitivity) * 0.01f));
    drumsBlend.setTargetValue(load(modulePower[11]) >= 0.5f
        && (drumsPunchTarget != 0.0f || drumsBodyTarget != 0.0f || drumsSnapTarget != 0.0f || drumsSizzleTarget != 0.0f || drumsRoomTarget != 0.0f
            || drumsAttackTarget != 1.0f || drumsReleaseTarget != 1.0f) ? 1.0f : 0.0f);
    const float maximizeTargetAmount = juce::jlimit(0.0f, 1.0f,
        sequenced(radiancefx::sequencer::maximizeAmountTargetChoice, raw.maximizeAmount) * 0.01f);
    const float maximizeTargetLufs = juce::jlimit(-31.0f, -6.0f, sequenced(
        radiancefx::sequencer::maximizeTargetTargetChoice, raw.maximizeTarget));
    const bool autoMaximize = isModulePowered(9) && maximizeTargetLufs > -30.5f;
    maximizePump.setTargetValue(juce::jlimit(-1.0f, 1.0f, sequenced(
        radiancefx::sequencer::maximizePumpTargetChoice, raw.maximizePump) * 0.01f));
    maximizeLink.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(
        radiancefx::sequencer::maximizeLinkTargetChoice, raw.maximizeLink) * 0.01f));
    if (!autoMaximize && maximizeTargetRunning)
    {
        maximizeLoudnessTarget.reset();
        maximizeAutoGain.setTargetValue(1.0f);
    }
    maximizeTargetRunning = autoMaximize;
    maximizeTransientProtect.setTargetValue(juce::jlimit(0.0f,1.0f,sequenced(
        radiancefx::sequencer::maximizeTransientProtectTargetChoice,raw.maximizeTransientProtect)*0.01f));
    maximizeBassProtect.setTargetValue(juce::jlimit(0.0f,1.0f,sequenced(
        radiancefx::sequencer::maximizeBassProtectTargetChoice,raw.maximizeBassProtect)*0.01f));
    if (!isModulePowered(9))
    {
        maximizeDeltaRequested.store(false,std::memory_order_relaxed);
        maximizeMatchRequested.store(false,std::memory_order_relaxed);
    }
    maximizeDelta.setTargetValue(isModulePowered(9) && getMaximizeDeltaMonitor() ? 1.0f : 0.0f);
    maximizeLevel.setTargetValue(load(modulePower[9]) >= 0.5f && (maximizeTargetAmount > 0.0f || autoMaximize)
        ? 1.0f : 0.0f);
    if (maximizeTargetAmount != lastMaximizeAmount)
    {
        lastMaximizeAmount = maximizeTargetAmount;
        maximizeDrive.setTargetValue(radiancefx::Maximize::driveForAmount(maximizeTargetAmount));
    }
    const float maximizeTargetCeiling = sequenced(radiancefx::sequencer::maximizeCeilingTargetChoice,
                                                  raw.maximizeCeiling);
    if (maximizeTargetCeiling != lastMaximizeCeiling)
    {
        lastMaximizeCeiling = maximizeTargetCeiling;
        maximizeCeiling.setTargetValue(radiancefx::Maximize::ceilingGain(maximizeTargetCeiling));
    }
    const float maximizeReleaseMs = sequenced(radiancefx::sequencer::maximizeReleaseTargetChoice, raw.maximizeRelease);
    if (maximizeReleaseMs != lastMaximizeRelease)
    {
        lastMaximizeRelease = maximizeReleaseMs;
        maximizeReleaseCoefficient.setTargetValue(radiancefx::Maximize::releaseTuning(maximizeReleaseMs, currentSampleRate));
    }
    maximizeHoldSamples.setTargetValue(juce::jlimit(0.0f, 120.0f, sequenced(radiancefx::sequencer::maximizeHoldTargetChoice, raw.maximizeHold)) * static_cast<float>(currentSampleRate * 0.001));
    maximizeKnee.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::maximizeKneeTargetChoice, raw.maximizeKnee) * 0.01f));
    maximizeDensity.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::maximizeDensityTargetChoice, raw.maximizeDensity) * 0.01f));
    maximizeResponse.setTargetValue(juce::jlimit(25.0f, 250.0f, sequenced(radiancefx::sequencer::maximizeResponseTargetChoice, raw.maximizeResponse)));
    maximizeAdapt.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::maximizeAdaptTargetChoice, raw.maximizeAdapt) * 0.01f));
    maximizeClipMix.setTargetValue(juce::jlimit(0.0f, 1.0f, sequenced(radiancefx::sequencer::maximizeClipMixTargetChoice, raw.maximizeClipMix) * 0.01f));
    const int maximizeMode = juce::jlimit(0, static_cast<int>(radiancefx::Maximize::count) - 1,
        static_cast<int>(std::lround(load(raw.maximizeMode))));
    for (std::size_t i = 0; i < maximizeModeWeights.size(); ++i)
        maximizeModeWeights[i].setTargetValue(static_cast<int>(i) == maximizeMode ? 1.0f : 0.0f);
    const int selectedExciteMode = radiancefx::Exciter::modeFromChoice(
        static_cast<int>(std::lround(load(raw.exciteMode))));
    for (std::size_t i = 0; i < exciteModeWeights.size(); ++i)
        exciteModeWeights[i].setTargetValue(static_cast<int>(i) == selectedExciteMode ? 1.0f : 0.0f);

    std::array<radiancefx::sequencer::GateStepMode,
               radiancefx::sequencer::stepCount> gateSteps {};
    if (gateEnabled)
        for (int step = 0; step < radiancefx::sequencer::stepCount; ++step)
            gateSteps[static_cast<size_t>(step)] =
                radiancefx::sequencer::gateStepModeFromChoice(
                    load(raw.sequencerGateSteps[static_cast<size_t>(step)]));
    const float shortLength = juce::jlimit(0.10f, 0.60f, sequenced(
        radiancefx::sequencer::sequencerGateShortTargetChoice,
        raw.sequencerGateShortLength));
    const float longLength = juce::jlimit(0.65f, 0.95f, sequenced(
        radiancefx::sequencer::sequencerGateLongTargetChoice,
        raw.sequencerGateLongLength));
    const bool gateProcessing = gateEnabled || !sequencerGateEnvelopes.open();
    const double gateAttack = gateProcessing ? radiancefx::sequencer::gateSmoothingCoefficient(
        juce::jlimit(1.0f, 100.0f, sequenced(radiancefx::sequencer::sequencerGateAttackTargetChoice,
            raw.sequencerGateAttack)), currentSampleRate) : 0.0f;
    const double gateRelease = gateProcessing ? radiancefx::sequencer::gateSmoothingCoefficient(
        juce::jlimit(1.0f, 100.0f, sequenced(radiancefx::sequencer::sequencerGateReleaseTargetChoice,
            raw.sequencerGateRelease)), currentSampleRate) : 0.0f;
    int gateActiveStep = -1;

    // Skip disabled engines for the entire block once their level fade has
    // completed. Advance hidden control ramps in one operation so that a
    // later enable still starts at the correct parameter and mode values.
    const auto active = [](const LinearSmoother& level)
    { return level.isSmoothing() || level.getCurrentValue() > 0.000001f; };
    const bool exciteActive = active(exciteLevel);
    exciter.setChoice(juce::roundToInt(load(raw.exciteOversampling)), exciteActive);
    bool captureExcite = exciteDisplayCapture.beginBlock(
        exciteDisplayEnabled.load(std::memory_order_relaxed) && isModulePowered(0), currentSampleRate, activeChannels > 1,
        selectedExciteMode == radiancefx::Exciter::selective
            ? radiancefx::excitedisplay::bassWindowLength(currentSampleRate) : radiancefx::excitedisplay::size);
    const auto bassManagementActive = [this, &active]() noexcept
    {
        return active(bassComp) || bassShelf.isSmoothing() || std::abs(bassShelf.getCurrentValue()) > 0.000001f
            || active(bassClarity) || active(bassMono) || active(bassSolo) || active(bassRumble);
    };
    const bool bassActive = (active(bassLevel) || bassManagementActive()) && active(bassLocalMix);
    bass.setChoice(juce::roundToInt(load(raw.bassOversampling)), bassMode,
        active(bassLevel) && active(bassLocalMix));
    bool captureBass = bassDisplayCapture.beginBlock(
        bassDisplayEnabled.load(std::memory_order_relaxed) && isModulePowered(1), currentSampleRate, activeChannels > 1,
        radiancefx::excitedisplay::bassWindowLength(currentSampleRate));
    const bool airActive = active(airLevel);
    air.setChoice(juce::roundToInt(load(raw.airOversampling)), airMode, airActive);
    bool captureAir = airDisplayCapture.beginBlock(
        airDisplayEnabled.load(std::memory_order_relaxed) && isModulePowered(2), currentSampleRate, activeChannels > 1);
    const bool warmthActive = active(warmthLevel);
    warmth.setChoice(juce::roundToInt(load(raw.warmthOversampling)), warmthActive);
    bool captureWarmth = warmthDisplayCapture.beginBlock(
        warmthDisplayEnabled.load(std::memory_order_relaxed) && isModulePowered(3), currentSampleRate, activeChannels > 1,
        radiancefx::excitedisplay::warmthWindowLength(currentSampleRate));
    const bool presenceActive = active(presenceLevel);
    presence.setChoice(juce::roundToInt(load(raw.presenceOversampling)), presenceMode, presenceActive);
    bool capturePresence = presenceDisplayCapture.beginBlock(
        presenceDisplayEnabled.load(std::memory_order_relaxed) && isModulePowered(4), currentSampleRate, activeChannels > 1,
        radiancefx::excitedisplay::presenceWindowLength(currentSampleRate));
    const bool spectralActive = active(spectralLevel);
    bool captureSpectral = spectralDisplayCapture.beginBlock(
        spectralDisplayEnabled.load(std::memory_order_relaxed) && isModulePowered(5), currentSampleRate, activeChannels > 1,
        radiancefx::excitedisplay::spectralWindowLength(currentSampleRate));
    // Transient controls are bipolar: reductions are active too.
    const auto transientNonNeutral = [this]() noexcept
    {
        return transientAttack.isSmoothing() || transientSustain.isSmoothing()
            || std::abs(transientAttack.getCurrentValue()) > 0.000001f
            || std::abs(transientSustain.getCurrentValue()) > 0.000001f
            || transientAuditionAttack.isSmoothing() || transientAuditionSustain.isSmoothing()
            || transientAuditionAttack.getCurrentValue() > 0.000001f || transientAuditionSustain.getCurrentValue() > 0.000001f
            || ((transientModeWeights[radiancefx::Transient::multiband].isSmoothing()
                    || transientModeWeights[radiancefx::Transient::multiband].getCurrentValue() > 0.000001f)
                && (transientHighAttack.isSmoothing() || transientHighSustain.isSmoothing()
                    || std::abs(transientHighAttack.getCurrentValue()) > 0.000001f
                    || std::abs(transientHighSustain.getCurrentValue()) > 0.000001f));
    };
    const bool transientActive = transientNonNeutral();
    bool captureTransient = transientDisplayCapture.beginBlock(
        transientDisplayEnabled.load(std::memory_order_relaxed) && isModulePowered(6), currentSampleRate, activeChannels > 1);
    const auto stereoNonNeutral = [this]() noexcept
    {
        const auto& dual = stereoModeWeights[radiancefx::Stereo::dualBand];
        return stereoWidth.isSmoothing() || std::abs(stereoWidth.getCurrentValue()) > 0.000001f
            || ((dual.isSmoothing() || dual.getCurrentValue() > 0.000001f)
                && (stereoLowWidth.isSmoothing() || std::abs(stereoLowWidth.getCurrentValue()) > 0.000001f));
    };
    const bool stereoActive = activeChannels > 1 && stereoNonNeutral();
    bool captureStereo = stereoDisplayCapture.beginBlock(
        stereoDisplayEnabled.load(std::memory_order_relaxed) && isModulePowered(7), currentSampleRate, activeChannels > 1);
    const bool phaseActive = active(phaseLevel)
        && (activeChannels > 1 || active(phaseModeWeights[radiancefx::Phase::rotation])
            || active(phaseModeWeights[radiancefx::Phase::contour])
            || active(phaseModeWeights[radiancefx::Phase::dispersion]));
    const bool kickActive = active(kickBlend);
    const bool kickToneActive = active(kickToneBlend);
    const bool kickEnhanceActive = active(kickEnhanceBlend);
    const int kickQualityChoice = juce::roundToInt(load(raw.kickOversampling));
    kickTone.setQuality(kickQualityChoice, kickToneActive);
    kickEnhance.setQuality(kickQualityChoice, kickEnhanceActive);
    const bool anyKickActive = kickActive || kickToneActive || kickEnhanceActive;
    const bool drumsActive = active(drumsBlend);
    bool captureDrums = drumsDisplayCapture.beginBlock(
        drumsDisplayEnabled.load(std::memory_order_relaxed) && isModulePowered(11), currentSampleRate, activeChannels > 1);
    if (!drumsActive)
    {
        drumsBlend.skip(sampleCount);
        drumsPunch.skip(sampleCount);
        drumsBody.skip(sampleCount);
        drumsSnap.skip(sampleCount);
        drumsSizzle.skip(sampleCount);
        drumsRoom.skip(sampleCount);
        drumsMix.skip(sampleCount);
        drumsAttack.skip(sampleCount);
        drumsRelease.skip(sampleCount);
        drumsSensitivity.skip(sampleCount);
    }
    bool captureKick = kickDisplayCapture.beginBlock(
        kickDisplayEnabled.load(std::memory_order_relaxed) && (isModulePowered(10) || kickFindCaptureRequested.load(std::memory_order_relaxed)), currentSampleRate, activeChannels > 1,
        radiancefx::excitedisplay::bassWindowLength(currentSampleRate));
    if (!kickActive)
    {
        kickBlend.skip(sampleCount);
        kickFrequency.skip(sampleCount);
        kickSub.skip(sampleCount);
        kickTail.skip(sampleCount);
        kickDeboom.skip(sampleCount);
        kickThump.skip(sampleCount);
        kickClick.skip(sampleCount);
    }
    if (!kickToneActive)
    {
        kickToneBlend.skip(sampleCount);
        kickToneFrequency.skip(sampleCount);
        kickLowCut.skip(sampleCount);
        kickLow.skip(sampleCount);
        kickMid.skip(sampleCount);
        kickAir.skip(sampleCount);
        kickDepth.skip(sampleCount);
        kickHeat.skip(sampleCount);
    }
    if (!kickEnhanceActive)
    {
        kickEnhanceBlend.skip(sampleCount);
        kickPressure.skip(sampleCount);
        kickComp.skip(sampleCount);
        kickPunch.skip(sampleCount);
        kickClip.skip(sampleCount);
        kickWidth.skip(sampleCount);
    }
    if (!anyKickActive) kickMix.skip(sampleCount);
    const bool maximizeActive = active(maximizeLevel);
    bool captureMaximize = maximizeDisplayCapture.beginBlock(
        maximizeDisplayEnabled.load(std::memory_order_relaxed) && isModulePowered(9), currentSampleRate, activeChannels > 1);
    if (!exciteActive)
    {
        excitePole.skip(sampleCount);
        exciteDrive.skip(sampleCount);
        exciteOrder.skip(sampleCount);
        exciteTone.skip(sampleCount);
        exciteDynamics.skip(sampleCount);
        exciteBandG.skip(sampleCount);
        exciteBandK.skip(sampleCount);
        exciteSecond.skip(sampleCount);
        exciteThird.skip(sampleCount);
        exciteFourth.skip(sampleCount);
        for (auto& weight : exciteModeWeights) weight.skip(sampleCount);
    }
    if (!bassActive)
    {
        bassLevel.skip(sampleCount);
        bassLocalMix.skip(sampleCount);
        bassTuning.skip(sampleCount);
        bassShape.skip(sampleCount);
        bassCutCoefficient.skip(sampleCount);
        bassCutMix.skip(sampleCount);
        bassResponseCoefficient.skip(sampleCount);
        bassDynamics.skip(sampleCount);
        bassHarmonic.skip(sampleCount);
        bassSubBlend.skip(sampleCount);
        bassBody.skip(sampleCount);
        bassDrive.skip(sampleCount);
        bassSoften.skip(sampleCount);
        bassCrossTuning.skip(sampleCount);
        bassComp.skip(sampleCount);
        bassShelf.skip(sampleCount);
        bassClarity.skip(sampleCount);
        bassMono.skip(sampleCount);
        bassMid.skip(sampleCount);
        bassSolo.skip(sampleCount);
        bassRumble.skip(sampleCount);
        for (auto& weight : bassModeWeights) weight.skip(sampleCount);
    }
    if (!airActive)
    {
        airShape.skip(sampleCount);
        airTone.skip(sampleCount);
        airDynamics.skip(sampleCount);
        airResponseCoefficient.skip(sampleCount);
        airHarmonic.skip(sampleCount);
        airGuard.skip(sampleCount);
        for (auto& coefficient : airCoefficients) coefficient.skip(sampleCount);
        for (auto& weight : airModeWeights) weight.skip(sampleCount);
    }
    if (!warmthActive)
    {
        warmthTuning.skip(sampleCount);
        warmthDrive.skip(sampleCount);
        warmthShape.skip(sampleCount);
        warmthTone.skip(sampleCount);
        warmthDynamics.skip(sampleCount);
        warmthComp.skip(sampleCount);
        warmthBias.skip(sampleCount);
        warmthBody.skip(sampleCount);
        for (auto& weight : warmthModeWeights) weight.skip(sampleCount);
    }
    if (!presenceActive)
    {
        for (auto& coefficient : presenceCoefficients) coefficient.skip(sampleCount);
        presenceShape.skip(sampleCount);
        presenceTone.skip(sampleCount);
        presenceDynamics.skip(sampleCount);
        presenceAttack.skip(sampleCount);
        presenceMask.skip(sampleCount);
        presenceGuard.skip(sampleCount);
        presenceHarmonic.skip(sampleCount);
        for (auto& coefficient : presenceResponseCoefficients) coefficient.skip(sampleCount);
        for (auto& weight : presenceModeWeights) weight.skip(sampleCount);
    }

    if (!spectralActive)
    {
        spectralResponseCoefficient.skip(sampleCount);
        spectralTilt.skip(sampleCount);
        spectralWidth.skip(sampleCount);
        spectralRange.skip(sampleCount);
        spectralLift.skip(sampleCount);
        spectralCut.skip(sampleCount);
        spectralAttack.skip(sampleCount);
        spectralSensitivity.skip(sampleCount);
        spectralDynamicAttack.skip(sampleCount);
        spectralSustain.skip(sampleCount);
        spectralBoostFloor.skip(sampleCount);
        spectralFocusPosition.skip(sampleCount);
        for (auto& weight : spectralModeWeights) weight.skip(sampleCount);
    }
    if (!transientActive)
    {
        transientAttack.skip(sampleCount);
        transientSustain.skip(sampleCount);
        transientHighAttack.skip(sampleCount);
        transientHighSustain.skip(sampleCount);
        transientAuditionAttack.skip(sampleCount);
        transientAuditionSustain.skip(sampleCount);
        transientSensitivity.skip(sampleCount);
        transientAttackTime.skip(sampleCount);
        transientSustainTime.skip(sampleCount);
        transientSoftness.skip(sampleCount);
        transientDecayTime.skip(sampleCount);
        transientBodyWeight.skip(sampleCount);
        transientDetectorCoefficient.skip(sampleCount);
        for (auto& weight : transientModeWeights) weight.skip(sampleCount);
    }
    if (!stereoActive)
    {
        stereoWidth.skip(sampleCount);
        stereoTuning.skip(sampleCount);
        stereoLowCutCoefficient.skip(sampleCount);
        stereoGuard.skip(sampleCount);
        stereoResponseCoefficient.skip(sampleCount);
        stereoFocusQ.skip(sampleCount);
        stereoDiffusion.skip(sampleCount);
        stereoSpread.skip(sampleCount);
        stereoTarget.skip(sampleCount);
        stereoDelay.skip(sampleCount);
        stereoLowWidth.skip(sampleCount);
        for (auto& weight : stereoModeWeights) weight.skip(sampleCount);
        if (activeChannels < 2) stereo.reset();
    }
    if (!phaseActive)
    {
        phaseLevel.skip(sampleCount);
        phaseTuning.skip(sampleCount);
        phaseDamping.skip(sampleCount);
        phaseStages.skip(sampleCount);
        phaseColour.skip(sampleCount);
        phaseOffset.skip(sampleCount);
        phaseSpread.skip(sampleCount);
        phaseSpacing.skip(sampleCount);
        phaseGuardPole.skip(sampleCount);
        phaseGuardMix.skip(sampleCount);
        for (auto& weight : phaseModeWeights) weight.skip(sampleCount);
        if (activeChannels < 2) phaseFx.reset();
    }
    const bool monitorMaximize = maximizeDisplayEnabled.load(std::memory_order_relaxed) && isModulePowered(9);
    const bool matchMaximize = monitorMaximize && getMaximizeMatchMonitor() && !getMaximizeDeltaMonitor();
    if (monitorMaximize && !maximizeMonitorRunning) maximizeMonitor.resetMeasurement();
    if (monitorMaximize != maximizeMonitorRunning)
    {
        maximizeTruePeakReading.store(-120,std::memory_order_relaxed);
        maximizeCrestReading.store(-120,std::memory_order_relaxed);
        maximizeMatchReading.store(1,std::memory_order_relaxed);
        maximizeMonitorRunning=monitorMaximize;
    }
    const bool protectMaximize = maximizeActive && (active(maximizeTransientProtect) || active(maximizeBassProtect));
    if (protectMaximize != maximizeProtectionRunning)
    {
        maximizeProtection.reset();
        maximizeProtectionRunning=protectMaximize;
    }
    const bool meterMaximize = monitorMaximize || autoMaximize;
    if (meterMaximize != maximizeMeterRunning)
    {
        maximizeLoudness.reset();
        maximizeMeterRunning = meterMaximize;
        maximizeMomentary.store(radiancefx::loudness::unavailable, std::memory_order_relaxed);
        maximizeShortTerm.store(radiancefx::loudness::unavailable, std::memory_order_relaxed);
        maximizeIntegrated.store(radiancefx::loudness::unavailable, std::memory_order_relaxed);
    }
    if (maximizeLoudnessReset.exchange(false, std::memory_order_relaxed))
    {
        maximizeLoudness.resetIntegrated();
        maximizeIntegrated.store(radiancefx::loudness::unavailable, std::memory_order_relaxed);
    }
    if (!maximizeActive)
    {
        maximizeTransientProtect.skip(sampleCount);
        maximizeBassProtect.skip(sampleCount);
        maximizePump.skip(sampleCount);
        maximizeLink.skip(sampleCount);
        maximizeAutoGain.skip(sampleCount);
        maximizeLevel.skip(sampleCount);
        maximizeDrive.skip(sampleCount);
        maximizeCeiling.skip(sampleCount);
        maximizeReleaseCoefficient.skip(sampleCount);
        maximizeHoldSamples.skip(sampleCount);
        maximizeKnee.skip(sampleCount);
        maximizeDensity.skip(sampleCount);
        maximizeResponse.skip(sampleCount);
        maximizeAdapt.skip(sampleCount);
        maximizeClipMix.skip(sampleCount);
        for (auto& weight : maximizeModeWeights) weight.skip(sampleCount);
    }
    auto* left = buffer.getWritePointer(0);
    auto* right = activeChannels > 1 ? buffer.getWritePointer(1) : nullptr;
    // All inactive effect and control ramps above have already been advanced.
    // Do not skip any active capture, kick finding, gate or gain-matching,
    // pending/latency-bearing quality path, or changing final control.
    const bool idleRender = !anyKickActive && !drumsActive && !exciteActive
        && !bassActive && !airActive && !warmthActive && !presenceActive
        && !spectralActive && !transientActive && !stereoActive && !phaseActive
        && !maximizeActive && !gateProcessing && !meterMaximize && !monitorMaximize && !matchMaximize
        && !maximizeMonitor.fading() && !pendingMaximizePath
        && (!maximizePath || maximizePath->delay() == 0)
        && !captureKick && !captureDrums && !captureExcite && !captureBass
        && !captureAir && !captureWarmth && !capturePresence && !captureSpectral
        && !captureTransient && !captureStereo && !captureMaximize
        && !mixValue.isSmoothing() && !outputGainValue.isSmoothing()
        && !bypassValue.isSmoothing() && !maximizeDelta.isSmoothing()
        && maximizeDelta.getCurrentValue() == 0.0f;
    if (idleRender)
    {
        const float mix = mixValue.getCurrentValue(), gain = outputGainValue.getCurrentValue();
        const float bypass = bypassValue.getCurrentValue();
        radiancefx::idle::renderBlock(left, sampleCount, mix, gain, bypass);
        if (right != nullptr)
            radiancefx::idle::renderBlock(right, sampleCount, mix, gain, bypass);
    }
    else
    for (int sample = 0; sample < sampleCount; ++sample)
    {
        const float dryL = left[sample];
        const float dryR = right != nullptr ? right[sample] : dryL;
        float gateTarget = 1.0f;
        if (gateEnabled)
        {
            gateActiveStep = -1;
            if (gateClock.enabled && (! gateClock.once || (gateClock.running
                && radiancefx::sequencer::oncePhaseActive(gateClock.phase
                    + static_cast<double>(sample) * gateClock.increment, gateClock.length))))
            {
                const auto position = radiancefx::sequencer::positionForPhase(
                    gateClock.phase
                        + static_cast<double>(sample) * gateClock.increment,
                    gateClock.last - gateClock.first + 1, gateClock.direction);
                gateActiveStep = gateClock.first + position.current;
                gateTarget = radiancefx::sequencer::gateStepTarget(
                    gateSteps[static_cast<size_t>(gateActiveStep)],
                    position.fraction, shortLength, longLength);
            }
        }
        const auto gateGains = gateProcessing
            ? sequencerGateEnvelopes.advance(gateMode, gateTarget, gateAttack, gateRelease)
            : std::array<float, 3> { 1.0f, 1.0f, 1.0f };

        float effectInputL = dryL * gateGains[0];
        float effectInputR = dryR * gateGains[0];
        const float kickInputL = effectInputL, kickInputR = effectInputR;
        if (kickActive)
        {
            const float blend = kickBlend.getNextValue();
            const radiancefx::Kick::Settings settings {
                kickFrequency.getNextValue(), blend * kickSub.getNextValue(),
                blend * kickTail.getNextValue(), blend * kickDeboom.getNextValue(),
                blend * kickThump.getNextValue(), blend * kickClick.getNextValue()
            };
            if (blend > 0.000001f)
                kick.process(effectInputL, effectInputR, right != nullptr, settings);
        }
        if (kickToneActive)
        {
            const float blend = kickToneBlend.getNextValue();
            const radiancefx::KickTone::Settings settings {
                kickToneFrequency.getNextValue(), kickLowCut.getNextValue(),
                kickLow.getNextValue(), kickMid.getNextValue(), kickAir.getNextValue(),
                kickDepth.getNextValue(), kickHeat.getNextValue()
            };
            if (blend > 0.000001f)
            {
                float toneL = effectInputL, toneR = effectInputR;
                kickTone.process(toneL, toneR, right != nullptr, settings);
                effectInputL += blend * (toneL - effectInputL);
                effectInputR += blend * (toneR - effectInputR);
            }
        }
        if (kickEnhanceActive)
        {
            const float blend = kickEnhanceBlend.getNextValue();
            const radiancefx::KickEnhance::Settings settings {
                kickPressure.getNextValue(), kickComp.getNextValue(), kickPunch.getNextValue(),
                kickClip.getNextValue(), kickWidth.getNextValue()
            };
            if (blend > 0.000001f)
            {
                float enhanceL = effectInputL, enhanceR = effectInputR;
                kickEnhance.process(enhanceL, enhanceR, right != nullptr, settings);
                effectInputL = radiancefx::KickEnhance::mix(effectInputL, enhanceL, blend);
                effectInputR = radiancefx::KickEnhance::mix(effectInputR, enhanceR, blend);
            }
        }
        if (anyKickActive)
        {
            const float mix = kickMix.getNextValue();
            effectInputL = radiancefx::KickEnhance::mix(kickInputL, effectInputL, mix);
            effectInputR = radiancefx::KickEnhance::mix(kickInputR, effectInputR, mix);
        }
        if (captureKick)
            captureKick = kickDisplayCapture.push(kickInputL, kickInputR, effectInputL, effectInputR);
        const float drumsInputL = effectInputL, drumsInputR = effectInputR;
        if (drumsActive)
        {
            const float blend = drumsBlend.getNextValue();
            const radiancefx::Drums::Settings settings {
                drumsPunch.getNextValue(), drumsBody.getNextValue(), drumsSnap.getNextValue(),
                drumsSizzle.getNextValue(), drumsRoom.getNextValue(),
                blend * drumsMix.getNextValue(),
                drumsAttack.getNextValue(), drumsRelease.getNextValue(), drumsSensitivity.getNextValue()
            };
            if (blend > 0.000001f)
                drums.process(effectInputL, effectInputR, right != nullptr, settings);
        }
        if (captureDrums)
            captureDrums = drumsDisplayCapture.push(drumsInputL, drumsInputR, effectInputL, effectInputR);
        // EXCITE is active only when its independent LED and amount allow it.
        // A 20 ms gain ramp keeps enable/disable and automation transitions smooth.
        float wetL = effectInputL;
        float wetR = effectInputR;
        if (exciteActive)
        {
            const float exciteAmount = exciteLevel.getNextValue();
            const radiancefx::Exciter::Settings settings {
                excitePole.getNextValue(), exciteDcPole, exciteTonePole,
                exciteDrive.getNextValue(), exciteOrder.getNextValue(),
                exciteTone.getNextValue(), exciteDynamics.getNextValue(),
                exciteBandG.getNextValue(), exciteBandK.getNextValue(),
                exciteSecond.getNextValue(), exciteThird.getNextValue(), exciteFourth.getNextValue()
            };
            radiancefx::Exciter::Weights weights {};
            for (std::size_t i = 0; i < weights.size(); ++i)
                weights[i] = exciteModeWeights[i].getNextValue();
            if (exciteAmount > 0.000001f)
            {
                float addedL = 0.0f, addedR = 0.0f;
                exciter.generated(effectInputL, effectInputR, right != nullptr, settings, weights, addedL, addedR);
                wetL += exciteAmount * addedL;
                if (right != nullptr)
                    wetR += exciteAmount * addedR;
            }
        }
        // The visible spectrum captures EXCITE's actual added component,
        // before any other engine, global MIX/OUT or output Gate.
        if (captureExcite)
            captureExcite = exciteDisplayCapture.push(effectInputL, effectInputR,
                wetL - effectInputL, wetR - effectInputR);
        const float bassInputL = wetL, bassInputR = wetR;
        if (bassActive)
        {
            const float bassAmount = bassLevel.getNextValue();
            const float synthesisTuning = bassTuning.getNextValue();
            const float crossTuning = bassCrossTuning.getNextValue();
            const float midOnly = bassMid.getNextValue();
            const radiancefx::Bass::Settings settings {
                crossTuning, bassShape.getNextValue(),
                bassCutCoefficient.getNextValue(), bassCutMix.getNextValue(),
                bassResponseCoefficient.getNextValue(), bassDynamics.getNextValue(),
                bassHarmonic.getNextValue(), bassSubBlend.getNextValue(), bassBody.getNextValue(),
                bassDrive.getNextValue(), bassSoften.getNextValue(), synthesisTuning
            };
            radiancefx::Bass::Weights weights {};
            for (std::size_t i = 0; i < weights.size(); ++i)
                weights[i] = bassModeWeights[i].getNextValue();
            if (bassAmount > 0.000001f)
            {
                if (right != nullptr && midOnly > 0.0f)
                {
                    const float mid=0.5f*(bassInputL+bassInputR);
                    float dl=0.0f, dr=0.0f;
                    bass.generated(bassInputL+midOnly*(mid-bassInputL),
                        bassInputR+midOnly*(mid-bassInputR), true, settings, weights, dl, dr);
                    const float correction=0.5f*(dl+dr);
                    dl+=midOnly*(correction-dl); dr+=midOnly*(correction-dr);
                    wetL+=bassAmount*dl; wetR+=bassAmount*dr;
                }
                else
                {
                    float dl=0.0f, dr=0.0f;
                    bass.generated(bassInputL, bassInputR, right != nullptr, settings, weights, dl, dr);
                    wetL += bassAmount * dl;
                    if (right != nullptr)
                        wetR += bassAmount * dr;
                }
            }
            const float dynamicStrength=bassAmount*weights[radiancefx::Bass::bassDynamics];
            const radiancefx::BassManagement::Settings management {
                crossTuning, settings.response, juce::jmax(bassComp.getNextValue(), 0.55f * dynamicStrength),
                dynamicStrength*settings.dynamics, bassShelf.getNextValue(), bassClarity.getNextValue(),
                bassMono.getNextValue(), bassRumble.getNextValue(), bassSolo.getNextValue(), midOnly
            };
            bassManager.process(wetL,wetR,right!=nullptr,management);
            const float localMix = bassLocalMix.getNextValue();
            if (localMix <= 0.0f)
            {
                wetL = bassInputL;
                if (right != nullptr) wetR = bassInputR;
            }
            else if (localMix < 1.0f)
            {
                wetL = bassInputL + localMix * (wetL - bassInputL);
                if (right != nullptr) wetR = bassInputR + localMix * (wetR - bassInputR);
            }
        }
        if (captureBass)
            captureBass = bassDisplayCapture.push(bassInputL, bassInputR,
                wetL - bassInputL, wetR - bassInputR);
        const float airInputL = wetL, airInputR = wetR;
        if (airActive)
        {
            const float airAmount = airLevel.getNextValue();
            radiancefx::Air::Coefficients airTuningAtSample {};
            for (std::size_t i = 0; i < airTuningAtSample.size(); ++i)
                airTuningAtSample[i] = airCoefficients[i].getNextValue();
            const radiancefx::Air::Settings controls {
                airShape.getNextValue(), airTone.getNextValue(), airDynamics.getNextValue(),
                airResponseCoefficient.getNextValue(), airHarmonic.getNextValue(), airGuard.getNextValue()
            };
            radiancefx::Air::Weights airWeights {};
            for (std::size_t i = 0; i < airWeights.size(); ++i)
                airWeights[i] = airModeWeights[i].getNextValue();
            if (airAmount > 0.000001f)
            {
                float addedL=0.0f, addedR=0.0f;
                air.generated(airInputL, airInputR, right != nullptr, airTuningAtSample, controls, airWeights, addedL, addedR);
                wetL += airAmount * addedL;
                if (right != nullptr)
                    wetR += airAmount * addedR;
            }
        }
        if (captureAir)
            captureAir = airDisplayCapture.push(airInputL, airInputR,
                wetL - airInputL, wetR - airInputR);
        const float warmthInputL = wetL, warmthInputR = wetR;
        if (warmthActive)
        {
            const float warmthAmount = warmthLevel.getNextValue();
            const float tuning = warmthTuning.getNextValue();
            const radiancefx::Warmth::Settings controls {
                warmthDrive.getNextValue(), warmthShape.getNextValue(), warmthTone.getNextValue(), warmthDynamics.getNextValue(),
                warmthComp.getNextValue(), warmthBias.getNextValue(), warmthBody.getNextValue()
            };
            radiancefx::Warmth::Weights weights {};
            for (std::size_t i = 0; i < weights.size(); ++i)
                weights[i] = warmthModeWeights[i].getNextValue();
            if (warmthAmount > 0.000001f)
            {
                float addedL=0.0f, addedR=0.0f;
                warmth.generated(warmthInputL, warmthInputR, right != nullptr, tuning, controls, weights, addedL, addedR);
                wetL += warmthAmount * addedL;
                if (right != nullptr)
                    wetR += warmthAmount * addedR;
            }
        }
        if (captureWarmth)
            captureWarmth = warmthDisplayCapture.push(warmthInputL, warmthInputR,
                wetL - warmthInputL, wetR - warmthInputR);
        const float presenceInputL = wetL, presenceInputR = wetR;
        if (presenceActive)
        {
            const float presenceAmount = presenceLevel.getNextValue();
            radiancefx::Presence::Coefficients tuning {};
            for (std::size_t i = 0; i < tuning.size(); ++i)
                tuning[i] = presenceCoefficients[i].getNextValue();
            radiancefx::Presence::Settings controls {
                presenceShape.getNextValue(), presenceTone.getNextValue(), presenceDynamics.getNextValue(),
                presenceAttack.getNextValue(), presenceMask.getNextValue(), presenceGuard.getNextValue(), presenceHarmonic.getNextValue(), {}
            };
            for (std::size_t i = 0; i < controls.response.size(); ++i)
                controls.response[i] = presenceResponseCoefficients[i].getNextValue();
            radiancefx::Presence::Weights weights {};
            for (std::size_t i = 0; i < weights.size(); ++i)
                weights[i] = presenceModeWeights[i].getNextValue();
            if (presenceAmount > 0.000001f)
            {
                float addedL = 0.0f, addedR = 0.0f;
                presence.generated(presenceInputL, presenceInputR, right != nullptr, tuning, controls, weights, addedL, addedR);
                wetL += presenceAmount * addedL;
                if (right != nullptr)
                    wetR += presenceAmount * addedR;
            }
        }
        if (capturePresence)
            capturePresence = presenceDisplayCapture.push(presenceInputL, presenceInputR,
                wetL - presenceInputL, wetR - presenceInputR);
        const float spectralInputL = wetL, spectralInputR = wetR;
        if (spectralActive)
        {
            const float spectralAmount = spectralLevel.getNextValue();
            const float response = spectralResponseCoefficient.getNextValue();
            const radiancefx::Spectral::Settings controls {
                spectralTilt.getNextValue(), spectralFocusPosition.getNextValue(), spectralWidth.getNextValue(), spectralRange.getNextValue(),
                spectralLift.getNextValue(), spectralCut.getNextValue(), spectralAttack.getNextValue(),
                spectralSensitivity.getNextValue(), spectralDynamicAttack.getNextValue(),
                spectralSustain.getNextValue(), spectralBoostFloor.getNextValue()
            };
            radiancefx::Spectral::Weights weights {};
            for (std::size_t i = 0; i < weights.size(); ++i)
                weights[i] = spectralModeWeights[i].getNextValue();
            if (spectralAmount > 0.000001f)
                spectral.process(wetL, wetR, right != nullptr, spectralAmount, response, controls, weights);
        }
        if (captureSpectral)
            captureSpectral = spectralDisplayCapture.push(spectralInputL, spectralInputR, wetL, wetR);
        const float transientInputL = wetL, transientInputR = wetR;
        if (transientActive)
        {
            const float attack = transientAttack.getNextValue();
            const float sustain = transientSustain.getNextValue();
            const radiancefx::Transient::Settings controls {
                transientSensitivity.getNextValue(), transientAttackTime.getNextValue(), transientSustainTime.getNextValue(), transientSoftness.getNextValue(),
                transientDetectorCoefficient.getNextValue(), transientDecayTime.getNextValue(), transientBodyWeight.getNextValue(),
                transientHighAttack.getNextValue(), transientHighSustain.getNextValue(),
                transientAuditionAttack.getNextValue(), transientAuditionSustain.getNextValue()
            };
            radiancefx::Transient::Weights weights {};
            for (std::size_t i = 0; i < weights.size(); ++i)
                weights[i] = transientModeWeights[i].getNextValue();
            if (std::abs(attack) > 0.000001f || std::abs(sustain) > 0.000001f
                || controls.auditionAttack > 0.0f || controls.auditionSustain > 0.0f
                || (weights[radiancefx::Transient::multiband] > 0.0f
                    && (std::abs(controls.highAttack) > 0.000001f || std::abs(controls.highSustain) > 0.000001f)))
                transient.process(wetL, wetR, right != nullptr, attack, sustain, controls, weights);
        }
        if (captureTransient)
            captureTransient = transientDisplayCapture.push(transientInputL, transientInputR, wetL, wetR);
        const float stereoInputL = wetL, stereoInputR = wetR;
        if (stereoActive)
        {
            const float width = stereoWidth.getNextValue();
            const float tuning = stereoTuning.getNextValue();
            const radiancefx::Stereo::Settings controls {
                stereoLowCutCoefficient.getNextValue(), stereoGuard.getNextValue(), stereoResponseCoefficient.getNextValue(),
                stereoFocusQ.getNextValue(), stereoDiffusion.getNextValue(), stereoSpread.getNextValue(), stereoTarget.getNextValue(),
                stereoDelay.getNextValue(), stereoLowWidth.getNextValue()
            };
            radiancefx::Stereo::Weights weights {};
            for (std::size_t i = 0; i < weights.size(); ++i)
                weights[i] = stereoModeWeights[i].getNextValue();
            if (std::abs(width) > 0.000001f || (weights[radiancefx::Stereo::dualBand] > 0.0f && std::abs(controls.lowWidth) > 0.000001f))
                stereo.process(wetL, wetR, width, tuning, controls, weights);
        }
        if (captureStereo)
            captureStereo = stereoDisplayCapture.push(stereoInputL, stereoInputR, wetL, wetR);
        if (phaseActive)
        {
            const radiancefx::Phase::Settings settings {
                phaseLevel.getNextValue(), phaseTuning.getNextValue(), phaseDamping.getNextValue(),
                phaseStages.getNextValue(), phaseColour.getNextValue(), phaseOffset.getNextValue(),
                phaseSpread.getNextValue(), phaseSpacing.getNextValue(),
                phaseGuardPole.getNextValue(), phaseGuardMix.getNextValue()
            };
            radiancefx::Phase::Weights weights {};
            for (std::size_t i = 0; i < weights.size(); ++i)
                weights[i] = phaseModeWeights[i].getNextValue();
            if (settings.amount > 0.000001f)
                phaseFx.process(wetL, wetR, right != nullptr, settings, weights);
        }
        radiancefx::quality::PathInput maxInput;
        maxInput.wet={wetL,wetR};maxInput.dry={dryL,dryR};
        maxInput.stereo=right!=nullptr;maxInput.measure=captureMaximize;
        if(maximizeActive)
        {
            maxInput.blend=maximizeLevel.getNextValue();
            const float baseDrive=maximizeDrive.getNextValue(), autoGain=maximizeAutoGain.getNextValue();
            maxInput.requestedDrive=juce::jlimit(0.25f,15.848932f,baseDrive*autoGain);
            const float transProtect=maximizeTransientProtect.getNextValue(),bassProtect=maximizeBassProtect.getNextValue();
            maxInput.drive=protectMaximize?maximizeProtection.process({wetL,wetR},maxInput.requestedDrive,transProtect,bassProtect):maxInput.requestedDrive;
            const float pump=maximizePump.getNextValue();
            maxInput.linkage=maximizeLink.getNextValue();
            maxInput.ceiling=maximizeCeiling.getNextValue();
            const float release=maximizeReleaseCoefficient.getNextValue();
            maxInput.settings={
                (std::min)(1.0f,release*(1.0f+(pump<0.0f?0.75f:3.0f)*pump)),maximizeHoldSamples.getNextValue(),maximizeKnee.getNextValue(),
                maximizeDensity.getNextValue(),maximizeResponse.getNextValue(),maximizeAdapt.getNextValue(),maximizeClipMix.getNextValue()
            };
            for(std::size_t i=0;i<maxInput.weights.size();++i)maxInput.weights[i]=maximizeModeWeights[i].getNextValue();
        }
        const float requestedDelta=maximizeDelta.getNextValue();
        const float requestedMix=mixValue.getNextValue();
        const float requestedGain=outputGainValue.getNextValue();
        const float requestedBypass=bypassValue.getNextValue();
        maxInput.final={gateGains[1],gateGains[2],requestedMix,requestedGain,requestedBypass,requestedDelta};
        const auto maxOutput=processMaximizePaths(maxInput);
        const auto maxLocalInput=maxOutput.localInput(),maxLocalOutput=maxOutput.localOutput();
        const float maximizeInputL=maxLocalInput.l,maximizeInputR=maxLocalInput.r;
        wetL=maxLocalOutput.l;wetR=maxLocalOutput.r;
        if (meterMaximize && maximizeLoudness.push(wetL, wetR, right != nullptr))
        {
            const auto loudness = maximizeLoudness.values();
            maximizeMomentary.store(loudness.momentary, std::memory_order_relaxed);
            maximizeShortTerm.store(loudness.shortTerm, std::memory_order_relaxed);
            maximizeIntegrated.store(loudness.integrated, std::memory_order_relaxed);
            if (autoMaximize)
                maximizeAutoGain.setTargetValue(maximizeLoudnessTarget.update(maximizeTargetLufs, loudness));
        }
        if (monitorMaximize && maximizeMonitor.push({maximizeInputL,maximizeInputR},{wetL,wetR},right!=nullptr))
        {
            const auto reading=maximizeMonitor.values();
            maximizeTruePeakReading.store(reading.truePeak,std::memory_order_relaxed);
            maximizeCrestReading.store(reading.crest,std::memory_order_relaxed);
            maximizeMatchReading.store(reading.match,std::memory_order_relaxed);
        }
        if(captureMaximize)
            captureMaximize=maximizeDisplayCapture.push(maximizeInputL,maximizeInputR,wetL,wetR,maxOutput.gainRatio());
        float match=1;
        if(matchMaximize||maximizeMonitor.fading())match=maximizeMonitor.nextGain(matchMaximize);
        const auto output=maxOutput.render(match);
        left[sample]=sanitiseSample(output.l,64.0f);
        if(right)right[sample]=sanitiseSample(output.r,64.0f);
    }
    // The analytical Phase graph follows effective sequenced controls while
    // visible. Publish only when needed, outside the sample loop.
    if (phaseDisplayEnabled.load(std::memory_order_relaxed) && load(modulePower[8]) >= 0.5f)
    {
        const std::array<float, 11> values { phaseLevel.getCurrentValue(), phaseTuning.getCurrentValue(),
            phaseDamping.getCurrentValue(), phaseStages.getCurrentValue(), phaseColour.getCurrentValue(),
            phaseOffset.getCurrentValue(), phaseSpread.getCurrentValue(), static_cast<float>(phaseMode),
            phaseSpacing.getCurrentValue(), phaseGuardPole.getCurrentValue(), phaseGuardMix.getCurrentValue() };
        phaseDisplayGeneration.fetch_add(1u, std::memory_order_acq_rel);
        for (std::size_t i = 0; i < values.size(); ++i)
            phaseDisplayValues[i].store(values[i], std::memory_order_relaxed);
        phaseDisplayGeneration.fetch_add(1u, std::memory_order_release);
    }
    // Publish one coherent display snapshot after the final audio sample.
    std::uint32_t displaySnapshot = static_cast<std::uint32_t>(gateActiveStep + 1) << 18;
    for (int bank = 0; bank < bankCount; ++bank)
        displaySnapshot |= static_cast<std::uint32_t>(displaySteps[static_cast<size_t>(bank)] + 1) << (6 * bank);
    sequencerDisplaySteps.store(displaySnapshot, std::memory_order_relaxed);
    if (exciteActive && !active(exciteLevel))
        exciter.reset();
    if (bassActive && (!active(bassLevel) || !active(bassLocalMix)))
        bass.reset();
    if (bassActive && (!active(bassLocalMix) || (!active(bassLevel) && !bassManagementActive())))
        bassManager.reset();
    if (airActive && !active(airLevel))
        air.reset();
    if (warmthActive && warmthLevel.getCurrentValue() <= 0.000001f && !warmthLevel.isSmoothing())
        warmth.reset();
    if (presenceActive && presenceLevel.getCurrentValue() <= 0.000001f && !presenceLevel.isSmoothing())
        presence.reset();
    if (spectralActive && spectralLevel.getCurrentValue() <= 0.000001f && !spectralLevel.isSmoothing())
        spectral.reset();
    if (transientActive && !transientNonNeutral())
        transient.reset();
    if (stereoActive && !stereoNonNeutral())
        stereo.reset();
    if (phaseActive && !active(phaseLevel))
        phaseFx.reset();
    if (kickActive && !active(kickBlend))
        kick.reset();
    if (kickToneActive && !active(kickToneBlend))
        kickTone.reset();
    if (kickEnhanceActive && !active(kickEnhanceBlend))
        kickEnhance.reset();
    if (drumsActive && !active(drumsBlend))
        drums.reset();
    if (maximizeActive && !active(maximizeLevel))
    {
        if(maximizePath)maximizePath->resetCore();
        if(pendingMaximizePath)pendingMaximizePath->resetCore();
    }
    lastQualityAudioMs.store(juce::Time::getMillisecondCounter(),std::memory_order_relaxed);
}

void RadianceAudioProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    const juce::ScopedLock lock(midiStateLock);
    auto state = parameters.copyState();
    state.setProperty("schemaVersion", stateSchemaVersion, nullptr);
    state.setProperty("instanceZoom", getInstanceZoom(), nullptr);
    state.setProperty("instanceEffectPage", getInstanceEffectPage(), nullptr);
    state.setProperty("instanceKickEnhancePage", getInstanceKickEnhancePage() ? 1 : 0, nullptr);
    state.setProperty("instanceBassManagePage", getInstanceBassManagePage() ? 1 : 0, nullptr);
    writeMidiMappingsToState(state);
    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destination);
}

void RadianceAudioProcessor::setStateInformation(const void* data, int size)
{
    const auto xml = getXmlFromBinary(data, size);
    if (xml == nullptr || ! xml->hasTagName("RadianceParameters"))
        return;
    auto state = juce::ValueTree::fromXml(*xml);
    // The state validator reconstructs the parameter tree.
    // Capture navigation separately and do not inject it into APVTS/presets.
    double effectPage = getInstanceEffectPage();
    double enhancePage = getInstanceKickEnhancePage() ? 1.0 : 0.0;
    const bool validEffectPage = dca::presetState::number(state.getProperty("instanceEffectPage"), effectPage)
        && std::floor(effectPage) == effectPage && effectPage >= 0.0
        && effectPage < static_cast<double>(modulePower.size());
    const bool validEnhancePage = dca::presetState::number(state.getProperty("instanceKickEnhancePage"), enhancePage)
        && (enhancePage == 0.0 || enhancePage == 1.0);
    double managePage=0.0;
    const bool validManagePage=dca::presetState::number(state.getProperty("instanceBassManagePage"),managePage)
        && (managePage==0.0 || managePage==1.0);
    if (validateAndPrepareState(state, true).failed())
        return;
    if (!validateSequencerTargetState(state)) return;
    const juce::ScopedLock lock(midiStateLock);
    restoreMidiMappingsFromState(state);
    setInstanceZoom(static_cast<int>(state.getProperty("instanceZoom", getInstanceZoom())));
    if (validEffectPage) setInstanceEffectPage(static_cast<int>(effectPage));
    if (validEnhancePage) setInstanceKickEnhancePage(enhancePage == 1.0);
    if (validManagePage) setInstanceBassManagePage(managePage == 1.0);
    stripInstanceProperties(state);
    setSavedParameterState(state);
    parameters.replaceState(state);
    for (int bank = 0; bank < radiancefx::sequencer::bankCount; ++bank)
    {
        selectedWaveforms[static_cast<size_t>(bank)] = juce::jlimit(-1, 13, static_cast<int>(state.getProperty("waveform" + juce::String(bank + 1), 4)));
        selectedUserSequences[static_cast<size_t>(bank)] = juce::File();
    }

}

juce::AudioProcessorEditor* RadianceAudioProcessor::createEditor()
{
    return new RadianceAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RadianceAudioProcessor();
}
