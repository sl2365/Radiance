#pragma once
#include "RadianceCaptionLayout.h"
#include "RadianceMaximizeMeterLayout.h"
#include "SortedChoiceAttachment.h"

#include "PluginProcessor.h"
#include "CompactRadioStyle.h"
#include "ComponentThemeEditor.h"
#include <array>
#include <cmath>
#include <functional>

class RadianceAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                       public juce::DragAndDropContainer,
                                       private juce::Timer,
                                       private juce::ListBoxModel
{
public:
    explicit RadianceAudioProcessorEditor(RadianceAudioProcessor&);
    ~RadianceAudioProcessorEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    using SliderAttachment =
        juce::AudioProcessorValueTreeState::SliderAttachment;

    class DetentedSlider final : public juce::Slider
    {
    public:
        std::function<bool()> onSavedStateReset;
        std::function<void()> onInitReset;
        void setBipolarCentreDetent(double value, double radius)
        {
            centreDetent = value;
            detentRadius = juce::jmax(0.0, radius);
            centreDetentEnabled = true;
            getProperties().set("hasCentreDetent", true);
            getProperties().set("centreDetentValue", value);
        }
        double snapValue(double attemptedValue, DragMode dragMode) override
        {
            if (centreDetentEnabled && dragMode != notDragging
                && std::abs(attemptedValue - centreDetent) <= detentRadius)
                return centreDetent;
            return attemptedValue;
        }
        void mouseDown(const juce::MouseEvent& event) override
        {
            middleResetGesture = event.mods.isMiddleButtonDown();
            if (middleResetGesture)
            {
                if (isEnabled() && onInitReset != nullptr)
                    onInitReset();
                return;
            }
            // Latch precision for the gesture: changing the native drag
            // sensitivity halfway through an absolute drag would jump the value.
            if (normalDragSensitivity > 0)
                setMouseDragSensitivity(normalDragSensitivity);
            normalDragSensitivity = 0;
            if (event.mods.isLeftButtonDown() && event.mods.isShiftDown())
            {
                normalDragSensitivity = getMouseDragSensitivity();
                setMouseDragSensitivity(normalDragSensitivity * 5);
            }
            juce::Slider::mouseDown(event);
        }
        void mouseDrag(const juce::MouseEvent& event) override
        {
            if (! middleResetGesture)
                juce::Slider::mouseDrag(event);
        }
        void mouseUp(const juce::MouseEvent& event) override
        {
            if (middleResetGesture)
            {
                middleResetGesture = false;
                return;
            }
            juce::Slider::mouseUp(event);
            if (normalDragSensitivity > 0)
            {
                setMouseDragSensitivity(normalDragSensitivity);
                normalDragSensitivity = 0;
            }
        }
        void mouseWheelMove(const juce::MouseEvent& event,
                            const juce::MouseWheelDetails& wheel) override
        {
            // Keep JUCE's native parameter gestures, range mapping and minimum
            // discrete increment; scale only the wheel movement.
            auto adjusted = wheel;
            if (event.mods.isShiftDown())
            {
                adjusted.deltaX *= 0.2f;
                adjusted.deltaY *= 0.2f;
            }
            juce::Slider::mouseWheelMove(event, adjusted);
        }
        void mouseDoubleClick(const juce::MouseEvent& event) override
        {
            if (!event.mods.isLeftButtonDown() || middleResetGesture || event.mods.isMiddleButtonDown() || event.mods.isRightButtonDown())
                return;
            if (onSavedStateReset != nullptr)
            {
                if (onSavedStateReset())
                    return;
                if (onInitReset != nullptr)
                {
                    onInitReset();
                    return;
                }
            }
            juce::Slider::mouseDoubleClick(event);
        }
    private:
        double centreDetent = 0.0;
        double detentRadius = 0.0;
        bool centreDetentEnabled = false;
        bool middleResetGesture = false;
        int normalDragSensitivity = 0;
    };

    class SteppedComboBox final : public juce::ComboBox
    {
    public:
        void mouseWheelMove(const juce::MouseEvent&,
                            const juce::MouseWheelDetails& wheel) override
        {
            if (! isEnabled() || getNumItems() <= 0
                || std::abs(wheel.deltaY) < 0.0001f)
                return;
            const int direction = wheel.deltaY > 0.0f ? -1 : 1;
            const auto now = juce::Time::getMillisecondCounter();
            if (direction == lastWheelDirection
                && now - lastWheelTimeMs < 100u)
                return;
            lastWheelDirection = direction;
            lastWheelTimeMs = now;
            const int current = getSelectedItemIndex();
            const int next = current < 0
                ? (direction > 0 ? 0 : getNumItems() - 1)
                : juce::jlimit(0, getNumItems() - 1, current + direction);
            if (next != getSelectedItemIndex())
                setSelectedItemIndex(next, juce::sendNotificationSync);
        }
    private:
        juce::uint32 lastWheelTimeMs = 0;
        int lastWheelDirection = 0;
    };

    class PresetDisplayLabel final : public juce::Label
    {
    public:
        std::function<void(int)> onStep;
        std::function<void()> onShowMenu;
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseWheelMove(const juce::MouseEvent&,
                            const juce::MouseWheelDetails&) override;
    private:
        juce::uint32 lastWheelTimeMs = 0;
        int lastWheelDirection = 0;
    };

    class PresetListBox final : public juce::ListBox
    {
    public:
        using juce::ListBox::ListBox;
        std::function<bool(int)> onHorizontalStep;
        bool keyPressed(const juce::KeyPress& key) override
        {
            int direction = 0;
            if (key.getKeyCode() == juce::KeyPress::leftKey)
                direction = -1;
            else if (key.getKeyCode() == juce::KeyPress::rightKey)
                direction = 1;
            if (direction != 0 && onHorizontalStep != nullptr
                && onHorizontalStep(direction))
                return true;
            return juce::ListBox::keyPressed(key);
        }
    };

    class ParameterDragLabel final : public juce::Label
    {
    public:
        std::function<juce::String()> parameterIdProvider;
        bool dragHandleOnly = false;
        bool dragHandleRight = false;
        void setCaptionBounds(juce::Rectangle<int> bounds);
        radiancefx::captionLayout::Extents naturalInlineExtents(int minimumHalf = 0) const;
        void setTargetAppearance(bool assigned, juce::Colour accent);
        void refreshThemeColour();
        void paint(juce::Graphics&) override;
        void mouseDrag(const juce::MouseEvent&) override;
    private:
        int captionCentreX = -1;
        bool targetAssigned = false;
        juce::Colour targetAccent { 0xff34d6c6 };
    };

    struct Dial
    {
        DetentedSlider slider;
        ParameterDragLabel label;
        std::unique_ptr<SliderAttachment> attachment;
        juce::String help;
        juce::String helpTitle;
        juce::String parameterId;
        int sequencerChoice = 0;
        juce::RangedAudioParameter* animationParameter = nullptr;
    };

    class SequencerPanel;
    class MidiLearnOverlay;
    class FolderTreeItem;
    class LookAndFeel final : public juce::LookAndFeel_V4, public templateTheme::PaletteProvider
    {
    public:
        explicit LookAndFeel(bool compactPopupFont = false, bool zoomPopup = false);
        void setThemePalette(const templateTheme::Palette& palette);
        const templateTheme::Palette& getThemePalette() const noexcept override { return *componentPalette; }
        juce::Label* createSliderTextBox(juce::Slider&) override;
        void drawLabel(juce::Graphics&, juce::Label&) override;
        void drawComboBox(juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
        void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
        void drawComboBoxTextWhenNothingSelected(juce::Graphics&, juce::ComboBox&, juce::Label&) override;
        juce::Font getPopupMenuFont() override;
        void getIdealPopupMenuSectionHeaderSizeWithOptions(const juce::String&, int, int&, int&, const juce::PopupMenu::Options&) override;
        juce::Font getComboBoxFont(juce::ComboBox&) override;
        void drawRotarySlider(juce::Graphics&, int, int, int, int,
                              float, float, float, juce::Slider&) override;
        void drawLinearSlider(juce::Graphics&, int, int, int, int,
                              float, float, float,
                              juce::Slider::SliderStyle,
                              juce::Slider&) override;
        void drawToggleButton(juce::Graphics&, juce::ToggleButton&,
                              bool, bool) override;
        void drawPopupMenuItem(juce::Graphics&,
                               const juce::Rectangle<int>&,
                               bool, bool, bool, bool, bool,
                               const juce::String&, const juce::String&,
                               const juce::Drawable*,
                               const juce::Colour*) override;
        void drawPopupMenuBackground(juce::Graphics&, int, int) override;
        void drawPopupMenuSectionHeader(juce::Graphics&, const juce::Rectangle<int>&, const juce::String&) override;
        juce::PopupMenu::Options getOptionsForComboBoxPopupMenu(
            juce::ComboBox&, juce::Label&) override;
        void setPopupBorderColour(juce::Colour colour)
        {
            popupBorderColour = colour;
        }
        void setPopupBorderColourProvider(std::function<juce::Colour()> provider)
        {
            popupBorderColourProvider = std::move(provider);
        }
        juce::Colour getPopupBorderColour() const
        {
            return popupBorderColourProvider ? popupBorderColourProvider() : popupBorderColour;
        }
    private:
        templateTheme::Palette initialPalette = templateTheme::factoryPalette();
        const templateTheme::Palette* componentPalette = &initialPalette;
        juce::Colour popupBorderColour;
        std::function<juce::Colour()> popupBorderColourProvider;
        bool useCompactPopupFont = false;
        bool useZoomPopup = false;
    };

    RadianceAudioProcessor& processor;
    LookAndFeel lookAndFeel;
    LookAndFeel zoomLookAndFeel { false, true };
    juce::Component content;
    juce::ToggleButton componentThemeButton;
    std::unique_ptr<templateTheme::ComponentThemeEditor> componentThemeEditor;
    std::vector<std::unique_ptr<Dial>> dials;
    Dial* exciteDial = nullptr;
    Dial* exciteFocusDial = nullptr;
    Dial* exciteDriveDial = nullptr;
    Dial* exciteOrderDial = nullptr;
    Dial* exciteToneDial = nullptr;
    Dial* exciteDynamicsDial = nullptr;
    Dial* exciteBandFrequencyDial = nullptr;
    Dial* exciteBandwidthDial = nullptr;
    Dial* exciteSecondDial = nullptr;
    Dial* exciteThirdDial = nullptr;
    Dial* exciteFourthDial = nullptr;
    template<std::size_t Capacity, int Engine>
    class EngineSpectrumView final : public juce::Component
    {
    public:
        explicit EngineSpectrumView(RadianceAudioProcessor&);
        void refresh();
        void enablementChanged() override;
        std::optional<float> findKickFrequency() const noexcept;
        double getCaptureTimeMs() const noexcept { return lastSpectrumTimeMs; }
        void paint(juce::Graphics&) override;
        void visibilityChanged() override;
    private:
        RadianceAudioProcessor& processor;
        radiancefx::excitedisplay::FrameT<Capacity> frame;
        radiancefx::excitedisplay::AnalyserT<Capacity> analyser;
        radiancefx::excitedisplay::SpectrumT<Capacity> inputDb {}, addedDb {};
        std::size_t windowLength = Engine == 0 ? radiancefx::excitedisplay::size : Capacity;
        struct SpectrumColumn
        {
            std::size_t lo = 0, hi = 0;
            float fraction = 0.0f;
            int first = 0, last = 0;
        };
        std::vector<SpectrumColumn> spectrumColumns;
        std::size_t mappedWindowLength = 0;
        double mappedSampleRate = 0.0;

        double lastSpectrumTimeMs = 0.0;
        double sampleRate = 44100.0;
        int staleTicks = 10;
        bool live = false;
    };
    using ExciteSpectrumView = EngineSpectrumView<radiancefx::excitedisplay::bassCapacity, 0>;
    using BassSpectrumView = EngineSpectrumView<radiancefx::excitedisplay::bassCapacity, 1>;
    using AirSpectrumView = EngineSpectrumView<radiancefx::excitedisplay::size, 2>;
    using WarmthSpectrumView = EngineSpectrumView<radiancefx::excitedisplay::warmthCapacity, 3>;
    using PresenceSpectrumView = EngineSpectrumView<radiancefx::excitedisplay::presenceCapacity, 4>;
    using SpectralSpectrumView = EngineSpectrumView<radiancefx::excitedisplay::spectralCapacity, 5>;
    using KickSpectrumView = EngineSpectrumView<radiancefx::excitedisplay::bassCapacity, 6>;
    std::unique_ptr<ExciteSpectrumView> exciteSpectrum;
    std::unique_ptr<BassSpectrumView> bassSpectrum;
    std::unique_ptr<AirSpectrumView> airSpectrum;
    std::unique_ptr<WarmthSpectrumView> warmthSpectrum;
    std::unique_ptr<PresenceSpectrumView> presenceSpectrum;
    std::unique_ptr<SpectralSpectrumView> spectralSpectrum;
    std::unique_ptr<KickSpectrumView> kickSpectrum;
    Dial* kickFrequencyDial = nullptr;
    Dial* kickSubDial = nullptr;
    Dial* kickTailDial = nullptr;
    Dial* kickDeboomDial = nullptr;
    Dial* kickThumpDial = nullptr;
    Dial* kickClickDial = nullptr;
    Dial* kickLowCutDial = nullptr;
    Dial* kickLowDial = nullptr;
    Dial* kickMidDial = nullptr;
    Dial* kickAirDial = nullptr;
    Dial* kickDepthDial = nullptr;
    Dial* kickHeatDial = nullptr;
    Dial* kickPressureDial = nullptr;
    Dial* kickCompDial = nullptr;
    Dial* kickPunchDial = nullptr;
    Dial* kickClipDial = nullptr;
    Dial* kickWidthDial = nullptr;
    Dial* kickMixDial = nullptr;
    bool kickEnhancePage = false;
    class KickPageRail final : public juce::Component
    {
    public:
        void paint(juce::Graphics&) override;
    };
    KickPageRail kickPageRail;
    std::array<juce::ToggleButton, 2> kickPageRadios;
    juce::ToggleButton kickFindButton;
    juce::Label kickPageLabel, kickToneLabel, kickNoteLabel;
    juce::Label kickOversamplingLabel;
    std::array<juce::ToggleButton, 3> kickOversamplingRadios;
    std::unique_ptr<juce::ParameterAttachment> kickOversamplingAttachment;
    double kickFindDeadline = 0.0, kickFindLastFrame = -1.0, kickFindCandidateTime = 0.0;
    float kickFindCandidate = 0.0f;
    float kickLastDisplayFrequency = -1.0f;
    void refreshKickFind();
    void setKickFindStatus(bool searching, bool failed = false);

    class TransientEnvelopeView final : public juce::Component
    {
    public:
        explicit TransientEnvelopeView(RadianceAudioProcessor&, bool drums = false);
        void refresh();
        void enablementChanged() override;
        void paint(juce::Graphics&) override;
        void visibilityChanged() override;
    private:
        RadianceAudioProcessor& processor;
        const bool drumsView;
        radiancefx::transientdisplay::Frame frame;
        int staleTicks = 0;
        bool live = false;
    };
    std::unique_ptr<TransientEnvelopeView> transientEnvelope, drumsEnvelope;
    Dial* drumsPunchDial = nullptr;
    Dial* drumsBodyDial = nullptr;
    Dial* drumsSnapDial = nullptr;
    Dial* drumsSizzleDial = nullptr;
    Dial* drumsRoomDial = nullptr;
    Dial* drumsMixDial = nullptr;
    Dial* drumsAttackDial = nullptr;
    Dial* drumsReleaseDial = nullptr;
    Dial* drumsSensitivityDial = nullptr;
    Dial* bassAmountDial = nullptr;
    Dial* bassFrequencyDial = nullptr;
    Dial* bassShapeDial = nullptr;
    Dial* bassLowCutDial = nullptr;
    Dial* bassDynamicsDial = nullptr;
    Dial* bassResponseDial = nullptr;
    Dial* bassHarmonicDial = nullptr;
    Dial* bassSubBlendDial = nullptr;
    Dial* bassBodyDial = nullptr;
    Dial* bassDriveDial = nullptr;
    Dial* bassSoftenDial = nullptr;
    Dial* bassMixDial = nullptr;
    Dial* bassCrossDial = nullptr;
    Dial* bassCompDial = nullptr;
    Dial* bassShelfDial = nullptr;
    Dial* bassClarityDial = nullptr;
    bool bassManagePage = false;
    KickPageRail bassPageRail;
    juce::Label bassPageLabel;
    std::array<juce::ToggleButton,2> bassPageRadios;
    std::array<juce::ToggleButton,4> bassManagementButtons;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>,4> bassManagementAttachments;
    Dial* airAmountDial = nullptr;
    Dial* airFrequencyDial = nullptr;
    Dial* airShapeDial = nullptr;
    Dial* airToneDial = nullptr;
    Dial* airDynamicsDial = nullptr;
    Dial* airResponseDial = nullptr;
    Dial* airHarmonicDial = nullptr;
    Dial* airGuardDial = nullptr;
    Dial* warmthAmountDial = nullptr;
    Dial* warmthFrequencyDial = nullptr;
    Dial* warmthDriveDial = nullptr;
    Dial* warmthShapeDial = nullptr;
    Dial* warmthToneDial = nullptr;
    Dial* warmthDynamicsDial = nullptr;
    Dial* warmthCompDial = nullptr;
    Dial* warmthBiasDial = nullptr;
    Dial* warmthBodyDial = nullptr;
    SteppedComboBox warmthModeBox;
    juce::Label warmthModeLabel;
    std::unique_ptr<dca::SortedChoiceAttachment> warmthModeAttachment;
    juce::Label warmthOversamplingLabel;
    std::array<juce::ToggleButton, 3> warmthOversamplingRadios;
    std::unique_ptr<juce::ParameterAttachment> warmthOversamplingAttachment;
    Dial* presenceAmountDial = nullptr;
    Dial* presenceFrequencyDial = nullptr;
    Dial* presenceShapeDial = nullptr;
    Dial* presenceToneDial = nullptr;
    Dial* presenceDynamicsDial = nullptr;
    Dial* presenceResponseDial = nullptr;
    Dial* presenceAttackDial = nullptr;
    Dial* presenceMaskDial = nullptr;
    Dial* presenceGuardDial = nullptr;
    Dial* presenceHarmonicDial = nullptr;
    SteppedComboBox presenceModeBox;
    juce::Label presenceModeLabel;
    std::unique_ptr<dca::SortedChoiceAttachment> presenceModeAttachment;
    juce::Label presenceOversamplingLabel;
    std::array<juce::ToggleButton, 3> presenceOversamplingRadios;
    std::unique_ptr<juce::ParameterAttachment> presenceOversamplingAttachment;
    Dial* spectralAmountDial = nullptr;
    Dial* spectralResponseDial = nullptr;
    Dial* spectralTiltDial = nullptr;
    Dial* spectralFocusDial = nullptr;
    Dial* spectralWidthDial = nullptr;
    Dial* spectralRangeDial = nullptr;
    Dial* spectralLiftDial = nullptr;
    Dial* spectralCutDial = nullptr;
    Dial* spectralAttackDial = nullptr;
    Dial* spectralSensitivityDial = nullptr;
    Dial* spectralDynamicAttackDial = nullptr;
    Dial* spectralSustainDial = nullptr;
    Dial* spectralBoostFloorDial = nullptr;
    SteppedComboBox spectralModeBox;
    juce::Label spectralModeLabel;
    std::unique_ptr<dca::SortedChoiceAttachment> spectralModeAttachment;
    Dial* transientAttackDial = nullptr;
    Dial* transientSustainDial = nullptr;
    Dial* transientSensitivityDial = nullptr;
    Dial* transientAttackTimeDial = nullptr;
    Dial* transientSustainTimeDial = nullptr;
    Dial* transientSoftnessDial = nullptr;
    Dial* transientDetectorFrequencyDial = nullptr;
    Dial* transientDecayTimeDial = nullptr;
    Dial* transientBodyWeightDial = nullptr;
    Dial* transientHighAttackDial = nullptr;
    Dial* transientHighSustainDial = nullptr;
    SteppedComboBox transientAuditionBox;
    juce::Label transientAuditionLabel;
    std::unique_ptr<dca::SortedChoiceAttachment> transientAuditionAttachment;
    SteppedComboBox transientModeBox;
    juce::Label transientModeLabel;
    std::unique_ptr<dca::SortedChoiceAttachment> transientModeAttachment;
    Dial* stereoWidthDial = nullptr;
    Dial* stereoFrequencyDial = nullptr;
    Dial* stereoLowCutDial = nullptr;
    Dial* stereoGuardDial = nullptr;
    Dial* stereoResponseDial = nullptr;
    Dial* stereoFocusQDial = nullptr;
    Dial* stereoDiffusionDial = nullptr;
    Dial* stereoSpreadDial = nullptr;
    Dial* stereoTargetDial = nullptr;
    Dial* stereoDelayDial = nullptr;
    Dial* stereoLowWidthDial = nullptr;
    class StereoScopeView final : public juce::Component
    {
    public:
        explicit StereoScopeView(RadianceAudioProcessor&);
        void refresh();
        void enablementChanged() override;
        void paint(juce::Graphics&) override;
        void visibilityChanged() override;
    private:
        RadianceAudioProcessor& processor;
        radiancefx::stereodisplay::Frame frame;
        int staleTicks = 0;
        bool live = false;
    };
    std::unique_ptr<StereoScopeView> stereoScope;
    SteppedComboBox stereoModeBox;
    juce::Label stereoModeLabel;
    std::unique_ptr<dca::SortedChoiceAttachment> stereoModeAttachment;
    Dial* phaseAmountDial = nullptr;
    Dial* phaseFrequencyDial = nullptr;
    Dial* phaseQDial = nullptr;
    Dial* phaseStagesDial = nullptr;
    Dial* phaseColourDial = nullptr;
    Dial* phaseOffsetDial = nullptr;
    Dial* phaseSpreadDial = nullptr;
    Dial* phaseSpacingDial = nullptr;
    Dial* phaseLowCutDial = nullptr;
    class PhaseResponseView final : public juce::Component
    {
    public:
        explicit PhaseResponseView(RadianceAudioProcessor&);
        void refresh();
        void enablementChanged() override;
        void paint(juce::Graphics&) override;
    private:
        RadianceAudioProcessor& processor;
        std::array<float, 11> lastValues {};
        double sampleRate = 44100.0;
        bool first = true, showingLiveResponse = false;
        std::uint32_t lastGeneration = 0;
        int staleTicks = 30;
    };
    std::unique_ptr<PhaseResponseView> phaseResponse;
    SteppedComboBox phaseModeBox;
    juce::Label phaseModeLabel;
    std::unique_ptr<dca::SortedChoiceAttachment> phaseModeAttachment;
    Dial* maximizeAmountDial = nullptr;
    Dial* maximizeCeilingDial = nullptr;
    Dial* maximizeReleaseDial = nullptr;
    Dial* maximizeHoldDial = nullptr;
    Dial* maximizeKneeDial = nullptr;
    Dial* maximizeDensityDial = nullptr;
    Dial* maximizeResponseDial = nullptr;
    Dial* maximizeAdaptDial = nullptr;
    Dial* maximizeClipMixDial = nullptr;
    Dial* maximizePumpDial = nullptr;
    Dial* maximizeLinkDial = nullptr;
    Dial* maximizeTargetDial = nullptr;
    Dial* maximizeTransientProtectDial = nullptr;
    Dial* maximizeBassProtectDial = nullptr;
    juce::ToggleButton maximizeDeltaButton, maximizeTruePeakButton;
    class MaximizeMeterView final : public juce::Component
    {
    public:
        explicit MaximizeMeterView(RadianceAudioProcessor&);
        void mouseDown(const juce::MouseEvent&) override;
        void refresh();
        void resized() override;
        void enablementChanged() override;
        void paint(juce::Graphics&) override;
        void visibilityChanged() override;
    private:
        radiancefx::maximizemeterlayout::Layout meterLayout() const;
        radiancefx::maximizemeterlayout::Layout displayLayout;
        RadianceAudioProcessor& processor;
        radiancefx::maximizedisplay::Frame frame;
        juce::ToggleButton matchButton;
        int staleTicks = 0;
        bool live = false;
    };
    std::unique_ptr<MaximizeMeterView> maximizeMeter;
    SteppedComboBox maximizeLookBox, maximizeOversamplingBox;
    juce::Label maximizeLookLabel, maximizeOversamplingLabel;
    std::unique_ptr<dca::SortedChoiceAttachment> maximizeLookAttachment, maximizeOversamplingAttachment;
    std::unique_ptr<juce::ParameterAttachment> maximizeTruePeakAttachment;
    SteppedComboBox maximizeModeBox;
    juce::Label maximizeModeLabel;
    std::unique_ptr<dca::SortedChoiceAttachment> maximizeModeAttachment;
    SteppedComboBox airModeBox;
    juce::Label airModeLabel;
    std::unique_ptr<dca::SortedChoiceAttachment> airModeAttachment;
    juce::Label airOversamplingLabel;
    std::array<juce::ToggleButton, 3> airOversamplingRadios;
    std::unique_ptr<juce::ParameterAttachment> airOversamplingAttachment;
    SteppedComboBox bassModeBox, bassOversamplingBox;
    juce::Label bassModeLabel, bassOversamplingLabel;
    std::unique_ptr<dca::SortedChoiceAttachment> bassModeAttachment, bassOversamplingAttachment;
    void updateEngineControlVisibility();
    void updateDisplayActivity();
    SteppedComboBox exciteModeBox, exciteOversamplingBox;
    juce::Label exciteModeLabel, exciteOversamplingLabel;
    std::unique_ptr<dca::SortedChoiceAttachment> exciteModeAttachment, exciteOversamplingAttachment;
    Dial* mixDial = nullptr;
    Dial* outputDial = nullptr;
    Dial* themeDial = nullptr;
    Dial* browserMixDial = nullptr;
    std::unique_ptr<juce::Drawable> logoDrawable;
    juce::Rectangle<float> logoVisibleFraction { 0.0f, 0.0f, 1.0f, 1.0f };
    juce::Image backgroundImage;
    juce::Label versionLabel;
    juce::Label logoHitArea;
    static constexpr std::size_t moduleCount = 12;
    std::array<juce::ToggleButton, moduleCount> moduleSelectors;
    std::array<juce::ToggleButton, moduleCount> modulePowerButtons;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, moduleCount> modulePowerAttachments;
    std::size_t selectedModule = 0;
    void selectModule(std::size_t);
    // Keep the larger paint bounds for the glow, but only the visible power
    // circle is interactive. Use the same diameter property as the renderer.
    class BypassToggle final : public juce::ToggleButton
    {
    public:
        bool hitTest(int x, int y) override
        {
            if (!juce::ToggleButton::hitTest(x, y))
                return false;
            const auto centre = getLocalBounds().toFloat().getCentre();
            const float radius = 0.5f * static_cast<float>(
                getProperties().getWithDefault("ledDiameter", 24.0f));
            const float dx = static_cast<float>(x) - centre.x;
            const float dy = static_cast<float>(y) - centre.y;
            return dx * dx + dy * dy <= radius * radius;
        }
    };
    BypassToggle bypassButton;
    std::unique_ptr<juce::ParameterAttachment> bypassAttachment;
    juce::ToggleButton mixLockButton;
    juce::ToggleButton presetBrowserButton;
    juce::ToggleButton previousPresetButton;
    juce::ToggleButton nextPresetButton;
    PresetDisplayLabel currentPresetLabel;
    juce::TreeView presetFolderTree;
    PresetListBox presetList { "Preset list", this };
    juce::Label presetFolderLabel;
    juce::Label presetListLabel;
    juce::ToggleButton presetSaveButton;
    juce::ToggleButton presetSaveAsButton;
    juce::ToggleButton presetOpenFolderButton;
    juce::ToggleButton midiLearnButton;
    juce::ToggleButton randomButton { "!!!" };
    juce::ToggleButton sequencerButton { "SEQ" };
    juce::ToggleButton sequencerPowerButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> sequencerPowerAttachment;
    std::array<std::unique_ptr<SequencerPanel>, radiancefx::sequencer::bankCount> sequencerPanels;
    SequencerPanel* sequencerPanel = nullptr;
    std::unique_ptr<MidiLearnOverlay> midiLearnOverlay;
    void setMidiLearnOpen(bool);
    std::unique_ptr<FolderTreeItem> presetFolderRoot;
    std::unique_ptr<juce::FileChooser> presetFileChooser;
    std::unique_ptr<juce::AlertWindow> presetFolderNameWindow;
    std::unique_ptr<juce::AlertWindow> presetOverwriteWindow;
    std::unique_ptr<juce::AlertWindow> presetDeleteWindow;
    juce::Array<juce::File> visiblePresetFiles;
    juce::File selectedPresetFolder;
    juce::File currentPresetFile;
    juce::File copiedPresetFile;
    juce::StringArray favouritePresetPaths;
    juce::Label information;

    static constexpr int designWidth = 926;
    static constexpr int collapsedDesignHeight = 276;
    static constexpr int expandedDesignHeight = 530;
    int activeDesignHeight() const noexcept
    {
        return sequencerOpen ? expandedDesignHeight : collapsedDesignHeight;
    }

    Dial* addDial(const char*, const char*, const char*,
                  bool attachToParameter = true);
    bool restoreDialFromSavedState(Dial&);
    void updateContextSensitiveHelp();
    juce::Colour themeAccent() const;
    juce::Colour colourBarColour() const;
    void refreshComponentTheme();
    void paintPanelSurround(juce::Graphics&, juce::Rectangle<float>, float globalY) const;
    void setPresetBrowserOpen(bool);
    void updatePresetBrowserVisibility();
    void rebuildPresetFolderTree();
    void selectPresetFolder(const juce::File&);
    void selectFavouritePresets();
    void refreshPresetList();
    void updatePresetNavigationDisplay();
    void setSequencerOpen(bool);
    void showZoomMenu();
    void setZoomPercent(int);
    void updateZoomLimits();
    void updateSequencerTargetHighlights();
    void updateAnimatedParameterDisplays();
    void randomiseEffectParameters();
    bool handlePresetCursorKey(int direction);
    void stepPreset(int direction);
    void showPresetQuickMenu();
    void loadPresetFile(const juce::File&);
    void loadPresetAtBrowserCell(int row, int column);
    void showPresetContextMenu(const juce::File&, juce::Point<int>);
    void confirmDeletePreset(const juce::File&);
    void showPresetFolderContextMenu(const juce::File&, bool,
                                     juce::Point<int>);
    void copyPreset(const juce::File&);
    void pastePresetIntoFolder(const juce::File&);
    void showCreatePresetFolderDialog(const juce::File&);
    void confirmDeletePresetFolder(const juce::File&);
    juce::Array<juce::File> favouritePresetFiles() const;
    juce::Array<juce::File> navigationPresetFiles() const;
    bool isPresetFavourite(const juce::File&) const;
    void togglePresetFavourite(const juce::File&);
    void loadFavouritePresets();
    void saveFavouritePresets() const;
    void saveCurrentPreset();
    void requestPresetSave(const juce::File&, bool saveAs);
    void writePresetFile(const juce::File&, bool saveAs, bool overwriteConfirmed);
    void showPresetSaveAs();
    int getNumRows() override;
    void paintListBoxItem(int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked(int, const juce::MouseEvent&) override;
    void returnKeyPressed(int) override;
    void selectedRowsChanged(int) override;
    void timerCallback() override;
    void saveInterfaceSettings() const;

    bool zoomReady = false, zoomMenuOpen = false, closingEditor = false;
    bool presetChooserActive = false;
    int observedEditorWidth = designWidth;
    std::uint64_t observedThemeRevision = 0;
    int stableSettingsTicks = 0;
    bool settingsDirty = false;
    bool restoringLockedMix = false;
    double lockedMixValue = 35.0;
    bool presetBrowserOpen = false;
    bool favouritesViewSelected = false;
    bool sequencerOpen = false;
    bool previousPresetKeyDown = false;
    bool nextPresetKeyDown = false;
    int selectedPresetBrowserColumn = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RadianceAudioProcessorEditor)
};
