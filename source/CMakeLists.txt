cmake_minimum_required(VERSION 3.25)
project(Radiance VERSION 1.58.0 LANGUAGES C CXX)

set(JUCE_DIR "${CMAKE_CURRENT_LIST_DIR}/../../_Tools/JUCE/_9.0.4")
if(NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "JUCE 9.0.4 not found at: ${JUCE_DIR}")
endif()
add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")

juce_add_plugin(Radiance
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "sl23"
    BUNDLE_ID "com.sl23.radiance"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_AUTO_MANIFEST FALSE
    PLUGIN_MANUFACTURER_CODE sl23
    PLUGIN_CODE rad1
    FORMATS VST3
    VST3_CATEGORIES Fx
    PRODUCT_NAME "Radiance")

set(ARTWORK_SOURCES "${CMAKE_CURRENT_LIST_DIR}/../Resources/logo.png")
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../Resources/background.png")
    list(APPEND ARTWORK_SOURCES "${CMAKE_CURRENT_LIST_DIR}/../Resources/background.png")
    target_compile_definitions(Radiance PRIVATE DCA_HAS_BACKGROUND_PNG=1)
elseif(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../Resources/background.jpg")
    list(APPEND ARTWORK_SOURCES "${CMAKE_CURRENT_LIST_DIR}/../Resources/background.jpg")
    target_compile_definitions(Radiance PRIVATE DCA_HAS_BACKGROUND_JPG=1)
endif()
juce_add_binary_data(RadianceResources SOURCES ${ARTWORK_SOURCES})

juce_generate_juce_header(Radiance)
target_sources(Radiance PRIVATE
    PluginProcessor.cpp PluginProcessor.h PresetStateCompatibility.h RadianceIdleRender.h
    PluginEditor.cpp PluginEditor.h SortedChoiceAttachment.h MidiLearnIcon.h InterfaceStateLogic.h SharedHeaderLayout.h
    ThemePalette.h SharedThemeStore.h ThemeBackdrop.h ComponentThemeEditor.h
    RadianceSequencer.h RadianceExciter.h RadianceExciteQuality.h RadianceHarmonicFilters.h RadianceHarmonicResampler.h RadianceExciteSpectrum.h RadianceBass.h RadianceBassQuality.h RadianceAir.h RadianceAirQuality.h RadianceWarmth.h RadianceWarmthQuality.h RadiancePresence.h RadiancePresenceQuality.h RadianceSpectral.h RadianceTransient.h RadianceTransientDisplay.h RadianceKnobTravel.h RadianceCaptionLayout.h RadianceStereo.h RadianceStereoDisplay.h RadiancePhase.h RadiancePhasePlot.h RadianceMaximize.h RadianceMasteringDynamics.h RadianceMaximizeQuality.h RadianceMaximizeLive.h RadianceMaximizeRefinement.h RadianceLoudness.h RadianceMaximizeDisplay.h RadianceMaximizeMeterLayout.h RadianceKick.h RadianceKickQuality.h RadianceKickTone.h RadianceKickEnhance.h RadianceKickPitch.h RadianceDrums.h)
target_compile_features(Radiance PRIVATE cxx_std_17)
target_compile_definitions(Radiance PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Radiance PRIVATE juce::juce_audio_utils RadianceResources
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags
           juce::juce_recommended_lto_flags)
