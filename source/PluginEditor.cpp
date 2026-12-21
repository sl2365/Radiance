#include "PluginEditor.h"
#include "RadianceKickPitch.h"
#include "RadiancePhasePlot.h"
#include "ThemeBackdrop.h"
#include "MidiLearnIcon.h"
#include "CompactRadioStyle.h"
#include "SharedHeaderLayout.h"
#include "RadianceKnobTravel.h"
#include "RadianceCaptionLayout.h"
#include <BinaryData.h>
#include <algorithm>
#include <cmath>

namespace
{
const juce::Colour knobTrackColour(0xff343940);
const juce::Colour knobBodyColour(0xff2b3036);
const juce::Colour knobLabelColour(0xff8d949e);
const juce::Colour knobValueColour(knobLabelColour.brighter(0.18f));
const juce::Colour controlAccentColour(0xff65cbb9);
const juce::Colour knobIndicatorColour(0xffd2b84f);
const juce::Colour bipolarLedColour(0xffd96b72);
const juce::Colour unipolarNegativeLedColour(0xff8f68cf);
const juce::Colour powerLedColour(0xff82d16a);
const juce::Colour presetAccentColour(0xff72b9a9);
// One disabled text shade for all sequencer captions and values, including
// JUCE's internal slider/combobox labels. Keep geometry opacity separate.
constexpr float sequencerDisabledOpacity = 0.48f;
bool sequencerDimmed(juce::Component& component)
{
    for (auto* current = &component; current != nullptr; current = current->getParentComponent())
        if (static_cast<bool>(current->getProperties().getWithDefault("sequencerDimmed", false)))
            return true;
    return false;
}
juce::Colour sequencerDisabledText(juce::Component& component)
{
    const auto& palette = templateTheme::getPalette(component.getLookAndFeel());
    return templateTheme::colour(palette, templateTheme::sequencerPanelBackground).interpolatedWith(
        templateTheme::colour(palette, templateTheme::text), sequencerDisabledOpacity);
}
struct ScopedSequencerGraphicsDim
{
    juce::Graphics& graphics;
    bool dim;
    ScopedSequencerGraphicsDim(juce::Graphics& g, juce::Component& component)
        : graphics(g), dim(sequencerDimmed(component))
    { if (dim) graphics.beginTransparencyLayer(sequencerDisabledOpacity); }
    ~ScopedSequencerGraphicsDim() { if (dim) graphics.endTransparencyLayer(); }
};
constexpr auto presetFileExtension = ".radpreset";
constexpr auto sequencerTargetDragPrefix = "radiance-sequencer-target:";

juce::String parameterHelp(const juce::String& title,
                           const juce::String& description)
{
    // Use a single line where possible; let the existing two-line fitted
    // label handle longer descriptions. Normalize embedded line breaks.
    return title.toUpperCase() + " | "
        + description.replaceCharacters("\r\n", "  ").trim();
}

// The help strip uses the control's full local name, not its abbreviated
// caption or the globally qualified host/automation parameter name.
juce::String dialHelpTitle(const juce::String& id, const juce::String& caption,
                           juce::String hostName)
{
    for (const auto* module : { "Excite", "Bass", "Air", "Warmth", "Presence",
                               "Spectral", "Transient", "Stereo", "Phase",
                               "Maximize", "Kick", "Drums" })
    {
        const auto prefix = juce::String(module);
        if (id.startsWithIgnoreCase(prefix) && hostName.startsWithIgnoreCase(prefix + " "))
        {
            hostName = hostName.substring(prefix.length() + 1).trim();
            break;
        }
    }
    if (id == "kickComp") return "Compression";
    if (id == "maximizeAdapt") return "Adaptation";
    return hostName.isNotEmpty() ? hostName : caption;
}

// Resolve an owning rotary/dropdown before a JUCE value editor or internal
// selected-item label. Unnamed components never supply a generic help title.
juce::String controlHelp(juce::Component* source, const juce::Component* stop)
{
    const auto helpFor = [](juce::Component& component) -> juce::String
    {
        const auto title = component.getName().trim();
        if (title.isEmpty()) return {};
        if (auto* client = dynamic_cast<juce::TooltipClient*>(&component))
        {
            const auto description = client->getTooltip().trim();
            if (description.isNotEmpty()) return parameterHelp(title, description);
        }
        return {};
    };
    for (auto* component = source; component != nullptr && component != stop;
         component = component->getParentComponent())
        if (dynamic_cast<juce::Slider*>(component) != nullptr
            || dynamic_cast<juce::ComboBox*>(component) != nullptr)
            return helpFor(*component);
    for (auto* component = source; component != nullptr && component != stop;
         component = component->getParentComponent())
    {
        const auto help = helpFor(*component);
        if (help.isNotEmpty()) return help;
    }
    return {};
}

juce::Array<juce::File> presetFilesInFolder(const juce::File& folder)
{
    juce::Array<juce::File> files;
    if (! folder.isDirectory())
        return files;

    folder.findChildFiles(files, juce::File::findFiles, false);
    files.removeIf([](const juce::File& file)
    {
        return ! file.hasFileExtension(presetFileExtension);
    });
    std::sort(files.begin(), files.end(),
              [](const juce::File& first, const juce::File& second)
              {
                  return first.getFileNameWithoutExtension().compareNatural(
                             second.getFileNameWithoutExtension(), true) < 0;
              });
    return files;
}

juce::Path makeStarPath(juce::Rectangle<float> bounds)
{
    juce::Path path;
    const auto centre = bounds.getCentre();
    const float outerRadius = 0.5f * juce::jmin(bounds.getWidth(),
                                                bounds.getHeight());
    const float innerRadius = outerRadius * 0.43f;
    for (int point = 0; point < 10; ++point)
    {
        const float radius = (point % 2 == 0) ? outerRadius : innerRadius;
        const float angle = -juce::MathConstants<float>::halfPi
            + static_cast<float>(point)
                * juce::MathConstants<float>::pi / 5.0f;
        const juce::Point<float> position(
            centre.x + std::cos(angle) * radius,
            centre.y + std::sin(angle) * radius);
        if (point == 0)
            path.startNewSubPath(position);
        else
            path.lineTo(position);
    }
    path.closeSubPath();
    return path;
}

struct InterfaceSettings
{
    bool sequencerOpen = false;
    bool sequencerAnimate = false;
};

InterfaceSettings loadInterfaceSettings()
{
    InterfaceSettings settings;
    const auto file = RadianceAudioProcessor::getSettingsDirectory()
        .getChildFile("Settings.ini");
    if (! file.existsAsFile())
        return settings;

    juce::StringArray lines;
    lines.addLines(file.loadFileAsString());
    bool inGuiSection = false;
    for (auto line : lines)
    {
        line = line.trim();
        if (line.startsWithChar('['))
        {
            inGuiSection = line.equalsIgnoreCase("[GUI]");
            continue;
        }
        if (! inGuiSection)
            continue;

        const int separator = line.indexOfChar('=');
        if (separator <= 0)
            continue;
        const auto key = line.substring(0, separator).trim();
        const auto value = line.substring(separator + 1).trim();
        if (key.equalsIgnoreCase("SequencerOpen"))
            settings.sequencerOpen = value.getIntValue() != 0;
        else if (key.equalsIgnoreCase("SequencerAnimate"))
            settings.sequencerAnimate = value.getIntValue() != 0;
    }
    return settings;
}

class PresetPopupList final : public juce::PopupMenu::CustomComponent,
                              private juce::ListBoxModel
{
public:
    PresetPopupList(juce::Array<juce::File> filesToUse,
                    const juce::File& currentFile,
                    const templateTheme::Palette& paletteToUse,
                    std::function<void(const juce::File&)> selectionCallback)
        : juce::PopupMenu::CustomComponent(false),
          files(std::move(filesToUse)),
          palette(paletteToUse),
          onSelected(std::move(selectionCallback)),
          list("Preset quick list", this)
    {
        list.setRowHeight(rowHeight);
        list.setColour(juce::ListBox::backgroundColourId,
                       templateTheme::colour(palette,templateTheme::menuBackground));
        list.setColour(juce::ListBox::outlineColourId,
                       juce::Colours::transparentBlack);
        list.setOutlineThickness(0);
        addAndMakeVisible(list);
        list.updateContent();

        const int currentRow = files.indexOf(currentFile);
        if (currentRow >= 0)
        {
            list.selectRow(currentRow, false, false);
            rowToReveal = currentRow;
        }
    }

    void getIdealSize(int& idealWidth, int& idealHeight) override
    {
        idealWidth = 224;
        idealHeight = juce::jmax(1, juce::jmin(maximumVisibleRows,
                                               files.size())) * rowHeight + 4;
    }

    void resized() override
    {
        // Leave the same two-pixel frame visible as the Mode and Type menus.
        list.setBounds(getLocalBounds().reduced(2));
        if (rowToReveal >= 0)
        {
            list.scrollToEnsureRowIsOnscreen(rowToReveal);
            rowToReveal = -1;
        }
    }

private:
    int getNumRows() override
    {
        return files.size();
    }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height,
                          bool rowIsSelected) override
    {
        if (! juce::isPositiveAndBelow(row, files.size()))
            return;

        if (rowIsSelected)
        {
            g.setColour(templateTheme::mapColour(palette, juce::Colour(0xff2a3037)));
            g.fillRoundedRectangle(3.0f, 1.0f,
                                   static_cast<float>(width - 6),
                                   static_cast<float>(height - 2), 2.0f);
        }

        g.setColour(rowIsSelected
            ? templateTheme::mapColour(palette, knobIndicatorColour).brighter(0.28f)
            : templateTheme::mapColour(palette, knobValueColour));
        g.setFont(getLookAndFeel().getPopupMenuFont());
        g.drawFittedText(files.getReference(row).getFileNameWithoutExtension(),
                         8, 0, juce::jmax(0, width - 16), height,
                         juce::Justification::centredLeft, 1, 1.0f);
    }

    void listBoxItemClicked(int row, const juce::MouseEvent&) override
    {
        chooseRow(row);
    }

    void returnKeyPressed(int row) override
    {
        chooseRow(row);
    }

    void chooseRow(int row)
    {
        if (! juce::isPositiveAndBelow(row, files.size()))
            return;

        if (onSelected)
            onSelected(files.getReference(row));
        triggerMenuItem();
    }

    static constexpr int rowHeight = 20;
    static constexpr int maximumVisibleRows = 20;
    juce::Array<juce::File> files;
    const templateTheme::Palette& palette;
    std::function<void(const juce::File&)> onSelected;
    juce::ListBox list;
    int rowToReveal = -1;
};
}

class RadianceAudioProcessorEditor::FolderTreeItem final
    : public juce::TreeViewItem
{
public:
    FolderTreeItem(juce::File directoryToUse,
                   std::function<void(const juce::File&, bool)>
                       selectionCallback,
                   std::function<void(const juce::File&, bool,
                                      juce::Point<int>)> contextCallback,
                   bool favouriteItem = false,
                   int depth = 0)
        : directory(std::move(directoryToUse)),
          onSelected(std::move(selectionCallback)),
          onContext(std::move(contextCallback)),
          isFavouriteItem(favouriteItem)
    {
        if (isFavouriteItem || depth >= 32)
            return;

        if (depth == 0)
            addSubItem(new FolderTreeItem(
                directory, onSelected, onContext, true, depth + 1));

        juce::Array<juce::File> childDirectories;
        directory.findChildFiles(childDirectories, juce::File::findDirectories,
                                 false);
        std::sort(childDirectories.begin(), childDirectories.end(),
                  [](const juce::File& first, const juce::File& second)
                  {
                      return first.getFileName().compareNatural(
                                 second.getFileName(), true) < 0;
                  });
        for (const auto& child : childDirectories)
            if (! child.isSymbolicLink())
                addSubItem(new FolderTreeItem(
                    child, onSelected, onContext, false, depth + 1));
    }

    bool mightContainSubItems() override
    {
        return getNumSubItems() > 0;
    }

    juce::String getUniqueName() const override
    {
        return isFavouriteItem
            ? directory.getFullPathName() + "::Favourites"
            : directory.getFullPathName();
    }

    int getItemHeight() const override
    {
        return 22;
    }

    void paintItem(juce::Graphics& g, int width, int height) override
    {
        if (isSelected())
        {
            g.setColour(templateTheme::ink(*this, presetAccentColour).withAlpha(0.30f));
            g.fillRoundedRectangle(0.0f, 1.0f, static_cast<float>(width),
                                   static_cast<float>(height - 2), 3.0f);
        }

        if (isFavouriteItem)
        {
            g.setColour(isSelected() ? templateTheme::ink(*this, knobIndicatorColour)
                                     : templateTheme::ink(*this, knobLabelColour).brighter(0.12f));
            g.fillPath(makeStarPath({ 2.0f,
                static_cast<float>(height) * 0.5f - 6.0f,
                12.0f, 12.0f }));
        }
        else
        {
            const auto folderBounds = juce::Rectangle<float>(
                2.0f, static_cast<float>(height) * 0.5f - 5.0f,
                13.0f, 10.0f);
            g.setColour(isSelected() ? templateTheme::ink(*this, knobIndicatorColour)
                                     : templateTheme::ink(*this, knobLabelColour).brighter(0.12f));
            g.fillRoundedRectangle(folderBounds, 1.5f);
            g.fillRect(folderBounds.getX() + 1.5f,
                       folderBounds.getY() - 2.0f, 5.0f, 3.0f);
        }
        g.setColour(isSelected() ? juce::Colours::white
                                 : templateTheme::ink(*this, knobValueColour));
        g.setFont(juce::Font(juce::FontOptions(11.0f)));
        g.drawFittedText(isFavouriteItem ? "Favourites"
                                         : directory.getFileName(),
                         21, 0, juce::jmax(0, width - 24), height,
                         juce::Justification::centredLeft, 1, 1.0f);
    }

    void itemSelectionChanged(bool isNowSelected) override
    {
        if (isNowSelected && onSelected)
            onSelected(directory, isFavouriteItem);
        repaintItem();
    }

    void itemClicked(const juce::MouseEvent& event) override
    {
        if (event.mods.isPopupMenu() && onContext)
            onContext(directory, isFavouriteItem,
                      event.getScreenPosition());
    }

    FolderTreeItem* findItemForDirectory(const juce::File& target,
                                         bool findFavourites = false)
    {
        if (isFavouriteItem == findFavourites
            && (findFavourites || directory == target))
            return this;

        for (int index = 0; index < getNumSubItems(); ++index)
            if (auto* child = dynamic_cast<FolderTreeItem*>(getSubItem(index)))
                if (auto* match = child->findItemForDirectory(
                        target, findFavourites))
                    return match;
        return nullptr;
    }

private:
    juce::File directory;
    std::function<void(const juce::File&, bool)> onSelected;
    std::function<void(const juce::File&, bool, juce::Point<int>)> onContext;
    bool isFavouriteItem = false;
};

namespace
{
void setParameterActualValue(juce::RangedAudioParameter* parameter,
                             float actualValue)
{
    if (parameter == nullptr)
        return;
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost(parameter->convertTo0to1(actualValue));
    parameter->endChangeGesture();
}
}

class RadianceAudioProcessorEditor::SequencerPanel final
    : public juce::Component
{
public:
    class StepGrid final : public juce::Component,
                           public juce::SettableTooltipClient
    {
    public:
        StepGrid(RadianceAudioProcessor& audioProcessor,
                 LookAndFeel& sharedLookAndFeelToUse,
                 LookAndFeel& compactLookAndFeelToUse,
                 std::function<void(const juce::String&)> helpCallback, int bank)
            : processor(audioProcessor), bankIndex(bank),
              sharedPopupLookAndFeel(sharedLookAndFeelToUse),
              compactPopupLookAndFeel(compactLookAndFeelToUse), stepHelp(std::move(helpCallback))
        {
            for (int step = 0; step < radiancefx::sequencer::stepCount; ++step)
            {
                steps[static_cast<size_t>(step)]
                    = processor.parameters.getParameter(
                        radiancefx::sequencer::stepParameterId(step, bankIndex));
                gateSteps[static_cast<size_t>(step)]
                    = processor.parameters.getParameter(
                        radiancefx::sequencer::gateStepParameterId(step));
            }
            masterPower = processor.parameters.getRawParameterValue("sequencerMasterEnabled");
            bankPower = processor.parameters.getRawParameterValue(radiancefx::sequencer::bankId("sequencerEnabled", bankIndex));
            gateModeValue = processor.parameters.getRawParameterValue("sequencerGateMode");
            start = processor.parameters.getRawParameterValue(radiancefx::sequencer::bankId("sequencerStart", bankIndex));
            end = processor.parameters.getRawParameterValue(radiancefx::sequencer::bankId("sequencerEnd", bankIndex));
            peak = processor.parameters.getRawParameterValue(radiancefx::sequencer::bankId("sequencerPeak", bankIndex));
            move = processor.parameters.getRawParameterValue(radiancefx::sequencer::bankId("sequencerMove", bankIndex));
            attack = processor.parameters.getRawParameterValue(
                radiancefx::sequencer::bankId("sequencerAttack", bankIndex));
            release = processor.parameters.getRawParameterValue(
                radiancefx::sequencer::bankId("sequencerRelease", bankIndex));
            setMouseCursor(juce::MouseCursor::NormalCursor);
            setTooltip("Click or drag vertically to set the sequencer steps; scroll to adjust; hold Shift before dragging or scrolling for fine adjustment");
        }

        void setAccent(juce::Colour colour)
        {
            accent = colour;
            repaint();
        }

        void setPolarityMode(int newMode)
        {
            newMode = juce::jlimit(0, 2, newMode);
            if (polarityMode == newMode)
                return;

            polarityMode = newMode;
            repaint();
        }

        void paint(juce::Graphics& graphics) override
        {
            const auto whole = getLocalBounds().toFloat();
            graphics.setColour(templateTheme::ink(*this, juce::Colour(0xff10151a)));
            graphics.fillRoundedRectangle(whole, 5.0f);
            const auto graph = graphBounds();
            const float columnWidth = graph.getWidth()
                                    / radiancefx::sequencer::stepCount;
            const bool isBipolar = polarityMode == 1;
            const bool isNegative = polarityMode == 2;
            const int first = juce::jlimit(0, 30,
                juce::roundToInt(start != nullptr ? start->load() : 1.0f) - 1);
            const int last = juce::jlimit(first + 1, 31,
                juce::roundToInt(end != nullptr ? end->load() : 32.0f) - 1);
            // The shared gate row must remain independently visible and editable.
            const bool masterOn = masterPower != nullptr && masterPower->load() >= 0.5f;
            const bool bankOn = masterOn && bankPower != nullptr && bankPower->load() >= 0.5f;
            // Gate processing uses SEQ 1's clock and is bypassed in OFF mode.
            const bool gateOn = gateModeValue != nullptr && juce::roundToInt(gateModeValue->load()) != 3;
            const auto displaySteps = processor.getSequencerDisplaySteps(bankIndex);
            const int active = bankOn ? displaySteps.sequence : -1;
            if (! bankOn)
                graphics.beginTransparencyLayer(0.48f);

            std::array<float, radiancefx::sequencer::stepCount> values {};
            float patternMinimum = 1.0f;
            float patternMaximum = 0.0f;
            for (int step = 0; step < radiancefx::sequencer::stepCount; ++step)
            {
                const auto index = static_cast<size_t>(step);
                values[index] = steps[index] != nullptr
                    ? steps[index]->convertFrom0to1(steps[index]->getValue())
                    : 1.0f;
                patternMinimum = juce::jmin(patternMinimum, values[index]);
                patternMaximum = juce::jmax(patternMaximum, values[index]);
            }
            const float peakValue = peak != nullptr ? peak->load() : 0.0f;
            const float moveValue = move != nullptr ? move->load() : 0.0f;
            for (auto& value : values)
                value = radiancefx::sequencer::applyDepthOffset(
                    value, patternMinimum, patternMaximum,
                    peakValue, moveValue, isBipolar);

            const auto displayedMagnitude = [isBipolar](float canonical)
            {
                return isBipolar ? juce::jlimit(0.0f, 1.0f, canonical)
                    : juce::jlimit(0.0f, 1.0f, 2.0f * canonical - 1.0f);
            };
            const auto displayY = [graph, isBipolar, isNegative,
                                   &displayedMagnitude](float canonical)
            {
                const float displayed = displayedMagnitude(canonical);
                if (isBipolar)
                    return graph.getBottom() - graph.getHeight() * displayed;
                return isNegative ? graph.getY()
                                      + graph.getHeight() * displayed
                                  : graph.getBottom()
                                      - graph.getHeight() * displayed;
            };
            if (isBipolar)
            {
                graphics.setColour(accent.withAlpha(0.22f));
                graphics.drawHorizontalLine(
                    juce::roundToInt(graph.getCentreY()), graph.getX(),
                    graph.getRight());
            }

            graphics.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            for (int step = 0; step < radiancefx::sequencer::stepCount; ++step)
            {
                const float x = graph.getX() + columnWidth * step;
                const auto cell = juce::Rectangle<float>(
                    x, graph.getY(), columnWidth, graph.getHeight());
                if ((step / 4) % 2 != 0)
                {
                    graphics.setColour(templateTheme::ink(*this, juce::Colour(0x0dffffff)));
                    graphics.fillRect(cell);
                }
                if (step == active)
                {
                    graphics.setColour(accent.withAlpha(0.22f));
                    graphics.fillRect(cell);
                }
                const float displayed = displayedMagnitude(
                    values[static_cast<size_t>(step)]);
                graphics.setColour(accent.withAlpha(
                    step == active ? 0.95f : 0.68f));
                if (isBipolar)
                {
                    const float y = graph.getBottom()
                                  - graph.getHeight() * displayed;
                    graphics.fillRect(x + 1.0f,
                        juce::jmin(y, graph.getCentreY()),
                        juce::jmax(1.0f, columnWidth - 2.0f),
                        std::abs(y - graph.getCentreY()));
                }
                else
                {
                    const float y = displayY(values[static_cast<size_t>(step)]);
                    graphics.fillRect(x + 1.0f,
                        isNegative ? graph.getY() : y,
                        juce::jmax(1.0f, columnWidth - 2.0f),
                        juce::jmax(0.0f, graph.getHeight() * displayed));
                }
                graphics.setColour(templateTheme::ink(*this, juce::Colour(0x553b4650)));
                graphics.drawVerticalLine(juce::roundToInt(x + columnWidth),
                                           graph.getY(), graph.getBottom());
            }

            const float attackValue = juce::jlimit(
                0.0f, 1.0f, attack != nullptr ? attack->load() : 0.0f);
            const float releaseValue = juce::jlimit(
                0.0f, 1.0f, release != nullptr ? release->load() : 0.0f);
            juce::Path envelope;
            constexpr int pointsPerStep = 16;
            for (int step = 0; step < radiancefx::sequencer::stepCount; ++step)
            {
                const int previous = (step - 1
                    + radiancefx::sequencer::stepCount)
                    % radiancefx::sequencer::stepCount;
                for (int point = 0; point <= pointsPerStep; ++point)
                {
                    const float position = static_cast<float>(point)
                                         / static_cast<float>(pointsPerStep);
                    const float value = radiancefx::sequencer::transition(
                        values[static_cast<size_t>(previous)],
                        values[static_cast<size_t>(step)], position,
                        attackValue, releaseValue);
                    const float x = graph.getX() + columnWidth
                        * (static_cast<float>(step) + position);
                    const float y = displayY(value);
                    if (step == 0 && point == 0)
                        envelope.startNewSubPath(x, y);
                    else
                        envelope.lineTo(x, y);
                }
            }
            graphics.setColour(templateTheme::ink(*this, juce::Colour(0xb0000000)));
            graphics.strokePath(envelope, juce::PathStrokeType(3.2f));
            graphics.setColour(accent.brighter(0.50f));
            graphics.strokePath(envelope, juce::PathStrokeType(1.35f));
            for (int step = 0; step < radiancefx::sequencer::stepCount; ++step)
            {
                if (step >= first && step <= last)
                    continue;
                const float x = graph.getX() + columnWidth * step;
                graphics.setColour(templateTheme::ink(*this, juce::Colour(0xb0101419)));
                graphics.fillRect(x, graph.getY(), columnWidth,
                                  graph.getHeight());
            }
            graphics.setColour(accent.withAlpha(0.72f));
            graphics.drawRoundedRectangle(graph, 4.0f, 1.1f);
            if (! bankOn)
                graphics.endTransparencyLayer();
            graphics.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            graphics.setColour(bankOn ? templateTheme::ink(*this, knobLabelColour)
                                      : sequencerDisabledText(*this));
            for (int step = 0; step < radiancefx::sequencer::stepCount; step += 4)
                graphics.drawText(juce::String(step + 1),
                    juce::roundToInt(graph.getX() + columnWidth * step), 0,
                    juce::roundToInt(columnWidth * 4.0f), 12,
                    juce::Justification::centredLeft);

            if (! gateOn)
                graphics.beginTransparencyLayer(0.48f);
            const auto gateColour = processor.sequencerColour(0);
            const int gateActive = gateOn ? displaySteps.gate : -1;
            const int gateFirst = juce::jlimit(0, 30, juce::roundToInt(processor.parameters.getRawParameterValue("sequencerStart")->load()) - 1);
            const int gateLast = juce::jlimit(gateFirst + 1, 31, juce::roundToInt(processor.parameters.getRawParameterValue("sequencerEnd")->load()) - 1);
            const auto gateRow = gateBounds();
            const float gateColumnWidth = gateRow.getWidth()
                                        / radiancefx::sequencer::stepCount;
            for (int step = 0; step < radiancefx::sequencer::stepCount; ++step)
            {
                const auto index = static_cast<size_t>(step);
                const float x = gateRow.getX() + gateColumnWidth * step;
                const auto cell = juce::Rectangle<float>(
                    x + 1.0f, gateRow.getY(),
                    juce::jmax(1.0f, gateColumnWidth - 2.0f),
                    gateRow.getHeight());
                const auto mode = gateSteps[index] != nullptr
                    ? radiancefx::sequencer::gateStepModeFromChoice(
                        gateSteps[index]->convertFrom0to1(
                            gateSteps[index]->getValue()))
                    : radiancefx::sequencer::GateStepMode::rest;
                const auto cellAccent = gateColour.withAlpha(
                    step == gateActive ? 0.95f : 0.72f);

                graphics.setColour(templateTheme::ink(*this, juce::Colour(0xff111820)));
                graphics.fillRoundedRectangle(cell, 2.0f);
                if (mode == radiancefx::sequencer::GateStepMode::shortStep)
                {
                    auto fill = cell.reduced(2.0f);
                    fill.setWidth(fill.getWidth() * 0.5f);
                    graphics.setColour(cellAccent);
                    graphics.fillRoundedRectangle(fill, 1.5f);
                }
                else if (mode == radiancefx::sequencer::GateStepMode::longStep
                         || mode == radiancefx::sequencer::GateStepMode::rest)
                {
                    graphics.setColour(cellAccent);
                    graphics.fillRoundedRectangle(cell.reduced(2.0f), 1.5f);
                    if (mode == radiancefx::sequencer::GateStepMode::rest)
                    {
                        const auto centre = cell.getCentre();
                        const float halfWidth = cell.getWidth() * 0.22f;
                        const float halfHeight = cell.getHeight() * 0.19f;
                        juce::Path arrow;
                        arrow.startNewSubPath(centre.x - halfWidth, centre.y);
                        arrow.lineTo(centre.x + halfWidth, centre.y);
                        arrow.startNewSubPath(centre.x + halfWidth, centre.y);
                        arrow.lineTo(centre.x + halfWidth - halfHeight,
                                     centre.y - halfHeight);
                        arrow.startNewSubPath(centre.x + halfWidth, centre.y);
                        arrow.lineTo(centre.x + halfWidth - halfHeight,
                                     centre.y + halfHeight);
                        graphics.setColour(templateTheme::ink(*this, juce::Colour(0xff10151a))
                                               .withAlpha(0.88f));
                        graphics.strokePath(
                            arrow, juce::PathStrokeType(1.25f));
                    }
                }

                graphics.setColour(
                    mode == radiancefx::sequencer::GateStepMode::off
                        ? templateTheme::ink(*this, knobTrackColour) : cellAccent.brighter(0.18f));
                graphics.drawRoundedRectangle(
                    cell, 2.0f, step == gateActive ? 1.4f : 0.8f);
                if (step < gateFirst || step > gateLast)
                {
                    graphics.setColour(templateTheme::ink(*this, juce::Colour(0xb0101419)));
                    graphics.fillRoundedRectangle(cell, 2.0f);
                }
            }
            if (! gateOn)
                graphics.endTransparencyLayer();
        }

        void mouseDown(const juce::MouseEvent& event) override
        {
            if (event.mods.isPopupMenu())
            {
                if (gateBounds().contains(event.position))
                    showGateMenu();
                else
                    showPatternMenu();
                return;
            }
            lastEditedCell = -1;
            fineStepIndex = -1;
            editingGateRow = gateBounds().contains(event.position);
            if (editingGateRow)
            {
                cycleGateMode(event.position);
                return;
            }
            const auto graph = graphBounds();
            if (event.mods.isShiftDown() && graph.contains(event.position))
            {
                const int step = stepAt(event.position, graph);
                if (auto* parameter = steps[static_cast<std::size_t>(step)])
                {
                    fineStepIndex = step;
                    fineStepAnchor = event.position;
                    fineStepStart = parameter->convertFrom0to1(parameter->getValue());
                    updateStepHelp(event.position);
                }
                return;
            }
            editAt(event.position);
        }

        void mouseDrag(const juce::MouseEvent& event) override
        {
            if (editingGateRow)
                return;
            if (fineStepIndex >= 0)
            {
                // Relative precision edit of the selected step, without an
                // absolute jump on mouse-down or editing neighbouring steps.
                const float height = juce::jmax(1.0f, graphBounds().getHeight());
                const float direction = polarityMode == 2 ? -1.0f : 1.0f;
                const float span = polarityMode == 1 ? 1.0f : 0.5f;
                const float minimum = polarityMode == 1 ? 0.0f : 0.5f;
                const float delta = direction * span * 0.2f
                    * (fineStepAnchor.y - event.position.y) / height;
                setParameterActualValue(steps[static_cast<std::size_t>(fineStepIndex)],
                    juce::jlimit(minimum, 1.0f, fineStepStart + delta));
                updateStepHelp(fineStepAnchor);
                repaint();
                return;
            }
            editAt(event.position);
        }

        void mouseUp(const juce::MouseEvent&) override
        {
            lastEditedCell = -1;
            fineStepIndex = -1;
            editingGateRow = false;
        }

        void mouseEnter(const juce::MouseEvent& event) override
        {
            updateStepHelp(event.position);
        }

        void mouseMove(const juce::MouseEvent& event) override
        {
            updateStepHelp(event.position);
        }

        void mouseWheelMove(const juce::MouseEvent& event,
                            const juce::MouseWheelDetails& wheel) override
        {
            const auto graph = graphBounds();
            if (! graph.contains(event.position) || wheel.deltaY == 0.0f)
                return;
            const int step = stepAt(event.position, graph);
            auto* parameter = steps[static_cast<std::size_t>(step)];
            if (parameter == nullptr) return;
            const float minimum = polarityMode == 1 ? 0.0f : 0.5f;
            // Wheel movement follows the visible bar edge in every polarity.
            const float direction = polarityMode == 2 ? -1.0f : 1.0f;
            const float delta = direction * (wheel.deltaY > 0.0f ? 1.0f : -1.0f)
                * (event.mods.isShiftDown() ? 0.005f : 0.025f);
            const float value = parameter->convertFrom0to1(parameter->getValue());
            setParameterActualValue(parameter, juce::jlimit(minimum, 1.0f, value + delta));
            updateStepHelp(event.position);
            repaint();
        }

        void nudge(int direction)
        {
            processor.nudgeSequencerPattern(false, direction, bankIndex);
            repaint();
        }

        void nudgeGates(int direction)
        {
            processor.nudgeSequencerPattern(true, direction);
            repaint();
        }

        std::function<void()> onSaveRequested;

    private:
        static int stepAt(juce::Point<float> position, juce::Rectangle<float> graph)
        {
            return juce::jlimit(0, radiancefx::sequencer::stepCount - 1,
                static_cast<int>(std::floor((position.x - graph.getX()) / graph.getWidth()
                    * radiancefx::sequencer::stepCount)));
        }

        void updateStepHelp(juce::Point<float> position)
        {
            const auto graph = graphBounds();
            juce::String description("Click or drag vertically to set the sequencer steps; scroll to adjust; hold Shift before dragging or scrolling for fine adjustment");
            if (graph.contains(position))
            {
                const int step = stepAt(position, graph);
                if (auto* parameter = steps[static_cast<std::size_t>(step)])
                {
                    const float canonical = parameter->convertFrom0to1(parameter->getValue());
                    const float value = polarityMode == 1 ? (2.0f * canonical - 1.0f)
                        : juce::jmax(0.0f, 2.0f * canonical - 1.0f) * (polarityMode == 2 ? -1.0f : 1.0f);
                    description += " | Step " + juce::String(step + 1) + ": " + juce::String(value * 100.0f, 1) + "%";
                }
            }
            setTooltip(description);
            if (stepHelp != nullptr) stepHelp(parameterHelp("Steps", description));
        }

        juce::Rectangle<float> graphBounds() const
        {
            const auto gate = gateBounds();
            auto graph = getLocalBounds().toFloat().reduced(5.0f)
                .withTrimmedTop(12.0f);
            graph.setBottom(gate.getY() - 4.0f);
            return graph;
        }

        juce::Rectangle<float> gateBounds() const
        {
            const auto inner = getLocalBounds().toFloat().reduced(5.0f);
            const float columnWidth = inner.getWidth()
                                    / radiancefx::sequencer::stepCount;
            const float height = juce::jmax(
                8.0f, std::floor(columnWidth * 0.60f));
            return { inner.getX(), inner.getBottom() - height,
                     inner.getWidth(), height };
        }

        void cycleGateMode(juce::Point<float> position)
        {
            const auto row = gateBounds();
            const int step = juce::jlimit(
                0, radiancefx::sequencer::stepCount - 1,
                static_cast<int>(std::floor(
                    (position.x - row.getX()) / row.getWidth()
                        * radiancefx::sequencer::stepCount)));
            auto* parameter = gateSteps[static_cast<size_t>(step)];
            if (parameter == nullptr)
                return;
            const int current = static_cast<int>(
                radiancefx::sequencer::gateStepModeFromChoice(
                    parameter->convertFrom0to1(parameter->getValue())));
            const int next = (current + 1)
                % (static_cast<int>(
                    radiancefx::sequencer::GateStepMode::rest) + 1);
            setParameterActualValue(parameter, static_cast<float>(next));
            repaint();
        }

        void editAt(juce::Point<float> position)
        {
            const auto graph = graphBounds();
            if (! graph.contains(position))
                return;
            const float column = (position.x - graph.getX()) / graph.getWidth()
                               * radiancefx::sequencer::stepCount;
            const int step = juce::jlimit(0,
                radiancefx::sequencer::stepCount - 1,
                static_cast<int>(std::floor(column)));
            const bool isBipolar = polarityMode == 1;
            const bool isNegative = polarityMode == 2;
            const float displayed = isBipolar
                ? juce::jlimit(0.0f, 1.0f,
                    (graph.getBottom() - position.y) / graph.getHeight())
                : juce::jlimit(0.0f, 1.0f,
                    (isNegative ? position.y - graph.getY()
                                : graph.getBottom() - position.y)
                        / graph.getHeight());
            const float canonical = isBipolar
                ? displayed : 0.5f + 0.5f * displayed;
            setParameterActualValue(steps[static_cast<size_t>(step)],
                                    canonical);
            lastEditedCell = step;
            updateStepHelp(position);
            repaint();
        }

        void showPatternMenu()
        {
            compactPopupLookAndFeel.setPopupBorderColour(
                sharedPopupLookAndFeel.getPopupBorderColour());
            juce::PopupMenu menu;
            menu.setLookAndFeel(&compactPopupLookAndFeel);
            menu.addItem(1, "Zero");
            menu.addItem(2, "Max");
            menu.addItem(3, "Min");
            menu.addItem(4, "Random");
            menu.addSeparator();
            menu.addItem(5, "Reset");
            menu.addItem(6, "Save Sequence...");
            menu.addSeparator();
            menu.addItem(7, "Copy");
            menu.addItem(8, "Paste", clipboardValid);
            const juce::Component::SafePointer<StepGrid> safeThis(this);
            menu.showMenuAsync(
                juce::PopupMenu::Options()
                    .withTargetComponent(this)
                    .withMinimumWidth(128)
                    .withStandardItemHeight(20),
                [safeThis](int result)
                {
                    if (safeThis == nullptr || result == 0)
                        return;
                    auto& grid = *safeThis;
                    const bool isBipolar = grid.polarityMode == 1;
                    if (result >= 1 && result <= 4)
                    {
                        juce::Random random;
                        for (auto* parameter : grid.steps)
                        {
                            const float value = result == 1 ? 0.5f
                                : result == 2 ? 1.0f
                                : result == 3 ? (isBipolar ? 0.0f : 0.5f)
                                : (isBipolar ? random.nextFloat()
                                             : 0.5f
                                                 + 0.5f * random.nextFloat());
                            setParameterActualValue(parameter, value);
                        }
                    }
                    else if (result == 5)
                    {
                        for (int step = 0;
                             step < radiancefx::sequencer::stepCount; ++step)
                        {
                            auto* parameter = grid.steps[static_cast<size_t>(step)];
                            const auto saved = grid.processor.getSavedParameterValue(
                                radiancefx::sequencer::stepParameterId(step, grid.bankIndex));
                            const float value = saved.has_value()
                                ? *saved
                                : parameter->convertFrom0to1(
                                      parameter->getDefaultValue());
                            setParameterActualValue(parameter, value);
                        }
                    }
                    else if (result == 6
                             && grid.onSaveRequested != nullptr)
                    {
                        grid.onSaveRequested();
                    }
                    else if (result == 7)
                    {
                        for (size_t index = 0; index < grid.steps.size(); ++index)
                            clipboard[index]
                                = grid.steps[index]->convertFrom0to1(
                                    grid.steps[index]->getValue());
                        clipboardValid = true;
                    }
                    else if (result == 8 && clipboardValid)
                    {
                        for (size_t index = 0; index < grid.steps.size(); ++index)
                            setParameterActualValue(grid.steps[index],
                                                    clipboard[index]);
                    }
                    grid.repaint();
                });
        }

        void showGateMenu()
        {
            compactPopupLookAndFeel.setPopupBorderColour(
                sharedPopupLookAndFeel.getPopupBorderColour());
            juce::PopupMenu menu;
            menu.setLookAndFeel(&compactPopupLookAndFeel);
            menu.addItem(1, "Short");
            menu.addItem(2, "Long");
            menu.addItem(3, "Rest");
            menu.addItem(4, "Off");
            menu.addItem(5, "Random");
            menu.addSeparator();
            menu.addItem(6, "Reset");
            menu.addSeparator();
            menu.addItem(7, "Copy");
            menu.addItem(8, "Paste", gateClipboardValid);
            const juce::Component::SafePointer<StepGrid> safeThis(this);
            menu.showMenuAsync(
                juce::PopupMenu::Options()
                    .withTargetComponent(this)
                    .withMinimumWidth(128)
                    .withStandardItemHeight(20),
                [safeThis](int result)
                {
                    if (safeThis == nullptr || result == 0)
                        return;
                    auto& grid = *safeThis;
                    if (result >= 1 && result <= 4)
                    {
                        const std::array<radiancefx::sequencer::GateStepMode, 4>
                            modes
                            {
                                radiancefx::sequencer::GateStepMode::shortStep,
                                radiancefx::sequencer::GateStepMode::longStep,
                                radiancefx::sequencer::GateStepMode::rest,
                                radiancefx::sequencer::GateStepMode::off
                            };
                        const auto mode = modes[static_cast<size_t>(result - 1)];
                        for (auto* parameter : grid.gateSteps)
                            setParameterActualValue(
                                parameter, static_cast<float>(mode));
                    }
                    else if (result == 5)
                    {
                        juce::Random random;
                        for (auto* parameter : grid.gateSteps)
                            setParameterActualValue(parameter,
                                static_cast<float>(random.nextInt(4)));
                    }
                    else if (result == 6)
                    {
                        for (int step = 0;
                             step < radiancefx::sequencer::stepCount; ++step)
                        {
                            auto* parameter = grid.gateSteps[
                                static_cast<size_t>(step)];
                            const auto saved = grid.processor
                                .getSavedParameterValue(
                                    radiancefx::sequencer::gateStepParameterId(
                                        step));
                            const float value = saved.has_value()
                                ? *saved
                                : parameter->convertFrom0to1(
                                      parameter->getDefaultValue());
                            setParameterActualValue(parameter, value);
                        }
                    }
                    else if (result == 7)
                    {
                        for (size_t index = 0;
                             index < grid.gateSteps.size(); ++index)
                            gateClipboard[index] = grid.gateSteps[index]
                                ->convertFrom0to1(
                                    grid.gateSteps[index]->getValue());
                        gateClipboardValid = true;
                    }
                    else if (result == 8 && gateClipboardValid)
                    {
                        for (size_t index = 0;
                             index < grid.gateSteps.size(); ++index)
                            setParameterActualValue(grid.gateSteps[index],
                                                    gateClipboard[index]);
                    }
                    grid.repaint();
                });
        }

        RadianceAudioProcessor& processor;
        const int bankIndex;
        LookAndFeel& sharedPopupLookAndFeel;
        LookAndFeel& compactPopupLookAndFeel;
        std::function<void(const juce::String&)> stepHelp;
        std::array<juce::RangedAudioParameter*,
                   radiancefx::sequencer::stepCount> steps {};
        std::array<juce::RangedAudioParameter*,
                   radiancefx::sequencer::stepCount> gateSteps {};
        std::atomic<float>* masterPower = nullptr;
        std::atomic<float>* bankPower = nullptr;
        std::atomic<float>* gateModeValue = nullptr;
        std::atomic<float>* start = nullptr;
        std::atomic<float>* end = nullptr;
        std::atomic<float>* peak = nullptr;
        std::atomic<float>* move = nullptr;
        std::atomic<float>* attack = nullptr;
        std::atomic<float>* release = nullptr;
        juce::Colour accent { controlAccentColour };
        int polarityMode = 0;
        int lastEditedCell = -1;
        int fineStepIndex = -1;
        juce::Point<float> fineStepAnchor;
        float fineStepStart = 0.5f;
        bool editingGateRow = false;
        inline static std::array<float,
                                 radiancefx::sequencer::stepCount> clipboard {};
        inline static bool clipboardValid = false;
        inline static std::array<float,
                                 radiancefx::sequencer::stepCount>
            gateClipboard {};
        inline static bool gateClipboardValid = false;
    };

    class TargetList final : public juce::Component,
                             public juce::DragAndDropTarget,
                             public juce::SettableTooltipClient
    {
    public:
        TargetList(RadianceAudioProcessor& audioProcessor,
                   std::function<void(const juce::String&)> helpCallback,
                   std::function<juce::Colour()> themeAccentProvider, int bank)
            : processor(audioProcessor), bankIndex(bank), showHelp(std::move(helpCallback)),
              getThemeAccent(std::move(themeAccentProvider))
        {
            for (int slot = 0; slot < radiancefx::sequencer::targetSlotCount;
                 ++slot)
            {
                choices[static_cast<size_t>(slot)]
                    = processor.parameters.getParameter(
                        radiancefx::sequencer::targetParameterId(slot, bankIndex));
                enabled[static_cast<size_t>(slot)]
                    = processor.parameters.getParameter(
                        radiancefx::sequencer::targetEnabledParameterId(slot, bankIndex));
                depths[static_cast<size_t>(slot)]
                    = processor.parameters.getParameter(
                        radiancefx::sequencer::targetDepthParameterId(slot, bankIndex));
                phases[static_cast<size_t>(slot)]
                    = processor.parameters.getParameter(
                        radiancefx::sequencer::targetPhaseParameterId(slot, bankIndex));
            }
            setName("Targets");
            setTooltip("Drop a parameter label here. Left dial: Depth; right dial: Phase.");
        }

        void visitMidiTargetDials(const std::function<void(juce::Component&, const juce::String&, juce::Rectangle<int>, bool)>& visit)
        {
            const auto slots = assignedSlots();
            for (int row = 0; row < visibleRowCount() && row + firstVisibleRow < static_cast<int>(slots.size()); ++row)
            {
                const int slot = slots[static_cast<std::size_t>(row + firstVisibleRow)];
                visit(*this, radiancefx::sequencer::targetDepthParameterId(slot, bankIndex), dialBounds(row, false), true);
                visit(*this, radiancefx::sequencer::targetPhaseParameterId(slot, bankIndex), dialBounds(row, true), true);
            }
        }

        bool isInterestedInDragSource(const SourceDetails& details) override
        {
            const auto description = details.description.toString();
            return description.startsWith(sequencerTargetDragPrefix)
                && radiancefx::sequencer::targetChoiceForParameter(
                    description.fromFirstOccurrenceOf(
                        sequencerTargetDragPrefix, false, false)) > 0;
        }

        void itemDragEnter(const SourceDetails&) override
        {
            dragOver = true;
            repaint();
        }

        void itemDragExit(const SourceDetails&) override
        {
            dragOver = false;
            repaint();
        }

        ~TargetList() override
        {
            closingTargetList = true;
            if (targetDialog != nullptr)
            {
                targetDialog->exitModalState(0);
                targetDialog->setLookAndFeel(nullptr);
                targetDialog.reset();
            }
        }

        void itemDropped(const SourceDetails& details) override
        {
            dragOver = false;
            repaint();
            if (targetDialog != nullptr) return;
            const int requested = radiancefx::sequencer::targetChoiceForParameter(
                details.description.toString().fromFirstOccurrenceOf(
                    sequencerTargetDragPrefix, false, false));
            using dca::targetOwnership::DropKind;
            const auto plan = processor.planSequencerTargetDrop(requested, bankIndex);
            switch (plan.kind)
            {
                case DropKind::unchanged: return;
                case DropKind::full:
                    showTargetNotice("SEQ " + juce::String(bankIndex + 1)
                        + " has no free target slots. No target assignments were changed.");
                    return;
                case DropKind::move: confirmTargetMove(requested, plan.source); return;
                case DropKind::add:
                    if (!processor.commitSequencerTargetDrop(requested, bankIndex, plan.source))
                        showTargetNotice("The target assignments changed. Please drop the parameter again.");
                    repaint();
                    return;
                default:
                    if (requested > 0) showTargetNotice("The target assignments are invalid. No target was changed.");
                    return;
            }
        }

        void paint(juce::Graphics& graphics) override
        {
            const bool bankDimmed = sequencerDimmed(*this);
            const auto dimInk = [bankDimmed](juce::Colour colour)
            { return bankDimmed ? colour.withMultipliedAlpha(sequencerDisabledOpacity) : colour; };
            graphics.setColour(dimInk(templateTheme::ink(*this, juce::Colour(0xff10151a))));
            graphics.fillRoundedRectangle(getLocalBounds().toFloat(), 5.0f);
            graphics.setColour(dimInk(dragOver
                ? processor.sequencerColour(bankIndex).brighter(0.25f)
                : processor.sequencerColour(bankIndex).withAlpha(0.65f)));
            graphics.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f),
                                           5.0f, dragOver ? 2.0f : 1.0f);
            graphics.setColour(bankDimmed ? sequencerDisabledText(*this) : templateTheme::ink(*this, knobLabelColour));
            graphics.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            graphics.drawText("TARGETS", 5, 3, getWidth() - 10, 14,
                              juce::Justification::centred);
            graphics.setColour(dimInk(templateTheme::ink(*this, knobIndicatorColour)));
            graphics.setFont(juce::FontOptions(12.5f, juce::Font::bold));
            graphics.drawText("!!!", randomButtonBounds(),
                              juce::Justification::centred, false);
            const auto slots = assignedSlots();
            const auto depthColour = getThemeAccent();
            if (slots.empty())
            {
                graphics.setColour(bankDimmed ? sequencerDisabledText(*this) : templateTheme::ink(*this, knobLabelColour).darker(0.25f));
                graphics.setFont(juce::FontOptions(10.5f));
                graphics.drawFittedText("DROP PARAMETER LABELS HERE",
                    8, 28, getWidth() - 16, getHeight() - 36,
                    juce::Justification::centred, 2, 1.0f);
                return;
            }
            const int visibleRows = juce::jmax(1, (getHeight() - 20) / rowHeight);
            const int maximumFirst = juce::jmax(
                0, static_cast<int>(slots.size()) - visibleRows);
            firstVisibleRow = juce::jlimit(0, maximumFirst, firstVisibleRow);
            for (int visibleRow = 0;
                 visibleRow < visibleRows
                    && firstVisibleRow + visibleRow
                        < static_cast<int>(slots.size());
                 ++visibleRow)
            {
                const int slot = slots[static_cast<size_t>(
                    firstVisibleRow + visibleRow)];
                const int y = 20 + visibleRow * rowHeight;
                const bool isEnabled = enabledForSlot(slot);
                graphics.setColour(dimInk(isEnabled
                                             ? processor.sequencerColour(bankIndex).withAlpha(0.18f)
                                             : templateTheme::ink(*this, juce::Colour(0xff171c21))));
                graphics.fillRoundedRectangle(4.0f, static_cast<float>(y),
                    static_cast<float>(getWidth() - 8),
                    static_cast<float>(rowHeight - 2), 2.5f);
                graphics.setColour(dimInk(isEnabled ? processor.sequencerColour(bankIndex)
                                             : templateTheme::ink(*this, knobTrackColour)));
                graphics.fillEllipse(8.0f, static_cast<float>(y + 6), 6.0f, 6.0f);

                const float rowAlpha = isEnabled ? 1.0f : 0.42f;
                for (const bool phaseDial : { false, true })
                {
                    const auto knob = dialBounds(visibleRow, phaseDial).toFloat();
                    graphics.setColour(dimInk(templateTheme::ink(*this, juce::Colour(0xff090c0f)).withMultipliedAlpha(
                        rowAlpha)));
                    graphics.fillEllipse(knob);
                    graphics.setColour(dimInk(depthColour.withAlpha(
                        0.42f * rowAlpha)));
                    graphics.drawEllipse(knob.reduced(0.5f), 1.0f);
                    const float amount = dialValue(slot, phaseDial);
                    if (amount > 0.0001f)
                    {
                        constexpr float startAngle =
                            juce::MathConstants<float>::pi * 1.20f;
                        constexpr float arcLength =
                            juce::MathConstants<float>::pi * 1.60f;
                        juce::Path arc;
                        const auto arcBounds = knob.reduced(2.5f);
                        arc.addCentredArc(
                            arcBounds.getCentreX(), arcBounds.getCentreY(),
                            arcBounds.getWidth() * 0.5f,
                            arcBounds.getHeight() * 0.5f, 0.0f,
                            startAngle, startAngle + arcLength * amount, true);
                        graphics.setColour(dimInk(depthColour.withAlpha(
                            0.90f * rowAlpha)));
                        graphics.strokePath(
                            arc, juce::PathStrokeType(
                                1.7f, juce::PathStrokeType::curved,
                                juce::PathStrokeType::rounded));
                    }

                }
                graphics.setColour(bankDimmed ? sequencerDisabledText(*this)
                    : (isEnabled ? templateTheme::ink(*this, knobValueColour)
                                 : templateTheme::ink(*this, knobLabelColour).darker(0.35f)));
                graphics.setFont(juce::FontOptions(10.5f,
                    isEnabled ? juce::Font::bold : juce::Font::plain));
                graphics.drawFittedText(radiancefx::sequencer::targetName(
                        choiceForSlot(slot)), 58, y + 1, getWidth() - 81,
                    rowHeight - 4, juce::Justification::centredLeft, 1, 1.0f);
                graphics.setColour(dimInk(templateTheme::ink(*this, knobLabelColour)));
                const float closeX = static_cast<float>(getWidth() - 12);
                const float closeY = static_cast<float>(y)
                                   + 0.5f * static_cast<float>(rowHeight - 2);
                graphics.drawLine(closeX - 3.0f, closeY - 3.0f,
                                  closeX + 3.0f, closeY + 3.0f, 1.25f);
                graphics.drawLine(closeX + 3.0f, closeY - 3.0f,
                                  closeX - 3.0f, closeY + 3.0f, 1.25f);
            }
            if (canScrollUp())
            {
                graphics.setColour(dimInk(processor.sequencerColour(bankIndex)));
                const auto bounds = scrollUpBounds().toFloat();
                const auto centre = bounds.getCentre();
                graphics.drawLine(centre.x - 4.0f, centre.y + 2.0f,
                                  centre.x, centre.y - 2.0f, 1.6f);
                graphics.drawLine(centre.x, centre.y - 2.0f,
                                  centre.x + 4.0f, centre.y + 2.0f, 1.6f);
            }
            if (canScrollDown())
            {
                graphics.setColour(dimInk(processor.sequencerColour(bankIndex)));
                const auto bounds = scrollDownBounds().toFloat();
                const auto centre = bounds.getCentre();
                graphics.drawLine(centre.x - 4.0f, centre.y - 2.0f,
                                  centre.x, centre.y + 2.0f, 1.6f);
                graphics.drawLine(centre.x, centre.y + 2.0f,
                                  centre.x + 4.0f, centre.y - 2.0f, 1.6f);
            }
        }

        void mouseDown(const juce::MouseEvent& event) override
        {
            if (event.mods.isMiddleButtonDown())
            {
                resetDial(event, true);
                return;
            }
            if (!event.mods.isLeftButtonDown()) return;
            if (randomButtonBounds().contains(event.getPosition()))
            {
                randomiseTargets();
                return;
            }
            if (canScrollUp() && scrollUpBounds().contains(event.getPosition()))
            {
                --firstVisibleRow;
                repaint();
                return;
            }
            if (canScrollDown()
                && scrollDownBounds().contains(event.getPosition()))
            {
                ++firstVisibleRow;
                repaint();
                return;
            }
            if (event.y < 20)
                return;
            const int row = (event.y - 20) / rowHeight + firstVisibleRow;
            const auto slots = assignedSlots();
            if (! juce::isPositiveAndBelow(row,
                                           static_cast<int>(slots.size())))
                return;
            const int slot = slots[static_cast<size_t>(row)];
            const int visibleRow = row - firstVisibleRow;
            const int dial = dialAt(visibleRow, event.getPosition());
            if (dial >= 0)
            {
                draggingPhase = dial == 1;
                draggedDialParameter = dialParameter(slot, draggingPhase);
                if (draggedDialParameter != nullptr)
                {
                    dragStartDialValue = dialValue(slot, draggingPhase);
                    dragStartY = event.y;
                    dialDragSensitivity = event.mods.isShiftDown() ? 600.0f : 120.0f;
                    draggedDialParameter->beginChangeGesture();
                }
            }
            else if (dialBounds(visibleRow, false).contains(event.getPosition())
                     || dialBounds(visibleRow, true).contains(event.getPosition()))
                return; // Empty corners are neither the knob nor the target row.
            else if (event.x >= getWidth() - 24)
                processor.removeSequencerTarget(bankIndex, slot);
            else
                setParameterActualValue(enabled[static_cast<size_t>(slot)],
                                        enabledForSlot(slot) ? 0.0f : 1.0f);
            repaint();
        }

        void mouseDrag(const juce::MouseEvent& event) override
        {
            if (draggedDialParameter == nullptr)
                return;

            const float value = juce::jlimit(
                0.0f, 1.0f,
                dragStartDialValue
                    + static_cast<float>(dragStartY - event.y) / dialDragSensitivity);
            draggedDialParameter->setValueNotifyingHost(
                draggedDialParameter->convertTo0to1(value));
            setDialTooltip(draggedDialParameter->convertFrom0to1(draggedDialParameter->getValue()), draggingPhase);
            repaint();
        }

        void mouseUp(const juce::MouseEvent&) override
        {
            if (draggedDialParameter != nullptr)
            {
                draggedDialParameter->endChangeGesture();
                draggedDialParameter = nullptr;
            }
        }

        void mouseDoubleClick(const juce::MouseEvent& event) override
        {
            if (event.mods.isLeftButtonDown() && !event.mods.isMiddleButtonDown() && !event.mods.isRightButtonDown())
                resetDial(event, false);
        }

        void resetDial(const juce::MouseEvent& event, bool init)
        {
            if (! isEnabled())
                return;
            const int row = (event.y - 20) / rowHeight + firstVisibleRow;
            const auto slots = assignedSlots();
            if (event.y < 20
                || ! juce::isPositiveAndBelow(
                    row, static_cast<int>(slots.size())))
                return;

            const int visibleRow = row - firstVisibleRow;
            const int dial = dialAt(visibleRow, event.getPosition());
            if (dial < 0)
                return;
            const bool phaseDial = dial == 1;
            const int slot = slots[static_cast<size_t>(row)];
            auto* parameter = dialParameter(slot, phaseDial);
            if (parameter == nullptr)
                return;
            if (draggedDialParameter != nullptr)
            {
                draggedDialParameter->endChangeGesture();
                draggedDialParameter = nullptr;
            }
            const auto saved = init ? std::optional<float>{}
                : processor.getSavedParameterValue(phaseDial
                    ? radiancefx::sequencer::targetPhaseParameterId(slot, bankIndex)
                    : radiancefx::sequencer::targetDepthParameterId(slot, bankIndex));
            const float value = saved.value_or(parameter->convertFrom0to1(parameter->getDefaultValue()));
            setParameterActualValue(parameter, value);
            setDialTooltip(parameter->convertFrom0to1(
                parameter->getValue()), phaseDial);
            repaint();
        }

        void mouseMove(const juce::MouseEvent& event) override
        {
            if (randomButtonBounds().contains(event.getPosition()))
            {
                setMouseCursor(juce::MouseCursor::PointingHandCursor);
                const auto tooltip =
                    "Randomise target assignments, enabled states and individual Depths";
                setName("Randomise Targets");
                setTooltip(tooltip);
                if (showHelp != nullptr)
                    showHelp(parameterHelp("Randomise Targets", tooltip));
                return;
            }
            if ((canScrollUp()
                    && scrollUpBounds().contains(event.getPosition()))
                || (canScrollDown()
                    && scrollDownBounds().contains(event.getPosition())))
            {
                setMouseCursor(juce::MouseCursor::PointingHandCursor);
                const bool upwards = scrollUpBounds().contains(
                    event.getPosition());
                const auto tooltip = upwards ? "Show earlier targets"
                                             : "Show later targets";
                setName("Targets");
                setTooltip(tooltip);
                if (showHelp != nullptr)
                    showHelp(parameterHelp("Targets", tooltip));
                return;
            }

            const int row = (event.y - 20) / rowHeight + firstVisibleRow;
            const auto slots = assignedSlots();
            const int visibleRow = row - firstVisibleRow;
            if (event.y >= 20
                && juce::isPositiveAndBelow(
                    row, static_cast<int>(slots.size()))
                && dialAt(visibleRow, event.getPosition()) >= 0)
            {
                setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
                const bool phaseDial = dialAt(visibleRow, event.getPosition()) == 1;
                setDialTooltip(dialValue(slots[static_cast<size_t>(row)], phaseDial), phaseDial);
            }
            else
            {
                setMouseCursor(juce::MouseCursor::NormalCursor);
                setName("Targets");
                setTooltip("Drop a parameter label here. Left dial: Depth; right dial: Phase.");
                if (showHelp != nullptr)
                    showHelp(parameterHelp("Targets", getTooltip()));
            }
        }

        void mouseWheelMove(const juce::MouseEvent& event,
                            const juce::MouseWheelDetails& wheel) override
        {
            const auto slots = assignedSlots();
            const int row = (event.y - 20) / rowHeight + firstVisibleRow;
            const int visibleRow = row - firstVisibleRow;
            if (event.y >= 20
                && juce::isPositiveAndBelow(
                    row, static_cast<int>(slots.size()))
                && dialAt(visibleRow, event.getPosition()) >= 0)
            {
                const bool phaseDial = dialAt(visibleRow, event.getPosition()) == 1;
                auto* parameter = dialParameter(slots[static_cast<size_t>(row)], phaseDial);
                if (parameter != nullptr)
                {
                    const float value = juce::jlimit(
                        0.0f, 1.0f,
                        parameter->convertFrom0to1(parameter->getValue())
                            + wheel.deltaY * (event.mods.isShiftDown() ? 0.024f : 0.12f));
                    parameter->beginChangeGesture();
                    parameter->setValueNotifyingHost(
                        parameter->convertTo0to1(value));
                    parameter->endChangeGesture();
                    setDialTooltip(parameter->convertFrom0to1(parameter->getValue()), phaseDial);
                    repaint();
                }
                return;
            }

            const int visibleRows = juce::jmax(1, (getHeight() - 20) / rowHeight);
            const int maximumFirst = juce::jmax(
                0, static_cast<int>(slots.size()) - visibleRows);
            firstVisibleRow = juce::jlimit(
                0, maximumFirst,
                firstVisibleRow + (wheel.deltaY > 0.0f ? -1 : 1));
            repaint();
        }

    private:
        void showTargetNotice(const juce::String& message)
        {
            openTargetDialog("Sequencer Targets", message, -1, {});
        }

        void confirmTargetMove(int choice, dca::targetOwnership::Location source)
        {
            const auto from = "SEQ " + juce::String(source.bank + 1);
            const auto to = "SEQ " + juce::String(bankIndex + 1);
            openTargetDialog("Move sequencer target?",
                radiancefx::sequencer::targetName(choice) + " is already assigned to " + from
                    + ".\n\nWould you like to move it to " + to + "?", choice, source);
        }

        void openTargetDialog(const juce::String& title, const juce::String& message,
                              int choice, dca::targetOwnership::Location source)
        {
            if (closingTargetList || targetDialog != nullptr) return;
            // Anchor the dialog to the entire plugin GUI, not the TARGETS list.
            auto* editor = findParentComponentOfClass<juce::AudioProcessorEditor>();
            auto* anchor = editor != nullptr ? static_cast<juce::Component*>(editor)
                                             : getTopLevelComponent();
            targetDialog = std::make_unique<juce::AlertWindow>(title, message,
                juce::AlertWindow::WarningIcon, anchor);
            targetDialog->setLookAndFeel(&getLookAndFeel());
            if (choice > 0)
            {
                targetDialog->addButton("Keep in SEQ " + juce::String(source.bank + 1), 0,
                    juce::KeyPress(juce::KeyPress::escapeKey, 0, 0),
                    juce::KeyPress(juce::KeyPress::returnKey, 0, 0));
                targetDialog->addButton("Move to SEQ " + juce::String(bankIndex + 1), 1);
            }
            else
                targetDialog->addButton("OK", 0, juce::KeyPress(juce::KeyPress::escapeKey, 0, 0),
                    juce::KeyPress(juce::KeyPress::returnKey, 0, 0));
            // Centre after the message and buttons have established the final size.
            targetDialog->centreAroundComponent(anchor, targetDialog->getWidth(),
                                               targetDialog->getHeight());
            const juce::Component::SafePointer<TargetList> safeThis(this);
            targetDialog->enterModalState(true, juce::ModalCallbackFunction::create(
                [safeThis, choice, source](int result)
                {
                    auto* list = safeThis.getComponent();
                    if (list == nullptr || list->closingTargetList || list->targetDialog == nullptr) return;
                    list->targetDialog->setLookAndFeel(nullptr);
                    list->targetDialog.reset();
                    if (result == 1 && choice > 0)
                    {
                        if (!list->processor.commitSequencerTargetDrop(choice, list->bankIndex, source))
                            list->showTargetNotice("The target assignments changed or the destination is full. No target was moved.");
                        list->repaint();
                    }
                }), false);
        }

        void randomiseTargets()
        {
            processor.randomiseSequencerTargets(bankIndex);
            firstVisibleRow = 0;
            repaint();
            if (showHelp != nullptr)
                showHelp("RANDOMISE TARGETS\nTarget assignments, enabled states and individual Depths were randomised using unassigned parameters.");
        }

        juce::Rectangle<int> randomButtonBounds() const
        {
            return { 0, 2, 24, 16 };
        }

        int choiceForSlot(int slot) const
        {
            auto* parameter = choices[static_cast<size_t>(slot)];
            return parameter != nullptr ? juce::roundToInt(
                parameter->convertFrom0to1(parameter->getValue())) : 0;
        }

        bool enabledForSlot(int slot) const
        {
            auto* parameter = enabled[static_cast<size_t>(slot)];
            return parameter != nullptr
                && parameter->convertFrom0to1(parameter->getValue()) >= 0.5f;
        }

        juce::RangedAudioParameter* dialParameter(int slot, bool phaseDial) const
        {
            return phaseDial ? phases[static_cast<size_t>(slot)] : depths[static_cast<size_t>(slot)];
        }

        float dialValue(int slot, bool phaseDial) const
        {
            auto* parameter = dialParameter(slot, phaseDial);
            return parameter != nullptr
                ? juce::jlimit(0.0f, 1.0f, parameter->convertFrom0to1(parameter->getValue()))
                : (phaseDial ? 0.0f : 1.0f);
        }

        juce::Rectangle<int> dialBounds(int visibleRow, bool phaseDial) const
        {
            return { phaseDial ? 38 : 18, 21 + visibleRow * rowHeight, 16, 16 };
        }

        int dialAt(int visibleRow, juce::Point<int> pos) const
        {
            for (const bool phaseDial : { false, true })
            {
                const auto delta = pos.toFloat() - dialBounds(visibleRow, phaseDial).toFloat().getCentre();
                if (delta.x * delta.x + delta.y * delta.y <= 64.0f)
                    return phaseDial ? 1 : 0;
            }
            return -1;
        }

        void setDialTooltip(float value, bool phaseDial)
        {
            const auto name = phaseDial ? "Target Phase" : "Target Depth";
            const auto tooltip = phaseDial
                ? "Shift this target's position in the sequence ("
                    + juce::String(juce::roundToInt(value * 360.0f)) + juce::String::fromUTF8("\xc2\xb0") + ")"
                : "Modulation amount (" + juce::String(juce::roundToInt(value * 100.0f)) + "%)";
            setName(name);
            setTooltip(tooltip);
            if (showHelp != nullptr)
                showHelp(parameterHelp(name, tooltip));
        }

        std::vector<int> assignedSlots() const
        {
            std::vector<int> result;
            for (int slot = 0; slot < radiancefx::sequencer::targetSlotCount;
                 ++slot)
                if (choiceForSlot(slot) > 0)
                    result.push_back(slot);
            return result;
        }

        int visibleRowCount() const
        {
            return juce::jmax(1, (getHeight() - 20) / rowHeight);
        }

        bool canScrollUp() const
        {
            return firstVisibleRow > 0;
        }

        bool canScrollDown() const
        {
            return firstVisibleRow + visibleRowCount()
                < static_cast<int>(assignedSlots().size());
        }

        juce::Rectangle<int> scrollUpBounds() const
        {
            return { getWidth() - 22, 1, 20, 18 };
        }

        juce::Rectangle<int> scrollDownBounds() const
        {
            return { getWidth() - 22, getHeight() - 14, 20, 13 };
        }

        RadianceAudioProcessor& processor;
        const int bankIndex;
        std::function<void(const juce::String&)> showHelp;
        std::function<juce::Colour()> getThemeAccent;
        std::array<juce::RangedAudioParameter*,
                   radiancefx::sequencer::targetSlotCount> choices {};
        std::array<juce::RangedAudioParameter*,
                   radiancefx::sequencer::targetSlotCount> enabled {};
        std::array<juce::RangedAudioParameter*,
                   radiancefx::sequencer::targetSlotCount> depths {}, phases {};
        bool draggingPhase = false;
        juce::RangedAudioParameter* draggedDialParameter = nullptr;
        float dragStartDialValue = 1.0f;
        int dragStartY = 0;
        float dialDragSensitivity = 120.0f;
        bool dragOver = false;
        bool closingTargetList = false;
        std::unique_ptr<juce::AlertWindow> targetDialog;
        int firstVisibleRow = 0;
        static constexpr int rowHeight = 20;
    };

    SequencerPanel(RadianceAudioProcessor& audioProcessor,
                   LookAndFeel& sharedLookAndFeel,
                   std::function<void(juce::Graphics&, juce::Rectangle<float>)> surroundPainter,
                   std::function<void(const juce::String&)> helpCallback,
                   std::function<juce::Colour()> themeAccentProvider, int bank)
        : processor(audioProcessor), bankIndex(bank),
          paintSurround(std::move(surroundPainter)),
          showHelp(std::move(helpCallback)),
          grid(audioProcessor, sharedLookAndFeel, patternMenuLookAndFeel, showHelp, bankIndex),
          targets(audioProcessor, showHelp, std::move(themeAccentProvider), bankIndex)
    {
        setLookAndFeel(&sharedLookAndFeel);
        patternMenuLookAndFeel.setThemePalette(sharedLookAndFeel.getThemePalette());
        addMouseListener(this, true);
        addAndMakeVisible(grid);
        addAndMakeVisible(targets);
        for (int choice = 0; choice < 3; ++choice)
        {
            auto& button = bankButtons[static_cast<size_t>(choice)];
            dca::compactRadio::configure(button);
            button.getProperties().set("sequencerBankSelector", true);
            button.setButtonText("SEQ " + juce::String(choice + 1));
            button.setName("Sequencer " + juce::String(choice + 1));
            button.setTooltip("Select the sequencer to edit; enabled sequencers run together");
            button.setClickingTogglesState(false);
            button.setToggleState(choice == bankIndex, juce::dontSendNotification);
            button.onClick = [this, choice] { if (onBankSelected != nullptr) onBankSelected(choice); };
            addAndMakeVisible(button);

            auto& power = bankPowerButtons[static_cast<size_t>(choice)];
            power.setButtonText({});
            power.setName("Sequencer " + juce::String(choice + 1) + " Power");
            power.setTooltip("Enable or disable modulation for sequencer " + juce::String(choice + 1));
            power.setClickingTogglesState(true);
            power.getProperties().set("statusLedOnly", true);
            power.getProperties().set("sequencerBankPower", true);
            power.getProperties().set("activeColour", powerLedColour.toString());
            power.getProperties().set("midiLearnId", radiancefx::sequencer::bankId("sequencerEnabled", choice));
            addAndMakeVisible(power);
        }
        const std::array<juce::Component*, 36> components
        {{ &hostSync, &bipolarButton,
           &animateButton, &gateModeButtons[0], &gateModeButtons[1],
           &gateModeButtons[2], &gateModeButtons[3],
           &waveformBox, &userSequenceBox, &directionBox,
           &rateSlider, &startSlider, &endSlider, &attackSlider,
           &releaseSlider, &peakSlider, &moveSlider,
           &startLabel, &endLabel, &attackLabel, &releaseLabel,
           &peakLabel, &moveLabel, &shortGateLabel, &longGateLabel,
           &nudgeLeft, &nudgeRight, &gateNudgeLeft, &gateNudgeRight,
           &rangeLinkButton,
           &shortGateSlider, &longGateSlider, &gateAttackSlider, &gateReleaseSlider,
           &gateAttackLabel, &gateReleaseLabel }};
        for (auto* component : components)
            addAndMakeVisible(component);

        waveformBox.getProperties().set("midiLearnId", radiancefx::sequencer::bankId("sequencerWaveform", bankIndex));
        userSequenceBox.getProperties().set("midiLearnId", radiancefx::sequencer::bankId("sequencerUserSequence", bankIndex));
        directionBox.getProperties().set("midiLearnId", radiancefx::sequencer::bankId("sequencerDirection", bankIndex));
        hostSync.getProperties().set("midiLearnId", radiancefx::sequencer::bankId("sequencerHostSync", bankIndex));
        rangeLinkButton.getProperties().set("midiLearnId", radiancefx::sequencer::bankId("sequencerRangeLink", bankIndex));
        hostSync.setButtonText("HOST SYNC");
        bipolarButton.setButtonText("UNIPOLAR +");
        animateButton.setButtonText("ANIMATE");
        hostSync.setName("Host Sync");
        bipolarButton.setName("Sequencer Polarity");
        animateButton.setName("Animate");
        waveformBox.setName("Waveform");
        userSequenceBox.setName("User Sequence");
        directionBox.setName("Direction");
        rateSlider.setName("Rate");
        startSlider.setName("Start");
        endSlider.setName("End");
        rangeLinkButton.setName("Start / End Link");
        attackSlider.setName("Sequencer Attack");
        releaseSlider.setName("Sequencer Release");
        peakSlider.setName("Depth");
        moveSlider.setName("Offset");
        shortGateSlider.setName("Short Gate");
        longGateSlider.setName("Long Gate");
        gateAttackSlider.setName("Gate Attack");
        gateReleaseSlider.setName("Gate Release");
        grid.setName("Steps");
        targets.setName("Targets");
        for (auto* button : { &hostSync, &bipolarButton,
                              &animateButton })
        {
            button->setClickingTogglesState(true);
            button->setColour(juce::ToggleButton::textColourId,
                              knobLabelColour);
            button->getProperties().set("activeColour",
                                        controlAccentColour.toString());
            button->getProperties().set("sequencerLabelStyle", true);
        }
        hostSync.getProperties().set("activeColour",
                                     juce::Colour(0xffffad42).toString());
        bipolarButton.setClickingTogglesState(false);
        bipolarButton.setToggleState(true, juce::dontSendNotification);
        for (auto* button : { &hostSync, &animateButton, &bipolarButton })
            button->getProperties().set("smallSequencerLed", true);
        const std::array<juce::String, 4> gateModeNames { "INPUT", "EFFECT", "OUTPUT", "OFF" };
        for (std::size_t i = 0; i < gateModeButtons.size(); ++i)
        {
            auto& button = gateModeButtons[i];
            button.setButtonText(gateModeNames[i]);
            button.setName("Gate Mode: " + gateModeNames[i]);
            dca::compactRadio::configure(button);
            button.setClickingTogglesState(false);
            button.getProperties().set("midiLearnId", "sequencerGateMode");
        }
        nudgeLeft.getProperties().set("midiLearnId", radiancefx::sequencer::bankId("sequencerStepNudge", bankIndex));
        nudgeRight.getProperties().set("midiLearnId", radiancefx::sequencer::bankId("sequencerStepNudge", bankIndex));
        gateNudgeLeft.getProperties().set("midiLearnId", "sequencerGateNudge");
        gateNudgeRight.getProperties().set("midiLearnId", "sequencerGateNudge");
        nudgeLeft.setName("Nudge pattern left");
        nudgeRight.setName("Nudge pattern right");
        gateNudgeLeft.setName("Nudge Gates left");
        gateNudgeRight.setName("Nudge Gates right");
        for (auto* button : { &nudgeLeft, &nudgeRight,
                              &gateNudgeLeft, &gateNudgeRight })
            button->setClickingTogglesState(false);
        nudgeLeft.getProperties().set("presetArrowDirection", -1);
        nudgeRight.getProperties().set("presetArrowDirection", 1);
        gateNudgeLeft.getProperties().set("presetArrowDirection", -1);
        gateNudgeRight.getProperties().set("presetArrowDirection", 1);
        for (auto* button : { &nudgeLeft, &nudgeRight,
                              &gateNudgeLeft, &gateNudgeRight })
            button->getProperties().set("compactPresetArrow", true);
        rangeLinkButton.setButtonText({});
        rangeLinkButton.setClickingTogglesState(true);
        rangeLinkButton.getProperties().set("rangeLinkIcon", true);
        rangeLinkButton.getProperties().set("yellowActive", true);
        rangeLinkButton.getProperties().set("compactRangeLink", true);
        rangeLinkButton.getProperties().set("activeColour",
                                             controlAccentColour.toString());
        nudgeLeft.onClick = [this] { grid.nudge(-1); };
        nudgeRight.onClick = [this] { grid.nudge(1); };
        gateNudgeLeft.onClick = [this] { grid.nudgeGates(-1); };
        gateNudgeRight.onClick = [this] { grid.nudgeGates(1); };

        hostSync.setTooltip("Synchronise the sequencer clock to the host tempo");
        bipolarButton.setTooltip(
            "Cycle target movement between Unipolar +, Bipolar and Unipolar -");
        animateButton.setTooltip(
            "Animate assigned controls without changing their stored values");
        animateButton.onClick = [this]
        {
            updateAnimatedControls();
            if (onAnimateChanged != nullptr)
                onAnimateChanged();
        };
        waveformBox.setTooltip("Replace the steps with a generated waveform");
        userSequenceBox.setTooltip("Load a saved user sequence");
        rateSlider.setTooltip("Set the sequencer rate");
        startSlider.setTooltip("Set the first step in the playback range");
        rangeLinkButton.setTooltip("Link Start and End so the range moves without changing length");
        endSlider.setTooltip("Set the last step in the playback range");
        directionBox.setTooltip("Choose the sequencer playback direction; Once plays the range once per MIDI note-on.");
        attackSlider.setTooltip("Smooth the rising edge between sequence steps");
        releaseSlider.setTooltip("Smooth the falling edge between sequence steps");
        peakSlider.setTooltip("Move all steps toward neutral or full scale; 0% restores the original curve");
        moveSlider.setTooltip("Offset the complete sequence up or down");
        nudgeLeft.setTooltip("Move the step values one position left");
        nudgeRight.setTooltip("Move the step values one position right");
        gateNudgeLeft.setTooltip("Move the Gate states one position left");
        gateNudgeRight.setTooltip("Move the Gate states one position right");
        shortGateSlider.setTooltip(
            "Set how much of a step remains open in Short Gate mode");
        longGateSlider.setTooltip(
            "Set how much of a step remains open in Long Gate mode");
        gateAttackSlider.setTooltip("Smooth the opening edge of each Gate pulse (ms time constant)");
        gateReleaseSlider.setTooltip("Smooth the closing edge of each Gate pulse (ms time constant)");
        gateModeButtons[0].setTooltip("Gate the input signal before the effect");
        gateModeButtons[1].setTooltip("Gate the effect signal only");
        gateModeButtons[2].setTooltip("Gate the complete output signal");
        gateModeButtons[3].setTooltip("Bypass Gate processing");

        // These headings are painted, so give them invisible help hit areas
        // with the same descriptions as their corresponding controls.
        const std::array<juce::Component*, 2> headingControls
        {{ &rateSlider, &directionBox }};
        for (size_t i = 0; i < headingControls.size(); ++i)
        {
            auto& heading = headingHelpAreas[i];
            auto* control = headingControls[i];
            heading.setName(control->getName());
            if (auto* tooltip = dynamic_cast<juce::TooltipClient*>(control))
                heading.setTooltip(tooltip->getTooltip());
            heading.setInterceptsMouseClicks(true, false);
            addAndMakeVisible(heading);
        }

        const auto configureTargetLabel = [](ParameterDragLabel& label,
                                             const juce::String& text,
                                             const juce::String& parameterId)
        {
            label.setText(text, juce::dontSendNotification);
            label.setName(text);
            label.setJustificationType(juce::Justification::centred);
            label.setFont(juce::Font(juce::FontOptions(
                10.5f, juce::Font::bold)));
            label.setColour(juce::Label::textColourId, knobLabelColour);
            label.setInterceptsMouseClicks(true, false);
            label.parameterIdProvider = [parameterId] { return parameterId; };
            label.setTooltip("Drag " + text
                             + " onto a sequencer target slot");
        };
        configureTargetLabel(startLabel, "START", radiancefx::sequencer::bankId("sequencerStart", bankIndex));
        configureTargetLabel(endLabel, "END", radiancefx::sequencer::bankId("sequencerEnd", bankIndex));
        configureTargetLabel(attackLabel, "SQ ATT", radiancefx::sequencer::bankId("sequencerAttack", bankIndex));
        configureTargetLabel(releaseLabel, "SQ REL", radiancefx::sequencer::bankId("sequencerRelease", bankIndex));
        configureTargetLabel(peakLabel, "DEPTH", radiancefx::sequencer::bankId("sequencerPeak", bankIndex));
        configureTargetLabel(moveLabel, "OFFSET", radiancefx::sequencer::bankId("sequencerMove", bankIndex));
        configureTargetLabel(shortGateLabel, "SHORT",
                             "sequencerGateShortLength");
        configureTargetLabel(longGateLabel, "LONG",
                             "sequencerGateLongLength");
        configureTargetLabel(gateAttackLabel, "GT ATT", "sequencerGateAttack");
        configureTargetLabel(gateReleaseLabel, "GT REL", "sequencerGateRelease");
        gateAttackLabel.setName(gateAttackSlider.getName());
        gateAttackLabel.setTooltip(gateAttackSlider.getTooltip());
        gateReleaseLabel.setName(gateReleaseSlider.getName());
        gateReleaseLabel.setTooltip(gateReleaseSlider.getTooltip());
        startLabel.setName(startSlider.getName());
        startLabel.setTooltip(startSlider.getTooltip());
        endLabel.setName(endSlider.getName());
        endLabel.setTooltip(endSlider.getTooltip());
        attackLabel.setName(attackSlider.getName());
        attackLabel.setTooltip(attackSlider.getTooltip());
        releaseLabel.setName(releaseSlider.getName());
        releaseLabel.setTooltip(releaseSlider.getTooltip());
        peakLabel.setName(peakSlider.getName());
        peakLabel.setTooltip(peakSlider.getTooltip());
        moveLabel.setName(moveSlider.getName());
        moveLabel.setTooltip(moveSlider.getTooltip());
        shortGateLabel.setName(shortGateSlider.getName());
        shortGateLabel.setTooltip(shortGateSlider.getTooltip());
        longGateLabel.setName(longGateSlider.getName());
        longGateLabel.setTooltip(longGateSlider.getTooltip());

        dca::addSortedChoices(waveformBox, {
            "Saw", "Saw Double", "Saw Down", "Saw Down Double", "Sine", "Sine Double",
            "Triangle", "Triangle Double", "Pulse 25", "Pulse 25 Double", "Square",
            "Square Double", "Pulse 75", "Pulse 75 Double" });
        waveformBox.setTextWhenNothingSelected("WAVEFORM");
        waveformBox.onChange = [this]
        {
            if (const int id = waveformBox.getSelectedId(); id > 0)
                processor.selectWaveform(id - 1, true, bankIndex);
            displayedWaveform = processor.getSelectedWaveform(bankIndex);
            grid.repaint();
        };
        displayedWaveform = processor.getSelectedWaveform(bankIndex);
        waveformBox.setSelectedId(displayedWaveform + 1, juce::dontSendNotification);

        dca::addSortedChoices(directionBox, { "Forward", "Bounce", "Reverse", "Played", "Random", "Once" });
        const std::array<juce::ComboBox*, 3> sequenceBoxes { &waveformBox, &userSequenceBox, &directionBox };
        for (auto* box : sequenceBoxes)
        {
            box->setJustificationType(juce::Justification::centred);
            box->setColour(juce::ComboBox::backgroundColourId,
                           juce::Colour(0xff19151f));
            box->setColour(juce::ComboBox::textColourId, knobValueColour);
            box->setColour(juce::ComboBox::outlineColourId, knobTrackColour);
            box->setColour(juce::ComboBox::arrowColourId,
                           knobIndicatorColour);
            box->setScrollWheelEnabled(true);
            box->getProperties().set("compactClosedCombo", true);
        }
        directionAttachment = std::make_unique<dca::SortedChoiceAttachment>(
            *processor.parameters.getParameter(radiancefx::sequencer::bankId("sequencerDirection", bankIndex)), directionBox);
        hostSyncAttachment = std::make_unique<
            juce::AudioProcessorValueTreeState::ButtonAttachment>(
                processor.parameters, radiancefx::sequencer::bankId("sequencerHostSync", bankIndex), hostSync);
        for (int choice = 0; choice < 3; ++choice)
        {
            const auto index = static_cast<size_t>(choice);
            bankPowerAttachments[index] = std::make_unique<
                juce::AudioProcessorValueTreeState::ButtonAttachment>(
                    processor.parameters, radiancefx::sequencer::bankId("sequencerEnabled", choice), bankPowerButtons[index]);
        }
        bankPowerButtons[static_cast<size_t>(bankIndex)].onStateChange = [this]
        {
            updateSequencerControlEnablement();
        };
        updateSequencerControlEnablement();
        auto* bipolarParameter = processor.parameters.getParameter(
            radiancefx::sequencer::bankId("sequencerBipolar", bankIndex));
        auto* negativeParameter = processor.parameters.getParameter(
            radiancefx::sequencer::bankId("sequencerUnipolarNegative", bankIndex));
        jassert(bipolarParameter != nullptr && negativeParameter != nullptr);
        if (bipolarParameter != nullptr && negativeParameter != nullptr)
        {
            bipolarModeAttachment = std::make_unique<juce::ParameterAttachment>(
                *bipolarParameter,
                [this](float)
                {
                    if (! updatingPolarityParameters)
                        syncPolarityFromParameters();
                }, nullptr);
            negativeModeAttachment = std::make_unique<juce::ParameterAttachment>(
                *negativeParameter,
                [this](float)
                {
                    if (! updatingPolarityParameters)
                        syncPolarityFromParameters();
                }, nullptr);
            bipolarButton.onClick = [this] { cyclePolarityMode(); };
            bipolarModeAttachment->sendInitialUpdate();
            negativeModeAttachment->sendInitialUpdate();
            syncPolarityFromParameters();
        }
        rangeLinkAttachment = std::make_unique<
            juce::AudioProcessorValueTreeState::ButtonAttachment>(
                processor.parameters, radiancefx::sequencer::bankId("sequencerRangeLink", bankIndex), rangeLinkButton);
        if (auto* gateModeParameter = processor.parameters.getParameter(
                "sequencerGateMode"))
        {
            gateModeAttachment = std::make_unique<juce::ParameterAttachment>(
                *gateModeParameter,
                [this](float)
                {
                    if (! updatingGateModeParameter)
                        syncGateModeFromParameter();
                }, nullptr);
            for (std::size_t i = 0; i < gateModeButtons.size(); ++i)
                gateModeButtons[i].onClick = [this, i] { selectGateMode(static_cast<int>(i)); };
            gateModeAttachment->sendInitialUpdate();
            syncGateModeFromParameter();
        }

        configureKnob(rateSlider, 0.0, 13.0, 1.0);
        configureKnob(startSlider, 1.0, 31.0, 1.0);
        configureKnob(endSlider, 2.0, 32.0, 1.0);
        configureKnob(attackSlider, 0.0, 1.0, 0.0);
        configureKnob(releaseSlider, 0.0, 1.0, 0.0);
        attackSlider.textFromValueFunction
            = releaseSlider.textFromValueFunction
            = [](double value)
            {
                return juce::String(juce::roundToInt(value * 100.0)) + "%";
            };
        attackSlider.valueFromTextFunction
            = releaseSlider.valueFromTextFunction
            = [](const juce::String& text)
            {
                const double entered = text.getDoubleValue();
                return juce::jlimit(0.0, 1.0,
                                    entered > 1.0 || text.containsChar('%')
                                        ? entered * 0.01 : entered);
            };
        attackSlider.setTextBoxStyle(
            juce::Slider::TextBoxBelow, false, 52, 14);
        releaseSlider.setTextBoxStyle(
            juce::Slider::TextBoxBelow, false, 52, 14);
        configureKnob(shortGateSlider, 0.10, 0.60, 0.0);
        configureKnob(longGateSlider, 0.65, 0.95, 0.0);
        shortGateSlider.setDoubleClickReturnValue(true, 0.50);
        longGateSlider.setDoubleClickReturnValue(true, 0.90);
        for (auto* slider : { &gateAttackSlider, &gateReleaseSlider })
        {
            configureKnob(*slider, 1.0, 100.0, 0.0);
            slider->setDoubleClickReturnValue(true, 2.0);
            slider->textFromValueFunction = [](double value)
            {
                return (std::abs(value - std::round(value)) < 0.0001 ? juce::String(juce::roundToInt(value)) : juce::String(value, 1)) + "ms";
            };
            slider->valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        }
        configureKnob(peakSlider, -1.0, 1.0, 0.0);
        configureKnob(moveSlider, -1.0, 1.0, 0.0);
        peakSlider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 14);
        moveSlider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 14);
        peakSlider.setScrollWheelEnabled(true);
        moveSlider.setScrollWheelEnabled(true);
        peakSlider.setBipolarCentreDetent(0.0, 0.03);
        peakSlider.setDoubleClickReturnValue(true, 0.0);
        moveSlider.setBipolarCentreDetent(0.0, 0.03);
        rateAttachment = makeSliderAttachment(radiancefx::sequencer::bankId("sequencerRate", bankIndex), rateSlider);
        startAttachment = makeSliderAttachment(radiancefx::sequencer::bankId("sequencerStart", bankIndex), startSlider);
        endAttachment = makeSliderAttachment(radiancefx::sequencer::bankId("sequencerEnd", bankIndex), endSlider);
        attackAttachment = makeSliderAttachment(radiancefx::sequencer::bankId("sequencerAttack", bankIndex), attackSlider);
        releaseAttachment = makeSliderAttachment(radiancefx::sequencer::bankId("sequencerRelease", bankIndex), releaseSlider);
        peakAttachment = makeSliderAttachment(radiancefx::sequencer::bankId("sequencerPeak", bankIndex), peakSlider);
        moveAttachment = makeSliderAttachment(radiancefx::sequencer::bankId("sequencerMove", bankIndex), moveSlider);
        shortGateAttachment = makeSliderAttachment(
            "sequencerGateShortLength", shortGateSlider);
        longGateAttachment = makeSliderAttachment(
            "sequencerGateLongLength", longGateSlider);
        configureSavedReset(rateSlider, radiancefx::sequencer::bankId("sequencerRate", bankIndex));
        configureSavedReset(startSlider, radiancefx::sequencer::bankId("sequencerStart", bankIndex));
        configureSavedReset(endSlider, radiancefx::sequencer::bankId("sequencerEnd", bankIndex));
        configureSavedReset(attackSlider, radiancefx::sequencer::bankId("sequencerAttack", bankIndex));
        configureSavedReset(releaseSlider, radiancefx::sequencer::bankId("sequencerRelease", bankIndex));
        configureSavedReset(peakSlider, radiancefx::sequencer::bankId("sequencerPeak", bankIndex));
        configureSavedReset(moveSlider, radiancefx::sequencer::bankId("sequencerMove", bankIndex));
        configureSavedReset(shortGateSlider, "sequencerGateShortLength");
        configureSavedReset(longGateSlider, "sequencerGateLongLength");
        gateAttackAttachment = makeSliderAttachment("sequencerGateAttack", gateAttackSlider);
        gateReleaseAttachment = makeSliderAttachment("sequencerGateRelease", gateReleaseSlider);
        configureSavedReset(gateAttackSlider, "sequencerGateAttack");
        configureSavedReset(gateReleaseSlider, "sequencerGateRelease");
        gateAttackSlider.updateText();
        gateReleaseSlider.updateText();
        linkedRangeLength = juce::jmax(
            1, juce::roundToInt(endSlider.getValue()
                               - startSlider.getValue()));
        rangeLinkButton.onClick = [this]
        {
            if (rangeLinkButton.getToggleState())
                linkedRangeLength = juce::jmax(
                    1, juce::roundToInt(endSlider.getValue()
                                       - startSlider.getValue()));
        };
        startSlider.onValueChange = [this]
        {
            if (! rangeLinkButton.getToggleState() || updatingLinkedRange)
                return;
            const juce::ScopedValueSetter<bool> guard(updatingLinkedRange, true);
            const int startValue = juce::roundToInt(startSlider.getValue());
            const int requestedEnd = startValue + linkedRangeLength;
            if (requestedEnd <= radiancefx::sequencer::stepCount)
                endSlider.setValue(requestedEnd, juce::sendNotificationSync);
            else
                startSlider.setValue(radiancefx::sequencer::stepCount
                                         - linkedRangeLength,
                                     juce::sendNotificationSync);
        };
        endSlider.onValueChange = [this]
        {
            if (! rangeLinkButton.getToggleState() || updatingLinkedRange)
                return;
            const juce::ScopedValueSetter<bool> guard(updatingLinkedRange, true);
            const int endValue = juce::roundToInt(endSlider.getValue());
            const int requestedStart = endValue - linkedRangeLength;
            if (requestedStart >= 1)
                startSlider.setValue(requestedStart, juce::sendNotificationSync);
            else
                endSlider.setValue(1 + linkedRangeLength,
                                   juce::sendNotificationSync);
        };
        rateSlider.textFromValueFunction = [](double value)
        {
            static const std::array<const char*, 14> names
            { "1/128", "1/64T", "1/64", "1/32T", "1/32", "1/16T",
              "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2T", "1/2", "1/1" };
            return juce::String(names[static_cast<size_t>(juce::jlimit(
                0, 13, juce::roundToInt(value)))]);
        };
        peakSlider.textFromValueFunction = moveSlider.textFromValueFunction
            = [](double value)
            {
                const auto percent = value * 100.0;
                return std::abs(percent) < 0.05
                    ? juce::String("0%")
                    : juce::String(percent, 1) + "%";
            };
        peakSlider.valueFromTextFunction = moveSlider.valueFromTextFunction
            = [](const juce::String& text) { return juce::jlimit(-1.0, 1.0, 0.01 * static_cast<double>(text.getFloatValue())); };
        shortGateSlider.textFromValueFunction
            = longGateSlider.textFromValueFunction
            = [](double value) { return juce::String(juce::roundToInt(value * 100.0)) + "%"; };
        attackSlider.updateText();
        releaseSlider.updateText();
        peakSlider.updateText();
        moveSlider.updateText();

        grid.onSaveRequested = [this] { saveUserSequence(); };
        userSequenceBox.setTextWhenNothingSelected("USER");
        userSequenceBox.onChange = [this] { loadSelectedUserSequence(); };
        refreshUserSequences();
        updateAccent();
    }

    ~SequencerPanel() override
    {
        sequenceFileChooser.reset();
        removeMouseListener(this);
        setLookAndFeel(nullptr);
    }

    juce::Colour getAccent() const noexcept { return accent; }
    bool getAnimate() const noexcept
    {
        return animateButton.getToggleState();
    }
    void setAnimate(bool shouldAnimate)
    {
        animateButton.setToggleState(shouldAnimate,
                                     juce::dontSendNotification);
        updateAnimatedControls();
    }
    std::function<void()> onAnimateChanged;
    std::function<void(int)> onBankSelected;
    bool isSequenceChooserActive() const noexcept { return sequenceChooserActive; }

    void refreshComponentTheme(const templateTheme::Palette& palette)
    {
        patternMenuLookAndFeel.setThemePalette(palette);
        updateAccent();
        grid.repaint(); targets.repaint(); repaint();
    }

    void updateTargetHighlights()
    {
        const auto update = [this](ParameterDragLabel& label)
        {
            const auto parameterId = label.parameterIdProvider != nullptr
                ? label.parameterIdProvider() : juce::String();
            const int assignedBank = processor.assignedSequencerBank(radiancefx::sequencer::targetChoiceForParameter(parameterId));
            label.setTargetAppearance(assignedBank >= 0, assignedBank >= 0 ? processor.sequencerColour(assignedBank) : accent);
        };
        update(startLabel);
        update(endLabel);
        update(attackLabel);
        update(releaseLabel);
        update(peakLabel);
        update(moveLabel);
        update(shortGateLabel);
        update(longGateLabel);
        update(gateAttackLabel);
        update(gateReleaseLabel);
    }
    void timerTick()
    {
        if (displayedWaveform != processor.getSelectedWaveform(bankIndex))
        {
            displayedWaveform = processor.getSelectedWaveform(bankIndex);
            waveformBox.setSelectedId(displayedWaveform + 1, juce::dontSendNotification);
        }
        const auto now = juce::Time::getMillisecondCounter();
        if (now - lastUserRefresh >= 500u && !userSequenceBox.isPopupActive())
        {
            lastUserRefresh = now;
            refreshUserSequences();
        }
        if (displayedUserSequence != processor.getSelectedUserSequence(bankIndex))
        {
            displayedUserSequence = processor.getSelectedUserSequence(bankIndex);
            userSequenceBox.setSelectedItemIndex(userSequenceFiles.indexOf(displayedUserSequence), juce::dontSendNotification);
        }
        updateSequencerControlEnablement();
        if (! updatingPolarityParameters)
            syncPolarityFromParameters();
        if (! updatingGateModeParameter)
            syncGateModeFromParameter();
        grid.repaint();
        targets.repaint();
        updateAnimatedControls();
    }

    void paint(juce::Graphics& graphics) override
    {
        if (paintSurround != nullptr)
            paintSurround(graphics, getLocalBounds().toFloat());
        const auto panelColour = templateTheme::colour(
            templateTheme::getPalette(getLookAndFeel()), templateTheme::sequencerPanelBackground);
        const auto drawPanel = [this, &graphics, panelColour](juce::Rectangle<float> area)
        {
            graphics.setColour(panelColour);
            graphics.fillRoundedRectangle(area, 8.0f);
            graphics.setColour(templateTheme::ink(*this, knobTrackColour));
            graphics.drawRoundedRectangle(area, 8.0f, 1.0f);
        };
        drawPanel({ 10.0f, 10.0f, static_cast<float>(getWidth() - 20), 68.0f });
        drawPanel({ 10.0f, 84.0f, static_cast<float>(getWidth() - 20), 152.0f });
        graphics.setColour(timingControlsEnabled
            ? templateTheme::ink(*this, knobLabelColour) : sequencerDisabledText(*this));
        graphics.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        graphics.drawText("RATE", 301, 11, 52, 13,
                          juce::Justification::centred);
        graphics.drawText("DIRECTION", 472, 11, 100, 13,
                          juce::Justification::centred);
        graphics.setColour(sequencerControlsEnabled
            ? templateTheme::ink(*this, knobLabelColour) : sequencerDisabledText(*this));
        graphics.drawText("STEPS", 12, 190, 58, 13,
                          juce::Justification::centred);
        graphics.setColour(gateControlsEnabled
            ? templateTheme::ink(*this, knobLabelColour) : sequencerDisabledText(*this));
        graphics.drawText("GATE", 70, 190, 62, 13,
                          juce::Justification::centred);
    }

    void resized() override
    {
        for (int choice = 0; choice < 3; ++choice)
        {
            const auto index = static_cast<size_t>(choice);
            bankPowerButtons[index].setBounds(16, 17 + choice * 20, 16, 16);
            bankButtons[index].setBounds(34, 15 + choice * 20, 64, 18);
        }
        hostSync.setBounds(100, 14, 88, 24);
        animateButton.setBounds(220, 14, 68, 24);
        waveformBox.setBounds(99, 45, 90, 20);
        userSequenceBox.setBounds(210, 45, 90, 20);
        headingHelpAreas[0].setBounds(301, 11, 52, 13);
        headingHelpAreas[1].setBounds(472, 11, 100, 13);
        rateSlider.setBounds(305, 26, 44, 48);
        startLabel.setCaptionBounds({ 353, 11, 52, 13 });
        startSlider.setBounds(357, 26, 44, 48);
        rangeLinkButton.setBounds(402, 33, 18, 18);
        endLabel.setCaptionBounds({ 419, 11, 52, 13 });
        endSlider.setBounds(423, 26, 44, 48);
        directionBox.setBounds(477, 33, 90, 20);
        shortGateLabel.setCaptionBounds({ 656, 11, 56, 13 });
        shortGateSlider.setBounds(662, 26, 44, 48);
        longGateLabel.setCaptionBounds({ 714, 11, 56, 13 });
        longGateSlider.setBounds(720, 26, 44, 48);
        gateAttackLabel.setCaptionBounds({ 771, 11, 58, 13 });
        gateAttackSlider.setBounds(774, 26, 52, 48);
        gateReleaseLabel.setCaptionBounds({ 829, 11, 58, 13 });
        gateReleaseSlider.setBounds(832, 26, 52, 48);
        // Four headerless radio rows before the Gate knobs.
        // The shared 10 px ring and 9 px label stay intact; only row pitch is compacted.
        for (std::size_t i = 0; i < gateModeButtons.size(); ++i)
            gateModeButtons[i].setBounds(586, 12 + static_cast<int>(i) * 16, 68, 16);
        bipolarButton.setBounds(12, 88, 118, 24);
        // Anchor every polarity caption to the centred UNIPOLAR + layout.
        // The LED and text origin must not move as the mode changes.
        const juce::Font polarityFont(juce::FontOptions(10.5f, juce::Font::bold));
        const float polarityCaptionWidth = juce::GlyphArrangement::getStringWidth(
            polarityFont, "UNIPOLAR +");
        const float polarityLedDiameter = dca::compactRadio::labelLedDiameter(bipolarButton);
        const float polarityContentX = static_cast<float>(bipolarButton.getWidth()) * 0.5f
            - (polarityLedDiameter + 5.0f + polarityCaptionWidth) * 0.5f;
        bipolarButton.getProperties().set("fixedLedCentreX",
            polarityContentX + polarityLedDiameter * 0.5f);
        attackLabel.setCaptionBounds({ 15, 118, 52, 13 });
        releaseLabel.setCaptionBounds({ 75, 118, 52, 13 });
        peakLabel.setCaptionBounds({ 137, 93, 56, 13 });
        moveLabel.setCaptionBounds({ 137, 167, 56, 13 });
        attackSlider.setBounds(15, 131, 52, 49);
        releaseSlider.setBounds(75, 131, 52, 49);
        peakSlider.setBounds(137, 107, 56, 40);
        moveSlider.setBounds(137, 181, 56, 40);
        nudgeLeft.setBounds(18, 204, 20, 20);
        nudgeRight.setBounds(44, 204, 20, 20);
        gateNudgeLeft.setBounds(78, 204, 20, 20);
        gateNudgeRight.setBounds(104, 204, 20, 20);
        grid.setBounds(194, 92, 554, 136);
        targets.setBounds(754, 92, getWidth() - 772, 136);
    }

    void visitMidiTargetDials(const std::function<void(juce::Component&, const juce::String&, juce::Rectangle<int>, bool)>& visit)
    { if (targets.isShowing()) targets.visitMidiTargetDials(visit); }
private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    void setPolarityMode(int polarityMode)
    {
        polarityMode = juce::jlimit(0, 2, polarityMode);
        displayedPolarityMode = polarityMode;
        grid.setPolarityMode(polarityMode);

        const bool isBipolar = polarityMode == 1;
        const bool isNegative = polarityMode == 2;
        bipolarButton.setButtonText(isBipolar ? "BIPOLAR"
            : (isNegative ? "UNIPOLAR -" : "UNIPOLAR +"));
        bipolarButton.getProperties().set(
            "activeColour",
            (isBipolar ? bipolarLedColour
                       : (isNegative ? unipolarNegativeLedColour
                                     : controlAccentColour)).toString());
        bipolarButton.setToggleState(true, juce::dontSendNotification);
        bipolarButton.repaint();
    }

    void syncPolarityFromParameters()
    {
        const auto* bipolar = processor.parameters.getRawParameterValue(
            radiancefx::sequencer::bankId("sequencerBipolar", bankIndex));
        const auto* negative = processor.parameters.getRawParameterValue(
            radiancefx::sequencer::bankId("sequencerUnipolarNegative", bankIndex));
        const bool isBipolar = bipolar != nullptr && bipolar->load() >= 0.5f;
        const bool isNegative = ! isBipolar && negative != nullptr
            && negative->load() >= 0.5f;
        const int polarityMode = isBipolar ? 1 : (isNegative ? 2 : 0);
        if (displayedPolarityMode == polarityMode)
            return;
        setPolarityMode(polarityMode);
    }

    void cyclePolarityMode()
    {
        if (bipolarModeAttachment == nullptr
            || negativeModeAttachment == nullptr)
            return;

        const int nextMode = (juce::jlimit(0, 2, displayedPolarityMode) + 1) % 3;

        // Advance the label, LED and grid as one state. The two persisted
        // booleans are then written as a canonical pair without exposing the
        // intermediate pair through either attachment callback.
        setPolarityMode(nextMode);
        const juce::ScopedValueSetter<bool> guard(
            updatingPolarityParameters, true);
        negativeModeAttachment->setValueAsCompleteGesture(
            nextMode == 2 ? 1.0f : 0.0f);
        bipolarModeAttachment->setValueAsCompleteGesture(
            nextMode == 1 ? 1.0f : 0.0f);
    }

    void setGateMode(int gateMode)
    {
        gateMode = juce::jlimit(0, 3, gateMode);
        displayedGateMode = gateMode;
        for (std::size_t i = 0; i < gateModeButtons.size(); ++i)
            gateModeButtons[i].setToggleState(static_cast<int>(i) == gateMode,
                                               juce::dontSendNotification);
        updateSequencerControlEnablement();
    }

    void syncGateModeFromParameter()
    {
        const auto* gateMode = processor.parameters.getRawParameterValue(
            "sequencerGateMode");
        const int mode = gateMode != nullptr
            ? juce::jlimit(0, 3, juce::roundToInt(gateMode->load())) : 0;
        if (displayedGateMode != mode)
            setGateMode(mode);
    }

    void selectGateMode(int nextMode)
    {
        if (gateModeAttachment == nullptr || nextMode == displayedGateMode)
            return;

        setGateMode(nextMode);
        const juce::ScopedValueSetter<bool> guard(
            updatingGateModeParameter, true);
        gateModeAttachment->setValueAsCompleteGesture(
            static_cast<float>(nextMode));
    }

    void mouseEnter(const juce::MouseEvent& event) override
    {
        if (showHelp == nullptr)
            return;

        const auto help = controlHelp(event.eventComponent, this);
        if (help.isNotEmpty()) showHelp(help);
    }

    void configureKnob(juce::Slider& slider, double minimum,
                       double maximum, double interval)
    {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 72, 18);
        slider.setRange(minimum, maximum, interval);
        slider.setMouseDragSensitivity(80);
        slider.setColour(juce::Slider::rotarySliderFillColourId,
                         knobIndicatorColour);
        slider.setColour(juce::Slider::textBoxTextColourId, knobValueColour);
        slider.setColour(juce::Slider::textBoxBackgroundColourId,
                         juce::Colours::transparentBlack);
        slider.setColour(juce::Slider::textBoxOutlineColourId,
                         juce::Colours::transparentBlack);
    }

    void updateSequencerControlEnablement()
    {
        const auto* master = processor.parameters.getRawParameterValue("sequencerMasterEnabled");
        const auto* bank = processor.parameters.getRawParameterValue(
            radiancefx::sequencer::bankId("sequencerEnabled", bankIndex));
        const bool shouldEnable = master != nullptr && master->load() >= 0.5f
            && bank != nullptr && bank->load() >= 0.5f;
        const bool gateOn = displayedGateMode >= 0 && displayedGateMode != 3;
        const bool timingOn = shouldEnable || (bankIndex == 0 && gateOn);
        if (controlEnablementInitialized && sequencerControlsEnabled == shouldEnable
            && timingControlsEnabled == timingOn && gateControlsEnabled == gateOn)
            return;

        controlEnablementInitialized = true;
        sequencerControlsEnabled = shouldEnable;
        timingControlsEnabled = timingOn;
        gateControlsEnabled = gateOn;
        const auto setState = [](juce::Component& control, bool editable, bool lit, bool iconOnly = false)
        {
            control.getProperties().set("sequencerDimmed", ! lit);
            control.setEnabled(editable);
            // Text is drawn with the common disabled ink; only icon-only controls
            // use component opacity. Gate controls remain editable even when dim.
            control.setAlpha(! lit && iconOnly ? sequencerDisabledOpacity : 1.0f);
            control.repaint();
        };
        for (auto* control : std::array<juce::Component*, 8> {{
            &hostSync, &directionBox, &rateSlider, &startSlider, &endSlider,
            &startLabel, &endLabel, &rangeLinkButton }})
            setState(*control, timingOn, timingOn, control == &rangeLinkButton);
        for (auto* control : std::array<juce::Component*, 15> {{
            &bipolarButton, &animateButton, &waveformBox, &userSequenceBox,
            &attackSlider, &releaseSlider, &peakSlider, &moveSlider,
            &attackLabel, &releaseLabel, &peakLabel, &moveLabel,
            &nudgeLeft, &nudgeRight, &targets }})
            setState(*control, shouldEnable, shouldEnable,
                     control == &nudgeLeft || control == &nudgeRight);
        for (auto* control : std::array<juce::Component*, 10> {{
            &gateNudgeLeft, &gateNudgeRight, &shortGateLabel, &longGateLabel,
            &shortGateSlider, &longGateSlider, &gateAttackLabel, &gateReleaseLabel,
            &gateAttackSlider, &gateReleaseSlider }})
            setState(*control, true, gateOn,
                     control == &gateNudgeLeft || control == &gateNudgeRight);
        // The shared grid paints its modulation and Gate rows independently.
        for (auto& button : gateModeButtons)
            setState(button, true, true);
        repaint();
    }

    void configureVerticalSlider(juce::Slider& slider, double minimum,
                                 double maximum, double interval)
    {
        slider.setSliderStyle(juce::Slider::LinearVertical);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setRange(minimum, maximum, interval);
        slider.setMouseDragSensitivity(80);
        slider.setColour(juce::Slider::rotarySliderFillColourId,
                         knobIndicatorColour);
    }

    std::unique_ptr<SliderAttachment> makeSliderAttachment(
        const juce::String& id, juce::Slider& slider)
    {
        if (processor.isMidiLearnTarget(id))
            slider.getProperties().set("midiLearnId", id);
        return std::make_unique<SliderAttachment>(processor.parameters,
                                                   id, slider);
    }

    void configureSavedReset(DetentedSlider& slider, juce::String id)
    {
        if (auto* parameter = processor.parameters.getParameter(id))
        {
            const double initValue = parameter->convertFrom0to1(parameter->getDefaultValue());
            slider.onInitReset = [&slider, initValue]
            {
                slider.setValue(initValue, juce::sendNotificationSync);
            };
        }
        slider.onSavedStateReset = [this, &slider, id = std::move(id)]
        {
            const auto saved = processor.getSavedParameterValue(id);
            if (! saved.has_value())
                return false;
            slider.setValue(*saved, juce::sendNotificationSync);
            return true;
        };
    }

    void updateAccent()
    {
        accent = processor.sequencerColour(bankIndex);
        grid.setAccent(accent);
        updateTargetHighlights();
        repaint();
    }

    void updateAnimatedControls()
    {
        const auto update = [this](juce::Slider& slider,
                                   const juce::String& parameterId)
        {
            const auto value = animateButton.getToggleState()
                ? processor.getSequencerAnimatedNormalised(parameterId)
                : std::nullopt;
            auto& sliderProperties = slider.getProperties();
            if (value.has_value())
            {
                const bool changed = ! sliderProperties.contains("animatedNormalised")
                    || std::abs(static_cast<float>(
                           sliderProperties["animatedNormalised"]) - *value)
                           > 0.000001f;
                if (changed)
                {
                    sliderProperties.set("animatedNormalised", *value);
                    slider.repaint();
                }
            }
            else if (sliderProperties.contains("animatedNormalised"))
            {
                sliderProperties.remove("animatedNormalised");
                slider.repaint();
            }
        };
        update(attackSlider, radiancefx::sequencer::bankId("sequencerAttack", bankIndex));
        update(releaseSlider, radiancefx::sequencer::bankId("sequencerRelease", bankIndex));
        update(peakSlider, radiancefx::sequencer::bankId("sequencerPeak", bankIndex));
        update(moveSlider, radiancefx::sequencer::bankId("sequencerMove", bankIndex));
        update(startSlider, radiancefx::sequencer::bankId("sequencerStart", bankIndex));
        update(endSlider, radiancefx::sequencer::bankId("sequencerEnd", bankIndex));
        update(shortGateSlider, "sequencerGateShortLength");
        update(longGateSlider, "sequencerGateLongLength");
        update(gateAttackSlider, "sequencerGateAttack");
        update(gateReleaseSlider, "sequencerGateRelease");
    }

    void refreshUserSequences()
    {
        auto files = processor.listUserSequences();
        if (files == userSequenceFiles) return;
        userSequenceFiles = std::move(files);
        userSequenceBox.clear(juce::dontSendNotification);
        for (int index = 0; index < userSequenceFiles.size(); ++index)
            userSequenceBox.addItem(userSequenceFiles[index].getFileNameWithoutExtension(), index + 1);
        userSequenceBox.setTextWhenNothingSelected("USER");
        displayedUserSequence = processor.getSelectedUserSequence(bankIndex);
        userSequenceBox.setSelectedItemIndex(userSequenceFiles.indexOf(displayedUserSequence), juce::dontSendNotification);
    }

    void loadSelectedUserSequence()
    {
        const int index = userSequenceBox.getSelectedItemIndex();
        if (juce::isPositiveAndBelow(index, userSequenceFiles.size()))
            processor.selectUserSequence(userSequenceFiles[index], true, bankIndex);
        displayedUserSequence = processor.getSelectedUserSequence(bankIndex);
        userSequenceBox.setSelectedItemIndex(userSequenceFiles.indexOf(displayedUserSequence), juce::dontSendNotification);
        grid.repaint();
    }

    void saveUserSequence()
    {
        if (sequenceChooserActive) return;
        sequenceChooserActive = true;
        sequenceFileChooser = std::make_unique<juce::FileChooser>(
            "Save Radiance User Sequence",
            RadianceAudioProcessor::getSequencesDirectory()
                .getChildFile("New Sequence.radianceseq"), "*.radianceseq");
        const juce::Component::SafePointer<SequencerPanel> safeThis(this);
        sequenceFileChooser->launchAsync(
            juce::FileBrowserComponent::saveMode
                | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser)
            {
                const auto chosenFile = chooser.getResult();
                juce::MessageManager::callAsync([safeThis, chosenFile]() mutable
                {
                    if (safeThis == nullptr)
                        return;
                    safeThis->sequenceChooserActive = false;
                    safeThis->sequenceFileChooser.reset();
                    auto file = chosenFile;
                    if (file == juce::File())
                        return;
                    if (! file.hasFileExtension(".radianceseq"))
                        file = file.withFileExtension(".radianceseq");
                    auto xml = std::make_unique<juce::XmlElement>(
                        "RadianceSequence");
                    xml->setAttribute("gateShort",
                        safeThis->shortGateSlider.getValue());
                    xml->setAttribute("gateLong",
                        safeThis->longGateSlider.getValue());
                    xml->setAttribute("gateAttack", safeThis->gateAttackSlider.getValue());
                    xml->setAttribute("gateRelease", safeThis->gateReleaseSlider.getValue());
                    for (int step = 0; step < radiancefx::sequencer::stepCount;
                         ++step)
                    {
                        auto* element = xml->createNewChildElement("Step");
                        element->setAttribute("index", step);
                        const auto read = [&safeThis](const juce::String& id)
                        {
                            auto* parameter = safeThis->processor.parameters
                                .getParameter(id);
                            return parameter != nullptr
                                ? parameter->convertFrom0to1(parameter->getValue())
                                : 0.0f;
                        };
                        element->setAttribute("value", read(
                            radiancefx::sequencer::stepParameterId(step, safeThis->bankIndex)));
                        element->setAttribute("gate", read(
                            radiancefx::sequencer::gateStepParameterId(step)));
                    }
                    if (xml->writeTo(file))
                        safeThis->refreshUserSequences();
                });
            });
    }

    RadianceAudioProcessor& processor;
    const int bankIndex;
    std::function<void(juce::Graphics&, juce::Rectangle<float>)> paintSurround;
    std::function<void(const juce::String&)> showHelp;
    LookAndFeel patternMenuLookAndFeel { true };
    StepGrid grid;
    TargetList targets;
    dca::compactRadio::LedLabelToggle hostSync;
    dca::compactRadio::LedLabelToggle bipolarButton;
    dca::compactRadio::LedLabelToggle animateButton;
    std::array<dca::compactRadio::LedLabelToggle, 4> gateModeButtons;
    std::array<dca::compactRadio::LedLabelToggle, 3> bankButtons, bankPowerButtons;
    juce::ToggleButton rangeLinkButton;
    juce::uint32 lastUserRefresh = 0;
    int displayedWaveform = -1;
    juce::File displayedUserSequence;
    SteppedComboBox waveformBox;
    SteppedComboBox userSequenceBox;
    SteppedComboBox directionBox;
    juce::ToggleButton nudgeLeft;
    juce::ToggleButton nudgeRight;
    juce::ToggleButton gateNudgeLeft;
    juce::ToggleButton gateNudgeRight;
    DetentedSlider rateSlider;
    DetentedSlider startSlider;
    DetentedSlider endSlider;
    DetentedSlider attackSlider;
    DetentedSlider releaseSlider;
    DetentedSlider peakSlider;
    DetentedSlider moveSlider;
    DetentedSlider shortGateSlider;
    DetentedSlider longGateSlider;
    DetentedSlider gateAttackSlider, gateReleaseSlider;
    std::array<juce::Label, 2> headingHelpAreas;
    ParameterDragLabel startLabel;
    ParameterDragLabel endLabel;
    ParameterDragLabel attackLabel;
    ParameterDragLabel releaseLabel;
    ParameterDragLabel peakLabel;
    ParameterDragLabel moveLabel;
    ParameterDragLabel shortGateLabel;
    ParameterDragLabel longGateLabel;
    ParameterDragLabel gateAttackLabel, gateReleaseLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        hostSyncAttachment, rangeLinkAttachment;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 3> bankPowerAttachments;
    std::unique_ptr<juce::ParameterAttachment> bipolarModeAttachment,
        negativeModeAttachment, gateModeAttachment;
    std::unique_ptr<dca::SortedChoiceAttachment> directionAttachment;
    std::unique_ptr<SliderAttachment> rateAttachment, startAttachment,
        endAttachment, attackAttachment, releaseAttachment, peakAttachment,
        moveAttachment, shortGateAttachment, longGateAttachment, gateAttackAttachment, gateReleaseAttachment;
    juce::Array<juce::File> userSequenceFiles;
    std::unique_ptr<juce::FileChooser> sequenceFileChooser;
    bool sequenceChooserActive = false;
    juce::Colour accent { 0xff34d6c6 };
    int linkedRangeLength = radiancefx::sequencer::stepCount - 1;
    int displayedPolarityMode = -1;
    int displayedGateMode = -1;
    bool updatingPolarityParameters = false;
    bool updatingGateModeParameter = false;
    bool updatingLinkedRange = false;
    bool sequencerControlsEnabled = true;
    bool timingControlsEnabled = true;
    bool gateControlsEnabled = true;
    bool controlEnablementInitialized = false;
};

void RadianceAudioProcessorEditor::PresetDisplayLabel::paint(
    juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(findColour(juce::Label::backgroundColourId));
    g.fillRoundedRectangle(bounds, 3.0f);
    g.setColour(findColour(juce::Label::outlineColourId));
    g.drawRoundedRectangle(bounds, 3.0f, 1.0f);
    g.setColour(isEnabled()
        ? findColour(juce::Label::textColourId)
        : findColour(juce::Label::textColourId).darker(0.45f));
    g.setFont(getFont());
    g.drawFittedText(getText(), getLocalBounds().reduced(6, 1),
                     getJustificationType(), 1, 1.0f);
}

void RadianceAudioProcessorEditor::PresetDisplayLabel::mouseDown(
    const juce::MouseEvent& event)
{
    if (isEnabled() && event.mods.isLeftButtonDown() && onShowMenu != nullptr)
        onShowMenu();
}

void RadianceAudioProcessorEditor::PresetDisplayLabel::mouseWheelMove(
    const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (! isEnabled() || onStep == nullptr
        || std::abs(wheel.deltaY) < 0.0001f)
        return;

    const int direction = wheel.deltaY > 0.0f ? -1 : 1;
    const auto now = juce::Time::getMillisecondCounter();
    if (direction == lastWheelDirection && now - lastWheelTimeMs < 100u)
        return;

    lastWheelDirection = direction;
    lastWheelTimeMs = now;
    onStep(direction);
}

void RadianceAudioProcessorEditor::ParameterDragLabel::setTargetAppearance(
    bool assigned, juce::Colour accent)
{
    if (targetAssigned == assigned && targetAccent == accent)
        return;

    targetAssigned = assigned;
    targetAccent = accent;
    refreshThemeColour();
    repaint();
}

void RadianceAudioProcessorEditor::ParameterDragLabel::refreshThemeColour()
{
    setColour(juce::Label::textColourId, targetAssigned ? targetAccent : templateTheme::ink(*this,knobLabelColour));
}

radiancefx::captionLayout::Extents
RadianceAudioProcessorEditor::ParameterDragLabel::naturalInlineExtents(int minimumHalf) const
{
    const auto captionFont = getFont();
    auto caption = getText().trim();
    while (caption.startsWith("::"))
        caption = caption.substring(2).trimStart();
    const float captionWidth = juce::GlyphArrangement::getStringWidth(captionFont, caption);
    const float markerWidth = juce::GlyphArrangement::getStringWidth(captionFont, "::");
    return radiancefx::captionLayout::naturalExtents(captionWidth, markerWidth,
                                                      dragHandleRight, minimumHalf);
}

void RadianceAudioProcessorEditor::ParameterDragLabel::setCaptionBounds(juce::Rectangle<int> bounds)
{
    const auto id = parameterIdProvider != nullptr ? parameterIdProvider() : juce::String();
    if (radiancefx::sequencer::targetChoiceForParameter(id) <= 0)
    {
        captionCentreX = -1;
        setBounds(bounds);
        return;
    }
    const auto extents = naturalInlineExtents();
    captionCentreX = extents.left;
    setBounds(bounds.getCentreX() - extents.left, bounds.getY(),
              extents.left + extents.right, bounds.getHeight());
}

void RadianceAudioProcessorEditor::ParameterDragLabel::paint(
    juce::Graphics& graphics)
{
    const auto parameterId = parameterIdProvider != nullptr
        ? parameterIdProvider() : juce::String();
    const bool draggable = radiancefx::sequencer::targetChoiceForParameter(
        parameterId) > 0;
    if (! draggable)
    {
        if (! dragHandleOnly)
            juce::Label::paint(graphics);
        return;
    }

    auto colour = targetAssigned ? targetAccent : templateTheme::ink(*this, knobLabelColour);
    if (sequencerDimmed(*this))
        colour = sequencerDisabledText(*this);
    else if (! isEnabled())
        colour = colour.darker(0.42f);

    auto caption = dragHandleOnly ? juce::String() : getText().trim();
    // The renderer owns the marker; a legacy prefixed caption must not duplicate it.
    while (caption.startsWith("::"))
        caption = caption.substring(2).trimStart();
    graphics.setColour(colour);
    const auto labelFont = getFont();
    graphics.setFont(labelFont);
    if (caption.isEmpty())
    {
        graphics.drawText("::", getLocalBounds(), juce::Justification::centred, false);
        return;
    }

    // Same inline marker convention as the shared Template. The actual
    // caption remains centred on its knob, independent of the marker.
    const int centre = captionCentreX >= 0 ? captionCentreX : getWidth() / 2;
    const float captionAdvance = juce::GlyphArrangement::getStringWidth(labelFont, caption);
    const float markerAdvance = juce::GlyphArrangement::getStringWidth(labelFont, "::");
    const int captionHalf = static_cast<int>(std::ceil(captionAdvance * 0.5f
        + radiancefx::captionLayout::padding));
    const float markerCentre = radiancefx::captionLayout::markerCentre(
        static_cast<float>(centre), captionAdvance, markerAdvance, dragHandleRight);
    const int markerLeft = static_cast<int>(std::floor(markerCentre - markerAdvance * 0.5f - 2.0f));
    const int markerRight = static_cast<int>(std::ceil(markerCentre + markerAdvance * 0.5f + 2.0f));
    graphics.drawText(caption, centre - captionHalf, 0, 2 * captionHalf,
                      getHeight(), getJustificationType(), false);
    graphics.drawText("::", markerLeft, 0, markerRight - markerLeft, getHeight(),
                      getJustificationType(), false);
}

void RadianceAudioProcessorEditor::ParameterDragLabel::mouseDrag(
    const juce::MouseEvent& event)
{
    if (event.getDistanceFromDragStart() < 4)
        return;
    const auto parameterId = parameterIdProvider != nullptr
        ? parameterIdProvider() : juce::String();
    if (radiancefx::sequencer::targetChoiceForParameter(parameterId) <= 0)
        return;
    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this))
        if (! container->isDragAndDropActive())
            container->startDragging(
                juce::var(juce::String(sequencerTargetDragPrefix) + parameterId),
                this);
}

RadianceAudioProcessorEditor::LookAndFeel::LookAndFeel(
    bool compactPopupFont, bool zoomPopup)
    : popupBorderColour(juce::Colour(0xffc6a86a)),
      useCompactPopupFont(compactPopupFont), useZoomPopup(zoomPopup)
{
    setColour(juce::Slider::textBoxTextColourId, knobValueColour);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff14181d));
    setColour(juce::PopupMenu::textColourId, knobValueColour);
    setColour(juce::PopupMenu::highlightedBackgroundColourId,
              juce::Colour(0xff2a3037));
    setColour(juce::PopupMenu::highlightedTextColourId,
              knobValueColour);
}

void RadianceAudioProcessorEditor::LookAndFeel::setThemePalette(const templateTheme::Palette& palette)
{
    componentPalette = &palette;
    setColour(juce::Slider::textBoxTextColourId, templateTheme::colour(palette,templateTheme::value));
    setColour(juce::PopupMenu::backgroundColourId, templateTheme::colour(palette,templateTheme::menuBackground));
    setColour(juce::PopupMenu::textColourId, templateTheme::colour(palette,templateTheme::value));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, templateTheme::colour(palette,templateTheme::menuHighlight));
    setColour(juce::PopupMenu::highlightedTextColourId, templateTheme::colour(palette,templateTheme::value));
}

juce::Font RadianceAudioProcessorEditor::LookAndFeel::getPopupMenuFont()
{
    auto font = juce::LookAndFeel_V4::getPopupMenuFont();
    if (useCompactPopupFont)
        font.setHeight(juce::jmax(9.0f, font.getHeight() - 1.5f));
    return font;
}

juce::Font RadianceAudioProcessorEditor::LookAndFeel::getComboBoxFont(
    juce::ComboBox& box)
{
    auto font = juce::LookAndFeel_V4::getComboBoxFont(box);
    if (static_cast<bool>(box.getProperties().getWithDefault(
            "compactClosedCombo", false)))
        font.setHeight(font.getHeight() * 0.85f);
    return font;
}

void RadianceAudioProcessorEditor::LookAndFeel::drawComboBoxTextWhenNothingSelected(
    juce::Graphics& g, juce::ComboBox& box, juce::Label& label)
{
    // JUCE paints the empty caption in ComboBox coordinates, whereas a
    // selected value is painted at the child label's actual origin.
    if (box.getName() == "User Sequence"
        && static_cast<bool>(box.getProperties().getWithDefault("compactClosedCombo", false)))
    {
        const juce::Graphics::ScopedSaveState saved(g);
        g.setOrigin(label.getX(), label.getY());
        if (sequencerDimmed(box))
        {
            // Match the selected-value label's disabled ink and text bounds.
            // JUCE's native placeholder uses a different shade, so bypass it
            // only while this USER selector is visually dimmed.
            g.setColour(sequencerDisabledText(label));
            g.setFont(label.getFont());
            g.drawFittedText(box.getTextWhenNothingSelected(),
                             label.getBorderSize().subtractedFrom(label.getLocalBounds()),
                             label.getJustificationType(), 1, 1.0f);
        }
        else
            juce::LookAndFeel_V4::drawComboBoxTextWhenNothingSelected(g, box, label);
        return;
    }
    juce::LookAndFeel_V4::drawComboBoxTextWhenNothingSelected(g, box, label);
}

void RadianceAudioProcessorEditor::LookAndFeel::drawLabel(juce::Graphics& g, juce::Label& label)
{
    if (label.getMinimumHorizontalScale() != 1.0f) label.setMinimumHorizontalScale(1.0f);
    if (! sequencerDimmed(label) || label.isBeingEdited())
    {
        juce::LookAndFeel_V4::drawLabel(g, label);
        return;
    }
    g.fillAll(label.findColour(juce::Label::backgroundColourId));
    g.setColour(sequencerDisabledText(label));
    g.setFont(label.getFont());
    g.drawFittedText(label.getText(), label.getBorderSize().subtractedFrom(label.getLocalBounds()),
                     label.getJustificationType(), 1, 1.0f);
}

// The compact controls need a much smaller right-hand arrow reservation
// than the native 30 px. Use the same geometry for painting and text layout.
namespace { constexpr int compactComboArrowSpace = 18; }
void RadianceAudioProcessorEditor::LookAndFeel::drawComboBox(
    juce::Graphics& g, int width, int height, bool down, int bx, int by,
    int bw, int bh, juce::ComboBox& box)
{
    const ScopedSequencerGraphicsDim dim(g, box);
    if (!static_cast<bool>(box.getProperties().getWithDefault("compactClosedCombo", false)))
    {
        juce::LookAndFeel_V4::drawComboBox(g,width,height,down,bx,by,bw,bh,box);
        return;
    }
    const juce::Rectangle<float> bounds(0.0f,0.0f,static_cast<float>(width),static_cast<float>(height));
    const float radius = 3.0f;
    g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle(bounds,radius);
    g.setColour(box.findColour(juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle(bounds.reduced(0.5f),radius,1.0f);
    const float x = static_cast<float>(width) - 10.0f, y = static_cast<float>(height) * 0.5f;
    juce::Path chevron;
    chevron.startNewSubPath(x-5.5f,y-2.0f);
    chevron.lineTo(x,y+3.0f);
    chevron.lineTo(x+5.5f,y-2.0f);
    g.setColour(box.findColour(juce::ComboBox::arrowColourId).withAlpha(box.isEnabled()?0.9f:0.2f));
    g.strokePath(chevron,juce::PathStrokeType(2.0f));
}

void RadianceAudioProcessorEditor::LookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label)
{
    if (!static_cast<bool>(box.getProperties().getWithDefault("compactClosedCombo", false)))
    {
        juce::LookAndFeel_V4::positionComboBoxText(box,label);
        return;
    }
    label.setBounds(2,1,juce::jmax(0,box.getWidth()-compactComboArrowSpace-2),juce::jmax(0,box.getHeight()-2));
    label.setBorderSize(juce::BorderSize<int>(0,1,0,1));
    label.setFont(getComboBoxFont(box));
    label.setMinimumHorizontalScale(1.0f);
}

juce::Label* RadianceAudioProcessorEditor::LookAndFeel::createSliderTextBox(juce::Slider& slider)
{
    auto* label = juce::LookAndFeel_V4::createSliderTextBox(slider);
    label->setFont(juce::Font(juce::FontOptions(12.5f)));
    label->setMinimumHorizontalScale(1.0f);
    label->setBorderSize(juce::BorderSize<int>(0, 1, 0, 1));
    return label;
}

void RadianceAudioProcessorEditor::LookAndFeel::drawRotarySlider(
    juce::Graphics& g, int x, int y, int width, int height,
    float position, float startAngle, float endAngle, juce::Slider& slider)
{
    const ScopedSequencerGraphicsDim dim(g, slider);
    if (slider.getProperties().contains("animatedNormalised"))
        position = juce::jlimit(0.0f, 1.0f, static_cast<float>(
            slider.getProperties()["animatedNormalised"]));
    const auto knobExtent = static_cast<float>(juce::jmin(width, height));
    const auto standardRadius = knobExtent * 0.40f + 2.0f;
    const auto radius = static_cast<bool>(slider.getProperties().getWithDefault(
        "afterglowTopBarKnob", false))
        ? juce::jmin(standardRadius, knobExtent * 0.5f - 2.0f)
        : standardRadius;
    const auto centre = juce::Point<float>(static_cast<float>(x + width) * 0.5f,
                                           static_cast<float>(y + height) * 0.5f);
    const auto angle = startAngle + position * (endAngle - startAngle);
    // Gate knobs remain editable in OFF but must use the same disabled
    // palette as an inactive modulation sequencer, not dimmed active ink.
    const bool enabled = slider.isEnabled() && ! sequencerDimmed(slider);
    const auto trackColour = enabled ? templateTheme::ink(*this, knobTrackColour) : templateTheme::ink(*this, juce::Colour(0xff25292e));
    const auto bodyColour = enabled ? templateTheme::ink(*this, knobBodyColour) : templateTheme::ink(*this, juce::Colour(0xff202328));
    auto indicatorColour = enabled ? (static_cast<bool>(slider.getProperties().getWithDefault("themeHsl",false))
            ? slider.findColour(juce::Slider::rotarySliderFillColourId)
            : templateTheme::ink(*this, slider.findColour(juce::Slider::rotarySliderFillColourId)))
                                   : templateTheme::ink(*this, juce::Colour(0xff555b63));

    if (enabled && slider.isMouseOverOrDragging())
        indicatorColour = indicatorColour.brighter(0.10f);

    float fillStartAngle = startAngle;
    float fillEndAngle = angle;
    if (static_cast<bool>(slider.getProperties().getWithDefault("hasCentreDetent", false)))
    {
        const double centreDetent = static_cast<double>(slider.getProperties()
            .getWithDefault("centreDetentValue", 0.0));
        const auto normalisedCentre = static_cast<float>(slider.getNormalisableRange()
            .convertTo0to1(centreDetent));
        const float centreAngle = startAngle + normalisedCentre * (endAngle - startAngle);
        fillStartAngle = juce::jmin(angle, centreAngle);
        fillEndAngle = juce::jmax(angle, centreAngle);
    }

    constexpr float ringThickness = 2.0f;
    juce::Path track;
    track.addCentredArc(centre.x, centre.y, radius, radius,
                        0.0f, startAngle, endAngle, true);
    g.setColour(trackColour);
    g.strokePath(track, juce::PathStrokeType(ringThickness,
                                              juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));

    if (std::abs(fillEndAngle - fillStartAngle) > 0.0001f)
    {
        juce::Path fill;
        fill.addCentredArc(centre.x, centre.y, radius, radius,
                           0.0f, fillStartAngle, fillEndAngle, true);
        g.setColour(indicatorColour);
        g.strokePath(fill, juce::PathStrokeType(ringThickness,
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    }

    g.setColour(bodyColour);
    g.fillEllipse(centre.x - radius * 0.72f,
                  centre.y - radius * 0.72f,
                  radius * 1.44f,
                  radius * 1.44f);
    g.setColour(indicatorColour);
    g.drawLine(centre.x, centre.y,
               centre.x + std::sin(angle) * radius * 0.58f,
               centre.y - std::cos(angle) * radius * 0.58f,
               2.0f);
}

void RadianceAudioProcessorEditor::LookAndFeel::drawLinearSlider(
    juce::Graphics& graphics, int x, int y, int width, int height,
    float sliderPosition, float minSliderPosition, float maxSliderPosition,
    juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (slider.getProperties().contains("animatedNormalised"))
    {
        const float animated = juce::jlimit(
            0.0f, 1.0f, static_cast<float>(
                slider.getProperties()["animatedNormalised"]));
        sliderPosition = style == juce::Slider::LinearVertical
            ? static_cast<float>(y + height - 1)
                - animated * static_cast<float>(height - 2)
            : static_cast<float>(x + 1)
                + animated * static_cast<float>(width - 2);
    }
    if (style != juce::Slider::LinearVertical
        && style != juce::Slider::LinearHorizontal)
    {
        juce::LookAndFeel_V4::drawLinearSlider(
            graphics, x, y, width, height, sliderPosition,
            minSliderPosition, maxSliderPosition, style, slider);
        return;
    }

    const bool enabled = slider.isEnabled();
    const auto accent = enabled
        ? (static_cast<bool>(slider.getProperties().getWithDefault("themeHsl",false))
            ? slider.findColour(juce::Slider::rotarySliderFillColourId)
            : templateTheme::ink(*this, slider.findColour(juce::Slider::rotarySliderFillColourId)))
        : templateTheme::ink(*this, juce::Colour(0xff555b63));
    if (style == juce::Slider::LinearHorizontal)
    {
        const float left = static_cast<float>(x + 1);
        const float right = static_cast<float>(x + width - 1);
        const float centreX = 0.5f * (left + right);
        const float centreY = static_cast<float>(y + height / 2);
        graphics.setColour(enabled
            ? templateTheme::ink(*this, juce::Colour(0xffb5bac0)).withAlpha(0.86f)
            : templateTheme::ink(*this, juce::Colour(0xff555b63)).withAlpha(0.58f));
        graphics.drawLine(left, centreY, right, centreY, 1.25f);
        graphics.drawLine(centreX, centreY - 4.0f,
                          centreX, centreY + 4.0f, 1.0f);
        graphics.setColour(accent);
        graphics.fillRoundedRectangle(sliderPosition - 2.0f,
                                      centreY - 6.0f,
                                      4.0f, 12.0f, 1.0f);
        return;
    }

    const float centreX = static_cast<float>(x + width / 2);
    const float top = static_cast<float>(y + 1);
    const float bottom = static_cast<float>(y + height - 1);
    const float centreY = 0.5f * (top + bottom);
    graphics.setColour(enabled
        ? templateTheme::ink(*this, knobTrackColour).withAlpha(0.90f)
        : templateTheme::ink(*this, juce::Colour(0xff555b63)).withAlpha(0.58f));
    graphics.drawLine(centreX, top, centreX, bottom, 1.25f);
    graphics.setColour(accent.withAlpha(enabled ? 0.92f : 0.42f));
    graphics.drawLine(centreX, centreY, centreX, sliderPosition, 2.6f);
    graphics.setColour(enabled
        ? templateTheme::ink(*this, knobTrackColour).withAlpha(0.90f)
        : templateTheme::ink(*this, juce::Colour(0xff555b63)).withAlpha(0.58f));
    graphics.drawLine(centreX - 4.0f, centreY,
                      centreX + 4.0f, centreY, 1.0f);
    graphics.setColour(accent);
    graphics.fillRoundedRectangle(centreX - 6.0f,
                                  sliderPosition - 2.0f,
                                  12.0f, 4.0f, 1.0f);
}

void RadianceAudioProcessorEditor::LookAndFeel::drawToggleButton(
    juce::Graphics& g, juce::ToggleButton& button,
    bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown)
{
    const auto bounds = button.getLocalBounds().toFloat();
    const bool ledOnly = static_cast<bool>(button.getProperties().getWithDefault("ledOnly", false));
    const bool statusLedOnly = static_cast<bool>(
        button.getProperties().getWithDefault("statusLedOnly", false));
    const bool snowflakeIcon = static_cast<bool>(
        button.getProperties().getWithDefault("snowflakeIcon", false));
    const bool kickFindIcon = static_cast<bool>(
        button.getProperties().getWithDefault("kickFindIcon", false));
    const bool deltaIcon = static_cast<bool>(
        button.getProperties().getWithDefault("deltaIcon", false));
    const bool listIcon = static_cast<bool>(
        button.getProperties().getWithDefault("listIcon", false));
    const bool themeGearIcon = static_cast<bool>(
        button.getProperties().getWithDefault("themeGearIcon", false));
    const int presetArrowDirection = static_cast<int>(
        button.getProperties().getWithDefault("presetArrowDirection", 0));
    const bool saveIcon = static_cast<bool>(
        button.getProperties().getWithDefault("saveIcon", false));
    const bool saveAsIcon = static_cast<bool>(
        button.getProperties().getWithDefault("saveAsIcon", false));
    const bool folderIcon = static_cast<bool>(
        button.getProperties().getWithDefault("folderIcon", false));
    const bool rangeLinkIcon = static_cast<bool>(
        button.getProperties().getWithDefault("rangeLinkIcon", false));
    const bool randomIcon = static_cast<bool>(
        button.getProperties().getWithDefault("randomIcon", false));
    const bool mixLockIcon = static_cast<bool>(
        button.getProperties().getWithDefault("mixLockIcon", false));
    const bool sequencerLabelStyle = static_cast<bool>(
        button.getProperties().getWithDefault("sequencerLabelStyle", false));
    const bool standardTextButton = static_cast<bool>(
        button.getProperties().getWithDefault("standardTextButton", false));
    const bool midiIcon = static_cast<bool>(button.getProperties().getWithDefault("midiLearnIcon", false));
    const bool yellowActive = static_cast<bool>(button.getProperties().getWithDefault("yellowActive", false));
    const bool active = button.getToggleState();
    // Use the visual state for icon colours without disabling Gate editing.
    const bool dimmed = sequencerDimmed(button);
    const bool enabled = button.isEnabled() && ! dimmed;
    if (dimmed)
    {
        shouldDrawButtonAsHighlighted = false;
        shouldDrawButtonAsDown = false;
    }
    if (static_cast<bool>(button.getProperties().getWithDefault("compactRadioToggle", false)))
    {
        dca::compactRadio::draw(g, button, shouldDrawButtonAsHighlighted,
                                shouldDrawButtonAsDown, [this](juce::Colour c) { return templateTheme::ink(*this,c); });
        return;
    }
    auto activeColour = ledOnly ? templateTheme::ink(*this, juce::Colour(0xffff9363)) : templateTheme::ink(*this, controlAccentColour);
    const auto configuredColour = button.getProperties()
        .getWithDefault("activeColour", juce::var()).toString();
    if (configuredColour.isNotEmpty())
        activeColour = templateTheme::ink(*this, juce::Colour::fromString(configuredColour));

    // Only the engine selectors have embeddedStatusLed. Resolve their
    // on-colour directly so the radio, bypass and sequencer LEDs stay separate.
    if (statusLedOnly && static_cast<bool>(button.getProperties().getWithDefault("embeddedStatusLed", false)))
        activeColour = templateTheme::colour(getThemePalette(), templateTheme::enginePower);

    if (shouldDrawButtonAsHighlighted)
        activeColour = activeColour.brighter(0.10f);
    if (shouldDrawButtonAsDown)
        activeColour = activeColour.darker(0.15f);

    if (snowflakeIcon || listIcon || themeGearIcon || presetArrowDirection != 0
        || saveIcon || saveAsIcon || folderIcon || rangeLinkIcon
        || randomIcon || mixLockIcon || standardTextButton || midiIcon || kickFindIcon || deltaIcon)
    {
        const auto buttonBounds = bounds.reduced(0.5f);
        if (! mixLockIcon)
        {
            g.setColour(active && enabled ? (yellowActive ? templateTheme::ink(*this, juce::Colour(0xff47432c)) : activeColour.darker(0.32f))
                                         : templateTheme::ink(*this, juce::Colour(0xff242a30)));
            g.fillRoundedRectangle(buttonBounds, 3.0f);
            g.setColour(active && enabled ? (yellowActive ? templateTheme::ink(*this, knobIndicatorColour) : activeColour.brighter(0.12f))
                                         : (shouldDrawButtonAsHighlighted
                                                ? templateTheme::ink(*this, knobLabelColour)
                                                : templateTheme::ink(*this, juce::Colour(0xff59616a))));
            g.drawRoundedRectangle(buttonBounds, 3.0f, 1.0f);
        }

        const auto iconColour = mixLockIcon
            ? (active && enabled ? activeColour
                                 : templateTheme::ink(*this, juce::Colour(0xff69717b)))
            : presetArrowDirection != 0
            ? templateTheme::ink(*this, knobIndicatorColour).withAlpha(enabled ? 0.9f : 0.2f)
            : (enabled
                   ? (active ? (yellowActive ? templateTheme::ink(*this, knobIndicatorColour).brighter(0.12f) : juce::Colours::white) : templateTheme::ink(*this, knobValueColour))
                   : templateTheme::ink(*this, knobLabelColour).darker(0.45f));
        g.setColour(iconColour);
        if (mixLockIcon)
        {
            const auto centre = bounds.getCentre();
            const auto body = juce::Rectangle<float>(10.0f, 8.0f)
                .withCentre(centre.translated(0.0f, 2.5f));
            const auto shackle = juce::Rectangle<float>(7.0f, 8.0f)
                .withCentre(centre.translated(0.0f, -2.0f));
            g.drawRoundedRectangle(shackle, 3.5f, 1.5f);
            g.fillRoundedRectangle(body, 1.5f);
            g.setColour(templateTheme::ink(*this, juce::Colour(0xff242a30)));
            g.fillEllipse(centre.x - 1.0f, centre.y + 1.0f,
                          2.0f, 2.0f);
        }
        else if (midiIcon)
        {
            radiancefx::artwork::drawMidiLearnIcon(g, bounds, iconColour);
        }
        else if (randomIcon)
        {
            g.setFont(juce::Font(juce::FontOptions(
                15.0f, juce::Font::bold)));
            g.drawText("!!!", button.getLocalBounds(),
                       juce::Justification::centred, false);
        }
        else if (kickFindIcon)
        {
            const auto centre = bounds.getCentre();
            const auto lens = centre.translated(-1.5f, -1.5f);
            g.drawEllipse(juce::Rectangle<float>(8.0f, 8.0f).withCentre(lens), 1.5f);
            g.drawLine(lens.x + 2.8f, lens.y + 2.8f, centre.x + 5.5f, centre.y + 5.5f, 1.5f);
        }
        else if (deltaIcon)
        {
            // Greek uppercase delta, drawn as a vector so it matches the
            // weight and size of the shared toolbar icons on any font setup.
            const auto centre = bounds.getCentre();
            juce::Path triangle;
            triangle.startNewSubPath(centre.x, centre.y - 6.5f);
            triangle.lineTo(centre.x + 6.5f, centre.y + 5.5f);
            triangle.lineTo(centre.x - 6.5f, centre.y + 5.5f);
            triangle.closeSubPath();
            g.strokePath(triangle, juce::PathStrokeType(1.5f,
                juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else if (standardTextButton)
        {
            const juce::Font font(juce::FontOptions(9.0f, juce::Font::bold));
            g.setFont(font);
            const bool embeddedEnginePower = static_cast<bool>(button.getProperties()
                .getWithDefault("embeddedEnginePower", false));
            const auto area = (embeddedEnginePower
                ? button.getLocalBounds().withTrimmedLeft(17)
                : static_cast<bool>(button.getProperties().getWithDefault("hasSequencerPower", false))
                    ? button.getLocalBounds().withTrimmedLeft(16) : button.getLocalBounds()).reduced(5, 2);
            if (embeddedEnginePower)
            {
                auto title = button.getButtonText();
                if (juce::GlyphArrangement::getStringWidth(font, title) > area.getWidth())
                {
                    const auto ellipsis = juce::String::fromUTF8("\xe2\x80\xa6");
                    while (title.isNotEmpty() && juce::GlyphArrangement::getStringWidth(font, title + ellipsis) > area.getWidth())
                        title = title.dropLastCharacters(1);
                    title += ellipsis;
                }
                juce::Graphics::ScopedSaveState saved(g);
                g.reduceClipRegion(area);
                g.drawText(title, area, juce::Justification::centred, false);
            }
            else
                g.drawFittedText(button.getButtonText(), area, juce::Justification::centred, 1, 1.0f);
        }
        else if (rangeLinkIcon)
        {
            const auto centre = bounds.getCentre();
            const float iconScale = static_cast<bool>(
                button.getProperties().getWithDefault(
                    "compactRangeLink", false)) ? 0.75f : 1.0f;
            const auto upper = juce::Rectangle<float>(
                10.0f * iconScale, 7.0f * iconScale)
                .withCentre(centre.translated(-3.5f * iconScale,
                                              -2.5f * iconScale));
            const auto lower = juce::Rectangle<float>(
                10.0f * iconScale, 7.0f * iconScale)
                .withCentre(centre.translated(3.5f * iconScale,
                                              2.5f * iconScale));
            g.drawRoundedRectangle(upper, 3.0f * iconScale,
                                   1.4f * iconScale);
            g.drawRoundedRectangle(lower, 3.0f * iconScale,
                                   1.4f * iconScale);
            g.drawLine(centre.x - 2.0f * iconScale,
                       centre.y - 1.5f * iconScale,
                       centre.x + 2.0f * iconScale,
                       centre.y + 1.5f * iconScale,
                       1.4f * iconScale);
        }
        else if (snowflakeIcon)
        {
            const auto centre = bounds.getCentre();
            const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight())
                               * 0.275f;
            for (int axis = 0; axis < 3; ++axis)
            {
                const float angle = static_cast<float>(axis)
                                  * juce::MathConstants<float>::pi / 3.0f;
                const juce::Point<float> direction(std::cos(angle),
                                                    std::sin(angle));
                g.drawLine(centre.x - direction.x * radius,
                           centre.y - direction.y * radius,
                           centre.x + direction.x * radius,
                           centre.y + direction.y * radius, 1.5f);
            }
            g.fillEllipse(centre.x - 1.25f, centre.y - 1.25f, 2.5f, 2.5f);
        }
        else if (themeGearIcon)
        {
            templateTheme::drawGearIcon(g, bounds);
        }
        else if (listIcon)
        {
            const float left = bounds.getX() + bounds.getWidth() * 0.26f;
            const float lineLeft = bounds.getX() + bounds.getWidth() * 0.43f;
            const float lineRight = bounds.getRight() - bounds.getWidth() * 0.22f;
            for (int row = 0; row < 3; ++row)
            {
                const float y = bounds.getY() + bounds.getHeight()
                              * (0.31f + static_cast<float>(row) * 0.19f);
                g.fillEllipse(left - 1.25f, y - 1.25f, 2.5f, 2.5f);
                g.drawLine(lineLeft, y, lineRight, y, 1.5f);
            }
        }
        else if (presetArrowDirection != 0)
        {
            const auto centre = bounds.getCentre();
            const float arrowScale = static_cast<bool>(
                button.getProperties().getWithDefault(
                    "compactPresetArrow", false)) ? 0.75f : 1.0f;
            const float innerOffset = 2.0f * arrowScale;
            const float pointOffset = 3.0f * arrowScale;
            const float halfHeight = 7.0f * arrowScale;
            juce::Path arrow;
            if (presetArrowDirection < 0)
            {
                arrow.startNewSubPath(centre.x + innerOffset,
                                      centre.y - halfHeight);
                arrow.lineTo(centre.x - pointOffset, centre.y);
                arrow.lineTo(centre.x + innerOffset,
                             centre.y + halfHeight);
            }
            else
            {
                arrow.startNewSubPath(centre.x - innerOffset,
                                      centre.y - halfHeight);
                arrow.lineTo(centre.x + pointOffset, centre.y);
                arrow.lineTo(centre.x - innerOffset,
                             centre.y + halfHeight);
            }
            g.strokePath(arrow, juce::PathStrokeType(2.0f * arrowScale));
        }
        else if (folderIcon)
        {
            const auto icon = juce::Rectangle<float>(14.0f, 10.0f)
                .withCentre(bounds.getCentre().translated(0.0f, 1.0f));
            g.fillRoundedRectangle(icon, 1.5f);
            g.fillRect(icon.getX() + 1.5f, icon.getY() - 2.0f,
                       5.0f, 3.0f);
        }
        else
        {
            const auto icon = bounds.withSizeKeepingCentre(14.0f, 14.0f);

            g.drawRoundedRectangle(icon, 1.5f, 1.4f);
            g.fillRect(icon.getX() + 3.0f, icon.getY(),
                       icon.getWidth() - 6.0f, 5.0f);
            g.setColour(templateTheme::ink(*this, juce::Colour(0xff242a30)));
            g.fillRect(icon.getX() + 5.0f, icon.getY() + 1.0f,
                       icon.getWidth() - 9.0f, 3.0f);
            g.setColour(iconColour);
            g.drawRect(icon.getX() + 3.5f, icon.getBottom() - 7.0f,
                       icon.getWidth() - 7.0f, 5.0f, 1.2f);

            if (saveAsIcon)
            {
                const auto pencilStart = juce::Point<float>(
                    icon.getRight() - 4.0f, icon.getBottom() + 2.5f);
                const auto pencilEnd = juce::Point<float>(
                    icon.getRight() + 3.0f, icon.getBottom() - 4.5f);
                g.drawLine({ pencilStart, pencilEnd }, 2.8f);
                g.fillEllipse(pencilEnd.x - 1.6f, pencilEnd.y - 1.6f,
                              3.2f, 3.2f);
                g.drawLine(pencilStart.x - 1.3f, pencilStart.y + 1.3f,
                           pencilStart.x + 1.3f, pencilStart.y - 1.3f,
                           1.3f);
            }
        }
        return;
    }

    const bool centredLed = ledOnly || statusLedOnly;
    const float configuredLedDiameter = static_cast<float>(
        button.getProperties().getWithDefault("ledDiameter", -1.0f));
    const float diameter = configuredLedDiameter > 0.0f
                         ? configuredLedDiameter
                         : statusLedOnly
                           ? dca::compactRadio::smallSequencerDiameter
                           : ledOnly
                             ? juce::jmin(bounds.getWidth(), bounds.getHeight()) - 6.0f
                             : dca::compactRadio::labelLedDiameter(button);
    const juce::Font toggleFont(sequencerLabelStyle
        ? juce::FontOptions(10.5f, juce::Font::bold)
        : juce::FontOptions(11.0f));
    const float textWidth = statusLedOnly ? 0.0f
        : juce::GlyphArrangement::getStringWidth(toggleFont, button.getButtonText());
    const float contentWidth = diameter + 5.0f + textWidth;
    const float contentX = bounds.getCentreX() - contentWidth * 0.5f;
    const float fixedLedCentreX = static_cast<float>(button.getProperties()
        .getWithDefault("fixedLedCentreX", -1.0f));
    const juce::Point<float> centre = centredLed
        ? bounds.getCentre()
        : juce::Point<float>(fixedLedCentreX >= 0.0f
                                 ? fixedLedCentreX
                                 : contentX + diameter * 0.5f,
                             bounds.getCentreY());
    const auto ledBounds = juce::Rectangle<float>(diameter, diameter).withCentre(centre);
    const bool dimLabelLed = ! centredLed && sequencerLabelStyle && sequencerDimmed(button);
    if (dimLabelLed)
        g.beginTransparencyLayer(sequencerDisabledOpacity);
    if (active && enabled)
    {
        g.setColour(activeColour.withAlpha(0.20f));
        g.fillEllipse(ledBounds.expanded(3.0f));
    }

    if (statusLedOnly)
    {
        const auto disabledActiveColour = activeColour.darker(0.72f);
        g.setColour(enabled
            ? (active ? activeColour : templateTheme::ink(*this, juce::Colour(0xff343940)))
            : (active ? disabledActiveColour : templateTheme::ink(*this, juce::Colour(0xff282c31))));
        g.fillEllipse(ledBounds);
        g.setColour(enabled
            ? (active ? activeColour.brighter(0.30f) : templateTheme::ink(*this, juce::Colour(0xff596069)))
            : (active ? disabledActiveColour.brighter(0.12f)
                      : templateTheme::ink(*this, juce::Colour(0xff41474e))));
        g.drawEllipse(ledBounds, 1.0f);
        if (button.getButtonText().isNotEmpty())
        {
            g.setColour(enabled
                ? (active ? templateTheme::ink(*this, juce::Colour(0xff17201b)) : templateTheme::ink(*this, knobValueColour))
                : templateTheme::ink(*this, knobValueColour).darker(0.45f));
            g.setFont(juce::Font(juce::FontOptions(8.0f, juce::Font::bold)));
            g.drawText(button.getButtonText(), ledBounds.toNearestInt(),
                       juce::Justification::centred, false);
        }
        return;
    }

    if (ledOnly)
    {
        g.setColour(templateTheme::ink(*this, juce::Colour(0xff24282e)));
        g.fillEllipse(ledBounds);
        g.setColour(active ? activeColour : templateTheme::ink(*this, juce::Colour(0xff69717b)));
        g.drawEllipse(ledBounds, 1.0f);

        const float iconRadius = diameter * 0.285f;
        const float gapAngle = juce::MathConstants<float>::pi * 0.23f;
        juce::Path powerRing;
        powerRing.addCentredArc(centre.x, centre.y, iconRadius, iconRadius, 0.0f,
                               gapAngle,
                               juce::MathConstants<float>::twoPi - gapAngle,
                               true);
        g.strokePath(powerRing, juce::PathStrokeType(1.8f,
                                                     juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));
        g.drawLine(centre.x, centre.y - iconRadius * 0.82f,
                   centre.x, centre.y + iconRadius * 0.10f, 1.8f);
        return;
    }

    g.setColour(active ? activeColour : templateTheme::ink(*this, juce::Colour(0xff343940)));
    g.fillEllipse(ledBounds);
    g.setColour(active ? activeColour.brighter(0.30f) : templateTheme::ink(*this, juce::Colour(0xff596069)));
    g.drawEllipse(ledBounds, 1.0f);

    if (dimLabelLed)
        g.endTransparencyLayer();
    g.setColour(dimLabelLed ? sequencerDisabledText(button)
        : (button.isEnabled() ? button.findColour(juce::ToggleButton::textColourId)
                              : templateTheme::ink(*this, knobLabelColour).darker(0.35f)));
    g.setFont(toggleFont);
    const int textX = juce::roundToInt(fixedLedCentreX >= 0.0f
        ? centre.x + diameter * 0.5f + 5.0f
        : contentX + diameter + 5.0f);
    g.drawFittedText(button.getButtonText(), textX, 0,
                     juce::jmax(0, button.getWidth() - textX), button.getHeight(),
                     juce::Justification::centredLeft, 1, 1.0f);
}

void RadianceAudioProcessorEditor::LookAndFeel::getIdealPopupMenuSectionHeaderSizeWithOptions(
    const juce::String& text, int standardMenuItemHeight,
    int& idealWidth, int& idealHeight, const juce::PopupMenu::Options& options)
{
    if (!useZoomPopup)
    {
        juce::LookAndFeel_V4::getIdealPopupMenuSectionHeaderSizeWithOptions(
            text, standardMenuItemHeight, idealWidth, idealHeight, options);
        return;
    }
    const int rowHeight = options.getStandardItemHeight() > 0
        ? options.getStandardItemHeight() : standardMenuItemHeight;
    getIdealPopupMenuItemSizeWithOptions(
        text, false, rowHeight,
        idealWidth, idealHeight, options);
    if (rowHeight > 0)
        idealHeight = rowHeight;
}

void RadianceAudioProcessorEditor::LookAndFeel::drawPopupMenuItem(
    juce::Graphics& g, const juce::Rectangle<int>& area,
    bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
    bool hasSubMenu, const juce::String& text,
    const juce::String& shortcutKeyText, const juce::Drawable* icon,
    const juce::Colour* textColour)
{
    const auto insetArea = area.withTrimmedLeft(3).withTrimmedRight(3);
    juce::LookAndFeel_V4::drawPopupMenuItem(
        g, insetArea, isSeparator, isActive, isHighlighted, isTicked,
        hasSubMenu, text, shortcutKeyText, icon, textColour);
}

void RadianceAudioProcessorEditor::LookAndFeel::drawPopupMenuSectionHeader(
    juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& sectionName)
{
    if (!useZoomPopup)
    {
        juce::LookAndFeel_V4::drawPopupMenuSectionHeader(g, area, sectionName);
        return;
    }
    auto font = getPopupMenuFont();
    const auto itemTextBounds = area.reduced(1);
    font.setHeight(juce::jmin(
        font.getHeight(),
        static_cast<float>(itemTextBounds.getHeight()) / 1.3f));
    g.setFont(font.boldened());
    g.setColour(findColour(juce::PopupMenu::headerTextColourId));
    g.drawFittedText(sectionName, area.reduced(12, 0),
                     juce::Justification::centredLeft, 1, 1.0f);
}

void RadianceAudioProcessorEditor::LookAndFeel::drawPopupMenuBackground(
    juce::Graphics& g, int width, int height)
{
    g.fillAll(templateTheme::ink(*this, juce::Colour(0xff14181d)));
    g.setColour(getPopupBorderColour());
    g.drawRect(0, 0, width, height, 2);
}

juce::PopupMenu::Options
RadianceAudioProcessorEditor::LookAndFeel::getOptionsForComboBoxPopupMenu(
    juce::ComboBox& box, juce::Label& label)
{
    return juce::PopupMenu::Options()
        .withTargetComponent(&box)
        .withTargetScreenArea(box.getScreenBounds())
        .withPreferredPopupDirection(
            juce::PopupMenu::Options::PopupDirection::downwards)
        .withMinimumWidth(box.getWidth())
        .withMaximumNumColumns(1)
        .withStandardItemHeight(label.getHeight());
}

class RadianceAudioProcessorEditor::MidiLearnOverlay final : public juce::Component
{
public:
    explicit MidiLearnOverlay(RadianceAudioProcessorEditor& e) : editor(e)
    {
        setMouseCursor(juce::MouseCursor::NormalCursor);
    }
    void refresh()
    {
        std::vector<Target> next;
        const auto add = [&](juce::Component& component, const juce::String& id, juce::Rectangle<int> local, bool circle)
        {
            if (id.isEmpty() || !component.isShowing() || !component.isEnabled()
                || !editor.processor.isMidiLearnTarget(id)) return;
            auto b = getLocalArea(&component, local).toFloat();
            if (b.isEmpty()) return;
            for (auto& t : next)
                // The master and bank power LEDs have distinct parameter IDs.
                // Combine deliberate radio/nudge groups only as before.
                if (t.id == id && id != "sequencerEnabled")
                { t.bounds = t.bounds.getUnion(b); t.circle = false; return; }
            next.push_back({ id, b, circle, editor.processor.getMidiLearnCC(id), editor.processor.getArmedMidiLearn() == id });
        };
        const auto scan = [&](const auto& self, juce::Component& parent) -> void
        {
            for (int i = 0; i < parent.getNumChildComponents(); ++i)
            {
                auto* child = parent.getChildComponent(i);
                if (child == this || !child->isShowing()) continue;
                const auto id = child->getProperties().getWithDefault("midiLearnId", juce::var()).toString();
                if (id.isNotEmpty())
                {
                    if (auto* slider = dynamic_cast<juce::Slider*>(child))
                    {
                        const auto style = slider->getSliderStyle();
                        const bool rotary = style == juce::Slider::Rotary || style == juce::Slider::RotaryHorizontalDrag
                            || style == juce::Slider::RotaryVerticalDrag || style == juce::Slider::RotaryHorizontalVerticalDrag;
                        auto b = slider->getLookAndFeel().getSliderLayout(*slider).sliderBounds;
                        if (rotary)
                        {
                            const auto size = juce::jmin(b.getWidth(), b.getHeight());
                            const int diameter = juce::jmin(size, juce::roundToInt(size * 0.8f + 7.0f));
                            b = juce::Rectangle<int>(diameter, diameter).withCentre(b.getCentre());
                        }
                        add(*child, id, b, rotary);
                    }
                    else if (static_cast<bool>(child->getProperties().getWithDefault("sequencerBankPower", false)))
                        add(*child, id, juce::Rectangle<int>(8, 8).withCentre(child->getLocalBounds().getCentre()), true);
                    else add(*child, id, child->getLocalBounds(), false);
                    continue;
                }
                self(self, *child);
            }
        };
        scan(scan, editor.content);
        if (editor.sequencerOpen && editor.sequencerPanel != nullptr) editor.sequencerPanel->visitMidiTargetDials(add);
        if (next != targets)
        {
            targets = std::move(next);
            repaint();
            updateMouseCursor();
        }
    }
    bool hitTest(int, int) override
    {
        // Receive mouse moves across the whole panel so underlying controls
        // cannot show their own hand cursor outside a MIDI target.
        return true;
    }
    juce::MouseCursor getMouseCursor() override
    {
        // JUCE queries this when the mouse moves, including inside a single
        // overlay component. Use the real local outline hit test, not a cached
        // cursor state or the rectangular bounding box of a rotary.
        return juce::MouseCursor(find(getMouseXYRelative().toFloat(), false) != nullptr
            ? juce::MouseCursor::PointingHandCursor
            : juce::MouseCursor::NormalCursor);
    }
    void mouseEnter(const juce::MouseEvent&) override { updateMouseCursor(); }
    void mouseMove(const juce::MouseEvent&) override { updateMouseCursor(); }
    void mouseDrag(const juce::MouseEvent&) override { updateMouseCursor(); }
    void mouseDown(const juce::MouseEvent& event) override
    {
        const auto* target = find(event.position);
        if (target == nullptr) return;
        const auto id = target->id;
        if (event.mods.isRightButtonDown())
        {
            editor.processor.clearMidiLearn(id);
            editor.information.setText("MIDI LEARN | Assignment cleared.", juce::dontSendNotification);
        }
        else if (event.mods.isLeftButtonDown())
        {
            editor.processor.armMidiLearn(id);
            const auto* parameter = editor.processor.parameters.getParameter(id);
            if (radiancefx::sequencer::baseId(id) == "sequencerStepNudge" || id == "sequencerGateNudge")
                editor.information.setText("MIDI LEARN | Turn an absolute MIDI CC knob for "
                    + juce::String(id == "sequencerStepNudge" ? "STEPS" : "GATE") + " nudge.",
                    juce::dontSendNotification);
            else
                editor.information.setText("MIDI LEARN | Move a MIDI controller for " + (parameter != nullptr ? parameter->getName(64) : (id == "sequencerWaveform" ? juce::String("WAVEFORM") : juce::String("USER"))) + ".", juce::dontSendNotification);
        }
        refresh();
    }
    void paint(juce::Graphics& g) override
    {
        for (const auto& target : targets)
        {
            const auto colour = target.armed ? templateTheme::ink(*this, juce::Colour(0xffffd46a)) : templateTheme::ink(*this, juce::Colour(0xff69bfff));
            g.setColour(colour.withAlpha(target.cc >= 0 || target.armed ? 1.0f : 0.7f));
            if (target.circle) g.drawEllipse(target.bounds, 1.5f);
            else g.drawRoundedRectangle(target.bounds, 2.0f, 1.3f);
            if (target.cc >= 0)
            {
                const auto badge = juce::Rectangle<float>(22.0f, 12.0f).withCentre(
                    { target.bounds.getCentreX(), target.bounds.getBottom() - 3.0f });
                g.setColour(templateTheme::ink(*this, juce::Colour(0xff316b9f)));
                g.fillRoundedRectangle(badge, 3.0f);
                g.setColour(templateTheme::ink(*this, juce::Colour(0xffa8d8ff)));
                g.drawRoundedRectangle(badge, 3.0f, 0.8f);
                g.setColour(juce::Colours::white);
                g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
                g.drawText(juce::String(target.cc), badge.toNearestInt(), juce::Justification::centred, false);
            }
        }
    }
private:
    struct Target
    {
        juce::String id;
        juce::Rectangle<float> bounds;
        bool circle;
        int cc;
        bool armed;
        bool operator==(const Target& t) const { return id == t.id && bounds == t.bounds && circle == t.circle && cc == t.cc && armed == t.armed; }
    };
    const Target* find(juce::Point<float> point, bool includeBadge = true) const
    {
        for (auto it = targets.rbegin(); it != targets.rend(); ++it)
        {
            bool inside = it->bounds.contains(point);
            if (inside && it->circle)
            {
                const auto centre = it->bounds.getCentre();
                const auto dx = point.x - centre.x;
                const auto dy = point.y - centre.y;
                const auto radius = it->bounds.getWidth() * 0.5f;
                inside = dx * dx + dy * dy <= radius * radius;
            }
            if (inside || (includeBadge && it->cc >= 0
                && juce::Rectangle<float>(22.0f, 12.0f)
                    .withCentre({ it->bounds.getCentreX(),
                                  it->bounds.getBottom() - 3.0f })
                    .contains(point)))
                return &*it;
        }
        return nullptr;
    }
    RadianceAudioProcessorEditor& editor;
    std::vector<Target> targets;
};

void RadianceAudioProcessorEditor::setMidiLearnOpen(bool open)
{
    if (midiLearnOverlay == nullptr) return;
    midiLearnButton.setToggleState(open, juce::dontSendNotification);
    midiLearnOverlay->setVisible(open);
    if (open)
    {
        midiLearnOverlay->setBounds(content.getLocalBounds());
        midiLearnOverlay->toFront(false);
        // Keep the mode switch available above the full-panel overlay.
        midiLearnButton.toFront(false);
        midiLearnOverlay->refresh();
        information.setText("MIDI LEARN | Click a highlighted control, then move a MIDI CC controller. Right-click to clear.", juce::dontSendNotification);
    }
    else processor.cancelMidiLearn();
    // Refresh even if the pointer is stationary when entering/leaving Learn.
    updateMouseCursor();
}

RadianceAudioProcessorEditor::RadianceAudioProcessorEditor(RadianceAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    processor.serviceComponentTheme(true);
    const auto storedSettings = loadInterfaceSettings();
    const auto presetsDirectory = RadianceAudioProcessor::getPresetsDirectory();
    loadFavouritePresets();
    const auto storedPresetFile = processor.getCurrentPresetFile();
    const auto storedPresetFolder = storedPresetFile.getParentDirectory();
    if (storedPresetFile != juce::File()
        && (storedPresetFolder == presetsDirectory
            || storedPresetFolder.isAChildOf(presetsDirectory)))
    {
        currentPresetFile = storedPresetFile;
        selectedPresetFolder = storedPresetFolder;
    }

    const auto decodeSoftwareArtwork = [](const void* data, size_t size)
    {
        const auto decoded = juce::ImageFileFormat::loadFrom(data, size);
        if (!decoded.isValid()) return juce::Image();
        juce::Image software(decoded.getFormat(), decoded.getWidth(), decoded.getHeight(), true, juce::SoftwareImageType());
        juce::Graphics graphics(software);
        graphics.drawImageAt(decoded, 0, 0);
        return software;
    };
    const auto logo = decodeSoftwareArtwork(BinaryData::logo_png, static_cast<size_t>(BinaryData::logo_pngSize));
    if (logo.isValid())
    {
        auto drawable = std::make_unique<juce::DrawableImage>();
        drawable->setImage(logo);
        logoDrawable = std::move(drawable);
    }
    // PNG canvases may include transparent padding. Measure the visible logo once.
    if (const auto* drawableImage = dynamic_cast<const juce::DrawableImage*>(logoDrawable.get()))
    {
        const auto image = drawableImage->getImage();
        if (image.isValid())
        {
            int left = image.getWidth(), right = 0;
            int top = image.getHeight(), bottom = 0;
            for (int y = 0; y < image.getHeight(); ++y)
                for (int x = 0; x < image.getWidth(); ++x)
                    if (image.getPixelAt(x, y).getAlpha() != 0)
                    {
                        left = juce::jmin(left, x); right = juce::jmax(right, x + 1);
                        top = juce::jmin(top, y); bottom = juce::jmax(bottom, y + 1);
                    }
            if (right > left && bottom > top)
                logoVisibleFraction = { static_cast<float>(left) / static_cast<float>(image.getWidth()),
                    static_cast<float>(top) / static_cast<float>(image.getHeight()),
                    static_cast<float>(right - left) / static_cast<float>(image.getWidth()),
                    static_cast<float>(bottom - top) / static_cast<float>(image.getHeight()) };
        }
    }
#if defined(DCA_HAS_BACKGROUND_PNG) && DCA_HAS_BACKGROUND_PNG
    backgroundImage = decodeSoftwareArtwork(
        BinaryData::background_png, static_cast<size_t>(BinaryData::background_pngSize));
#elif defined(DCA_HAS_BACKGROUND_JPG) && DCA_HAS_BACKGROUND_JPG
    backgroundImage = decodeSoftwareArtwork(
        BinaryData::background_jpg, static_cast<size_t>(BinaryData::background_jpgSize));
#endif
    lookAndFeel.setThemePalette(processor.componentPalette());
    zoomLookAndFeel.setThemePalette(processor.componentPalette());
    lookAndFeel.setPopupBorderColourProvider([this] { return themeAccent(); });
    zoomLookAndFeel.setPopupBorderColourProvider([this] { return themeAccent(); });
    setLookAndFeel(&lookAndFeel);
    addAndMakeVisible(content);
    content.addMouseListener(this, true);
    content.setInterceptsMouseClicks(false, true);

    logoHitArea.setName("Zoom");
    logoHitArea.setTooltip("Choose the interface zoom percentage");
    logoHitArea.setInterceptsMouseClicks(true, false);
    logoHitArea.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    content.addAndMakeVisible(logoHitArea);

    versionLabel.setText("v" + juce::String(JucePlugin_VersionString),
                         juce::dontSendNotification);
    versionLabel.setJustificationType(juce::Justification::centred);
    versionLabel.setColour(juce::Label::textColourId, knobIndicatorColour);
    versionLabel.setFont(juce::Font(juce::FontOptions(8.5f,
                                                     juce::Font::bold)));
    content.addAndMakeVisible(versionLabel);

    exciteDial = addDial("exciteAmount", "AMOUNT", "Controls the amount of generated harmonics added to the original.");
    exciteFocusDial = addDial("exciteFocus", "FOCUS", "Sets the frequency region used for harmonic generation.");
    exciteDriveDial = addDial("exciteDrive", "DRIVE", "Adjusts excitation drive; in Selective, changes harmonic gain. 50% is neutral.");
    exciteOrderDial = addDial("exciteOrder", "ORDER", "Shifts the generator toward higher-order harmonics.");
    exciteToneDial = addDial("exciteTone", "TONE", "Softens or brightens only the generated content.");
    exciteDynamicsDial = addDial("exciteDynamics", "DYN", "Negative favours body and decays; positive accentuates attacks.");
    exciteBandFrequencyDial = addDial("exciteBandFrequency", "FREQ", "Sets the centre of the source band used for harmonic generation.");
    exciteBandwidthDial = addDial("exciteBandwidth", "WIDTH", "Sets the nominal source band width in octaves; the cascaded filters concentrate excitation.");
    exciteSecondDial = addDial("exciteSecond", "2ND", "Controls the level of the generated second-order harmonic.");
    exciteThirdDial = addDial("exciteThird", "3RD", "Controls the level of the generated third-order harmonic.");
    exciteFourthDial = addDial("exciteFourth", "4TH", "Controls the level of the generated fourth-order harmonic.");
    for (auto* dial : { exciteBandFrequencyDial, exciteBandwidthDial, exciteSecondDial, exciteThirdDial, exciteFourthDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name);
        dial->slider.setName(name);
        const bool frequency = dial == exciteBandFrequencyDial;
        const bool bandwidth = dial == exciteBandwidthDial;
        dial->slider.textFromValueFunction = [frequency, bandwidth](double value)
        { return frequency ? juce::String(juce::roundToInt(value)) + " Hz"
                  : juce::String(value, 1) + (bandwidth ? " oct" : "%"); };
        dial->slider.valueFromTextFunction = [](const juce::String& value) { return value.getDoubleValue(); };
        dial->slider.updateText();
    }
    bassAmountDial = addDial("bassAmount", "AMOUNT", "Controls the amount of added bass enhancement.");
    bassFrequencyDial = addDial("bassFrequency", "FREQ", "Sets the bass filter frequency when CROSS follows it, or the sine pitch in Synthesis.");
    bassShapeDial = addDial("bassShape", "SHAPE", "Broadens or focuses the bass filter around its frequency.");
    bassLowCutDial = addDial("bassLowCut", "LO CUT", "Removes very low frequencies from the added bass only; 0 is Off.");
    bassDynamicsDial = addDial("bassDynamics", "DYN", "Negative softens attacks or favours body; positive emphasises attacks.");
    bassResponseDial = addDial("bassResponse", "RESP", "Sets the slow dynamic detector response time.");
    bassHarmonicDial = addDial("bassHarmonic", "HARM", "Negative favours even harmonics, positive favours odd harmonics.");
    bassSubBlendDial = addDial("bassSubBlend", "SUB", "Blends the original low-band component and generated octave-down bass.");
    bassBodyDial = addDial("bassBody", "BODY", "Adds deeper bass weight to the focused resonant or tight sound.");
    bassDriveDial = addDial("bassDrive", "DRIVE", "Sets saturation, folding or generated octave/sine strength.");
    bassSoftenDial = addDial("bassSoften", "SOFT", "Softens the added correction; in Synthesis also smooths the envelope.");
    bassMixDial = addDial("bassMix", "MIX", "Blends bass enhancement and management with the dry input.");
    bassCrossDial = addDial("bassCross", "CROSS", "Sets the low-band crossover; Follow uses the Frequency knob.");
    bassCompDial = addDial("bassComp", "COMP", "Applies stereo-linked compression to the isolated low band.");
    bassShelfDial = addDial("bassShelf", "SHELF", "Boosts or cuts low-band weight in decibels.");
    bassClarityDial = addDial("bassClarity", "CLARITY", "Reduces low-mid energy above the crossover.");
    airAmountDial = addDial("airAmount", "AMOUNT", "Controls high-frequency enhancement strength.");
    airFrequencyDial = addDial("airFrequency", "FREQ", "Sets the frequency region for high-frequency lift and harmonic air.");
    airShapeDial = addDial("airShape", "SHAPE", "Broadens or focuses the air filter transition.");
    airToneDial = addDial("airTone", "TONE", "Softens or brightens only the added air.");
    airDynamicsDial = addDial("airDynamics", "DYN", "Negative favours body and decays; positive favours attacks.");
    airResponseDial = addDial("airResponse", "RESP", "Sets the dynamic detector and guard recovery time.");
    airHarmonicDial = addDial("airHarmonic", "HARM", "Balances direct shelf lift and generated harmonics.");
    airGuardDial = addDial("airGuard", "GUARD", "Increases protection against excessive added sibilance.");
    warmthAmountDial = addDial("warmthAmount", "AMOUNT", "Controls analogue-style warmth and harmonic richness.");
    warmthFrequencyDial = addDial("warmthFrequency", "FREQ", "Sets the low-mid region of the warmth processing.");
    warmthDriveDial = addDial("warmthDrive", "DRIVE", "Adjusts the intensity and harmonic character of the selected saturation curve.");
    warmthShapeDial = addDial("warmthShape", "SHAPE", "Broadens or focuses the low-mid filter around the selected frequency.");
    warmthToneDial = addDial("warmthTone", "TONE", "Darkens or brightens the added warmth; also adjusts Tape softening.");
    warmthDynamicsDial = addDial("warmthDynamics", "DYN", "Negative favours body and decays; positive favours attacks.");
    warmthCompDial = addDial("warmthComp", "COMP", "Adjusts compression of the added Tape or Bloom signal.");
    warmthBiasDial = addDial("warmthBias", "BIAS", "Adjusts the balance of even and odd harmonic colour.");
    warmthBodyDial = addDial("warmthBody", "BODY", "Balances deeper weight and focused resonance in Transformer mode.");
    presenceAmountDial = addDial("presenceAmount", "AMOUNT", "Controls vocal and instrumental definition.");
    presenceFrequencyDial = addDial("presenceFrequency", "FREQ", "Sets the centre of the upper-mid enhancement band.");
    presenceShapeDial = addDial("presenceShape", "SHAPE", "Broadens or focuses the presence filter around FREQ.");
    presenceToneDial = addDial("presenceTone", "TONE", "Darkens or brightens only the added presence.");
    presenceDynamicsDial = addDial("presenceDynamics", "DYN", "Negative favours body and decays; positive favours attacks.");
    presenceResponseDial = addDial("presenceResponse", "RESP", "Adjusts the speed of the dynamic presence detectors.");
    presenceAttackDial = addDial("presenceAttack", "ATTACK", "Adjusts the transient lift in Articulation mode.");
    presenceMaskDial = addDial("presenceMask", "MASK", "Adjusts low-mid masking reduction in Clarity mode.");
    presenceGuardDial = addDial("presenceGuard", "GUARD", "Restrains enhancement when the focused region is already prominent.");
    presenceHarmonicDial = addDial("presenceHarmonic", "HARM", "Balances direct presence with generated harmonics in Edge mode.");
    spectralAmountDial = addDial("spectralAmount", "AMOUNT", "Controls the depth of adaptive multiband enhancement.");
    spectralResponseDial = addDial("spectralResponse", "RESP", "Controls the spectral adaptation time in milliseconds.");
    spectralTiltDial = addDial("spectralTilt", "TILT", "Applies a broad tonal bias to the spectral correction.");
    spectralFocusDial = addDial("spectralFocus", "FOCUS", "Sets the focus frequency when WIDTH is reduced below 100%.");
    spectralWidthDial = addDial("spectralWidth", "WIDTH", "Narrows processing around FOCUS; 100% includes all six bands.");
    spectralRangeDial = addDial("spectralRange", "RANGE", "Limits the maximum per-band gain change without changing the wet mix.");
    spectralLiftDial = addDial("spectralLift", "LIFT", "Adjusts upward gain in Balance and Reveal modes.");
    spectralCutDial = addDial("spectralCut", "CUT", "Adjusts downward gain in Contrast, Smooth and Resonance modes.");
    spectralAttackDial = addDial("spectralAttack", "ATTACK", "Adjusts per-band transient enhancement in Detail mode.");
    spectralSensitivityDial = addDial("spectralSensitivity", "SENS", "Sets how readily Resonance reacts to bands that dominate their neighbours.");
    spectralDynamicAttackDial = addDial("spectralDynamicAttack", "ATTACK", "Independently boosts or reduces per-band onsets in Dynamics mode.");
    spectralSustainDial = addDial("spectralSustain", "SUSTAIN", "Independently boosts or reduces per-band body and decay in Dynamics mode.");
    spectralBoostFloorDial = addDial("spectralBoostFloor", "FLOOR", "Restrains positive spectral correction when a band is below this level; OFF preserves the original processing.");
    for (auto* dial : { spectralSensitivityDial, spectralDynamicAttackDial, spectralSustainDial, spectralBoostFloorDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name);
        dial->slider.setName(name);
        const bool floor = dial == spectralBoostFloorDial;
        if (dial == spectralDynamicAttackDial || dial == spectralSustainDial)
            dial->slider.setBipolarCentreDetent(0.0, 2.0);
        dial->slider.textFromValueFunction = [floor](double value)
        { return floor && value <= -90.0 ? juce::String("OFF") : juce::String(value, 1) + (floor ? " dB" : "%"); };
        dial->slider.valueFromTextFunction = [floor](const juce::String& value)
        { return floor && value.equalsIgnoreCase("OFF") ? -90.0 : value.getDoubleValue(); };
        dial->slider.updateText();
    }
    for (auto* dial : { exciteDial, exciteFocusDial, exciteDriveDial, exciteOrderDial, exciteToneDial, exciteDynamicsDial, bassAmountDial, bassFrequencyDial, bassShapeDial, bassLowCutDial, bassDynamicsDial, bassResponseDial, bassHarmonicDial, bassSubBlendDial, bassBodyDial, airAmountDial, airFrequencyDial, airShapeDial, airToneDial, airDynamicsDial, airResponseDial, airHarmonicDial, airGuardDial, warmthAmountDial, warmthFrequencyDial, warmthDriveDial, warmthShapeDial, warmthToneDial, warmthDynamicsDial, warmthCompDial, warmthBiasDial, warmthBodyDial, presenceAmountDial, presenceFrequencyDial, presenceShapeDial, presenceToneDial, presenceDynamicsDial, presenceResponseDial, presenceAttackDial, presenceMaskDial, presenceGuardDial, presenceHarmonicDial, spectralAmountDial, spectralResponseDial, spectralTiltDial, spectralFocusDial, spectralWidthDial, spectralRangeDial, spectralLiftDial, spectralCutDial, spectralAttackDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name);
        dial->slider.setName(name);
        const bool frequency = dial == exciteFocusDial || dial == bassFrequencyDial || dial == airFrequencyDial || dial == warmthFrequencyDial || dial == presenceFrequencyDial || dial == spectralFocusDial;
        const bool milliseconds = dial == spectralResponseDial || dial == bassResponseDial || dial == airResponseDial || dial == presenceResponseDial;
        const bool lowCut = dial == bassLowCutDial;
        if (dial == exciteToneDial || dial == exciteDynamicsDial || dial == bassShapeDial || dial == bassDynamicsDial || dial == bassHarmonicDial || dial == airShapeDial || dial == airToneDial || dial == airDynamicsDial
            || dial == warmthShapeDial || dial == warmthToneDial || dial == warmthDynamicsDial || dial == warmthBiasDial
            || dial == presenceShapeDial || dial == presenceToneDial || dial == presenceDynamicsDial || dial == spectralTiltDial)
            dial->slider.setBipolarCentreDetent(0.0, 2.0);
        dial->slider.textFromValueFunction = [frequency, milliseconds, lowCut](double value)
        {
            if (lowCut) return value <= 0.0 ? juce::String("OFF") : juce::String(value, 1) + " Hz";
            return (frequency ? juce::String(juce::roundToInt(value)) : juce::String(value, 1))
                + (frequency ? " Hz" : milliseconds ? " ms" : "%");
        };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        dial->slider.updateText();
    }
    for (auto* dial : { bassAmountDial, bassFrequencyDial, bassShapeDial, bassLowCutDial,
                        bassDynamicsDial, bassResponseDial, bassHarmonicDial, bassSubBlendDial,
                        bassBodyDial, bassDriveDial, bassSoftenDial, bassMixDial,
                        bassCrossDial, bassCompDial, bassShelfDial, bassClarityDial })
    {
        dial->slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 52, 14);
        dial->label.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    }
    for (auto* dial : { bassDriveDial, bassSoftenDial, bassMixDial, bassCompDial, bassClarityDial })
    {
        dial->slider.textFromValueFunction = [](double value) { return juce::String(value, 1) + "%"; };
        dial->slider.valueFromTextFunction = [](const juce::String& value) { return value.getDoubleValue(); };
        dial->slider.updateText();
    }
    bassCrossDial->slider.textFromValueFunction = [](double value)
    { return value <= 0.0 ? juce::String("FOLLOW") : juce::String(juce::roundToInt(value)) + " Hz"; };
    bassCrossDial->slider.valueFromTextFunction = [](const juce::String& value)
    { return value.equalsIgnoreCase("FOLLOW") ? 0.0 : value.getDoubleValue(); };
    bassCrossDial->slider.updateText();
    bassShelfDial->slider.setBipolarCentreDetent(0.0, 0.5);
    bassShelfDial->slider.textFromValueFunction = [](double value) { return juce::String(value,1) + " dB"; };
    bassShelfDial->slider.valueFromTextFunction = [](const juce::String& value) { return value.getDoubleValue(); };
    bassShelfDial->slider.updateText();
    transientAttackDial = addDial("transientAttack", "ATTACK", "Increases or reduces onsets; controls the low band in Multiband.");
    transientSustainDial = addDial("transientSustain", "SUSTAIN", "Shapes body and decay; controls the low band in Multiband.");
    transientSensitivityDial = addDial("transientSensitivity", "SENS", "Adjusts relative onset sensitivity without a fixed level threshold.");
    transientAttackTimeDial = addDial("transientAttackTime", "AT TIME", "Adjusts attack recognition duration while retaining rounded gain transitions.");
    transientSustainTimeDial = addDial("transientSustainTime", "SU TIME", "Adjusts recovery of the body detector between onsets.");
    transientSoftnessDial = addDial("transientSoftness", "SOFT", "Rounds gain changes further without altering the dry audio.");
    transientDetectorFrequencyDial = addDial("transientDetectorFrequency", "FREQ", "Sets the detector crossover in Punch/Snap or the audio band split in Multiband.");
    transientDecayTimeDial = addDial("transientDecayTime", "DECAY", "Adjusts the peak history used to identify falling tails.");
    transientBodyWeightDial = addDial("transientBodyWeight", "BODY", "Favours sustained body over decaying tails in Body mode.");
    transientHighAttackDial = addDial("transientHighAttack", "HI ATT", "Independently increases or reduces high-band onsets in Multiband.");
    transientHighSustainDial = addDial("transientHighSustain", "HI SUS", "Independently shapes high-band body and decay in Multiband.");
    for (auto* dial : { transientAttackDial, transientSustainDial, transientHighAttackDial, transientHighSustainDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name);
        dial->slider.setName(name);
        dial->slider.setBipolarCentreDetent(0.0, 2.0);
        dial->slider.setDoubleClickReturnValue(true, 0.0);
        dial->slider.textFromValueFunction = [](double value)
        { return juce::String(value, 1) + "%"; };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        dial->slider.updateText();
    }
    for (auto* dial : { transientSensitivityDial, transientAttackTimeDial, transientSustainTimeDial, transientSoftnessDial, transientDetectorFrequencyDial, transientDecayTimeDial, transientBodyWeightDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name);
        dial->slider.setName(name);
        const bool frequency = dial == transientDetectorFrequencyDial;
        const bool milliseconds = dial == transientAttackTimeDial || dial == transientSustainTimeDial || dial == transientDecayTimeDial;
        dial->slider.textFromValueFunction = [frequency, milliseconds](double value)
        { return (frequency ? juce::String(juce::roundToInt(value)) : juce::String(value, 1)) + (frequency ? " Hz" : milliseconds ? " ms" : "%"); };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        dial->slider.updateText();
    }
    stereoWidthDial = addDial("stereoWidth", "WIDTH", "Narrows or widens the stereo image; in Dual Band, controls the high band.");
    stereoFrequencyDial = addDial("stereoFrequency", "FREQ", "Sets the crossover, Focus centre frequency or low-frequency protection for artificial stereo.");
    stereoLowCutDial = addDial("stereoLowCut", "LO CUT", "Protects the low frequencies from the width modification; OFF leaves the original processing.");
    stereoGuardDial = addDial("stereoGuard", "GUARD", "Restrains additional widening when the input is already wide.");
    stereoResponseDial = addDial("stereoResponse", "RESP", "Sets the response time of Guard and Dynamic width detection.");
    stereoFocusQDial = addDial("stereoFocusQ", "Q", "Adjusts the width of the frequency region shaped by Focus.");
    stereoDiffusionDial = addDial("stereoDiffusion", "DIFF", "Changes the allpass diffusion of Spatial or Decorrelation generated side audio.");
    stereoSpreadDial = addDial("stereoSpread", "SPREAD", "Adjusts how much artificial width is generated from the mid signal.");
    stereoTargetDial = addDial("stereoTarget", "TARGET", "Sets how wide the input can become before Dynamic restrains widening.");
    stereoDelayDial = addDial("stereoDelay", "DELAY", "Sets the short delay used for complementary Haas side generation.");
    stereoLowWidthDial = addDial("stereoLowWidth", "LO WIDTH", "Independently narrows or widens the low band in Dual Band mode.");
    for (auto* dial : { stereoWidthDial, stereoFrequencyDial, stereoLowWidthDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name);
        dial->slider.setName(name);
        const bool frequency = dial == stereoFrequencyDial;
        if (!frequency)
        {
            dial->slider.setBipolarCentreDetent(0.0, 2.0);
            dial->slider.setDoubleClickReturnValue(true, 0.0);
        }
        dial->slider.textFromValueFunction = [frequency](double value)
        { return (frequency ? juce::String(juce::roundToInt(value)) : juce::String(value, 1)) + (frequency ? " Hz" : "%"); };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        dial->slider.updateText();
    }
    for (auto* dial : { stereoLowCutDial, stereoGuardDial, stereoResponseDial, stereoFocusQDial, stereoDiffusionDial, stereoSpreadDial, stereoTargetDial, stereoDelayDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name);
        dial->slider.setName(name);
        const bool lowCut = dial == stereoLowCutDial;
        const bool milliseconds = dial == stereoResponseDial || dial == stereoDelayDial;
        const bool q = dial == stereoFocusQDial;
        dial->slider.textFromValueFunction = [lowCut, milliseconds, q](double value)
        {
            if (lowCut) return value <= 0.0 ? juce::String("OFF") : juce::String(juce::roundToInt(value)) + " Hz";
            if (q) return juce::String(value, 2);
            return juce::String(value, 1) + (milliseconds ? " ms" : "%");
        };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        dial->slider.updateText();
    }
    phaseAmountDial = addDial("phaseAmount", "AMOUNT", "Controls the amount of phase-based enhancement.");
    phaseFrequencyDial = addDial("phaseFrequency", "FREQ", "Sets the centre frequency of the phase manipulation.");
    phaseQDial = addDial("phaseQ", "Q", "Controls the width of the phase transition.");
    phaseStagesDial = addDial("phaseStages", "STAGES", "Selects one to four cascaded allpass sections.");
    phaseColourDial = addDial("phaseColour", "COLOUR", "Controls phase-derived tonal emphasis or cancellation.");
    phaseOffsetDial = addDial("phaseOffset", "OFFSET", "Delays the left channel for negative values or right channel for positive values.");
    phaseSpreadDial = addDial("phaseSpread", "SPREAD", "Adds frequency-selective side information from the mid signal.");
    phaseSpacingDial = addDial("phaseSpacing", "SPACING", "Adjusts separation of the dispersion stage frequencies; 100% retains original spacing.");
    phaseLowCutDial = addDial("phaseLowCut", "LO CUT", "Protects low frequencies from stereo phase changes, retaining original mid and side content.");
    for (auto* dial : { phaseAmountDial, phaseFrequencyDial, phaseQDial, phaseStagesDial,
                        phaseColourDial, phaseOffsetDial, phaseSpreadDial, phaseSpacingDial, phaseLowCutDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name);
        dial->slider.setName(name);
        const bool frequency = dial == phaseFrequencyDial;
        const bool q = dial == phaseQDial;
        const bool stages = dial == phaseStagesDial;
        const bool offset = dial == phaseOffsetDial;
        if (dial == phaseColourDial || offset)
            dial->slider.setBipolarCentreDetent(0.0, offset ? 0.12 : 2.0);
        const bool lowCut = dial == phaseLowCutDial;
        dial->slider.textFromValueFunction = [frequency, q, stages, offset, lowCut](double value)
        {
            if (lowCut) return value <= 0.0 ? juce::String("OFF") : juce::String(juce::roundToInt(value)) + " Hz";
            return (frequency || stages ? juce::String(juce::roundToInt(value)) : juce::String(value, q || offset ? 2 : 1))
                + (frequency ? " Hz" : offset ? " ms" : q || stages ? "" : "%");
        };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        dial->slider.updateText();
    }
    maximizeAmountDial = addDial("maximizeAmount", "AMT", "Increases drive into the loudness processor by up to 18 dB.");
    maximizeCeilingDial = addDial("maximizeCeiling", "CEILING", "Sets the sample-peak ceiling of the fully wet maximizer signal.");
    maximizeReleaseDial = addDial("maximizeRelease", "REL", "Sets the linked peak limiter recovery time, including the limited part of the CLIP blend.");
    maximizeHoldDial = addDial("maximizeHold", "HOLD", "Holds peak reduction before allowing recovery, including the limited part of the CLIP blend.");
    maximizeKneeDial = addDial("maximizeKnee", "KNEE", "Adjusts how gradually Soft Clip rounds peaks; zero uses a hard knee.");
    maximizeDensityDial = addDial("maximizeDensity", "DENS", "Sets the level of added drive retained in sustained material.");
    maximizeResponseDial = addDial("maximizeResponse", "RESP", "Scales the Density and Adaptive programme detector response times.");
    maximizeAdaptDial = addDial("maximizeAdapt", "ADAPT", "Adjusts how strongly release follows the input peak-to-average ratio.");
    maximizeClipMixDial = addDial("maximizeClipMix", "CLIP", "Blends the clipping curve with held peak limiting without introducing dry audio.");
    maximizePumpDial = addDial("maximizePump", "PUMP", "Scales gain recovery: negative is slower and positive is faster; zero is original.");
    maximizeLinkDial = addDial("maximizeLink", "LINK", "Crossfades independent stereo limiting and fully linked processing.");
    maximizeTargetDial = addDial("maximizeTarget", "TARGET", "Optional local-output loudness target in LUFS; OFF restores manual drive.");
    maximizeTransientProtectDial=addDial("maximizeTransientProtect","TRANS","Reduces added drive on detected attacks to preserve their waveform instead of over-clipping.");
    maximizeBassProtectDial=addDial("maximizeBassProtect","BASS","Reduces added drive on bass-heavy material to limit low-frequency distortion and pumping.");
    for(auto* dial : {maximizeTransientProtectDial,maximizeBassProtectDial})
    {
        const auto name=processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name);dial->slider.setName(name);
        dial->slider.textFromValueFunction=[](double v){return juce::String(v,1)+"%";};
        dial->slider.valueFromTextFunction=[](const juce::String& t){return t.getDoubleValue();};
        dial->slider.setTextBoxStyle(juce::Slider::TextBoxBelow,false,52,14);
        dial->label.setFont(juce::Font(juce::FontOptions(11.0f,juce::Font::bold)));
        dial->slider.updateText();
    }
    maximizePumpDial->slider.setBipolarCentreDetent(0.0, 2.0);
    for (auto* dial : { maximizePumpDial, maximizeLinkDial, maximizeTargetDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name); dial->slider.setName(name);
        const bool target = dial == maximizeTargetDial;
        dial->slider.textFromValueFunction = [target](double value)
        { return target ? (value <= -31.0 ? juce::String("OFF") : juce::String(value, 1))
                        : juce::String(value, 1) + "%"; };
        dial->slider.valueFromTextFunction = [](const juce::String& text)
        { return text.equalsIgnoreCase("OFF") ? -31.0 : text.getDoubleValue(); };
        dial->slider.updateText();
    }
    for (auto* dial : { maximizeAmountDial, maximizeCeilingDial, maximizeReleaseDial, maximizeHoldDial,
        maximizeKneeDial, maximizeDensityDial, maximizeResponseDial, maximizeAdaptDial, maximizeClipMixDial,
        maximizePumpDial, maximizeLinkDial, maximizeTargetDial })
    {
        dial->slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 52, 14);
        dial->label.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    }
    maximizeDeltaButton.setName("Delta");
    maximizeDeltaButton.setTooltip("Auditions only the difference between the input and processed signal.");
    maximizeDeltaButton.getProperties().set("deltaIcon", true);
    maximizeDeltaButton.getProperties().set("yellowActive", true);
    maximizeDeltaButton.getProperties().set("activeColour", presetAccentColour.toString());
    maximizeDeltaButton.setClickingTogglesState(true);
    maximizeDeltaButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    maximizeDeltaButton.onClick = [this]
    { processor.setMaximizeDeltaMonitor(maximizeDeltaButton.getToggleState()); };
    content.addAndMakeVisible(maximizeDeltaButton);
    for (auto* dial : { maximizeAmountDial, maximizeCeilingDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name);
        dial->slider.setName(name);
        const bool ceiling = dial == maximizeCeilingDial;
        dial->slider.textFromValueFunction = [ceiling](double value)
        { return juce::String(value, 1) + (ceiling ? " dB" : "%"); };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        dial->slider.updateText();
    }
    for (auto* dial : { maximizeReleaseDial, maximizeHoldDial, maximizeKneeDial, maximizeDensityDial, maximizeResponseDial, maximizeAdaptDial, maximizeClipMixDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name);
        dial->slider.setName(name);
        const bool milliseconds = dial == maximizeReleaseDial || dial == maximizeHoldDial || dial == maximizeResponseDial;
        dial->slider.textFromValueFunction = [milliseconds](double value)
        { return juce::String(value, 1) + (milliseconds ? " ms" : "%"); };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        dial->slider.updateText();
    }
    kickFrequencyDial = addDial("kickFrequency", "FREQ", "Sets the tuned kick reinforcement frequency; FIND estimates it from incoming audio.");
    kickSubDial = addDial("kickSub", "SUB", "Adds input-driven tuned low-frequency resonance.");
    kickTailDial = addDial("kickTail", "TAIL", "Shortens the low-frequency decay or extends it with a tuned resonance.");
    kickDeboomDial = addDial("kickDeboom", "DEBOOM", "Reduces low-mid boom, especially in the decay.");
    kickThumpDial = addDial("kickThump", "THUMP", "Reinforces the low-frequency punch of the onset.");
    kickClickDial = addDial("kickClick", "CLICK", "Emphasises the upper-frequency attack.");
    for (auto* dial : { kickFrequencyDial, kickSubDial, kickTailDial, kickDeboomDial, kickThumpDial, kickClickDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name); dial->slider.setName(name);
        const bool frequency = dial == kickFrequencyDial;
        // Match the Sequencer SQ ATT/REL controls, including the 14px value box.
        dial->slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 52, 14);
        dial->label.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        if (dial == kickTailDial) dial->slider.setBipolarCentreDetent(0.0, 2.0);
        dial->slider.textFromValueFunction = [frequency](double value)
        { return juce::String(value, 1) + (frequency ? "Hz" : "%"); };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        dial->slider.updateText();
    }
    kickLowCutDial = addDial("kickLowCut", "LO CUT", "Removes unwanted subsonic energy; OFF leaves the bottom end unchanged.");
    kickLowDial = addDial("kickLow", "LOW", "Boosts or cuts the broad low-frequency shelf around 110 Hz.");
    kickMidDial = addDial("kickMid", "MID", "Boosts or cuts the broad body band around 420 Hz.");
    kickAirDial = addDial("kickAir", "AIR", "Boosts or cuts the high-frequency shelf around 3.5 kHz.");
    kickDepthDial = addDial("kickDepth", "DEPTH", "Adds a tuned upper bass harmonic for audible body and small-speaker translation.");
    kickHeatDial = addDial("kickHeat", "HEAT", "Adds rounded, level-compensated saturation and density.");
    for (auto* dial : { kickLowCutDial, kickLowDial, kickMidDial, kickAirDial, kickDepthDial, kickHeatDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name); dial->slider.setName(name);
        const bool lowCut = dial == kickLowCutDial;
        const bool eq = dial == kickLowDial || dial == kickMidDial || dial == kickAirDial;
        dial->slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 52, 14);
        dial->label.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        if (eq) dial->slider.setBipolarCentreDetent(0.0, 0.25);
        dial->slider.textFromValueFunction = [lowCut, eq](double value)
        {
            if (lowCut) return value <= 0.0 ? juce::String("OFF") : juce::String(juce::roundToInt(value)) + "Hz";
            return juce::String(value, 1) + (eq ? "dB" : "%");
        };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        dial->slider.updateText();
    }
    kickPressureDial = addDial("kickPressure", "PRESS", "Independently compresses low, mid and high bands with moderate makeup for density.");
    kickCompDial = addDial("kickComp", "COMP", "Applies linked broadband compression for more consistent kick levels.");
    kickPunchDial = addDial("kickPunch", "PUNCH", "Emphasises the transient using fast and slow envelope contrast.");
    kickClipDial = addDial("kickClip", "CLIP", "Lowers the soft-knee sample-peak clipping ceiling to shape peaks.");
    kickWidthDial = addDial("kickWidth", "WIDTH", "Narrows the full stereo signal or widens existing side energy above the bass region.");
    kickMixDial = addDial("kickMix", "MIX", "Blends the complete Shape, Tone and Enhance result with the KICK input.");
    for (auto* dial : { kickPressureDial, kickCompDial, kickPunchDial, kickClipDial, kickWidthDial, kickMixDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name); dial->slider.setName(name);
        dial->slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 52, 14);
        dial->label.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        if (dial == kickWidthDial) dial->slider.setBipolarCentreDetent(0.0, 2.0);
        dial->slider.textFromValueFunction = [](double value) { return juce::String(value, 1) + "%"; };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        dial->slider.updateText();
    }
    drumsPunchDial = addDial("drumsPunch", "PUNCH", "Boosts or softens the low-band attack.");
    drumsBodyDial = addDial("drumsBody", "BODY", "Adds or reduces held low-mid drum body.");
    drumsSnapDial = addDial("drumsSnap", "SNAP", "Shapes mid/high-band transient definition.");
    drumsSizzleDial = addDial("drumsSizzle", "SIZZLE", "Adjusts high-band definition and attack.");
    drumsRoomDial = addDial("drumsRoom", "ROOM", "Emphasises or tames the falling mid/high-band tails; not a separate reverb or room extractor.");
    drumsMixDial = addDial("drumsMix", "MIX", "Blends the complete DRUMS stage with its input.");
    drumsAttackDial = addDial("drumsAttack", "ATT", "Sharpens or softens onsets and scales band-specific attack times; 100% is neutral.");
    drumsReleaseDial = addDial("drumsRelease", "REL", "Shortens or enhances tails and scales detector release times; 100% is neutral.");
    drumsSensitivityDial = addDial("drumsSensitivity", "SENS", "Adjusts onset and tail detection sensitivity, including quieter hits.");
    for (auto* dial : { drumsPunchDial, drumsBodyDial, drumsSnapDial, drumsSizzleDial, drumsRoomDial, drumsMixDial, drumsAttackDial, drumsReleaseDial, drumsSensitivityDial })
    {
        const auto name = processor.parameters.getParameter(dial->parameterId)->getName(64);
        dial->label.setName(name); dial->slider.setName(name);
        dial->slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 52, 14);
        dial->label.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        if (dial == drumsPunchDial || dial == drumsBodyDial || dial == drumsSnapDial
            || dial == drumsSizzleDial || dial == drumsRoomDial)
            dial->slider.setBipolarCentreDetent(0.0, 2.0);
        dial->slider.textFromValueFunction = [](double value) { return juce::String(value, 1) + "%"; };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        dial->slider.updateText();
    }
    mixDial = addDial(
        "mix", "MIX",
        "Blend dry and processed audio.");
    mixDial->slider.setBipolarCentreDetent(50.0, 2.0);
    mixDial->slider.setDoubleClickReturnValue(true, 50.0);
    mixDial->slider.textFromValueFunction = [](double value)
    {
        const double signedValue = 2.0 * value - 100.0;
        return juce::String(signedValue, 1) + "%";
    };
    mixDial->slider.valueFromTextFunction = [](const juce::String& text)
    { return juce::jlimit(0.0, 100.0, 50.0 + 0.5 * static_cast<double>(text.getFloatValue())); };
    mixDial->slider.updateText();
    outputDial = addDial(
        "output", "OUT",
        "Adjust the final output level. 0 dB is unity gain.");
    outputDial->slider.setBipolarCentreDetent(0.0, 0.6);
    outputDial->slider.setDoubleClickReturnValue(true, 0.0);
    outputDial->slider.textFromValueFunction = [](double value) { return juce::String(value, 1) + " dB"; };
    outputDial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
    outputDial->slider.updateText();
    themeDial = addDial(
        "", "THEME",
        "Fade between background artwork and the selected colour gradient.",
        false);
    themeDial->label.setJustificationType(juce::Justification::centred);
    themeDial->slider.setRange(0.0, 100.0, 0.0);
    themeDial->slider.setValue(processor.componentPalette().themePercent.value_or(50.0),
                               juce::dontSendNotification);
    themeDial->slider.setDoubleClickReturnValue(true, 50.0);
    themeDial->slider.onInitReset = [this]
    {
        themeDial->slider.setValue(50.0, juce::sendNotificationSync);
    };
    themeDial->slider.setTextBoxStyle(
        juce::Slider::NoTextBox, false, 0, 0);
    themeDial->slider.getProperties().set("afterglowTopBarKnob", true);
    themeDial->slider.onValueChange = [this]
    {
        auto& theme = processor.componentPalette();
        const bool pendingExternalRefresh = observedThemeRevision != processor.componentThemeRevision();
        const auto value = themeDial->slider.getValue();
        if (theme.themePercent != value)
        {
            theme.themePercent = value;
            processor.componentThemeChanged();
        }
        if (pendingExternalRefresh)
        {
            refreshComponentTheme();
            if (componentThemeEditor != nullptr) componentThemeEditor->refresh(true);
        }
        else
            observedThemeRevision = processor.componentThemeRevision();
        if (themeDial->slider.isMouseOverOrDragging(true))
            information.setText(
                parameterHelp(themeDial->helpTitle, themeDial->help),
                juce::dontSendNotification);
        repaint();
        if (sequencerPanel != nullptr) sequencerPanel->repaint();
    };

    componentThemeEditor = std::make_unique<templateTheme::ComponentThemeEditor>(*this,
        processor.componentPalette(), processor.componentThemeFile(), processor.componentThemeSettings(),
        [this] { processor.componentThemeChanged(); refreshComponentTheme(); },
        [this](const juce::String& message) { information.setText(message, juce::dontSendNotification); },
        [this](bool visible) { componentThemeButton.setToggleState(visible, juce::dontSendNotification); });
    componentThemeButton.setName("Theme Editor");
    componentThemeButton.setTooltip("Customise and share the component colour palette");
    componentThemeButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    componentThemeButton.getProperties().set("themeGearIcon", true);
    componentThemeButton.getProperties().set("yellowActive", true);
    componentThemeButton.getProperties().set("activeColour", presetAccentColour.toString());
    componentThemeButton.setClickingTogglesState(false);
    componentThemeButton.onClick = [this] {
        componentThemeEditor->setZoomScale(juce::jmin(static_cast<float>(getWidth()) / designWidth,
            static_cast<float>(getHeight()) / activeDesignHeight()));
        componentThemeEditor->show(!componentThemeEditor->isVisible());
    };
    content.addAndMakeVisible(componentThemeButton);

    browserMixDial = addDial(
        "mix", "MIX",
        "Adjust the main Mix level while the preset browser is open.");
    browserMixDial->parameterId.clear();
    browserMixDial->slider.onSavedStateReset = [this]
    {
        const auto saved = processor.getSavedParameterValue("mix");
        if (! saved.has_value()) return false;
        browserMixDial->slider.setValue(*saved, juce::sendNotificationSync);
        return true;
    };
    browserMixDial->label.parameterIdProvider = {};
    browserMixDial->label.setInterceptsMouseClicks(true, false);
    browserMixDial->slider.setTextBoxStyle(
        juce::Slider::NoTextBox, false, 0, 0);
    browserMixDial->slider.getProperties().set("afterglowTopBarKnob", true);
    browserMixDial->slider.setBipolarCentreDetent(50.0, 2.0);
    browserMixDial->slider.setDoubleClickReturnValue(true, 50.0);
    browserMixDial->slider.textFromValueFunction = [](double value)
    {
        const double signedValue = 2.0 * value - 100.0;
        return juce::String(signedValue, 1) + "%";
    };
    browserMixDial->slider.valueFromTextFunction = [](const juce::String& text)
    { return juce::jlimit(0.0, 100.0, 50.0 + 0.5 * static_cast<double>(text.getFloatValue())); };
    browserMixDial->slider.updateText();
    browserMixDial->slider.setVisible(false);
    browserMixDial->label.setVisible(false);

    const auto configureCombo = [this](SteppedComboBox& box,
                                        juce::Label& label,
                                        const juce::String& title,
                                        const juce::String& tooltip)
    {
        box.setJustificationType(juce::Justification::centred);
        box.setColour(juce::ComboBox::backgroundColourId,
                      juce::Colour(0xff19151f));
        box.setColour(juce::ComboBox::textColourId, knobValueColour);
        box.setColour(juce::ComboBox::outlineColourId, knobTrackColour);
        box.setColour(juce::ComboBox::arrowColourId, knobIndicatorColour);
        box.setScrollWheelEnabled(true);
        box.getProperties().set("compactClosedCombo", true);
        box.setName(title);
        box.setTooltip(tooltip);
        content.addAndMakeVisible(box);
        label.setText(title.toUpperCase(), juce::dontSendNotification);
        label.setName(title);
        label.setTooltip(tooltip);
        label.setInterceptsMouseClicks(true, false);
        label.setJustificationType(juce::Justification::centred);
        label.setBorderSize(juce::BorderSize<int>(0));
        label.setColour(juce::Label::textColourId, knobLabelColour);
        label.setFont(juce::Font(juce::FontOptions(
            10.5f, juce::Font::bold)));
        content.addAndMakeVisible(label);
    };

    const auto configureQualityRadios = [this](juce::Label& heading,
        std::array<juce::ToggleButton, 3>& radios,
        std::unique_ptr<juce::ParameterAttachment>& attachment,
        const char* parameterId, const juce::String& tooltip)
    {
        dca::compactRadio::configureHeading(heading);
        heading.setText("OS", juce::dontSendNotification);
        heading.setName("Oversampling");
        heading.setTooltip(tooltip);
        heading.setInterceptsMouseClicks(true, false);
        content.addAndMakeVisible(heading);
        auto* group = &radios;
        auto select = [group](float value)
        {
            for (std::size_t i = 0; i < group->size(); ++i)
                (*group)[i].setToggleState(static_cast<int>(i) == juce::roundToInt(value),
                                           juce::dontSendNotification);
        };
        attachment = std::make_unique<juce::ParameterAttachment>(
            *processor.parameters.getParameter(parameterId), select, nullptr);
        const std::array<const char*, 3> captions { "Off", "2x", "4x" };
        for (std::size_t i = 0; i < radios.size(); ++i)
        {
            auto& radio = radios[i];
            dca::compactRadio::configure(radio);
            radio.setButtonText(captions[i]);
            radio.setName("Oversampling");
            radio.setTooltip(juce::String(captions[i]) + ": " + tooltip);
            radio.setClickingTogglesState(false);
            radio.onClick = [binding = attachment.get(), select, i]
            {
                binding->setValueAsCompleteGesture(static_cast<float>(i));
                select(static_cast<float>(i));
            };
            content.addAndMakeVisible(radio);
        }
        attachment->sendInitialUpdate();
    };

    dca::addSortedChoices(exciteModeBox, { "Balanced", "Even", "Odd", "Adaptive", "Silk", "Selective" });
    configureCombo(exciteModeBox, exciteModeLabel, "MODE",
        "Selects classic, adaptive, Silk or independent frequency-selective harmonic generation.");
    exciteModeLabel.setText("MODE", juce::dontSendNotification);
    exciteModeBox.getProperties().set("midiLearnId", "exciteMode");
    exciteModeAttachment = std::make_unique<dca::SortedChoiceAttachment>(
        *processor.parameters.getParameter("exciteMode"), exciteModeBox);
    exciteModeBox.onChange = [this] { updateEngineControlVisibility(); };
    dca::addSortedChoices(exciteOversamplingBox, { "Off", "2x", "4x" });
    configureCombo(exciteOversamplingBox, exciteOversamplingLabel, "Oversampling",
        "Runs harmonic generation at 2x or 4x; reduces aliasing in the added signal without delaying dry audio.");
    exciteOversamplingLabel.setText("OS", juce::dontSendNotification);
    exciteOversamplingAttachment = std::make_unique<dca::SortedChoiceAttachment>(
        *processor.parameters.getParameter("exciteOversampling"), exciteOversamplingBox);
    exciteSpectrum = std::make_unique<ExciteSpectrumView>(processor);
    content.addAndMakeVisible(*exciteSpectrum);

    dca::addSortedChoices(bassModeBox, { "Bass Punch", "Dynamic Bass", "Harmonics", "Resonant", "Subharmonic", "Tight Bass", "Virtual Bass", "Saturation", "Octave Up", "Synthesis", "Wavefold", "Resonant Cut", "Bass Dynamics" });
    configureCombo(bassModeBox, bassModeLabel, "MODE",
        "Selects the bass enhancement algorithm.");
    bassModeLabel.setText("MODE", juce::dontSendNotification);
    bassModeBox.getProperties().set("midiLearnId", "bassMode");
    bassModeAttachment = std::make_unique<dca::SortedChoiceAttachment>(
        *processor.parameters.getParameter("bassMode"), bassModeBox);
    bassModeBox.onChange = [this] { updateEngineControlVisibility(); };
    dca::addSortedChoices(bassOversamplingBox, { "Off", "2x", "4x" });
    configureCombo(bassOversamplingBox, bassOversamplingLabel, "Oversampling",
        "Reduces aliasing in Harmonics, Virtual Bass, Saturation, Octave Up and Wavefold. Other modes remain at the host sample rate.");
    bassOversamplingLabel.setText("OS", juce::dontSendNotification);
    bassOversamplingAttachment = std::make_unique<dca::SortedChoiceAttachment>(
        *processor.parameters.getParameter("bassOversampling"), bassOversamplingBox);
    bassSpectrum = std::make_unique<BassSpectrumView>(processor);
    content.addAndMakeVisible(*bassSpectrum);

    dca::addSortedChoices(airModeBox, { "Dynamic Brilliance", "Harmonic Air", "Spectral Lift", "Focused Air", "Sibilance Guard" });
    configureCombo(airModeBox, airModeLabel, "MODE",
        "Selects adaptive brilliance, focused enhancement, harmonic air, sibilance-aware lift or a smooth high shelf.");
    airModeLabel.setText("MODE", juce::dontSendNotification);
    airModeBox.getProperties().set("midiLearnId", "airMode");
    airModeAttachment = std::make_unique<dca::SortedChoiceAttachment>(
        *processor.parameters.getParameter("airMode"), airModeBox);
    airModeBox.onChange = [this] { updateEngineControlVisibility(); };
    configureQualityRadios(airOversamplingLabel, airOversamplingRadios, airOversamplingAttachment,
        "airOversampling",
        "Reduces aliasing in Harmonic Air's generated harmonics; shelf, dynamics and dry audio remain at the host rate.");
    airSpectrum = std::make_unique<AirSpectrumView>(processor);
    content.addAndMakeVisible(*airSpectrum);

    dca::addSortedChoices(warmthModeBox, { "Tape", "Transformer", "Tube", "Bloom", "Console" });
    configureCombo(warmthModeBox, warmthModeLabel, "MODE",
        "Chooses dynamic Bloom, Console saturation, Tape compression, Transformer body or Tube harmonics.");
    warmthModeLabel.setText("MODE", juce::dontSendNotification);
    warmthModeBox.getProperties().set("midiLearnId", "warmthMode");
    warmthModeAttachment = std::make_unique<dca::SortedChoiceAttachment>(
        *processor.parameters.getParameter("warmthMode"), warmthModeBox);
    warmthModeBox.onChange = [this] { updateEngineControlVisibility(); };
    configureQualityRadios(warmthOversamplingLabel, warmthOversamplingRadios, warmthOversamplingAttachment,
        "warmthOversampling",
        "Reduces aliasing from WARMTH's nonlinear curves in every mode; tonal filters and dry audio remain at the host rate.");
    warmthSpectrum = std::make_unique<WarmthSpectrumView>(processor);
    content.addAndMakeVisible(*warmthSpectrum);

    dca::addSortedChoices(presenceModeBox, { "Articulation", "Clarity", "Forward", "Focus", "Edge" });
    configureCombo(presenceModeBox, presenceModeLabel, "MODE",
        "Chooses transient Articulation, adaptive Clarity, harmonic Edge, guarded Focus or direct Forward lift.");
    presenceModeLabel.setText("MODE", juce::dontSendNotification);
    presenceModeBox.getProperties().set("midiLearnId", "presenceMode");
    presenceModeAttachment = std::make_unique<dca::SortedChoiceAttachment>(
        *processor.parameters.getParameter("presenceMode"), presenceModeBox);
    presenceModeBox.onChange = [this] { updateEngineControlVisibility(); };
    configureQualityRadios(presenceOversamplingLabel, presenceOversamplingRadios, presenceOversamplingAttachment,
        "presenceOversampling", "Reduces aliasing in Edge's generated harmonics; direct lift and dynamics remain at the host rate.");
    presenceSpectrum = std::make_unique<PresenceSpectrumView>(processor);
    content.addAndMakeVisible(*presenceSpectrum);

    dca::addSortedChoices(spectralModeBox, { "Balance", "Contrast", "Detail", "Reveal", "Smooth", "Resonance", "Dynamics" });
    configureCombo(spectralModeBox, spectralModeLabel, "MODE",
        "Chooses spectral balance, contrast, detail, upward lift, downward smoothing, local resonance suppression or per-band dynamics.");
    spectralModeLabel.setText("MODE", juce::dontSendNotification);
    spectralModeBox.getProperties().set("midiLearnId", "spectralMode");
    spectralModeAttachment = std::make_unique<dca::SortedChoiceAttachment>(
        *processor.parameters.getParameter("spectralMode"), spectralModeBox);
    spectralModeBox.onChange = [this] { updateEngineControlVisibility(); };
    spectralSpectrum = std::make_unique<SpectralSpectrumView>(processor);
    content.addAndMakeVisible(*spectralSpectrum);

    dca::addSortedChoices(transientModeBox, { "Classic", "Punch", "Tail", "Snap", "Body", "Adaptive", "Multiband" });
    configureCombo(transientModeBox, transientModeLabel, "MODE",
        "Chooses broadband, frequency-weighted, adaptive or independent two-band transient shaping.");
    transientModeLabel.setText("MODE", juce::dontSendNotification);
    transientModeBox.getProperties().set("midiLearnId", "transientMode");
    transientModeAttachment = std::make_unique<dca::SortedChoiceAttachment>(
        *processor.parameters.getParameter("transientMode"), transientModeBox);
    transientModeBox.onChange = [this] { updateEngineControlVisibility(); };
    dca::addSortedChoices(transientAuditionBox, { "All", "Attack", "Sustain" });
    configureCombo(transientAuditionBox, transientAuditionLabel, "Audition",
        "Listens to all audio or the detected attack or sustain portion of the shaped signal.");
    transientAuditionBox.getProperties().set("midiLearnId", "transientAudition");
    transientAuditionAttachment = std::make_unique<dca::SortedChoiceAttachment>(
        *processor.parameters.getParameter("transientAudition"), transientAuditionBox);
    transientEnvelope = std::make_unique<TransientEnvelopeView>(processor);
    content.addAndMakeVisible(*transientEnvelope);
    drumsEnvelope = std::make_unique<TransientEnvelopeView>(processor, true);
    content.addAndMakeVisible(*drumsEnvelope);

    dca::addSortedChoices(stereoModeBox, { "Full Band", "High Band", "Low Band", "Spatial", "Focus", "Dynamic", "Haas", "Decorrelation", "Dual Band" });
    configureCombo(stereoModeBox, stereoModeLabel, "MODE",
        "Chooses full-band, frequency-selective, spatial or signal-adaptive width shaping.");
    stereoModeLabel.setText("MODE", juce::dontSendNotification);
    stereoModeBox.getProperties().set("midiLearnId", "stereoMode");
    stereoModeAttachment = std::make_unique<dca::SortedChoiceAttachment>(
        *processor.parameters.getParameter("stereoMode"), stereoModeBox);
    stereoModeBox.onChange = [this] { updateEngineControlVisibility(); };
    stereoScope = std::make_unique<StereoScopeView>(processor);
    content.addAndMakeVisible(*stereoScope);

    dca::addSortedChoices(phaseModeBox, { "Rotation", "Contour", "Stereo Phase", "Dispersion", "Alignment" });
    configureCombo(phaseModeBox, phaseModeLabel, "MODE",
        "Chooses phase rotation, phase-derived contour, stereo spread, dispersion or manual channel alignment.");
    phaseModeLabel.setText("MODE", juce::dontSendNotification);
    phaseModeBox.getProperties().set("midiLearnId", "phaseMode");
    phaseModeAttachment = std::make_unique<dca::SortedChoiceAttachment>(
        *processor.parameters.getParameter("phaseMode"), phaseModeBox);
    phaseModeBox.onChange = [this] { updateEngineControlVisibility(); };
    phaseResponse = std::make_unique<PhaseResponseView>(processor);
    content.addAndMakeVisible(*phaseResponse);

    dca::addSortedChoices(maximizeModeBox, { "Clean", "Density", "Soft Clip", "Adaptive", "Hard Clip" });
    configureCombo(maximizeModeBox, maximizeModeLabel, "MODE",
        "Chooses peak limiting, programme levelling, adaptive release or deliberate clipping.");
    maximizeModeLabel.setText("MODE", juce::dontSendNotification);
    maximizeModeBox.getProperties().set("midiLearnId", "maximizeMode");
    maximizeModeAttachment = std::make_unique<dca::SortedChoiceAttachment>(
        *processor.parameters.getParameter("maximizeMode"), maximizeModeBox);
    maximizeModeBox.onChange = [this] { updateEngineControlVisibility(); };
    const juce::String qualityTip = " Updates live with host latency compensation; * indicates a transition.";
    // Numeric order with Off first; item IDs remain the stored choice indices.
    const juce::StringArray lookChoices {"Off","1 ms","2 ms","5 ms","10 ms","20 ms"};
    for(int i=0;i<lookChoices.size();++i) maximizeLookBox.addItem(lookChoices[i],i+1);
    configureCombo(maximizeLookBox, maximizeLookLabel, "Lookahead", "Anticipates peaks and adds delay." + qualityTip);
    maximizeLookLabel.setText("LOOK",juce::dontSendNotification);
    maximizeLookAttachment = std::make_unique<dca::SortedChoiceAttachment>(*processor.parameters.getParameter("maximizeLook"), maximizeLookBox);
    dca::addSortedChoices(maximizeOversamplingBox, { "Off", "2x", "4x", "8x" });
    configureCombo(maximizeOversamplingBox, maximizeOversamplingLabel, "Oversampling", "Processes at a higher sample rate to reduce nonlinear aliasing." + qualityTip);
    maximizeOversamplingLabel.setText("OS",juce::dontSendNotification);
    // Match the compact FX header font and vertical justification as well
    // as the bounds, so LOOK and OS have precisely the same visual baseline.
    for (auto* label : { &maximizeLookLabel, &maximizeOversamplingLabel, &maximizeModeLabel })
    {
        label->setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        label->setJustificationType(juce::Justification::centredTop);
    }
    maximizeOversamplingAttachment = std::make_unique<dca::SortedChoiceAttachment>(*processor.parameters.getParameter("maximizeOversampling"), maximizeOversamplingBox);
    const auto styleMaxButton=[this](juce::ToggleButton& button,const juce::String& text,const juce::String& name,const juce::String& tip)
    {
        button.setButtonText(text);button.setName(name);button.setTooltip(tip);
        button.getProperties().set("standardTextButton",true);
        button.getProperties().set("yellowActive",true);
        button.getProperties().set("activeColour",presetAccentColour.toString());
        button.setClickingTogglesState(true);
        button.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        content.addAndMakeVisible(button);
    };
    styleMaxButton(maximizeTruePeakButton,"TP","True Peak","Estimated inter-sample peak protection with a safety reserve; not certified."+qualityTip);
    maximizeTruePeakAttachment=std::make_unique<juce::ParameterAttachment>(*processor.parameters.getParameter("maximizeTruePeak"),
        [this](float v){maximizeTruePeakButton.setToggleState(v>=0.5f,juce::dontSendNotification);});
    maximizeTruePeakButton.onClick=[this]{maximizeTruePeakAttachment->setValueAsCompleteGesture(maximizeTruePeakButton.getToggleState()?1.0f:0.0f);};
    maximizeTruePeakAttachment->sendInitialUpdate();
    const std::array<juce::String,4> manageIds { "bassMono","bassMid","bassSolo","bassRumble" };
    const std::array<juce::String,4> manageTexts { "MONO","MID","SOLO","RUMBLE" };
    const std::array<juce::String,4> manageNames { "Mono Bass","Mid Only","Solo Bass","Rumble Filter" };
    const std::array<juce::String,4> manageTips {
        "Centres the low-frequency side signal without changing its mid component.",
        "Applies enhancement, compression and tone corrections to the mid channel only.",
        "Auditions the processed low band; switch off before final playback.",
        "Removes extreme low-frequency content using a 30 Hz high-pass." };
    for (std::size_t i=0;i<bassManagementButtons.size();++i)
    {
        auto& button=bassManagementButtons[i];
        styleMaxButton(button,manageTexts[i],manageNames[i],manageTips[i]);
        button.getProperties().set("midiLearnId",manageIds[i]);
        bassManagementAttachments[i]=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processor.parameters,manageIds[i],button);
    }
    bassPageLabel.setFont(juce::Font(juce::FontOptions(10.5f,juce::Font::bold)));
    bassPageLabel.setColour(juce::Label::textColourId,knobLabelColour);
    bassPageLabel.setBorderSize(juce::BorderSize<int>(0));
    bassPageLabel.setJustificationType(juce::Justification::centredLeft);
    bassPageLabel.setInterceptsMouseClicks(false,false);
    content.addAndMakeVisible(bassPageLabel);
    bassPageRail.setInterceptsMouseClicks(false,false);
    content.addAndMakeVisible(bassPageRail);
    for(std::size_t i=0;i<bassPageRadios.size();++i)
    {
        auto& radio=bassPageRadios[i];
        dca::compactRadio::configure(radio);
        radio.setName(i==0?"Process":"Manage");
        radio.setTooltip(i==0?"Show the selected mode's processing controls.":"Show independent bass management controls.");
        radio.setClickingTogglesState(false);
        radio.onClick=[this,i]
        {
            bassManagePage=i==1;
            processor.setInstanceBassManagePage(bassManagePage);
            updateEngineControlVisibility();
        };
        content.addAndMakeVisible(radio);
    }
    maximizeMeter = std::make_unique<MaximizeMeterView>(processor);
    content.addAndMakeVisible(*maximizeMeter);
    kickSpectrum = std::make_unique<KickSpectrumView>(processor);
    content.addAndMakeVisible(*kickSpectrum);
    kickPageLabel.setText("SHAPE", juce::dontSendNotification);
    kickToneLabel.setText("TONE", juce::dontSendNotification);
    for (auto* label : { &kickPageLabel, &kickToneLabel, &kickNoteLabel })
    {
        label->setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        label->setBorderSize(juce::BorderSize<int>(0));
        label->setJustificationType(juce::Justification::centred);
        label->setColour(juce::Label::textColourId, knobLabelColour);
        label->setInterceptsMouseClicks(false, false);
        content.addAndMakeVisible(*label);
    }
    kickPageLabel.setJustificationType(juce::Justification::centredLeft);
    kickToneLabel.setJustificationType(juce::Justification::centredLeft);
    kickFindButton.setName("Find");
    kickFindButton.getProperties().set("kickFindIcon", true);
    kickFindButton.getProperties().set("yellowActive", true);
    kickFindButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    kickFindButton.setClickingTogglesState(false);
    setKickFindStatus(false);
    kickFindButton.onClick = [this]
    {
        kickFindDeadline = juce::Time::getMillisecondCounterHiRes() + 5000.0;
        kickFindLastFrame = kickSpectrum != nullptr ? kickSpectrum->getCaptureTimeMs() : 0.0;
        kickFindCandidate = 0.0f;
        kickFindCandidateTime = 0.0;
        setKickFindStatus(true);
        updateDisplayActivity();
    };
    content.addAndMakeVisible(kickFindButton);
    configureQualityRadios(kickOversamplingLabel, kickOversamplingRadios, kickOversamplingAttachment,
        "kickOversampling", "Reduces aliasing in HEAT and CLIP; Shape, DEPTH, EQ and dynamics remain at the host rate.");
    kickPageRail.setInterceptsMouseClicks(false, false);
    content.addAndMakeVisible(kickPageRail);
    for (std::size_t i = 0; i < kickPageRadios.size(); ++i)
    {
        auto& radio = kickPageRadios[i];
        dca::compactRadio::configure(radio);
        radio.setName(i == 0 ? "Tone" : "Enhance");
        radio.setTooltip(i == 0 ? "Show the Tone controls in the lower row."
                                : "Show the Enhance controls in the lower row.");
        radio.setClickingTogglesState(false);
        radio.onClick = [this, i]
        {
            kickEnhancePage = i == 1;
            processor.setInstanceKickEnhancePage(kickEnhancePage);
            updateEngineControlVisibility();
        };
        content.addAndMakeVisible(radio);
    }


    const std::array<juce::String, moduleCount> moduleNames {{"EXCITE","BASS","AIR","WARMTH","PRESENCE","SPECTRAL","TRANSIENT","STEREO","PHASE","MAXIMIZE","KICK","DRUMS"}};
    const std::array<juce::String, moduleCount> moduleIds {{"exciteEnabled","bassEnabled","airEnabled","warmthEnabled","presenceEnabled","spectralEnabled","transientEnabled","stereoEnabled","phaseEnabled","maximizeEnabled","kickEnabled","drumsEnabled"}};
    const std::array<juce::String, moduleCount> moduleDescriptions {{"Controlled harmonic clarity and detail","Psychoacoustic low-frequency enhancement","High-frequency openness and sparkle","Analogue-style harmonic enrichment","Vocal and instrumental definition","Adaptive frequency enhancement","Attack, sustain and punch shaping","Stereo width and spatial enhancement","Phase-based tonal shaping","Loudness and peak control","Kick-specific resonance, decay and attack shaping","Multiband drum and percussion envelope shaping"}};
    for (std::size_t i = 0; i < moduleCount; ++i)
    {
        auto& selector = moduleSelectors[i];
        auto& power = modulePowerButtons[i];
        selector.setButtonText(moduleNames[i]);
        selector.setName(moduleNames[i]);
        selector.setTooltip(moduleDescriptions[i]);
        selector.setClickingTogglesState(false);
        selector.getProperties().set("standardTextButton", true);
        selector.getProperties().set("embeddedEnginePower", true);
        selector.getProperties().set("yellowActive", true);
        selector.getProperties().set("leftTextInset", 16);
        selector.onClick = [this, i] { selectModule(i); };
        content.addAndMakeVisible(selector);
        power.setName(moduleNames[i]);
        power.setTooltip(moduleDescriptions[i]);
        power.setClickingTogglesState(true);
        power.getProperties().set("statusLedOnly", true);
        power.getProperties().set("embeddedStatusLed", true);
        power.getProperties().set("midiLearnId", moduleIds[i]);
        content.addAndMakeVisible(power);
        modulePowerAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processor.parameters, moduleIds[i], power);
    }
    kickEnhancePage = processor.getInstanceKickEnhancePage();
    bassManagePage = processor.getInstanceBassManagePage();
    selectModule(static_cast<std::size_t>(processor.getInstanceEffectPage()));

    const auto trackLockedMix = [this](Dial& dial)
    {
        const auto existing = dial.slider.onValueChange;
        dial.slider.onValueChange = [this, &dial, existing]
        {
            if (existing != nullptr)
                existing();
            if (mixLockButton.getToggleState() && ! restoringLockedMix)
                lockedMixValue = dial.slider.getValue();
        };
    };
    trackLockedMix(*mixDial);
    trackLockedMix(*browserMixDial);
    mixLockButton.setClickingTogglesState(true);
    mixLockButton.setName("Mix Lock");
    mixLockButton.getProperties().set("mixLockIcon", true);
    mixLockButton.getProperties().set(
        "activeColour", knobIndicatorColour.toString());
    mixLockButton.setTooltip(
        "Lock the current Mix level so loading presets cannot change it");
    mixLockButton.onClick = [this]
    {
        if (mixLockButton.getToggleState() && mixDial != nullptr)
            lockedMixValue = mixDial->slider.getValue();
        information.setText(
            mixLockButton.getToggleState()
                ? "MIX LOCK: ON | Presets retain the current Mix level."
                : "MIX LOCK: OFF | Presets can load their saved Mix level.",
            juce::dontSendNotification);
    };
    content.addAndMakeVisible(mixLockButton);

    bypassButton.getProperties().set("midiLearnId", "bypass");
    bypassButton.setName("Power");
    bypassButton.setTooltip("Switch processing on or off.");
    bypassButton.getProperties().set("ledOnly", true);
    bypassButton.getProperties().set("ledDiameter", 24.0f);
    bypassButton.getProperties().set(
        "activeColour", powerLedColour.toString());
    content.addAndMakeVisible(bypassButton);
    if (auto* parameter = processor.parameters.getParameter("bypass"))
        bypassAttachment = std::make_unique<juce::ParameterAttachment>(
            *parameter,
            [this](float value)
            {
                bypassButton.setToggleState(
                    value < 0.5f, juce::dontSendNotification);
            });
    bypassButton.onClick = [this]
    {
        // The host parameter is Bypass, while the UI presents Power.
        if (auto* parameter = processor.parameters.getParameter("bypass"))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost(
                bypassButton.getToggleState() ? 0.0f : 1.0f);
            parameter->endChangeGesture();
        }
    };
    if (bypassAttachment != nullptr)
        bypassAttachment->sendInitialUpdate();

    presetBrowserButton.setName("Preset Browser");
    presetBrowserButton.setTooltip("Open or close the preset browser");
    presetBrowserButton.getProperties().set("listIcon", true);
    presetBrowserButton.getProperties().set("yellowActive", true);
    presetBrowserButton.getProperties().set(
        "activeColour", presetAccentColour.toString());
    presetBrowserButton.setClickingTogglesState(true);
    presetBrowserButton.onClick = [this]
    {
        setPresetBrowserOpen(presetBrowserButton.getToggleState());
    };
    content.addAndMakeVisible(presetBrowserButton);

    const auto configurePresetStepButton = [this](
        juce::ToggleButton& button, int direction,
        const juce::String& description)
    {
        button.setName(description);
        button.setTooltip(direction < 0 ? "Load the preceding preset." : "Load the following preset.");
        button.getProperties().set("presetArrowDirection", direction);
        button.setClickingTogglesState(false);
        content.addAndMakeVisible(button);
    };
    configurePresetStepButton(previousPresetButton, -1, "Previous preset");
    configurePresetStepButton(nextPresetButton, 1, "Next preset");
    previousPresetButton.onClick = [this] { stepPreset(-1); };
    nextPresetButton.onClick = [this] { stepPreset(1); };

    currentPresetLabel.setJustificationType(juce::Justification::centred);
    currentPresetLabel.setColour(juce::Label::backgroundColourId,
                                 juce::Colour(0xff14181d));
    currentPresetLabel.setColour(juce::Label::outlineColourId,
                                 knobTrackColour);
    currentPresetLabel.setColour(juce::Label::textColourId,
                                 knobValueColour);
    currentPresetLabel.setFont(juce::Font(
        juce::FontOptions(10.0f, juce::Font::bold)));
    currentPresetLabel.setMinimumHorizontalScale(1.0f);
    currentPresetLabel.setInterceptsMouseClicks(true, false);
    currentPresetLabel.setName("Current Preset");
    currentPresetLabel.onStep = [this](int direction) { stepPreset(direction); };
    currentPresetLabel.onShowMenu = [this] { showPresetQuickMenu(); };
    content.addAndMakeVisible(currentPresetLabel);

    const auto configureBrowserHeading = [this](
        juce::Label& label, const juce::String& text)
    {
        label.setText(text, juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centredLeft);
        label.setColour(juce::Label::textColourId, knobLabelColour);
        label.setFont(juce::Font(juce::FontOptions(
            9.5f, juce::Font::bold)));
        content.addChildComponent(label);
    };
    configureBrowserHeading(presetFolderLabel, "FOLDERS");
    configureBrowserHeading(presetListLabel, "PRESETS");
    presetFolderTree.setRootItemVisible(false);
    presetFolderTree.setDefaultOpenness(false);
    presetFolderTree.setIndentSize(14);
    presetFolderTree.setColour(juce::TreeView::backgroundColourId,
                               juce::Colour(0xff11151a));
    presetFolderTree.setColour(juce::TreeView::linesColourId,
                               knobTrackColour);
    presetFolderTree.setColour(
        juce::TreeView::selectedItemBackgroundColourId,
        juce::Colours::transparentBlack);
    content.addChildComponent(presetFolderTree);
    presetList.setRowHeight(22);
    presetList.setColour(juce::ListBox::backgroundColourId,
                         juce::Colour(0xff11151a));
    presetList.setColour(juce::ListBox::outlineColourId, knobTrackColour);
    presetList.setOutlineThickness(1);
    presetList.onHorizontalStep = [this](int direction)
    {
        return handlePresetCursorKey(direction);
    };
    content.addChildComponent(presetList);

    const auto configureBrowserActionButton = [this](
        juce::ToggleButton& button, const juce::String& name,
        const juce::Identifier& icon)
    {
        button.setName(name);
        if (icon == juce::Identifier("saveIcon"))
            button.setTooltip("Save changes to the current preset.");
        else if (icon == juce::Identifier("saveAsIcon"))
            button.setTooltip("Save the current settings as a new preset.");
        else
            button.setTooltip("Open the selected preset folder in the file manager.");
        button.getProperties().set(icon, true);
        button.getProperties().set(
            "activeColour", presetAccentColour.toString());
        button.setClickingTogglesState(false);
        content.addChildComponent(button);
    };
    configureBrowserActionButton(
        presetSaveButton, "Save preset", juce::Identifier("saveIcon"));
    configureBrowserActionButton(
        presetSaveAsButton, "Save preset as", juce::Identifier("saveAsIcon"));
    configureBrowserActionButton(
        presetOpenFolderButton, "Open current preset folder",
        juce::Identifier("folderIcon"));
    presetSaveButton.onClick = [this] { saveCurrentPreset(); };
    presetSaveAsButton.onClick = [this] { showPresetSaveAs(); };
    presetOpenFolderButton.onClick = [this]
    {
        const auto root = RadianceAudioProcessor::getPresetsDirectory();
        auto folder = selectedPresetFolder;
        if (! folder.isDirectory()
            || (folder != root && ! folder.isAChildOf(root)))
            folder = root;
        if (! folder.startAsProcess())
            information.setText(
                "PRESET FOLDER | The current folder could not be opened.",
                juce::dontSendNotification);
    };

    midiLearnButton.setName("MIDI LEARN");
    midiLearnButton.setTooltip("Click a highlighted control, then move a MIDI CC controller; right-click to clear its assignment.");
    midiLearnButton.setClickingTogglesState(true);
    midiLearnButton.getProperties().set("midiLearnIcon", true);
    midiLearnButton.getProperties().set("yellowActive", true);
    midiLearnButton.onClick = [this] { setMidiLearnOpen(midiLearnButton.getToggleState()); };
    content.addAndMakeVisible(midiLearnButton);

    randomButton.setClickingTogglesState(false);
    randomButton.setName("Randomise");
    randomButton.getProperties().set("randomIcon", true);
    randomButton.getProperties().set(
        "activeColour", knobIndicatorColour.toString());
    randomButton.setTooltip(
        "Randomises output level between -6 and 0 dB; other parameters remain unchanged.");
    randomButton.onClick = [this] { randomiseEffectParameters(); };
    content.addAndMakeVisible(randomButton);

    information.setText(
        juce::String(JucePlugin_Name).toUpperCase() + " "
            + JucePlugin_VersionString + " | Audio enhancement",
        juce::dontSendNotification);
    information.setColour(juce::Label::textColourId,
                          juce::Colours::lightgrey);
    information.setJustificationType(juce::Justification::centredLeft);
    information.setFont(juce::FontOptions(11.5f));
    information.setMinimumHorizontalScale(1.0f);
    content.addAndMakeVisible(information);

    for (int bank = 0; bank < radiancefx::sequencer::bankCount; ++bank)
    {
        auto& panel = sequencerPanels[static_cast<size_t>(bank)];
        panel = std::make_unique<SequencerPanel>(
            processor, lookAndFeel,
            [this](juce::Graphics& g, juce::Rectangle<float> area)
            {
                paintPanelSurround(g, area, static_cast<float>(collapsedDesignHeight));
            },
            [this](const juce::String& helpText)
            {
                information.setText(helpText, juce::dontSendNotification);
            },
            [this] { return colourBarColour(); }, bank);
        content.addChildComponent(*panel);
        panel->setAnimate(storedSettings.sequencerAnimate);
        panel->onBankSelected = [this](int choice)
        {
            if (sequencerPanel == sequencerPanels[static_cast<size_t>(choice)].get()) return;
            if (sequencerPanel != nullptr) sequencerPanel->setVisible(false);
            sequencerPanel = sequencerPanels[static_cast<size_t>(choice)].get();
            sequencerPanel->setVisible(sequencerOpen);
            sequencerPanel->timerTick();
            updateSequencerTargetHighlights();
            updateAnimatedParameterDisplays();
        };
        panel->onAnimateChanged = [this]
        {
            if (sequencerPanel == nullptr) return;
            for (auto& other : sequencerPanels) if (other != nullptr) other->setAnimate(sequencerPanel->getAnimate());
            updateAnimatedParameterDisplays();
            saveInterfaceSettings();
        };
    }
    sequencerPanel = sequencerPanels[0].get();
    sequencerOpen = storedSettings.sequencerOpen;
    sequencerPanel->setVisible(sequencerOpen);

    sequencerButton.setClickingTogglesState(true);
    sequencerButton.setName("Sequencer");
    sequencerButton.setToggleState(sequencerOpen,
                                   juce::dontSendNotification);
    sequencerButton.getProperties().set("standardTextButton", true);
    sequencerButton.getProperties().set("yellowActive", true);
    sequencerButton.getProperties().set(
        "activeColour", controlAccentColour.toString());
    sequencerButton.setTooltip("Show or hide the sequencer");
    sequencerButton.onClick = [this]
    {
        setSequencerOpen(sequencerButton.getToggleState());
    };
    content.addAndMakeVisible(sequencerButton);
    sequencerButton.getProperties().set("hasSequencerPower", true);
    sequencerPowerButton.setName("Sequencer Master On");
    sequencerPowerButton.setTooltip("Enable or disable all three modulation sequencers");
    sequencerPowerButton.setClickingTogglesState(true);
    sequencerPowerButton.getProperties().set("midiLearnId", "sequencerMasterEnabled");
    sequencerPowerButton.getProperties().set("statusLedOnly", true);
    sequencerPowerButton.getProperties().set("activeColour", powerLedColour.toString());
    sequencerButton.addAndMakeVisible(sequencerPowerButton);
    sequencerPowerAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.parameters, "sequencerMasterEnabled", sequencerPowerButton);

    midiLearnOverlay = std::make_unique<MidiLearnOverlay>(*this);
    content.addChildComponent(*midiLearnOverlay);
    midiLearnOverlay->setVisible(false);

    updateSequencerTargetHighlights();
    updatePresetNavigationDisplay();
    updatePresetBrowserVisibility();
    refreshComponentTheme();
    setResizable(true, true);
    updateZoomLimits();
    const float scale = static_cast<float>(processor.getInstanceZoom()) * 0.01f;
    setSize(juce::roundToInt(static_cast<float>(designWidth) * scale),
            juce::roundToInt(static_cast<float>(activeDesignHeight()) * scale));
    zoomReady = true;
    observedEditorWidth = getWidth();
    saveInterfaceSettings();
    startTimerHz(30);
}

RadianceAudioProcessorEditor::~RadianceAudioProcessorEditor()
{
    processor.setPhaseDisplayEnabled(false);
    processor.setExciteDisplayEnabled(false);
    processor.setBassDisplayEnabled(false);
    processor.setAirDisplayEnabled(false);
    processor.setWarmthDisplayEnabled(false);
    processor.setPresenceDisplayEnabled(false);
    processor.setSpectralDisplayEnabled(false);
    processor.setTransientDisplayEnabled(false);
    processor.setStereoDisplayEnabled(false);
    processor.setMaximizeDisplayEnabled(false);
    processor.setMaximizeDeltaMonitor(false);
    processor.setMaximizeMatchMonitor(false);
    processor.setKickDisplayEnabled(false);
    processor.setKickFindCaptureRequested(false);
    processor.setDrumsDisplayEnabled(false);
    closingEditor = true;
    stopTimer();
    processor.flushComponentTheme();
    componentThemeEditor.reset();
    juce::PopupMenu::dismissAllActiveMenus();
    presetFileChooser.reset();
    if (presetOverwriteWindow != nullptr)
    {
        presetOverwriteWindow->exitModalState(0);
        presetOverwriteWindow->setLookAndFeel(nullptr);
        presetOverwriteWindow.reset();
    }
    if (presetDeleteWindow != nullptr)
    {
        presetDeleteWindow->exitModalState(0);
        presetDeleteWindow->setLookAndFeel(nullptr);
        presetDeleteWindow.reset();
    }
    processor.cancelMidiLearn();
    midiLearnOverlay.reset();
    saveInterfaceSettings();
    if (presetFolderNameWindow != nullptr)
    {
        presetFolderNameWindow->exitModalState(0);
        presetFolderNameWindow->setLookAndFeel(nullptr);
        presetFolderNameWindow.reset();
    }
    content.removeMouseListener(this);
    presetFolderTree.setRootItem(nullptr);
    presetFolderRoot.reset();
    sequencerPanel = nullptr;
    for (auto& panel : sequencerPanels) panel.reset();
    logoDrawable.reset();
    backgroundImage = juce::Image();
    setLookAndFeel(nullptr);
}

bool RadianceAudioProcessorEditor::keyPressed(const juce::KeyPress& key)
{
    if (key.getKeyCode() == juce::KeyPress::leftKey)
        return handlePresetCursorKey(-1);
    if (key.getKeyCode() == juce::KeyPress::rightKey)
        return handlePresetCursorKey(1);
    return juce::AudioProcessorEditor::keyPressed(key);
}

void RadianceAudioProcessorEditor::mouseDown(const juce::MouseEvent& event)
{
    if (event.eventComponent == &logoHitArea && event.mods.isLeftButtonDown())
    {
        showZoomMenu();
        return;
    }
    if (! presetBrowserOpen || ! event.mods.isPopupMenu())
        return;
    for (auto* component = event.eventComponent; component != nullptr;
         component = component->getParentComponent())
    {
        if (component != &presetList)
            continue;
        const auto relative = event.getEventRelativeTo(&presetList);
        const int row = presetList.getRowContainingPosition(
            juce::roundToInt(relative.position.x),
            juce::roundToInt(relative.position.y));
        if (row < 0)
            showPresetContextMenu({}, event.getScreenPosition());
        return;
    }
}

void RadianceAudioProcessorEditor::mouseEnter(const juce::MouseEvent& event)
{
    const auto isWithin = [](juce::Component* component,
                             const juce::Component& owner)
    {
        for (auto* current = component; current != nullptr;
             current = current->getParentComponent())
            if (current == &owner)
                return true;
        return false;
    };
    for (const auto& dial : dials)
        if (isWithin(event.eventComponent, dial->slider)
            || isWithin(event.eventComponent, dial->label))
        {
            information.setText(
                parameterHelp(dial->helpTitle, dial->help),
                juce::dontSendNotification);
            return;
        }
    if (sequencerPanel != nullptr
        && isWithin(event.eventComponent, *sequencerPanel))
        return;
    const auto help = controlHelp(event.eventComponent, &content);
    if (help.isNotEmpty()) information.setText(help, juce::dontSendNotification);
}

RadianceAudioProcessorEditor::Dial* RadianceAudioProcessorEditor::addDial(
    const char* id, const char* caption, const char* description,
    bool attachToParameter)
{
    auto dial = std::make_unique<Dial>();
    dial->help = description;
    dial->parameterId = attachToParameter ? juce::String(id)
                                          : juce::String();
    dial->sequencerChoice = radiancefx::sequencer::targetChoiceForParameter(dial->parameterId);
    dial->animationParameter = attachToParameter ? processor.parameters.getParameter(id) : nullptr;
    if (auto* parameter = dial->animationParameter)
        dial->helpTitle = dialHelpTitle(id, caption, parameter->getName(64));
    else
        dial->helpTitle = caption;
    dial->slider.setSliderStyle(
        juce::Slider::RotaryHorizontalVerticalDrag);
    dial->slider.setTextBoxStyle(
        juce::Slider::TextBoxBelow, false, 72, 18);
    dial->slider.setMouseDragSensitivity(80);
    dial->slider.setColour(
        juce::Slider::rotarySliderFillColourId, knobIndicatorColour);
    dial->slider.setColour(
        juce::Slider::textBoxTextColourId, knobValueColour);
    dial->slider.setColour(juce::Slider::textBoxBackgroundColourId,
                           juce::Colours::transparentBlack);
    dial->slider.setColour(juce::Slider::textBoxOutlineColourId,
                           juce::Colours::transparentBlack);
    dial->label.setText(caption, juce::dontSendNotification);
    auto* pointer = dial.get();
    dial->label.parameterIdProvider = [pointer]
    {
        return pointer->parameterId;
    };
    dial->slider.setName(caption);
    if (attachToParameter) dial->slider.getProperties().set("midiLearnId", id);
    dial->slider.setTooltip(description);
    dial->label.setName(caption);
    dial->label.setTooltip(description);
    dial->label.setJustificationType(juce::Justification::centredTop);
    dial->label.setInterceptsMouseClicks(true, false);
    dial->label.setColour(juce::Label::textColourId, knobLabelColour);
    dial->label.setFont(juce::Font(juce::FontOptions(
        11.5f, juce::Font::bold)));
    dial->label.setMinimumHorizontalScale(1.0f);
    content.addAndMakeVisible(dial->slider);
    content.addAndMakeVisible(dial->label);
    if (attachToParameter)
        dial->attachment = std::make_unique<SliderAttachment>(
            processor.parameters, id, dial->slider);
    if (attachToParameter)
    {
        if (auto* parameter = processor.parameters.getParameter(id))
        {
            const auto& range = parameter->getNormalisableRange();
            if (range.start >= 0.0f && range.interval == 0.0f && range.skew != 1.0f)
            {
                const double midpoint = range.convertFrom0to1(0.5f);
                const double k = radiancefx::knobTravel::curvature(range.start, range.end, midpoint);
                const double current = pointer->slider.getValue();
                pointer->slider.setNormalisableRange(juce::NormalisableRange<double>(
                    range.start, range.end,
                    [k](double lo, double hi, double t)
                    { return radiancefx::knobTravel::fromUnit(lo, hi, k, t); },
                    [k](double lo, double hi, double v)
                    { return radiancefx::knobTravel::toUnit(lo, hi, k, v); }));
                pointer->slider.setValue(current, juce::dontSendNotification);
            }
            const double initValue = parameter->convertFrom0to1(parameter->getDefaultValue());
            pointer->slider.onInitReset = [pointer, initValue]
            {
                pointer->slider.setValue(initValue, juce::sendNotificationSync);
            };
        }
        pointer->slider.onSavedStateReset = [this, pointer]
        {
            return restoreDialFromSavedState(*pointer);
        };
    }
    pointer->slider.onValueChange = [this, pointer]
    {
        // Preset loads, host automation and sequencer value updates must not
        // replace help belonging to a different control under the pointer.
        if (!pointer->slider.isMouseOverOrDragging(true)) return;
        information.setText(
            parameterHelp(pointer->helpTitle, pointer->help),
            juce::dontSendNotification);
    };
    dials.push_back(std::move(dial));
    return pointer;
}

bool RadianceAudioProcessorEditor::restoreDialFromSavedState(Dial& dial)
{
    if (dial.parameterId.isEmpty())
        return false;
    const auto saved = processor.getSavedParameterValue(dial.parameterId);
    if (! saved.has_value())
        return false;
    dial.slider.setValue(*saved, juce::sendNotificationSync);
    information.setText(
        "RESTORED: " + dial.label.getText() + " = "
            + dial.slider.getTextFromValue(dial.slider.getValue())
            + "\nReturned to the value stored in the current saved state.",
        juce::dontSendNotification);
    return true;
}

void RadianceAudioProcessorEditor::refreshComponentTheme()
{
    const auto& palette = processor.componentPalette();
    observedThemeRevision = processor.componentThemeRevision();
    if (themeDial != nullptr) themeDial->slider.setValue(palette.themePercent.value_or(50.0), juce::dontSendNotification);
    lookAndFeel.setThemePalette(palette);
    zoomLookAndFeel.setThemePalette(palette);
    for (auto& panel : sequencerPanels) if (panel != nullptr) panel->refreshComponentTheme(palette);
    const auto apply = [&](const auto& self, juce::Component& component) -> void
    {
        const auto update = [&](int id)
        {
            if (!component.isColourSpecified(id)) return;
            const juce::Identifier key("themeFactory_" + juce::String(id));
            auto& properties = component.getProperties();
            if (!properties.contains(key)) properties.set(key, component.findColour(id).toString());
            const auto base = juce::Colour::fromString(properties[key].toString());
            component.setColour(id,templateTheme::mapColour(palette,base));
        };
        if (auto* label = dynamic_cast<ParameterDragLabel*>(&component)) label->refreshThemeColour();
        else if (dynamic_cast<juce::Label*>(&component) != nullptr)
        {
            update(juce::Label::textColourId); update(juce::Label::backgroundColourId); update(juce::Label::outlineColourId);
        }
        if (dynamic_cast<juce::Slider*>(&component) != nullptr)
        {
            update(juce::Slider::textBoxTextColourId); update(juce::Slider::textBoxBackgroundColourId); update(juce::Slider::textBoxOutlineColourId);
        }
        else if (dynamic_cast<juce::ComboBox*>(&component) != nullptr)
        {
            update(juce::ComboBox::backgroundColourId); update(juce::ComboBox::textColourId);
            update(juce::ComboBox::outlineColourId); update(juce::ComboBox::arrowColourId);
        }
        else
        {
            if (dynamic_cast<juce::ToggleButton*>(&component) != nullptr) update(juce::ToggleButton::textColourId);
            if (dynamic_cast<juce::ListBox*>(&component) != nullptr)
            { update(juce::ListBox::backgroundColourId); update(juce::ListBox::outlineColourId); }
            else if (dynamic_cast<juce::TreeView*>(&component) != nullptr)
            { update(juce::TreeView::backgroundColourId); update(juce::TreeView::linesColourId); }
            else
                for (int i=0;i<component.getNumChildComponents();++i) self(self,*component.getChildComponent(i));
        }
        component.repaint();
    };
    apply(apply,content);
    repaint();
}

juce::Colour RadianceAudioProcessorEditor::themeAccent() const
{
    return templateTheme::colour(processor.componentPalette(), templateTheme::effectAccent);
}

juce::Colour RadianceAudioProcessorEditor::colourBarColour() const
{
    // The bar and target depth dials use the exact rightmost gradient top.
    return templateTheme::colour(processor.componentPalette(), templateTheme::effectTop);
}

void RadianceAudioProcessorEditor::paintPanelSurround(
    juce::Graphics& g, juce::Rectangle<float> area, float globalY) const
{
    const float theme = static_cast<float>(processor.componentPalette().themePercent.value_or(50.0));
    templateTheme::paintSurround(g,area,globalY,designWidth,expandedDesignHeight,
                                  backgroundImage,theme,processor.componentPalette());
}

void RadianceAudioProcessorEditor::updateContextSensitiveHelp()
{
    repaint();
}
void RadianceAudioProcessorEditor::setPresetBrowserOpen(bool shouldOpen)
{
    presetBrowserOpen = shouldOpen;
    presetBrowserButton.setToggleState(shouldOpen,
                                       juce::dontSendNotification);
    if (shouldOpen)
    {
        const auto root = RadianceAudioProcessor::getPresetsDirectory();
        root.createDirectory();
        if (! selectedPresetFolder.isDirectory()
            || (selectedPresetFolder != root
                && ! selectedPresetFolder.isAChildOf(root)))
            selectedPresetFolder = root;
        rebuildPresetFolderTree();
        information.setText(
            "PRESET BROWSER | Choose a folder, then click a preset to load it.\nSAVE confirms before overwriting; SAVE AS creates a new preset or copy.",
            juce::dontSendNotification);
    }
    updatePresetBrowserVisibility();
}

void RadianceAudioProcessorEditor::updatePresetBrowserVisibility()
{
    for (const auto& dial : dials)
    {
        const bool visible = dial.get() == themeDial
            ? ! presetBrowserOpen
            : (dial.get() == browserMixDial
                ? presetBrowserOpen : ! presetBrowserOpen);
        dial->slider.setVisible(visible);
        dial->label.setVisible(visible);
    }

    for (std::size_t i = 0; i < moduleCount; ++i)
    {
        moduleSelectors[i].setVisible(!presetBrowserOpen);
        modulePowerButtons[i].setVisible(!presetBrowserOpen);
    }
    updateEngineControlVisibility();
    information.setVisible(! presetBrowserOpen);
    if (presetBrowserOpen) setMidiLearnOpen(false);
    midiLearnButton.setVisible(!presetBrowserOpen);
    randomButton.setVisible(! presetBrowserOpen);
    mixLockButton.setVisible(! presetBrowserOpen);
    presetFolderLabel.setVisible(presetBrowserOpen);
    presetListLabel.setVisible(presetBrowserOpen);
    presetFolderTree.setVisible(presetBrowserOpen);
    presetList.setVisible(presetBrowserOpen);
    presetSaveButton.setVisible(presetBrowserOpen);
    presetSaveAsButton.setVisible(presetBrowserOpen);
    presetOpenFolderButton.setVisible(presetBrowserOpen);
    resized();
    repaint();
}

void RadianceAudioProcessorEditor::updateZoomLimits()
{
    const auto height = activeDesignHeight();
    if (auto* zoomConstrainer = getConstrainer())
        zoomConstrainer->setFixedAspectRatio(
            static_cast<double>(designWidth) / static_cast<double>(height));
    setResizeLimits(juce::roundToInt(designWidth * 0.75f),
                    juce::roundToInt(height * 0.75f),
                    designWidth * 3, height * 3);
}

void RadianceAudioProcessorEditor::setZoomPercent(int percent)
{
    processor.setInstanceZoom(percent);
    const auto scale = juce::jlimit(75, 300, percent) * 0.01f;
    setSize(juce::roundToInt(designWidth * scale),
            juce::roundToInt(activeDesignHeight() * scale));
    saveInterfaceSettings();
}

void RadianceAudioProcessorEditor::showZoomMenu()
{
    if (zoomMenuOpen) { juce::PopupMenu::dismissAllActiveMenus(); return; }
    zoomMenuOpen = true;
    juce::PopupMenu menu;
    menu.setLookAndFeel(&zoomLookAndFeel);
    const int current = juce::jlimit(
        75, 300, juce::roundToInt(
            100.0f * static_cast<float>(getWidth())
                / static_cast<float>(designWidth)));
    const auto zoomHeading = "GUI Zoom: " + juce::String(current) + "%";
    menu.addSectionHeader(zoomHeading);
    for (int percent = 75; percent <= 300; percent += 25)
        menu.addItem(percent, juce::String(percent) + "%", true,
                     percent == current);
    menu.addSeparator();
    menu.addItem(301, "Set as Default");

    const juce::Component::SafePointer<RadianceAudioProcessorEditor> safeThis(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options()
            .withTargetComponent(&logoHitArea)
            .withTargetScreenArea(logoHitArea.getScreenBounds())
            .withPreferredPopupDirection(
                juce::PopupMenu::Options::PopupDirection::downwards)
            .withMinimumWidth(75)
            .withMaximumNumColumns(1)
            .withStandardItemHeight(19),
        [safeThis](int result)
        {
            if (safeThis == nullptr || safeThis->closingEditor) return;
            safeThis->zoomMenuOpen = false;
            if (result == 301) safeThis->processor.saveDefaultZoom();
            else if (result >= 75 && result <= 300) safeThis->setZoomPercent(result);
        });
}

void RadianceAudioProcessorEditor::setSequencerOpen(bool shouldOpen)
{
    if (sequencerOpen == shouldOpen)
        return;

    const float scale = juce::jlimit(
        0.75f, 3.0f,
        static_cast<float>(getWidth()) / static_cast<float>(designWidth));
    sequencerOpen = shouldOpen;
    sequencerButton.setToggleState(shouldOpen, juce::dontSendNotification);
    if (sequencerPanel != nullptr)
        sequencerPanel->setVisible(shouldOpen);
    updateZoomLimits();
    setSize(juce::roundToInt(static_cast<float>(designWidth) * scale),
            juce::roundToInt(static_cast<float>(activeDesignHeight()) * scale));
    saveInterfaceSettings();
    resized();
    repaint();
}

void RadianceAudioProcessorEditor::updateSequencerTargetHighlights()
{
    if (sequencerPanel == nullptr)
        return;

    const auto owners = processor.sequencerTargetOwners();
    for (const auto& dial : dials)
    {
        const int choice = dial->sequencerChoice;
        const int bank = dial->label.parameterIdProvider != nullptr && radiancefx::sequencer::TargetLayout::validChoice(choice)
            ? owners[static_cast<std::size_t>(choice)].bank : -1;
        dial->label.setTargetAppearance(bank >= 0, processor.sequencerColour(bank >= 0 ? bank : 0));
    }
    sequencerPanel->updateTargetHighlights();
}

void RadianceAudioProcessorEditor::updateAnimatedParameterDisplays()
{
    const bool animate = sequencerPanel != nullptr
                      && sequencerPanel->getAnimate();
    const auto owners = animate ? processor.sequencerTargetOwners() : radiancefx::sequencer::TargetLayout::Owners {};
    for (const auto& dial : dials)
    {
        const int choice = dial->sequencerChoice;
        const bool assigned = animate && dial->label.parameterIdProvider != nullptr
            && radiancefx::sequencer::TargetLayout::validChoice(choice)
            && owners[static_cast<std::size_t>(choice)].assigned();
        auto value = assigned ? processor.getSequencerAnimatedNormalised(choice, true) : std::nullopt;
        if (value.has_value())
            if (auto* parameter = dial->animationParameter)
                value = static_cast<float>(dial->slider.valueToProportionOfLength(
                    parameter->convertFrom0to1(*value)));
        auto& sliderProperties = dial->slider.getProperties();
        if (value.has_value())
        {
            const bool changed = ! sliderProperties.contains("animatedNormalised")
                || std::abs(static_cast<float>(
                       sliderProperties["animatedNormalised"]) - *value)
                       > 0.000001f;
            if (changed)
            {
                sliderProperties.set("animatedNormalised", *value);
                dial->slider.repaint();
            }
        }
        else if (sliderProperties.contains("animatedNormalised"))
        {
            sliderProperties.remove("animatedNormalised");
            dial->slider.repaint();
        }
    }
}

void RadianceAudioProcessorEditor::updateEngineControlVisibility()
{
    const bool exciteVisible = !presetBrowserOpen && selectedModule == 0;
    const bool bassVisible = !presetBrowserOpen && selectedModule == 1;
    const bool airVisible = !presetBrowserOpen && selectedModule == 2;
    const bool warmthVisible = !presetBrowserOpen && selectedModule == 3;
    const bool presenceVisible = !presetBrowserOpen && selectedModule == 4;
    const bool spectralVisible = !presetBrowserOpen && selectedModule == 5;
    const bool transientVisible = !presetBrowserOpen && selectedModule == 6;
    const bool stereoVisible = !presetBrowserOpen && selectedModule == 7;
    const bool phaseVisible = !presetBrowserOpen && selectedModule == 8;
    const bool maximizeVisible = !presetBrowserOpen && selectedModule == 9;
    const bool kickVisible = !presetBrowserOpen && selectedModule == 10;
    const bool drumsVisible = !presetBrowserOpen && selectedModule == 11;
    const bool selectiveExcite = radiancefx::Exciter::modeFromChoice(exciteModeBox.getSelectedId() - 1) == radiancefx::Exciter::selective;
    const auto showExciteDial = [exciteVisible](Dial* dial, bool relevant)
    {
        if (dial != nullptr) { dial->label.setVisible(exciteVisible && relevant); dial->slider.setVisible(exciteVisible && relevant); }
    };
    for (auto* dial : { exciteDial, exciteDriveDial, exciteToneDial, exciteDynamicsDial })
        showExciteDial(dial, true);
    for (auto* dial : { exciteFocusDial, exciteOrderDial })
        showExciteDial(dial, !selectiveExcite);
    for (auto* dial : { exciteBandFrequencyDial, exciteBandwidthDial, exciteSecondDial, exciteThirdDial, exciteFourthDial })
        showExciteDial(dial, selectiveExcite);
    const int bassMode = juce::jmax(1, bassModeBox.getSelectedId()) - 1;
    const auto showBassDial = [bassVisible](Dial* dial, bool relevant)
    {
        if (dial != nullptr) { dial->label.setVisible(bassVisible && relevant); dial->slider.setVisible(bassVisible && relevant); }
    };
    const bool colouredBass = bassMode >= radiancefx::Bass::saturation && bassMode <= radiancefx::Bass::wavefold;
    const bool processBass = !bassManagePage;
    for(auto* dial : {bassAmountDial,bassFrequencyDial,bassMixDial,bassCompDial})
        showBassDial(dial,true);
    showBassDial(bassShapeDial,bassMode!=radiancefx::Bass::bassDynamics);
    showBassDial(bassDriveDial,colouredBass);
    showBassDial(bassLowCutDial,processBass && bassMode!=radiancefx::Bass::bassDynamics);
    showBassDial(bassDynamicsDial,processBass);
    showBassDial(bassResponseDial,processBass);
    showBassDial(bassHarmonicDial, processBass && (bassMode == radiancefx::Bass::harmonics || bassMode == radiancefx::Bass::virtualBass));
    showBassDial(bassSubBlendDial, processBass && bassMode == radiancefx::Bass::subharmonic);
    showBassDial(bassBodyDial, processBass && (bassMode == radiancefx::Bass::resonant || bassMode == radiancefx::Bass::tight));
    showBassDial(bassSoftenDial, processBass && colouredBass);
    for(auto* dial : {bassCrossDial,bassShelfDial,bassClarityDial})
        showBassDial(dial,bassManagePage);
    for(auto& button : bassManagementButtons) button.setVisible(bassVisible && bassManagePage);
    bassPageRail.setVisible(bassVisible);
    bassPageLabel.setVisible(bassVisible);
    bassPageLabel.setText(bassManagePage?"MANAGE":"PROCESS",juce::dontSendNotification);
    for(std::size_t i=0;i<bassPageRadios.size();++i)
    {
        bassPageRadios[i].setToggleState((i==1)==bassManagePage,juce::dontSendNotification);
        bassPageRadios[i].setVisible(bassVisible);
    }
    if (bassSpectrum != nullptr)
    {
        bassSpectrum->setVisible(bassVisible);

    }
    for (auto* dial : { airAmountDial, airFrequencyDial, airShapeDial, airToneDial, airDynamicsDial, airResponseDial })
        if (dial != nullptr) { dial->label.setVisible(airVisible); dial->slider.setVisible(airVisible); }
    const int airMode = juce::jmax(1, airModeBox.getSelectedId()) - 1;
    const auto showAirDial = [airVisible](Dial* dial, bool relevant)
    {
        if (dial != nullptr) { dial->label.setVisible(airVisible && relevant); dial->slider.setVisible(airVisible && relevant); }
    };
    showAirDial(airHarmonicDial, airMode == radiancefx::Air::harmonicAir);
    showAirDial(airGuardDial, airMode == radiancefx::Air::dynamicBrilliance || airMode == radiancefx::Air::sibilanceGuard);
    if (airSpectrum != nullptr)
    {
        airSpectrum->setVisible(airVisible);

    }
    for (auto* dial : { warmthAmountDial, warmthFrequencyDial, warmthDriveDial, warmthShapeDial, warmthToneDial, warmthDynamicsDial })
        if (dial != nullptr) { dial->label.setVisible(warmthVisible); dial->slider.setVisible(warmthVisible); }
    const int warmthMode = juce::jmax(1, warmthModeBox.getSelectedId()) - 1;
    const auto showWarmthDial = [warmthVisible](Dial* dial, bool relevant)
    {
        if (dial != nullptr) { dial->label.setVisible(warmthVisible && relevant); dial->slider.setVisible(warmthVisible && relevant); }
    };
    showWarmthDial(warmthCompDial, warmthMode == radiancefx::Warmth::tape || warmthMode == radiancefx::Warmth::bloom);
    showWarmthDial(warmthBiasDial, warmthMode == radiancefx::Warmth::tube || warmthMode == radiancefx::Warmth::console);
    showWarmthDial(warmthBodyDial, warmthMode == radiancefx::Warmth::transformer);
    if (warmthSpectrum != nullptr)
    {
        warmthSpectrum->setVisible(warmthVisible);

    }
    warmthModeBox.setVisible(warmthVisible);
    warmthModeLabel.setVisible(warmthVisible);
    for (auto& radio : warmthOversamplingRadios) radio.setVisible(warmthVisible);
    warmthOversamplingLabel.setVisible(warmthVisible);
    for (auto* dial : { presenceAmountDial, presenceFrequencyDial, presenceShapeDial, presenceToneDial, presenceDynamicsDial, presenceResponseDial })
        if (dial != nullptr) { dial->label.setVisible(presenceVisible); dial->slider.setVisible(presenceVisible); }
    const int presenceMode = juce::jmax(1, presenceModeBox.getSelectedId()) - 1;
    const auto showPresenceDial = [presenceVisible](Dial* dial, bool relevant)
    {
        if (dial != nullptr) { dial->label.setVisible(presenceVisible && relevant); dial->slider.setVisible(presenceVisible && relevant); }
    };
    showPresenceDial(presenceAttackDial, presenceMode == radiancefx::Presence::articulation);
    showPresenceDial(presenceMaskDial, presenceMode == radiancefx::Presence::clarity);
    showPresenceDial(presenceGuardDial, presenceMode == radiancefx::Presence::focus);
    showPresenceDial(presenceHarmonicDial, presenceMode == radiancefx::Presence::edge);
    if (presenceSpectrum != nullptr)
    {
        presenceSpectrum->setVisible(presenceVisible);

    }
    presenceModeBox.setVisible(presenceVisible);
    presenceModeLabel.setVisible(presenceVisible);
    const bool presenceQualityVisible = presenceVisible && radiancefx::harmonic::PresenceQuality::supportsMode(presenceMode);
    presenceOversamplingLabel.setVisible(presenceQualityVisible);
    for (auto& radio : presenceOversamplingRadios) radio.setVisible(presenceQualityVisible);
    for (auto* dial : { spectralAmountDial, spectralResponseDial, spectralTiltDial, spectralFocusDial, spectralWidthDial, spectralRangeDial, spectralBoostFloorDial })
        if (dial != nullptr) { dial->label.setVisible(spectralVisible); dial->slider.setVisible(spectralVisible); }
    const int spectralMode = juce::jmax(1, spectralModeBox.getSelectedId()) - 1;
    const auto showSpectralDial = [spectralVisible](Dial* dial, bool relevant)
    {
        if (dial != nullptr) { dial->label.setVisible(spectralVisible && relevant); dial->slider.setVisible(spectralVisible && relevant); }
    };
    showSpectralDial(spectralLiftDial, spectralMode == radiancefx::Spectral::balance || spectralMode == radiancefx::Spectral::reveal);
    showSpectralDial(spectralCutDial, spectralMode == radiancefx::Spectral::contrast || spectralMode == radiancefx::Spectral::smooth || spectralMode == radiancefx::Spectral::resonance);
    showSpectralDial(spectralAttackDial, spectralMode == radiancefx::Spectral::detail);
    showSpectralDial(spectralSensitivityDial, spectralMode == radiancefx::Spectral::resonance);
    showSpectralDial(spectralDynamicAttackDial, spectralMode == radiancefx::Spectral::dynamics);
    showSpectralDial(spectralSustainDial, spectralMode == radiancefx::Spectral::dynamics);
    if (spectralSpectrum != nullptr)
    {
        spectralSpectrum->setVisible(spectralVisible);

    }
    spectralModeBox.setVisible(spectralVisible);
    spectralModeLabel.setVisible(spectralVisible);
    for (auto* dial : { transientAttackDial, transientSustainDial, transientSensitivityDial, transientAttackTimeDial, transientSustainTimeDial, transientSoftnessDial })
        if (dial != nullptr) { dial->label.setVisible(transientVisible); dial->slider.setVisible(transientVisible); }
    const int transientMode = juce::jmax(1, transientModeBox.getSelectedId()) - 1;
    const auto showTransientDial = [transientVisible](Dial* dial, bool relevant)
    {
        if (dial != nullptr) { dial->label.setVisible(transientVisible && relevant); dial->slider.setVisible(transientVisible && relevant); }
    };
    showTransientDial(transientDetectorFrequencyDial, transientMode == radiancefx::Transient::punch || transientMode == radiancefx::Transient::snap || transientMode == radiancefx::Transient::multiband);
    showTransientDial(transientDecayTimeDial, transientMode == radiancefx::Transient::tail);
    showTransientDial(transientBodyWeightDial, transientMode == radiancefx::Transient::body);
    showTransientDial(transientHighAttackDial, transientMode == radiancefx::Transient::multiband);
    showTransientDial(transientHighSustainDial, transientMode == radiancefx::Transient::multiband);
    transientAuditionBox.setVisible(transientVisible);
    transientAuditionLabel.setVisible(transientVisible);
    if (transientEnvelope != nullptr)
    {
        transientEnvelope->setVisible(transientVisible);

    }
    transientModeBox.setVisible(transientVisible);
    transientModeLabel.setVisible(transientVisible);
    const int stereoMode = juce::jmax(1, stereoModeBox.getSelectedId()) - 1;
    const auto showStereoDial = [stereoVisible](Dial* dial, bool relevant)
    {
        if (dial != nullptr) { dial->label.setVisible(stereoVisible && relevant); dial->slider.setVisible(stereoVisible && relevant); }
    };
    for (auto* dial : { stereoWidthDial, stereoLowCutDial, stereoGuardDial, stereoResponseDial })
        showStereoDial(dial, true);
    showStereoDial(stereoFrequencyDial, stereoMode == radiancefx::Stereo::highBand || stereoMode == radiancefx::Stereo::lowBand
        || stereoMode == radiancefx::Stereo::focus || stereoMode == radiancefx::Stereo::spatial
        || stereoMode == radiancefx::Stereo::haas || stereoMode == radiancefx::Stereo::decorrelate || stereoMode == radiancefx::Stereo::dualBand);
    showStereoDial(stereoFocusQDial, stereoMode == radiancefx::Stereo::focus);
    showStereoDial(stereoSpreadDial, stereoMode == radiancefx::Stereo::spatial || stereoMode == radiancefx::Stereo::haas || stereoMode == radiancefx::Stereo::decorrelate);
    showStereoDial(stereoDiffusionDial, stereoMode == radiancefx::Stereo::spatial || stereoMode == radiancefx::Stereo::decorrelate);
    showStereoDial(stereoDelayDial, stereoMode == radiancefx::Stereo::haas);
    showStereoDial(stereoLowWidthDial, stereoMode == radiancefx::Stereo::dualBand);
    showStereoDial(stereoTargetDial, stereoMode == radiancefx::Stereo::dynamic);
    stereoModeBox.setVisible(stereoVisible);
    stereoModeLabel.setVisible(stereoVisible);
    if (stereoScope != nullptr)
    {
        stereoScope->setVisible(stereoVisible);

    }
    const int phaseMode = juce::jmax(1, phaseModeBox.getSelectedId()) - 1;
    const bool phaseAlignment = phaseMode == radiancefx::Phase::alignment;
    const bool phaseCascade = phaseMode == radiancefx::Phase::rotation
        || phaseMode == radiancefx::Phase::dispersion;
    const auto showPhaseDial = [phaseVisible](Dial* dial, bool relevant)
    {
        if (dial != nullptr) { dial->label.setVisible(phaseVisible && relevant); dial->slider.setVisible(phaseVisible && relevant); }
    };
    showPhaseDial(phaseAmountDial, true);
    showPhaseDial(phaseFrequencyDial, !phaseAlignment);
    showPhaseDial(phaseQDial, !phaseAlignment);
    showPhaseDial(phaseColourDial, !phaseAlignment);
    showPhaseDial(phaseStagesDial, phaseCascade);
    showPhaseDial(phaseOffsetDial, phaseAlignment);
    showPhaseDial(phaseSpreadDial, phaseMode == radiancefx::Phase::stereoPhase);
    showPhaseDial(phaseSpacingDial, phaseMode == radiancefx::Phase::dispersion);
    showPhaseDial(phaseLowCutDial, phaseMode == radiancefx::Phase::stereoPhase);
    phaseModeBox.setVisible(phaseVisible);
    phaseModeLabel.setVisible(phaseVisible);
    if (phaseResponse != nullptr)
    {
        phaseResponse->setVisible(phaseVisible);

    }
    if (exciteSpectrum != nullptr)
    {
        exciteSpectrum->setVisible(exciteVisible);

    }
    const auto showKickDial = [](Dial* dial, bool show)
    {
        if (dial != nullptr) { dial->label.setVisible(show); dial->slider.setVisible(show); }
    };
    for (auto* dial : { kickFrequencyDial, kickSubDial, kickTailDial, kickDeboomDial, kickThumpDial, kickClickDial })
        showKickDial(dial, kickVisible);
    for (auto* dial : { kickLowCutDial, kickLowDial, kickMidDial, kickAirDial, kickDepthDial, kickHeatDial })
        showKickDial(dial, kickVisible && !kickEnhancePage);
    for (auto* dial : { kickPressureDial, kickCompDial, kickPunchDial, kickClipDial, kickWidthDial, kickMixDial })
        showKickDial(dial, kickVisible && kickEnhancePage);
    kickOversamplingLabel.setVisible(kickVisible);
    for (auto& radio : kickOversamplingRadios) radio.setVisible(kickVisible);
    kickPageRail.setVisible(kickVisible);
    for (std::size_t i = 0; i < kickPageRadios.size(); ++i)
    {
        auto& radio = kickPageRadios[i];
        radio.setToggleState((i == 1) == kickEnhancePage, juce::dontSendNotification);
        radio.setVisible(kickVisible);
    }
    kickToneLabel.setText(kickEnhancePage ? "ENHANCE" : "TONE", juce::dontSendNotification);
    kickFindButton.setVisible(kickVisible);
    kickPageLabel.setVisible(kickVisible);
    kickToneLabel.setVisible(kickVisible);
    kickNoteLabel.setVisible(kickVisible);
    if (!kickVisible)
    {
        kickFindDeadline = 0.0;
        setKickFindStatus(false);
    }
    if (kickSpectrum != nullptr)
    {
        kickSpectrum->setVisible(kickVisible);

    }
    for (auto* dial : { drumsPunchDial, drumsBodyDial, drumsSnapDial, drumsSizzleDial, drumsRoomDial, drumsMixDial, drumsAttackDial, drumsReleaseDial, drumsSensitivityDial })
        showKickDial(dial, drumsVisible);
    if (drumsEnvelope != nullptr)
    {
        drumsEnvelope->setVisible(drumsVisible);

    }
    const int maximizeMode = juce::jmax(1, maximizeModeBox.getSelectedId()) - 1;
    const bool maximizeClipping = maximizeMode == radiancefx::Maximize::softClip || maximizeMode == radiancefx::Maximize::hardClip;
    const bool maximizeDensityMode = maximizeMode == radiancefx::Maximize::density;
    const bool maximizeAdaptive = maximizeMode == radiancefx::Maximize::adaptive;
    const auto showMaximizeDial = [maximizeVisible](Dial* dial, bool relevant)
    {
        if (dial == nullptr) return;
        // Contextual mode controls share two slots; hidden controls cannot
        // intercept the visible dial. Keep the common control grid fixed.
        for (auto* control : std::array<juce::Component*, 2> { &dial->label, &dial->slider })
        {
            control->getProperties().set("sequencerDimmed", !relevant);
            control->setEnabled(relevant);
            control->setVisible(maximizeVisible && relevant);
            control->repaint();
        }
    };
    for (auto* dial : { maximizeAmountDial, maximizeCeilingDial, maximizeReleaseDial, maximizeHoldDial,
        maximizePumpDial, maximizeLinkDial, maximizeTargetDial })
        showMaximizeDial(dial, true);
    showMaximizeDial(maximizeKneeDial, maximizeMode == radiancefx::Maximize::softClip);
    showMaximizeDial(maximizeDensityDial, maximizeDensityMode);
    showMaximizeDial(maximizeResponseDial, maximizeDensityMode || maximizeAdaptive);
    showMaximizeDial(maximizeAdaptDial, maximizeAdaptive);
    showMaximizeDial(maximizeClipMixDial, maximizeClipping);
    // Protection works in every MAXIMIZE mode; give each its own fixed slot.
    showMaximizeDial(maximizeTransientProtectDial, true);
    showMaximizeDial(maximizeBassProtectDial, true);
    for (auto* control : std::array<juce::Component*,4> { &maximizeLookBox,&maximizeLookLabel,&maximizeOversamplingBox,&maximizeOversamplingLabel })
        control->setVisible(maximizeVisible);
    maximizeTruePeakButton.setVisible(maximizeVisible);
    maximizeDeltaButton.setVisible(maximizeVisible);
    if (!maximizeVisible) {processor.setMaximizeDeltaMonitor(false);processor.setMaximizeMatchMonitor(false);}
    maximizeModeBox.setVisible(maximizeVisible);
    maximizeModeLabel.setVisible(maximizeVisible);
    if (maximizeMeter != nullptr)
    {
        maximizeMeter->setVisible(maximizeVisible);

    }
    airModeBox.setVisible(airVisible);
    airModeLabel.setVisible(airVisible);
    const bool airQualityVisible = airVisible && radiancefx::harmonic::AirQuality::supportsMode(airMode);
    airOversamplingLabel.setVisible(airQualityVisible);
    for (auto& radio : airOversamplingRadios) radio.setVisible(airQualityVisible);
    exciteModeBox.setVisible(exciteVisible);
    exciteModeLabel.setVisible(exciteVisible);
    exciteOversamplingBox.setVisible(exciteVisible);
    exciteOversamplingLabel.setVisible(exciteVisible);
    bassModeBox.setVisible(bassVisible);
    bassModeLabel.setVisible(bassVisible);
    bassOversamplingBox.setVisible(bassVisible);
    bassOversamplingLabel.setVisible(bassVisible);
    bassOversamplingBox.setEnabled(radiancefx::harmonic::BassQuality::supportsMode(bassMode));
    bassOversamplingLabel.setEnabled(bassOversamplingBox.isEnabled());
    updateDisplayActivity();
}

void RadianceAudioProcessorEditor::selectModule(std::size_t index)
{
    selectedModule = juce::jmin(index, moduleCount - 1);
    processor.setInstanceEffectPage(static_cast<int>(selectedModule));
    for (std::size_t i = 0; i < moduleCount; ++i)
        moduleSelectors[i].setToggleState(i == selectedModule, juce::dontSendNotification);
    updateEngineControlVisibility();
}

void RadianceAudioProcessorEditor::randomiseEffectParameters()
{
    juce::Random random;
    setParameterActualValue(processor.parameters.getParameter("output"),
                            -6.0f + random.nextFloat() * 6.0f);
    information.setText("RANDOMISE | Output level changed.",
                        juce::dontSendNotification);

}

void RadianceAudioProcessorEditor::loadFavouritePresets()
{
    favouritePresetPaths.clear();
    const auto file = RadianceAudioProcessor::getSettingsDirectory()
        .getChildFile("Favourites.ini");
    if (! file.existsAsFile())
        return;

    juce::StringArray lines;
    lines.addLines(file.loadFileAsString());
    bool inFavourites = false;
    for (auto line : lines)
    {
        line = line.trim();
        if (line.startsWithChar('['))
        {
            inFavourites = line.equalsIgnoreCase("[Favourites]");
            continue;
        }
        if (! inFavourites || ! line.startsWithIgnoreCase("Preset="))
            continue;

        auto relativePath = line.substring(7).trim()
            .replaceCharacter('\\', '/');
        if (relativePath.isNotEmpty()
            && ! favouritePresetPaths.contains(relativePath, true))
            favouritePresetPaths.add(relativePath);
    }
}

void RadianceAudioProcessorEditor::saveFavouritePresets() const
{
    const auto settingsDirectory =
        RadianceAudioProcessor::getSettingsDirectory();
    settingsDirectory.createDirectory();
    juce::String contents("[Favourites]\r\n");
    for (const auto& relativePath : favouritePresetPaths)
        contents += "Preset=" + relativePath + "\r\n";
    settingsDirectory.getChildFile("Favourites.ini")
        .replaceWithText(contents, false, false, "\r\n");
}

bool RadianceAudioProcessorEditor::isPresetFavourite(
    const juce::File& file) const
{
    const auto root = RadianceAudioProcessor::getPresetsDirectory();
    if (! file.existsAsFile()
        || (file.getParentDirectory() != root
            && ! file.isAChildOf(root)))
        return false;

    const auto relativePath = file.getRelativePathFrom(root)
        .replaceCharacter('\\', '/');
    return favouritePresetPaths.contains(relativePath, true);
}

juce::Array<juce::File>
RadianceAudioProcessorEditor::favouritePresetFiles() const
{
    const auto root = RadianceAudioProcessor::getPresetsDirectory();
    juce::Array<juce::File> files;
    for (const auto& relativePath : favouritePresetPaths)
    {
        const auto file = root.getChildFile(relativePath);
        if (file.existsAsFile() && file.hasFileExtension(presetFileExtension)
            && (file.getParentDirectory() == root || file.isAChildOf(root)))
            files.addIfNotAlreadyThere(file);
    }
    std::sort(files.begin(), files.end(),
              [](const juce::File& first, const juce::File& second)
              {
                  const int nameOrder = first.getFileNameWithoutExtension()
                      .compareNatural(second.getFileNameWithoutExtension(),
                                      true);
                  return nameOrder != 0
                      ? nameOrder < 0
                      : first.getFullPathName().compareNatural(
                            second.getFullPathName(), true) < 0;
              });
    return files;
}

juce::Array<juce::File>
RadianceAudioProcessorEditor::navigationPresetFiles() const
{
    if (favouritesViewSelected)
        return favouritePresetFiles();

    const auto root = RadianceAudioProcessor::getPresetsDirectory();
    auto folder = currentPresetFile.existsAsFile()
        ? currentPresetFile.getParentDirectory()
        : selectedPresetFolder;
    if (! folder.isDirectory()
        || (folder != root && ! folder.isAChildOf(root)))
        folder = root;
    return presetFilesInFolder(folder);
}

void RadianceAudioProcessorEditor::togglePresetFavourite(
    const juce::File& file)
{
    const auto root = RadianceAudioProcessor::getPresetsDirectory();
    if (! file.existsAsFile()
        || (file.getParentDirectory() != root && ! file.isAChildOf(root)))
        return;

    const auto relativePath = file.getRelativePathFrom(root)
        .replaceCharacter('\\', '/');
    const int existing = favouritePresetPaths.indexOf(relativePath, true);
    if (existing >= 0)
        favouritePresetPaths.remove(existing);
    else
        favouritePresetPaths.add(relativePath);
    saveFavouritePresets();
    refreshPresetList();
}

void RadianceAudioProcessorEditor::copyPreset(const juce::File& file)
{
    if (! file.existsAsFile() || ! file.hasFileExtension(presetFileExtension))
        return;
    copiedPresetFile = file;
    information.setText(
        "PRESET COPIED: " + file.getFileNameWithoutExtension()
            + "\nRight-click a real preset folder and choose Paste preset here, or right-click the preset list and choose Paste.",
        juce::dontSendNotification);
}

void RadianceAudioProcessorEditor::pastePresetIntoFolder(
    const juce::File& folder)
{
    const auto root = RadianceAudioProcessor::getPresetsDirectory();
    if (! copiedPresetFile.existsAsFile() || ! folder.isDirectory()
        || (folder != root && ! folder.isAChildOf(root)))
        return;

    const auto baseName = copiedPresetFile.getFileNameWithoutExtension();
    auto destination = folder.getChildFile(
        baseName + presetFileExtension);
    if (destination.exists())
    {
        destination = folder.getChildFile(
            baseName + " Copy" + presetFileExtension);
        int copyNumber = 2;
        while (destination.exists())
            destination = folder.getChildFile(
                baseName + " Copy " + juce::String(copyNumber++)
                    + presetFileExtension);
    }

    if (! copiedPresetFile.copyFileTo(destination))
    {
        information.setText(
            "PRESET PASTE FAILED | The preset file could not be copied.",
            juce::dontSendNotification);
        return;
    }

    selectedPresetFolder = folder;
    favouritesViewSelected = false;
    rebuildPresetFolderTree();
    information.setText(
        "PRESET PASTED: " + destination.getFileNameWithoutExtension()
            + "\nThe copy is independent of the original and can be edited or saved normally.",
        juce::dontSendNotification);
}

void RadianceAudioProcessorEditor::showPresetContextMenu(
    const juce::File& file, juce::Point<int> position)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&lookAndFeel);
    if (file.existsAsFile())
        menu.addItem(1, "Copy");
    menu.addItem(2, "Paste",
                 copiedPresetFile.existsAsFile()
                    && ! favouritesViewSelected
                    && selectedPresetFolder.isDirectory());
    if (file.existsAsFile() && file.hasFileExtension(presetFileExtension))
    {
        menu.addSeparator();
        menu.addItem(3, "Delete");
    }
    const auto safeThis = juce::Component::SafePointer<
        RadianceAudioProcessorEditor>(this);
    const auto destinationFolder = selectedPresetFolder;
    menu.showMenuAsync(
        juce::PopupMenu::Options()
            .withTargetScreenArea({ position.x, position.y, 1, 1 })
            .withMinimumWidth(150),
        [safeThis, file, destinationFolder](int result)
        {
            if (auto* editor = safeThis.getComponent())
            {
                if (result == 1)
                    editor->copyPreset(file);
                else if (result == 2)
                    editor->pastePresetIntoFolder(destinationFolder);
                else if (result == 3)
                    editor->confirmDeletePreset(file);
            }
        });
}

void RadianceAudioProcessorEditor::confirmDeletePreset(const juce::File& file)
{
    const auto root = RadianceAudioProcessor::getPresetsDirectory();
    if (closingEditor || presetDeleteWindow != nullptr
        || presetOverwriteWindow != nullptr
        || ! file.existsAsFile() || ! file.hasFileExtension(presetFileExtension)
        || ! file.isAChildOf(root))
        return;

    presetDeleteWindow = std::make_unique<juce::AlertWindow>(
        "Delete Preset?",
        "Are you sure you want to delete the preset '" + file.getFileNameWithoutExtension()
            + "'?\n\nThe preset will be moved to the system Recycle Bin or Trash.",
        juce::AlertWindow::WarningIcon, this);
    presetDeleteWindow->setLookAndFeel(&lookAndFeel);
    presetDeleteWindow->addButton("Cancel", 0,
        juce::KeyPress(juce::KeyPress::escapeKey, 0, 0));
    presetDeleteWindow->addButton("Delete", 1);

    const auto safeThis = juce::Component::SafePointer<
        RadianceAudioProcessorEditor>(this);
    presetDeleteWindow->enterModalState(
        true,
        juce::ModalCallbackFunction::create(
            [safeThis, file](int result)
            {
                auto* editor = safeThis.getComponent();
                if (editor == nullptr || editor->closingEditor
                    || editor->presetDeleteWindow == nullptr)
                    return;

                editor->presetDeleteWindow->setLookAndFeel(nullptr);
                editor->presetDeleteWindow.reset();
                if (result != 1)
                    return;

                const auto rootDirectory = RadianceAudioProcessor::getPresetsDirectory();
                if (! file.existsAsFile() || ! file.hasFileExtension(presetFileExtension)
                    || ! file.isAChildOf(rootDirectory) || ! file.moveToTrash())
                {
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::AlertWindow::WarningIcon,
                        "Preset Deletion Failed",
                        "The preset could not be moved to the system Recycle Bin or Trash.",
                        "OK", editor);
                    return;
                }

                const auto relativePath = file.getRelativePathFrom(rootDirectory)
                    .replaceCharacter('\\', '/');
                const int favouriteIndex = editor->favouritePresetPaths.indexOf(relativePath, true);
                if (favouriteIndex >= 0)
                {
                    editor->favouritePresetPaths.remove(favouriteIndex);
                    editor->saveFavouritePresets();
                }
                if (editor->copiedPresetFile == file)
                    editor->copiedPresetFile = juce::File();
                if (editor->processor.getCurrentPresetFile() == file)
                    editor->processor.parameters.state.removeProperty("currentPresetPath", nullptr);
                if (editor->currentPresetFile == file)
                    editor->currentPresetFile = juce::File();

                editor->refreshPresetList();
                editor->information.setText(
                    "PRESET DELETED: " + file.getFileNameWithoutExtension()
                        + "\nThe preset has been moved to the system Recycle Bin or Trash.",
                    juce::dontSendNotification);
            }),
        false);
}

void RadianceAudioProcessorEditor::showCreatePresetFolderDialog(
    const juce::File& parentFolder)
{
    const auto root = RadianceAudioProcessor::getPresetsDirectory();
    if (! parentFolder.isDirectory()
        || (parentFolder != root && ! parentFolder.isAChildOf(root)))
        return;

    presetFolderNameWindow = std::make_unique<juce::AlertWindow>(
        "New Preset Folder",
        "Enter a name for the new folder inside "
            + (parentFolder == root ? juce::String("Presets")
                                    : parentFolder.getFileName()) + ".",
        juce::AlertWindow::NoIcon);
    presetFolderNameWindow->setLookAndFeel(&lookAndFeel);
    presetFolderNameWindow->addTextEditor(
        "folderName", {}, "Folder name:");
    presetFolderNameWindow->addButton(
        "Create", 1,
        juce::KeyPress(juce::KeyPress::returnKey, 0, 0));
    presetFolderNameWindow->addButton(
        "Cancel", 0,
        juce::KeyPress(juce::KeyPress::escapeKey, 0, 0));

    const auto safeThis = juce::Component::SafePointer<
        RadianceAudioProcessorEditor>(this);
    presetFolderNameWindow->enterModalState(
        true,
        juce::ModalCallbackFunction::create(
            [safeThis, parentFolder](int result)
            {
                auto* editor = safeThis.getComponent();
                if (editor == nullptr || editor->presetFolderNameWindow == nullptr)
                    return;

                const auto name = editor->presetFolderNameWindow
                    ->getTextEditorContents("folderName").trim();
                editor->presetFolderNameWindow->setLookAndFeel(nullptr);
                editor->presetFolderNameWindow.reset();
                if (result != 1)
                    return;

                if (name.isEmpty() || name == "." || name == ".."
                    || name.containsAnyOf("\\/:*?\"<>|")
                    || name.endsWithChar('.') || name.endsWithChar(' '))
                {
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::AlertWindow::WarningIcon,
                        "Invalid Folder Name",
                        "Please use a normal folder name without \\ / : * ? \" < > | or a trailing dot.",
                        "OK", editor);
                    return;
                }

                const auto folder = parentFolder.getChildFile(name);
                if (folder.exists())
                {
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::AlertWindow::WarningIcon,
                        "Folder Already Exists",
                        "A file or folder with that name already exists.",
                        "OK", editor);
                    return;
                }

                const auto createResult = folder.createDirectory();
                if (createResult.failed())
                {
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::AlertWindow::WarningIcon,
                        "Folder Creation Failed",
                        createResult.getErrorMessage(), "OK", editor);
                    return;
                }

                editor->selectedPresetFolder = folder;
                editor->favouritesViewSelected = false;
                editor->rebuildPresetFolderTree();
            }),
        false);
}

void RadianceAudioProcessorEditor::confirmDeletePresetFolder(
    const juce::File& folder)
{
    const auto root = RadianceAudioProcessor::getPresetsDirectory();
    if (! folder.isDirectory() || folder == root
        || ! folder.isAChildOf(root))
        return;

    const bool hasContents = folder.getNumberOfChildFiles(
        juce::File::findFilesAndDirectories) > 0;
    const auto message = hasContents
        ? "Delete the folder '" + folder.getFileName()
            + "' and everything inside it?\n\nThis moves the folder, presets and subfolders to the system Recycle Bin or Trash."
        : "Delete the empty folder '" + folder.getFileName()
            + "'?\n\nThis moves it to the system Recycle Bin or Trash.";
    const auto safeThis = juce::Component::SafePointer<
        RadianceAudioProcessorEditor>(this);
    juce::AlertWindow::showOkCancelBox(
        juce::AlertWindow::WarningIcon,
        "Delete Preset Folder", message,
        "Delete", "Cancel", this,
        juce::ModalCallbackFunction::create(
            [safeThis, folder](int result)
            {
                auto* editor = safeThis.getComponent();
                if (editor == nullptr || result != 1)
                    return;

                const bool containedCurrentPreset =
                    editor->currentPresetFile.existsAsFile()
                    && editor->currentPresetFile.isAChildOf(folder);
                const bool containedCopiedPreset =
                    editor->copiedPresetFile.existsAsFile()
                    && editor->copiedPresetFile.isAChildOf(folder);
                if (! folder.moveToTrash())
                {
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::AlertWindow::WarningIcon,
                        "Folder Deletion Failed",
                        "The preset folder could not be moved to the system Recycle Bin or Trash.",
                        "OK", editor);
                    return;
                }

                const auto rootDirectory =
                    RadianceAudioProcessor::getPresetsDirectory();
                bool favouritesChanged = false;
                for (int index = editor->favouritePresetPaths.size();
                     --index >= 0;)
                {
                    const auto favouriteFile = rootDirectory.getChildFile(
                        editor->favouritePresetPaths[index]);
                    if (favouriteFile.isAChildOf(folder))
                    {
                        editor->favouritePresetPaths.remove(index);
                        favouritesChanged = true;
                    }
                }
                if (favouritesChanged)
                    editor->saveFavouritePresets();
                if (containedCopiedPreset)
                    editor->copiedPresetFile = juce::File();
                if (containedCurrentPreset)
                {
                    editor->currentPresetFile = juce::File();
                    editor->processor.parameters.state.removeProperty(
                        "currentPresetPath", nullptr);
                }

                editor->selectedPresetFolder = rootDirectory;
                editor->favouritesViewSelected = false;
                editor->rebuildPresetFolderTree();
                editor->updatePresetNavigationDisplay();
            }));
}

void RadianceAudioProcessorEditor::showPresetFolderContextMenu(
    const juce::File& folder, bool favourites, juce::Point<int> position)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&lookAndFeel);
    menu.addItem(1, "New folder...");
    menu.addItem(2, "Delete folder...",
                 ! favourites
                    && folder != RadianceAudioProcessor::getPresetsDirectory()
                    && folder.isDirectory());
    menu.addSeparator();
    menu.addItem(3, "Paste preset here",
                 ! favourites && copiedPresetFile.existsAsFile()
                    && folder.isDirectory());
    const auto safeThis = juce::Component::SafePointer<
        RadianceAudioProcessorEditor>(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options()
            .withTargetScreenArea({ position.x, position.y, 1, 1 })
            .withMinimumWidth(150),
        [safeThis, folder, favourites](int result)
        {
            if (auto* editor = safeThis.getComponent())
            {
                if (result == 1)
                    editor->showCreatePresetFolderDialog(
                        favourites
                            ? RadianceAudioProcessor::getPresetsDirectory()
                            : folder);
                else if (result == 2)
                    editor->confirmDeletePresetFolder(folder);
                else if (result == 3)
                    editor->pastePresetIntoFolder(folder);
            }
        });
}

void RadianceAudioProcessorEditor::rebuildPresetFolderTree()
{
    const auto root = RadianceAudioProcessor::getPresetsDirectory();
    root.createDirectory();
    presetFolderTree.setRootItem(nullptr);
    presetFolderRoot.reset();
    presetFolderRoot = std::make_unique<FolderTreeItem>(
        root,
        [this](const juce::File& folder, bool favourites)
        {
            if (favourites)
                selectFavouritePresets();
            else
                selectPresetFolder(folder);
        },
        [this](const juce::File& folder, bool favourites,
               juce::Point<int> position)
        {
            showPresetFolderContextMenu(folder, favourites, position);
        });
    presetFolderTree.setRootItem(presetFolderRoot.get());
    presetFolderRoot->setOpen(true);

    auto target = selectedPresetFolder;
    if (! target.isDirectory()
        || (target != root && ! target.isAChildOf(root)))
        target = root;

    if (auto* item = presetFolderRoot->findItemForDirectory(
            target, favouritesViewSelected))
    {
        for (auto* parent = item->getParentItem(); parent != nullptr;
             parent = parent->getParentItem())
            parent->setOpen(true);
        item->setSelected(true, true, juce::sendNotification);
        presetFolderTree.scrollToKeepItemVisible(item);
    }
    else
    {
        selectedPresetFolder = root;
        presetFolderRoot->setSelected(true, true, juce::sendNotification);
    }
}

void RadianceAudioProcessorEditor::selectPresetFolder(
    const juce::File& folder)
{
    const auto root = RadianceAudioProcessor::getPresetsDirectory();
    if (! folder.isDirectory()
        || (folder != root && ! folder.isAChildOf(root)))
        return;

    favouritesViewSelected = false;
    selectedPresetFolder = folder;
    refreshPresetList();
}

void RadianceAudioProcessorEditor::selectFavouritePresets()
{
    favouritesViewSelected = true;
    refreshPresetList();
}

void RadianceAudioProcessorEditor::refreshPresetList()
{
    visiblePresetFiles = favouritesViewSelected
        ? favouritePresetFiles()
        : presetFilesInFolder(selectedPresetFolder);

    presetList.updateContent();
    presetList.deselectAllRows();
    if ((favouritesViewSelected && isPresetFavourite(currentPresetFile))
        || (! favouritesViewSelected
            && currentPresetFile.getParentDirectory() == selectedPresetFolder))
        for (int index = 0; index < visiblePresetFiles.size(); ++index)
            if (visiblePresetFiles[index] == currentPresetFile)
            {
                selectedPresetBrowserColumn = index % 2;
                presetList.selectRow(index / 2);
                break;
            }
    presetList.repaint();
    updatePresetNavigationDisplay();
}

void RadianceAudioProcessorEditor::updatePresetNavigationDisplay()
{
    const auto files = navigationPresetFiles();
    const bool hasPresets = ! files.isEmpty();
    previousPresetButton.setEnabled(hasPresets);
    nextPresetButton.setEnabled(hasPresets);

    if (currentPresetFile != juce::File())
    {
        currentPresetLabel.setText(
            currentPresetFile.getFileNameWithoutExtension(),
            juce::dontSendNotification);
        currentPresetLabel.setTooltip(currentPresetFile.getFullPathName());
    }
    else
    {
        currentPresetLabel.setText("NO PRESET", juce::dontSendNotification);
        currentPresetLabel.setTooltip({});
    }
}

bool RadianceAudioProcessorEditor::handlePresetCursorKey(int direction)
{
    auto& keyDown = direction < 0
        ? previousPresetKeyDown : nextPresetKeyDown;
    if (! keyDown)
        stepPreset(direction);
    keyDown = true;
    return true;
}

void RadianceAudioProcessorEditor::stepPreset(int direction)
{
    const auto files = navigationPresetFiles();
    if (files.isEmpty())
    {
        information.setText(
            "PRESET NAVIGATION | No presets are available in the selected folder.",
            juce::dontSendNotification);
        updatePresetNavigationDisplay();
        return;
    }

    int currentIndex = files.indexOf(currentPresetFile);
    if (currentIndex < 0)
        currentIndex = direction >= 0 ? -1 : 0;
    const int nextIndex = (currentIndex + (direction >= 0 ? 1 : -1)
                           + files.size()) % files.size();
    loadPresetFile(files[nextIndex]);
}

void RadianceAudioProcessorEditor::showPresetQuickMenu()
{
    const auto files = navigationPresetFiles();
    if (files.isEmpty())
    {
        information.setText(
            "PRESET MENU | No presets are available in the current folder.",
            juce::dontSendNotification);
        return;
    }

    const auto safeThis = juce::Component::SafePointer<
        RadianceAudioProcessorEditor>(this);
    auto quickList = std::make_unique<PresetPopupList>(
        files, currentPresetFile, processor.componentPalette(),
        [safeThis](const juce::File& file)
        {
            if (auto* editor = safeThis.getComponent())
                editor->loadPresetFile(file);
        });

    juce::PopupMenu menu;
    menu.setLookAndFeel(&lookAndFeel);
    menu.addCustomItem(1, std::move(quickList), nullptr, "Preset list");
    menu.showMenuAsync(
        juce::PopupMenu::Options()
            .withTargetComponent(&currentPresetLabel)
            .withTargetScreenArea(currentPresetLabel.getScreenBounds())
            .withPreferredPopupDirection(
                juce::PopupMenu::Options::PopupDirection::downwards)
            .withMinimumWidth(220)
            .withMaximumNumColumns(1));
}

int RadianceAudioProcessorEditor::getNumRows()
{
    return (visiblePresetFiles.size() + 1) / 2;
}

void RadianceAudioProcessorEditor::paintListBoxItem(
    int row, juce::Graphics& g, int width, int height, bool rowIsSelected)
{
    const int firstColumnWidth = width / 2;
    for (int column = 0; column < 2; ++column)
    {
        const int index = row * 2 + column;
        if (! juce::isPositiveAndBelow(index, visiblePresetFiles.size()))
            continue;

        const int cellX = column == 0 ? 0 : firstColumnWidth;
        const int cellWidth = column == 0
            ? firstColumnWidth : width - firstColumnWidth;
        const auto& file = visiblePresetFiles.getReference(index);
        const bool isSelected = rowIsSelected
                             && column == selectedPresetBrowserColumn;
        if (isSelected)
        {
            g.setColour(templateTheme::ink(*this, presetAccentColour).withAlpha(0.30f));
            g.fillRoundedRectangle(static_cast<float>(cellX + 2), 1.0f,
                                   static_cast<float>(cellWidth - 4),
                                   static_cast<float>(height - 2), 3.0f);
        }

        const bool isCurrent = file == currentPresetFile;
        const bool isFavourite = isPresetFavourite(file);
        g.setColour(isFavourite ? templateTheme::ink(*this, knobIndicatorColour)
                                : templateTheme::ink(*this, knobLabelColour).darker(0.25f));
        g.fillPath(makeStarPath({ static_cast<float>(cellX + 7),
                                 static_cast<float>(height) * 0.5f - 5.0f,
                                 10.0f, 10.0f }));
        g.setColour(isCurrent ? templateTheme::ink(*this, knobIndicatorColour) : templateTheme::ink(*this, knobValueColour));
        g.setFont(juce::Font(juce::FontOptions(
            11.0f, isCurrent ? juce::Font::bold : juce::Font::plain)));
        g.drawFittedText(file.getFileNameWithoutExtension(), cellX + 24, 0,
                         juce::jmax(0, cellWidth - 48), height,
                         juce::Justification::centredLeft, 1, 1.0f);
        if (isCurrent)
        {
            g.setColour(templateTheme::ink(*this, knobIndicatorColour));
            g.fillEllipse(static_cast<float>(cellX + cellWidth - 18),
                          static_cast<float>(height) * 0.5f - 3.0f,
                          6.0f, 6.0f);
        }
    }
}

void RadianceAudioProcessorEditor::listBoxItemClicked(
    int row, const juce::MouseEvent& event)
{
    const int eventWidth = event.eventComponent != nullptr
        ? event.eventComponent->getWidth() : presetList.getWidth();
    const int clickedColumn = event.position.x
        >= static_cast<float>(eventWidth) * 0.5f ? 1 : 0;
    const int clickedIndex = row * 2 + clickedColumn;
    if (! juce::isPositiveAndBelow(clickedIndex, visiblePresetFiles.size()))
    {
        if (event.mods.isPopupMenu())
            showPresetContextMenu({}, event.getScreenPosition());
        return;
    }
    selectedPresetBrowserColumn = clickedColumn;
    presetList.repaintRow(row);
    const int index = row * 2 + selectedPresetBrowserColumn;
    if (! juce::isPositiveAndBelow(index, visiblePresetFiles.size()))
        return;

    const int firstColumnWidth = eventWidth / 2;
    const int cellX = selectedPresetBrowserColumn == 0
        ? 0 : firstColumnWidth;
    const float positionInCell = event.position.x
        - static_cast<float>(cellX);
    const auto file = visiblePresetFiles[index];
    if (event.mods.isPopupMenu())
    {
        showPresetContextMenu(file, event.getScreenPosition());
        return;
    }
    if (positionInCell >= 3.0f && positionInCell <= 22.0f)
    {
        togglePresetFavourite(file);
        return;
    }
    loadPresetFile(file);
}

void RadianceAudioProcessorEditor::returnKeyPressed(int row)
{
    loadPresetAtBrowserCell(row, selectedPresetBrowserColumn);
}

void RadianceAudioProcessorEditor::selectedRowsChanged(int row)
{
    if (row < 0)
        return;

    if (! juce::isPositiveAndBelow(
            row * 2 + selectedPresetBrowserColumn,
            visiblePresetFiles.size()))
        selectedPresetBrowserColumn = 0;

    presetList.repaintRow(row);
}

void RadianceAudioProcessorEditor::loadPresetAtBrowserCell(
    int row, int column)
{
    const int index = row * 2 + juce::jlimit(0, 1, column);
    if (! juce::isPositiveAndBelow(index, visiblePresetFiles.size()))
        return;

    loadPresetFile(visiblePresetFiles[index]);
}

void RadianceAudioProcessorEditor::loadPresetFile(const juce::File& file)
{
    const bool preserveMix = mixLockButton.getToggleState();
    const double mixToPreserve = lockedMixValue;
    const juce::ScopedValueSetter<bool> mixRestoreGuard(
        restoringLockedMix, preserveMix);
    const auto result = processor.loadPresetFromFile(file);
    if (result.failed())
    {
        information.setText("PRESET LOAD FAILED | " + result.getErrorMessage(),
                            juce::dontSendNotification);
        return;
    }

    if (preserveMix)
    {
        setParameterActualValue(
            processor.parameters.getParameter("mix"),
            static_cast<float>(mixToPreserve));
        lockedMixValue = mixToPreserve;
    }

    currentPresetFile = file;
    selectedPresetFolder = file.getParentDirectory();
    if (presetBrowserOpen)
        refreshPresetList();
    else
        updatePresetNavigationDisplay();
    information.setText(
        "PRESET LOADED: " + file.getFileNameWithoutExtension()
            + "\nClick another preset to load it, or use the Save As... button to save a copy.",
        juce::dontSendNotification);
}

void RadianceAudioProcessorEditor::saveCurrentPreset()
{
    if (currentPresetFile == juce::File())
    {
        showPresetSaveAs();
        return;
    }

    requestPresetSave(currentPresetFile, false);
}

void RadianceAudioProcessorEditor::requestPresetSave(const juce::File& file, bool saveAs)
{
    if (closingEditor || presetOverwriteWindow != nullptr
        || presetDeleteWindow != nullptr)
        return;

    if (! file.existsAsFile())
    {
        writePresetFile(file, saveAs, false);
        return;
    }

    presetOverwriteWindow = std::make_unique<juce::AlertWindow>(
        "Overwrite Preset?",
        "Are you sure you want to overwrite the preset '" + file.getFileNameWithoutExtension()
            + "'?\n\nThe existing preset will be replaced with the current settings.",
        juce::AlertWindow::WarningIcon, this);
    presetOverwriteWindow->setLookAndFeel(&lookAndFeel);
    presetOverwriteWindow->addButton("Cancel", 0,
        juce::KeyPress(juce::KeyPress::escapeKey, 0, 0));
    presetOverwriteWindow->addButton("Overwrite", 1);

    const auto safeThis = juce::Component::SafePointer<
        RadianceAudioProcessorEditor>(this);
    presetOverwriteWindow->enterModalState(
        true,
        juce::ModalCallbackFunction::create(
            [safeThis, file, saveAs](int result)
            {
                auto* editor = safeThis.getComponent();
                if (editor == nullptr || editor->closingEditor
                    || editor->presetOverwriteWindow == nullptr)
                    return;

                editor->presetOverwriteWindow->setLookAndFeel(nullptr);
                editor->presetOverwriteWindow.reset();
                if (result == 1)
                    editor->writePresetFile(file, saveAs, true);
            }),
        false);
}

void RadianceAudioProcessorEditor::writePresetFile(const juce::File& file, bool saveAs,
                                          bool overwriteConfirmed)
{
    // Recheck the destination before writing, in case a new file appeared.
    if (! overwriteConfirmed && file.existsAsFile())
    {
        requestPresetSave(file, saveAs);
        return;
    }

    const auto result = processor.savePresetToFile(file);
    if (result.failed())
    {
        information.setText("PRESET SAVE FAILED | " + result.getErrorMessage(),
                            juce::dontSendNotification);
        return;
    }

    if (saveAs)
    {
        currentPresetFile = file;
        selectedPresetFolder = file.getParentDirectory();
        rebuildPresetFolderTree();
    }
    else
    {
        refreshPresetList();
    }
    updatePresetNavigationDisplay();
    information.setText(
        juce::String(saveAs ? "PRESET SAVED AS: " : "PRESET SAVED: ")
            + file.getFileNameWithoutExtension()
            + (overwriteConfirmed
                ? "\nThe preset file has been overwritten with the latest settings."
                : "\nThe preset has been saved."),
        juce::dontSendNotification);
}

void RadianceAudioProcessorEditor::showPresetSaveAs()
{
    if (presetChooserActive) return;
    const auto root = RadianceAudioProcessor::getPresetsDirectory();
    root.createDirectory();
    auto destinationFolder = selectedPresetFolder;
    if (! destinationFolder.isDirectory()
        || (destinationFolder != root
            && ! destinationFolder.isAChildOf(root)))
        destinationFolder = root;

    const auto suggestedName = currentPresetFile == juce::File()
        ? juce::String("New Preset")
        : currentPresetFile.getFileNameWithoutExtension();
    const auto suggestedFile = destinationFolder.getChildFile(
        suggestedName + presetFileExtension);
    presetChooserActive = true;
    if (componentThemeEditor != nullptr) componentThemeEditor->setExternalDialogActive(true);
    presetFileChooser = std::make_unique<juce::FileChooser>(
        "Save Radiance Preset As", suggestedFile,
        "*" + juce::String(presetFileExtension), true, false, this);
    const auto safeThis = juce::Component::SafePointer<
        RadianceAudioProcessorEditor>(this);
    presetFileChooser->launchAsync(
        juce::FileBrowserComponent::saveMode
            | juce::FileBrowserComponent::canSelectFiles,
        [safeThis](const juce::FileChooser& chooser)
        {
            const auto chosenFile = chooser.getResult();
            juce::MessageManager::callAsync([safeThis, chosenFile]() mutable
            {
                auto* editor = safeThis.getComponent();
                if (editor == nullptr || editor->closingEditor)
                    return;
                editor->presetChooserActive = false;
                editor->presetFileChooser.reset();
                auto file = chosenFile;
                if (file == juce::File())
                    return;
                if (! file.hasFileExtension(presetFileExtension))
                    file = file.withFileExtension(presetFileExtension);

                const auto rootDirectory =
                    RadianceAudioProcessor::getPresetsDirectory();
                const auto parentDirectory = file.getParentDirectory();
                if (parentDirectory != rootDirectory
                    && ! parentDirectory.isAChildOf(rootDirectory))
                {
                    editor->information.setText(
                        "PRESET SAVE FAILED | Presets must be saved inside the Radiance Presets folder.",
                        juce::dontSendNotification);
                    return;
                }

                editor->requestPresetSave(file, true);
            });
        });
}

RadianceAudioProcessorEditor::MaximizeMeterView::MaximizeMeterView(RadianceAudioProcessor& p)
    : processor(p)
{
    setInterceptsMouseClicks(true, true);
    setMouseCursor(juce::MouseCursor::NormalCursor);
    matchButton.setButtonText("MATCH");
    matchButton.setName("Gain Match");
    matchButton.setTooltip("Matches output to input RMS by attenuation for fair audition; leaves target and meters unchanged.");
    matchButton.getProperties().set("standardTextButton",true);
    matchButton.getProperties().set("yellowActive",true);
    matchButton.setClickingTogglesState(true);
    matchButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    matchButton.onClick=[this]{processor.setMaximizeMatchMonitor(matchButton.getToggleState());};
    addAndMakeVisible(matchButton);
}

radiancefx::maximizemeterlayout::Layout
RadianceAudioProcessorEditor::MaximizeMeterView::meterLayout() const
{
    const juce::Font meterFont(juce::FontOptions(9.0f));
    const auto measure = [&meterFont](const juce::String& value)
    {
        return static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(meterFont, value))) + 2;
    };
    return radiancefx::maximizemeterlayout::make(getWidth(), getHeight(), {
        measure("INPUT"), measure("OUTPUT"), std::max(measure("LIVE"), measure("IDLE")),
        measure("GAIN REDUCTION"), measure("-120.0 dB"),
        measure("CREST"), measure("120.0 dB"), measure("TRUE PEAK"), measure("-120.0 dBTP"),
        {std::max(measure("M LUFS"), measure("-120.0")),
         std::max(measure("S LUFS"), measure("-120.0")),
         std::max(measure("I LUFS / RESET"), measure("-120.0"))}
    });
}

void RadianceAudioProcessorEditor::MaximizeMeterView::resized()
{
    displayLayout = meterLayout();
    const auto rect = displayLayout.match;
    matchButton.setBounds(rect.x, rect.y, rect.w, rect.h);
}

void RadianceAudioProcessorEditor::MaximizeMeterView::mouseDown(const juce::MouseEvent& e)
{
    if (isEnabled() && displayLayout.reset.contains(e.x, e.y))
        processor.requestMaximizeLoudnessReset();
}

void RadianceAudioProcessorEditor::MaximizeMeterView::visibilityChanged()
{
    if (!isVisible())
    {
        processor.setMaximizeMatchMonitor(false);
        matchButton.setToggleState(false,juce::dontSendNotification);
        live = false;
        frame.count = 0;
        staleTicks = 0;
        repaint();
    }
}

void RadianceAudioProcessorEditor::MaximizeMeterView::enablementChanged()
{
    if(!isEnabled()) processor.setMaximizeMatchMonitor(false);
    matchButton.setToggleState(processor.getMaximizeMatchMonitor(),juce::dontSendNotification);
    matchButton.setVisible(isEnabled());
    live = false; staleTicks = 0; frame.count = 0;
    repaint();
}

void RadianceAudioProcessorEditor::MaximizeMeterView::refresh()
{
    if (!isShowing() || !isEnabled()) return;
    matchButton.setToggleState(processor.getMaximizeMatchMonitor(),juce::dontSendNotification);
    if (processor.readMaximizeDisplay(frame))
    {
        live = true;
        staleTicks = 0;
        repaint();
    }
    else if (live && ++staleTicks >= 8)
    {
        live = false;
        frame.count = 0;
        repaint();
    }
}

void RadianceAudioProcessorEditor::MaximizeMeterView::paint(juce::Graphics& g)
{
    const auto& palette = processor.componentPalette();
    const auto border = templateTheme::colour(palette, templateTheme::displayBorder);
    const auto grid = templateTheme::colour(palette, templateTheme::displayGrid);
    const auto text = templateTheme::colour(palette, templateTheme::displayText);
    const auto inputColour = templateTheme::colour(palette, templateTheme::displayInput);
    const auto outputColour = templateTheme::colour(palette, templateTheme::displayOutput);
    const auto reductionColour = templateTheme::colour(palette, templateTheme::displayGainReduction);
    const auto background = templateTheme::colour(palette, templateTheme::displayBackground);
    const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(background);
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(border);
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
    g.setFont(juce::FontOptions(9.0f));
    if (!isEnabled())
    {
        g.setColour(text.withAlpha(0.65f));
        g.drawText("OFF", getLocalBounds(), juce::Justification::centred);
        return;
    }

    const auto dbFor = [](float v)
    { return 20.0f * std::log10(std::max(v, 0.000001f)); };
    const auto& layout = displayLayout;
    const auto rect = [](const radiancefx::maximizemeterlayout::Rect& r)
    { return juce::Rectangle<int>(r.x, r.y, r.w, r.h); };
    const auto draw = [&](const juce::String& value, const radiancefx::maximizemeterlayout::Rect& r,
                          juce::Justification alignment)
    { g.drawText(value, rect(r), alignment, false); };
    g.setColour(inputColour);
    draw("INPUT", layout.input, juce::Justification::centredLeft);
    g.setColour(outputColour);
    draw("OUTPUT", layout.output, juce::Justification::centredLeft);
    g.setColour(text.withAlpha(0.85f));
    draw(live ? "LIVE" : "IDLE", layout.status, juce::Justification::centredRight);
    const auto peakPlot = rect(layout.peakPlot).toFloat();
    const auto reductionPlot = rect(layout.reductionPlot).toFloat();
    const auto peakY = [&](float db)
    { return peakPlot.getY() + peakPlot.getHeight() * (12.0f - std::clamp(db, -48.0f, 12.0f)) / 60.0f; };
    const auto reductionY = [&](float db)
    { return reductionPlot.getY() - reductionPlot.getHeight() * std::clamp(db, -36.0f, 0.0f) / 36.0f; };
    for (const int db : { 0, -24, -48 })
    {
        const float y = peakY(static_cast<float>(db));
        g.setColour(grid.withAlpha(db == 0 ? 0.9f : 0.4f));
        g.drawHorizontalLine(juce::roundToInt(y), peakPlot.getX(), peakPlot.getRight());
        g.setColour(text);
        g.drawText(juce::String(db), 3, juce::roundToInt(y) - 5, 24, 10, juce::Justification::centredRight);
    }
    g.setColour(reductionColour);
    draw("GAIN REDUCTION", layout.gainLabel, juce::Justification::centredLeft);
    if (live && frame.count > 0)
    {
        const float reduction = std::min(0.0f, std::max(-120.0f, dbFor(frame.gainRatio[frame.count - 1])));
        draw(juce::String(reduction > -0.05f ? 0.0f : reduction, 1) + " dB",
            layout.gainValue, juce::Justification::centredRight);
    }
    for (const int db : { 0, -18, -36 })
    {
        const float y = reductionY(static_cast<float>(db));
        g.setColour(grid.withAlpha(db == 0 ? 0.9f : 0.4f));
        g.drawHorizontalLine(juce::roundToInt(y), reductionPlot.getX(), reductionPlot.getRight());
        g.setColour(text);
        g.drawText(juce::String(db), 3, juce::roundToInt(y) - 5, 24, 10, juce::Justification::centredRight);
    }
    const auto monitor = processor.getMaximizeMonitoring();
    const bool stacked = layout.crestLabel.y != layout.crestValue.y;
    const auto labelAlignment = stacked ? juce::Justification::centred : juce::Justification::centredLeft;
    const auto valueAlignment = stacked ? juce::Justification::centred : juce::Justification::centredRight;
    g.setColour(text.withAlpha(0.85f));
    draw("CREST", layout.crestLabel, labelAlignment);
    draw("TRUE PEAK", layout.peakLabel, labelAlignment);
    g.setColour(outputColour);
    draw(live && monitor.crest > -119 ? juce::String(monitor.crest, 1) + " dB" : "--",
         layout.crestValue, valueAlignment);
    draw(live && monitor.truePeak > -119 ? juce::String(monitor.truePeak, 1) + " dBTP" : "--",
         layout.peakValue, valueAlignment);
    const auto loudness = processor.getMaximizeLoudness();
    const auto showLufs = [&](const juce::String& name, float value, std::size_t i)
    {
        g.setColour(text.withAlpha(0.8f));
        draw(name, layout.lufsLabel[i], juce::Justification::centred);
        g.setColour(outputColour);
        draw(value > -119.0f ? juce::String(value, 1) : juce::String("--"),
             layout.lufsValue[i], juce::Justification::centred);
    };
    showLufs("M LUFS", loudness.momentary, 0);
    showLufs("S LUFS", loudness.shortTerm, 1);
    showLufs("I LUFS / RESET", loudness.integrated, 2);
    if (!live || frame.count == 0)
    {
        g.setColour(text.withAlpha(0.75f));
        g.drawText("WAITING FOR AUDIO", peakPlot.toNearestInt(), juce::Justification::centred);
        return;
    }
    const auto trace = [&](const auto& values, const auto& yFor, juce::Colour colour)
    {
        juce::Path path;
        const auto first = radiancefx::maximizedisplay::historySize - frame.count;
        for (std::size_t i = 0; i < frame.count; ++i)
        {
            const float x = peakPlot.getX() + peakPlot.getWidth() * static_cast<float>(first + i)
                / static_cast<float>(radiancefx::maximizedisplay::historySize - 1);
            const float y = yFor(dbFor(values[i]));
            if (i == 0) path.startNewSubPath(x, y);
            else path.lineTo(x, y);
        }
        g.setColour(colour);
        if (frame.count == 1)
            g.fillEllipse(peakPlot.getRight() - 1.0f, yFor(dbFor(values[0])) - 1.0f, 2.0f, 2.0f);
        else g.strokePath(path, juce::PathStrokeType(1.2f));
    };
    trace(frame.input, peakY, inputColour);
    trace(frame.output, peakY, outputColour);
    trace(frame.gainRatio, reductionY, reductionColour);
}

RadianceAudioProcessorEditor::StereoScopeView::StereoScopeView(RadianceAudioProcessor& p)
    : processor(p)
{
    setInterceptsMouseClicks(false, false);
}

void RadianceAudioProcessorEditor::StereoScopeView::visibilityChanged()
{
    if (!isVisible())
    {
        live = false;
        staleTicks = 0;
        repaint();
    }
}

void RadianceAudioProcessorEditor::StereoScopeView::enablementChanged()
{
    live = false; staleTicks = 0;
    repaint();
}

void RadianceAudioProcessorEditor::StereoScopeView::refresh()
{
    if (!isShowing() || !isEnabled()) return;
    if (processor.readStereoDisplay(frame))
    {
        live = true;
        staleTicks = 0;
        repaint();
    }
    else if (live && ++staleTicks >= 8)
    {
        live = false;
        repaint();
    }
}

void RadianceAudioProcessorEditor::StereoScopeView::paint(juce::Graphics& g)
{
    const auto& palette = processor.componentPalette();
    const auto border = templateTheme::colour(palette, templateTheme::displayBorder);
    const auto grid = templateTheme::colour(palette, templateTheme::displayGrid);
    const auto text = templateTheme::colour(palette, templateTheme::displayText);
    const auto inputColour = templateTheme::colour(palette, templateTheme::displayInput);
    const auto outputColour = templateTheme::colour(palette, templateTheme::displayOutput);
    const auto background = templateTheme::colour(palette, templateTheme::displayBackground);
    const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(background);
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(border);
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
    g.setFont(juce::FontOptions(9.0f));
    if (!isEnabled())
    {
        g.setColour(text.withAlpha(0.65f));
        g.drawText("OFF", getLocalBounds(), juce::Justification::centred);
        return;
    }

    // Scope axes: vertical = mono/mid; horizontal = out-of-phase side.
    // Diagonals correspond to left-only and right-only signals.
    constexpr float cx = 67.0f, cy = 77.0f, radius = 51.0f;
    g.setColour(grid.withAlpha(0.7f));
    g.drawEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 0.8f);
    g.drawLine(cx, cy - radius, cx, cy + radius, 0.8f);
    g.drawLine(cx - radius, cy, cx + radius, cy, 0.8f);
    constexpr float diagonal = radius * 0.70710678f;
    g.setColour(grid.withAlpha(0.45f));
    g.drawLine(cx - diagonal, cy - diagonal, cx + diagonal, cy + diagonal, 0.8f);
    g.drawLine(cx + diagonal, cy - diagonal, cx - diagonal, cy + diagonal, 0.8f);
    g.setColour(text);
    g.drawText("Y: MID", 40, 6, 54, 12, juce::Justification::centred);
    g.drawText("X: SIDE", 30, 132, 74, 12, juce::Justification::centred);
    // Same gain normalization for both traces; the plot represents image
    // shape, and correlation uses the full-rate samples before normalization.
    if (live)
    {
        float maxRadius = 0.0001f;
        for (std::size_t i = 0; i < radiancefx::stereodisplay::points; ++i)
        {
            maxRadius = std::max(maxRadius, std::hypot(frame.inputMid[i], frame.inputSide[i]));
            maxRadius = std::max(maxRadius, std::hypot(frame.outputMid[i], frame.outputSide[i]));
        }
        const float scale = radius / maxRadius;
        const auto trace = [&](const auto& mid, const auto& side, juce::Colour colour)
        {
            g.setColour(colour.withAlpha(0.72f));
            for (std::size_t i = 0; i < radiancefx::stereodisplay::points; ++i)
            {
                if (std::abs(mid[i]) + std::abs(side[i]) < 0.0000001f) continue;
                g.fillRect(cx + side[i] * scale - 0.65f, cy - mid[i] * scale - 0.65f, 1.3f, 1.3f);
            }
        };
        trace(frame.inputMid, frame.inputSide, inputColour);
        trace(frame.outputMid, frame.outputSide, outputColour);
    }
    g.setColour(text);
    g.drawText("CORRELATION", 130, 6, 96, 12, juce::Justification::centred);
    const auto correlation = [&](const char* name, float value, bool valid, int y, juce::Colour colour)
    {
        g.setColour(colour);
        g.drawText(name, 132, y, 49, 12, juce::Justification::centredLeft);
        g.drawText(live && valid ? juce::String(value, 2) : juce::String("--"),
            181, y, 43, 12, juce::Justification::centredRight);
        const juce::Rectangle<float> bar(132.0f, static_cast<float>(y + 15), 92.0f, 8.0f);
        g.setColour(grid.withAlpha(0.4f));
        g.fillRoundedRectangle(bar, 2.0f);
        if (live && valid)
        {
            const float middle = bar.getCentreX();
            const float end = middle + 0.5f * bar.getWidth() * std::clamp(value, -1.0f, 1.0f);
            g.setColour(colour);
            g.fillRect(std::min(middle, end), bar.getY(), std::abs(end - middle), bar.getHeight());
        }
        g.setColour(text.withAlpha(0.75f));
        g.drawVerticalLine(178, bar.getY() - 1.0f, bar.getBottom() + 1.0f);
    };
    correlation("INPUT", frame.inputCorrelation, frame.inputSignal, 26, inputColour);
    correlation("OUTPUT", frame.outputCorrelation, frame.outputSignal, 63, outputColour);
    g.setColour(text);
    g.drawText("-1", 130, 88, 18, 11, juce::Justification::centredLeft);
    g.drawText("0", 169, 88, 18, 11, juce::Justification::centred);
    g.drawText("1", 206, 88, 19, 11, juce::Justification::centredRight);
    g.setColour(text.withAlpha(0.8f));
    g.drawText(live ? (frame.stereo ? "LIVE STEREO" : "MONO BUS") : "IDLE", 130, 112, 96, 12, juce::Justification::centred);
    g.drawText("AUTO SCALE", 130, 129, 96, 12, juce::Justification::centred);
}

RadianceAudioProcessorEditor::TransientEnvelopeView::TransientEnvelopeView(RadianceAudioProcessor& p, bool drums)
    : processor(p), drumsView(drums)
{
    setInterceptsMouseClicks(false, false);
}

void RadianceAudioProcessorEditor::TransientEnvelopeView::visibilityChanged()
{
    if (!isVisible())
    {
        live = false;
        staleTicks = 0;
        frame.count = 0;
        repaint();
    }
}

void RadianceAudioProcessorEditor::TransientEnvelopeView::enablementChanged()
{
    live = false; staleTicks = 0; frame.count = 0;
    repaint();
}

void RadianceAudioProcessorEditor::TransientEnvelopeView::refresh()
{
    if (!isShowing() || !isEnabled()) return;
    if (drumsView ? processor.readDrumsDisplay(frame) : processor.readTransientDisplay(frame))
    {
        live = true;
        staleTicks = 0;
        repaint();
    }
    else if (live && ++staleTicks >= 8)
    {
        live = false;
        frame.count = 0;
        repaint();
    }
}

void RadianceAudioProcessorEditor::TransientEnvelopeView::paint(juce::Graphics& g)
{
    const auto& palette = processor.componentPalette();
    const auto border = templateTheme::colour(palette, templateTheme::displayBorder);
    const auto grid = templateTheme::colour(palette, templateTheme::displayGrid);
    const auto text = templateTheme::colour(palette, templateTheme::displayText);
    const auto inputColour = templateTheme::colour(palette, templateTheme::displayInput);
    const auto outputColour = templateTheme::colour(palette, templateTheme::displayOutput);
    const auto background = templateTheme::colour(palette, templateTheme::displayBackground);
    const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(background);
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(border);
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
    g.setFont(juce::FontOptions(9.0f));
    if (!isEnabled())
    {
        g.setColour(text.withAlpha(0.65f));
        g.drawText("OFF", getLocalBounds(), juce::Justification::centred);
        return;
    }
    g.setColour(text);
    g.drawText("dB", 3, 4, 24, 10, juce::Justification::centredRight);
    g.setColour(inputColour);
    g.drawText("INPUT", 34, 3, 64, 13, juce::Justification::centredLeft);
    g.setColour(outputColour);
    g.drawText("OUTPUT", 101, 3, 64, 13, juce::Justification::centredLeft);
    g.setColour(text.withAlpha(0.8f));
    g.drawText(live ? "LIVE" : "IDLE", getWidth() - 53, 3, 45, 13, juce::Justification::centredRight);
    const juce::Rectangle<float> plot(30.0f, 20.0f, static_cast<float>(getWidth() - 38), 113.0f);
    const auto yFor = [&](float db)
    { return plot.getY() + plot.getHeight() * (12.0f - std::clamp(db, -60.0f, 12.0f)) / 72.0f; };
    for (const int db : { 12, 0, -12, -24, -36, -48, -60 })
    {
        const float y = yFor(static_cast<float>(db));
        g.setColour(grid.withAlpha(db == 0 ? 0.9f : 0.45f));
        g.drawHorizontalLine(juce::roundToInt(y), plot.getX(), plot.getRight());
        g.setColour(text);
        g.drawText(juce::String(db), 3, juce::roundToInt(y) - 5, 24, 10, juce::Justification::centredRight);
    }
    const double duration = frame.secondsPerBucket * static_cast<double>(radiancefx::transientdisplay::historySize);
    for (const double age : { 1.0, 0.5, 0.0 })
    {
        const float x = plot.getRight() - plot.getWidth() * static_cast<float>(age / duration);
        if (x < plot.getX()) continue;
        g.setColour(grid.withAlpha(0.6f));
        g.drawVerticalLine(juce::roundToInt(x), plot.getY(), plot.getBottom());
        g.setColour(text);
        const auto label = age == 0.0 ? juce::String("NOW") : age == 1.0 ? juce::String("-1s") : juce::String("-0.5s");
        g.drawText(label, juce::jlimit(0, getWidth() - 34, juce::roundToInt(x) - 17), 139, 34, 11, juce::Justification::centred);
    }
    if (!live || frame.count == 0)
    {
        g.setColour(text.withAlpha(0.75f));
        g.drawText("WAITING FOR AUDIO", plot.toNearestInt(), juce::Justification::centred);
        return;
    }
    const auto drawEnvelope = [&](const auto& values, juce::Colour colour)
    {
        juce::Path path;
        // Align the newest peak on the right and leave unrecorded history blank.
        const auto first = radiancefx::transientdisplay::historySize - frame.count;
        for (std::size_t i = 0; i < frame.count; ++i)
        {
            const float x = plot.getX() + plot.getWidth() * static_cast<float>(first + i)
                / static_cast<float>(radiancefx::transientdisplay::historySize - 1);
            const float y = yFor(20.0f * std::log10(std::max(values[i], 0.000001f)));
            if (i == 0) path.startNewSubPath(x, y);
            else path.lineTo(x, y);
        }
        g.setColour(colour);
        if (frame.count == 1)
            g.fillEllipse(plot.getRight() - 1.0f, yFor(20.0f * std::log10(std::max(values[0], 0.000001f))) - 1.0f, 2.0f, 2.0f);
        else
            g.strokePath(path, juce::PathStrokeType(1.25f));
    };
    drawEnvelope(frame.input, inputColour);
    drawEnvelope(frame.output, outputColour);
}

template<std::size_t Capacity, int Engine>
RadianceAudioProcessorEditor::EngineSpectrumView<Capacity, Engine>::EngineSpectrumView(RadianceAudioProcessor& p)
    : processor(p)
{
    setInterceptsMouseClicks(false, false);
    inputDb.fill(-120.0f);
    addedDb.fill(-120.0f);
}

template<std::size_t Capacity, int Engine>
void RadianceAudioProcessorEditor::EngineSpectrumView<Capacity, Engine>::visibilityChanged()
{
    if constexpr (Engine >= 0 && Engine <= 6)
    {
        if (!isVisible())
        {
            live = false;
            staleTicks = 0;
            lastSpectrumTimeMs = 0.0;
            repaint();
        }
    }
}

template<std::size_t Capacity, int Engine>
void RadianceAudioProcessorEditor::EngineSpectrumView<Capacity, Engine>::enablementChanged()
{
    live = false; staleTicks = 0; lastSpectrumTimeMs = 0.0;
    repaint();
}

template<std::size_t Capacity, int Engine>
void RadianceAudioProcessorEditor::EngineSpectrumView<Capacity, Engine>::refresh()
{
    if (!isShowing() || !isEnabled()) return;
    constexpr bool isBass = Engine == 1;
    bool ready = false;
    if constexpr (isBass) ready = processor.readBassDisplay(frame);
    else if constexpr (Engine == 2) ready = processor.readAirDisplay(frame);
    else if constexpr (Engine == 3) ready = processor.readWarmthDisplay(frame);
    else if constexpr (Engine == 4) ready = processor.readPresenceDisplay(frame);
    else if constexpr (Engine == 5) ready = processor.readSpectralDisplay(frame);
    else if constexpr (Engine == 6) ready = processor.readKickDisplay(frame);
    else ready = processor.readExciteDisplay(frame);
    if (ready)
    {
        radiancefx::excitedisplay::SpectrumT<Capacity> nextInput {}, nextAdded {};
        analyser.analyse(frame, nextInput, nextAdded);
        const bool reset = !live || sampleRate != frame.sampleRate || windowLength != frame.length;
        sampleRate = frame.sampleRate;
        windowLength = frame.length;
        const double now = juce::Time::getMillisecondCounterHiRes();
        const float fallDb = (isBass || Engine == 3 || Engine == 4 || Engine == 5 || Engine == 6 || (Engine == 0 && windowLength > radiancefx::excitedisplay::size))
            ? static_cast<float>(juce::jlimit(1.0, 30.0, 0.12 * (now - lastSpectrumTimeMs)))
            : 4.0f;
        lastSpectrumTimeMs = now;
        for (std::size_t i = 0; i <= windowLength / 2; ++i)
        {
            // Fast rise/slower fall keeps the live lines readable without
            // fabricating harmonic content. Values are actual FFT bins.
            inputDb[i] = reset ? nextInput[i] : std::max(nextInput[i], inputDb[i] - fallDb);
            addedDb[i] = reset ? nextAdded[i] : std::max(nextAdded[i], addedDb[i] - fallDb);
        }
        staleTicks = 0;
        live = true;
        repaint();
    }
    else if (live && ++staleTicks >= 8)
    {
        live = false;
        inputDb.fill(-120.0f);
        addedDb.fill(-120.0f);
        repaint();
    }
}

template<std::size_t Capacity, int Engine>
void RadianceAudioProcessorEditor::EngineSpectrumView<Capacity, Engine>::paint(juce::Graphics& g)
{
    using namespace radiancefx::excitedisplay;
    constexpr bool isBass = Engine == 1;
    constexpr bool isAir = Engine == 2;
    constexpr bool isWarmth = Engine == 3;
    constexpr bool isPresence = Engine == 4;
    constexpr bool isSpectral = Engine == 5 || Engine == 6;
    const std::size_t activeBins = windowLength / 2 + 1;
    const auto& palette = processor.componentPalette();
    const auto border = templateTheme::colour(palette, templateTheme::displayBorder);
    const auto grid = templateTheme::colour(palette, templateTheme::displayGrid);
    const auto text = templateTheme::colour(palette, templateTheme::displayText);
    const auto inputColour = templateTheme::colour(palette, templateTheme::displayInput);
    const auto addedColour = templateTheme::colour(palette,
        isSpectral ? templateTheme::displayOutput : templateTheme::displayAdded);
    const auto background = templateTheme::colour(palette, templateTheme::displayBackground);
    const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(background);
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(border);
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
    g.setFont(juce::FontOptions(9.0f));
    if (!isEnabled())
    {
        g.setColour(text.withAlpha(0.65f));
        g.drawText("OFF", getLocalBounds(), juce::Justification::centred);
        return;
    }
    g.setColour(text);
    g.drawText("dB", 3, 4, 24, 10, juce::Justification::centredRight);
    g.setColour(inputColour);
    g.drawText("INPUT", 34, 3, 64, 13, juce::Justification::centredLeft);
    g.setColour(addedColour);
    g.drawText(isSpectral ? "OUTPUT" : "ADDED", 101, 3, 64, 13, juce::Justification::centredLeft);
    g.setColour(text.withAlpha(0.8f));
    g.drawText(live ? "LIVE" : "IDLE", getWidth() - 53, 3, 45, 13, juce::Justification::centredRight);
    const juce::Rectangle<float> plot(30.0f, 20.0f, static_cast<float>(getWidth() - 38), 113.0f);
    const bool selectiveSpectrum = Engine == 0 && windowLength > radiancefx::excitedisplay::size;
    const double lowHz = isBass ? 10.0 : isAir ? 500.0 : isWarmth ? 30.0 : isSpectral ? 20.0 : selectiveSpectrum ? 50.0 : 100.0;
    const double highHz = std::max(200.0, std::min(isBass ? 2000.0 : isWarmth ? 10000.0 : isPresence ? 16000.0 : 20000.0, sampleRate * 0.49));
    const auto xFor = [&](double hz)
    { return plot.getX() + plot.getWidth() * static_cast<float>(std::log(hz / lowHz) / std::log(highHz / lowHz)); };
    const auto yFor = [&](float db)
    { return plot.getY() + plot.getHeight() * (12.0f - std::clamp(db, -84.0f, 12.0f)) / 96.0f; };
    for (const int db : { 12, 0, -24, -48, -72, -84 })
    {
        // The bottom two ticks are close; leave -84 unlabeled.
        const float y = yFor(static_cast<float>(db));
        g.setColour(grid.withAlpha(db == 0 ? 0.9f : 0.45f));
        g.drawHorizontalLine(juce::roundToInt(y), plot.getX(), plot.getRight());
        if (db != -84)
        {
            g.setColour(text);
            g.drawText(juce::String(db), 3, juce::roundToInt(y) - 5, 24, 10, juce::Justification::centredRight);
        }
    }
    const std::array<double, 6> bassTicks { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0 };
    const std::array<double, 6> exciteTicks { 100.0, 1000.0, 10000.0, 0.0, 0.0, 0.0 };
    const std::array<double, 6> selectiveTicks { 50.0, 200.0, 1000.0, 5000.0, 10000.0, 0.0 };
    const std::array<double, 6> airTicks { 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 0.0 };
    const std::array<double, 6> warmthTicks { 50.0, 100.0, 300.0, 1000.0, 3000.0, 10000.0 };
    const std::array<double, 6> presenceTicks { 100.0, 300.0, 1000.0, 3000.0, 6000.0, 12000.0 };
    const std::array<double, 6> spectralTicks { 20.0, 100.0, 300.0, 1000.0, 5000.0, 15000.0 };
    for (const double hz : (isBass ? bassTicks : isAir ? airTicks : isWarmth ? warmthTicks : isPresence ? presenceTicks : isSpectral ? spectralTicks : selectiveSpectrum ? selectiveTicks : exciteTicks))
    {
        if (hz < lowHz || hz > highHz) continue;
        const float x = xFor(hz);
        g.setColour(grid.withAlpha(0.6f));
        g.drawVerticalLine(juce::roundToInt(x), plot.getY(), plot.getBottom());
        g.setColour(text);
        g.drawText(hz >= 1000.0 ? juce::String(hz / 1000.0, 0) + "k" : juce::String(hz, 0),
            juce::roundToInt(x) - 15, 139, 30, 11, juce::Justification::centred);
    }
    if constexpr (Engine == 6)
    {
        if (const auto* frequency = processor.parameters.getRawParameterValue("kickFrequency"))
        {
            const float x = xFor(frequency->load(std::memory_order_relaxed));
            g.setColour(text.withAlpha(0.65f));
            g.drawVerticalLine(juce::roundToInt(x), plot.getY(), plot.getBottom());
        }
    }
    if (!live)
    {
        g.setColour(text.withAlpha(0.75f));
        g.drawText("WAITING FOR AUDIO", plot.toNearestInt(), juce::Justification::centred);
        return;
    }
    // The logarithmic column-to-bin mapping is identical for both traces.
    // Rebuild only when the window, sample rate or display width changes.
    const int columns = juce::jmax(1, juce::roundToInt(plot.getWidth()));
    if (spectrumColumns.size() != static_cast<std::size_t>(columns + 1)
        || mappedWindowLength != windowLength || mappedSampleRate != sampleRate)
    {
        spectrumColumns.resize(static_cast<std::size_t>(columns + 1));
        const auto binAt = [&](double column)
        {
            const double hz = lowHz * std::pow(highHz / lowHz, std::clamp(column / columns, 0.0, 1.0));
            return std::clamp(hz * static_cast<double>(windowLength) / sampleRate, 0.0, static_cast<double>(activeBins - 1));
        };
        for (int column = 0; column <= columns; ++column)
        {
            const double centre = binAt(column);
            auto& mapping = spectrumColumns[static_cast<std::size_t>(column)];
            mapping.lo = static_cast<std::size_t>(std::floor(centre));
            mapping.hi = std::min(mapping.lo + 1, activeBins - 1);
            mapping.fraction = static_cast<float>(centre - mapping.lo);
            mapping.first = static_cast<int>(std::ceil(binAt(column - 0.5)));
            mapping.last = static_cast<int>(std::floor(binAt(column + 0.5)));
        }
        mappedWindowLength = windowLength;
        mappedSampleRate = sampleRate;
    }
    const auto drawSpectrum = [&](const SpectrumT<Capacity>& db, juce::Colour colour)
    {
        juce::Path path;
        for (int column = 0; column <= columns; ++column)
        {
            const auto& mapping = spectrumColumns[static_cast<std::size_t>(column)];
            float level = db[mapping.lo] + mapping.fraction * (db[mapping.hi] - db[mapping.lo]);
            // Preserve peaks where a pixel spans multiple bins.
            for (int bin = mapping.first; bin <= mapping.last; ++bin)
                level = std::max(level, db[static_cast<std::size_t>(bin)]);
            const float x = plot.getX() + plot.getWidth() * static_cast<float>(column) / columns;
            if (column == 0) path.startNewSubPath(x, yFor(level)); else path.lineTo(x, yFor(level));
        }
        g.setColour(colour);
        g.strokePath(path, juce::PathStrokeType(1.2f));
    };
    drawSpectrum(inputDb, inputColour.withAlpha(0.8f));
    drawSpectrum(addedDb, addedColour);
}

template<std::size_t Capacity, int Engine>
std::optional<float> RadianceAudioProcessorEditor::EngineSpectrumView<Capacity, Engine>::findKickFrequency() const noexcept
{
    if constexpr (Engine == 6)
    {
        if (!live || juce::Time::getMillisecondCounterHiRes() - lastSpectrumTimeMs > 180.0) return {};
        auto estimate = [&](std::size_t c)
        { return radiancefx::kickpitch::estimate(frame.input[c].data(), frame.length, frame.sampleRate); };
        if (!frame.stereo) return estimate(0);
        // Select the louder channel so antiphase stereo kicks do not cancel.
        double energy[2] {};
        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t i = 0; i < frame.length; ++i)
                energy[c] += static_cast<double>(frame.input[c][i]) * frame.input[c][i];
        const auto channel = energy[1] > energy[0] ? 1u : 0u;
        if (auto result = estimate(channel)) return result;
        return estimate(1u - channel);
    }
    return {};
}

void RadianceAudioProcessorEditor::KickPageRail::paint(juce::Graphics& g)
{
    g.setColour(templateTheme::ink(*this, knobLabelColour).withAlpha(0.45f));
    g.drawVerticalLine(getWidth() / 2, 0.0f, static_cast<float>(getHeight()));
}

void RadianceAudioProcessorEditor::setKickFindStatus(bool searching, bool failed)
{
    kickFindButton.setToggleState(searching, juce::dontSendNotification);
    kickFindButton.setTooltip(searching ? "Listening for a stable kick fundamental..."
        : failed ? "No stable fundamental found. Click to try again."
                 : "Estimate the fundamental of an isolated incoming kick. Play a kick within five seconds; manual FREQ remains available.");
}

void RadianceAudioProcessorEditor::refreshKickFind()
{
    if (kickSpectrum == nullptr || !kickSpectrum->isShowing()) return;
    if (kickFindDeadline != 0.0)
    {
        const double frameTime = kickSpectrum->getCaptureTimeMs();
        if (frameTime != kickFindLastFrame)
        {
            kickFindLastFrame = frameTime;
            if (const auto estimated = kickSpectrum->findKickFrequency())
            {
                // Require two fresh, reasonably consistent windows. A
                // descending attack sweep or a single noise-like window
                // therefore does not immediately overwrite manual tuning.
                if (kickFindCandidate > 0.0f && frameTime - kickFindCandidateTime <= 250.0
                    && std::abs(*estimated - kickFindCandidate) <= 0.04f * kickFindCandidate)
                {
                    setParameterActualValue(processor.parameters.getParameter("kickFrequency"), *estimated);
                    kickFindDeadline = 0.0;
                    setKickFindStatus(false);
                }
                else
                {
                    kickFindCandidate = *estimated;
                    kickFindCandidateTime = frameTime;
                }
            }
        }
        if (kickFindDeadline != 0.0 && juce::Time::getMillisecondCounterHiRes() >= kickFindDeadline)
        {
            kickFindDeadline = 0.0;
            setKickFindStatus(false, true);
            information.setText("FIND | No stable kick frequency found. Click to try again.",
                                juce::dontSendNotification);
        }
    }
    const float frequency = processor.parameters.getRawParameterValue("kickFrequency")->load(std::memory_order_relaxed);
    const int note = juce::roundToInt(69.0 + 12.0 * std::log2(frequency / 440.0));
    const auto noteName = juce::MidiMessage::getMidiNoteName(note, true, true, 4);
    kickNoteLabel.setText(noteName, juce::dontSendNotification);
    if (frequency != kickLastDisplayFrequency)
    {
        kickLastDisplayFrequency = frequency;
        kickSpectrum->repaint();
    }
}

RadianceAudioProcessorEditor::PhaseResponseView::PhaseResponseView(RadianceAudioProcessor& p)
    : processor(p)
{
    setInterceptsMouseClicks(false, false);
    refresh();
}

void RadianceAudioProcessorEditor::PhaseResponseView::enablementChanged()
{
    first = true; showingLiveResponse = false; staleTicks = 30;
    repaint();
}

void RadianceAudioProcessorEditor::PhaseResponseView::refresh()
{
    if (!isShowing() || !isEnabled()) return;
    // Analytical response, with a preview when the transport is stopped
    // and the most recent effective DSP settings while audio is flowing.
    constexpr std::array<const char*, 10> ids { "phaseAmount", "phaseFrequency", "phaseQ",
        "phaseStages", "phaseColour", "phaseOffset", "phaseSpread", "phaseMode",
        "phaseSpacing", "phaseLowCut" };
    std::array<float, 10> rawValues {};
    for (std::size_t i = 0; i < rawValues.size(); ++i)
        if (const auto* raw = processor.parameters.getRawParameterValue(ids[i]))
            rawValues[i] = raw->load(std::memory_order_relaxed);
    const double sr = processor.getSampleRate() > 1.0 ? processor.getSampleRate() : 44100.0;
    std::array<float, 11> values { juce::jlimit(0.0f, 1.0f, rawValues[0] * 0.01f),
        radiancefx::Phase::tuning(rawValues[1], sr), radiancefx::Phase::dampingForQ(rawValues[2]),
        juce::jlimit(1.0f, 4.0f, rawValues[3]), juce::jlimit(-1.0f, 1.0f, rawValues[4] * 0.01f),
        juce::jlimit(-10.0f, 10.0f, rawValues[5]) * static_cast<float>(sr * 0.001),
        juce::jlimit(0.0f, 1.0f, rawValues[6] * 0.01f), rawValues[7],
        juce::jlimit(0.0f, 2.0f, rawValues[8] * 0.01f),
        radiancefx::Phase::stereoGuardPole(rawValues[9], sr),
        radiancefx::Phase::stereoGuardMix(rawValues[9]) };
    std::array<float, 11> effective {};
    std::uint32_t generation = 0;
    const auto* enabled = processor.parameters.getRawParameterValue("phaseEnabled");
    bool live = false;
    if (enabled != nullptr && enabled->load(std::memory_order_relaxed) >= 0.5f
        && processor.readPhaseDisplay(effective, generation))
    {
        if (generation != lastGeneration)
        {
            lastGeneration = generation;
            staleTicks = 0;
        }
        else staleTicks = std::min(30, staleTicks + 1);
        live = staleTicks < 5 && effective[7] == values[7];
        if (live) values = effective;
    }
    else staleTicks = 30;
    if (first || values != lastValues || sr != sampleRate || live != showingLiveResponse)
    {
        first = false;
        lastValues = values;
        sampleRate = sr;
        showingLiveResponse = live;
        repaint();
    }
}

void RadianceAudioProcessorEditor::PhaseResponseView::paint(juce::Graphics& g)
{
    using Phase = radiancefx::Phase;
    const auto mode = static_cast<Phase::Mode>(juce::jlimit(0, static_cast<int>(Phase::count) - 1,
        juce::roundToInt(lastValues[7])));
    const Phase::Settings settings {
        lastValues[0], lastValues[1], lastValues[2], lastValues[3],
        lastValues[4], lastValues[5], lastValues[6], lastValues[8], lastValues[9], lastValues[10]
    };
    const auto& palette = processor.componentPalette();
    const auto border = templateTheme::colour(palette, templateTheme::displayBorder);
    const auto grid = templateTheme::colour(palette, templateTheme::displayGrid);
    const auto text = templateTheme::colour(palette, templateTheme::displayText);
    const auto magnitudeColour = templateTheme::colour(palette, templateTheme::displayPhaseMagnitude);
    const auto phaseColour = templateTheme::colour(palette, templateTheme::displayPhaseAngle);
    const auto generatedColour = templateTheme::colour(palette, templateTheme::displayPhaseGenerated);
    const auto background = templateTheme::colour(palette, templateTheme::displayBackground);
    auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(background);
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(border);
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
    g.setFont(juce::FontOptions(9.0f));
    if (!isEnabled())
    {
        g.setColour(text.withAlpha(0.65f));
        g.drawText("OFF", getLocalBounds(), juce::Justification::centred);
        return;
    }
    g.setColour(text);
    const bool monoBypass = processor.getTotalNumOutputChannels() < 2
        && (mode == Phase::stereoPhase || mode == Phase::alignment);
    const juce::String heading = monoBypass ? "MONO BUS - BYPASSED"
        : mode == Phase::stereoPhase ? "SIDE RESPONSE / GENERATED SIDE"
        : mode == Phase::alignment ? (settings.delaySamples < 0 ? "LEFT CHANNEL RESPONSE" : "RIGHT CHANNEL RESPONSE")
        : "PHASE RESPONSE";
    g.drawText(heading, 6, 3, getWidth() - 12, 13, juce::Justification::centred);
    const juce::Rectangle<float> magPlot(30.0f, 20.0f, static_cast<float>(getWidth() - 38), 55.0f);
    const juce::Rectangle<float> anglePlot(30.0f, 86.0f, static_cast<float>(getWidth() - 38), 47.0f);
    const double highHz = std::max(30.0, std::min(20000.0, sampleRate * 0.49));
    const double frequencyRatio = highHz / 20.0;
    const auto xFor = [&](double hz)
    { return magPlot.getX() + magPlot.getWidth() * static_cast<float>(std::log(hz / 20.0) / std::log(frequencyRatio)); };
    const auto yMag = [&](double db)
    { return magPlot.getY() + magPlot.getHeight() * static_cast<float>((12.0 - std::clamp(db, -24.0, 12.0)) / 36.0); };
    const auto yAngle = [&](double radians)
    { return anglePlot.getY() + anglePlot.getHeight() * static_cast<float>((juce::MathConstants<double>::pi - radians) / juce::MathConstants<double>::twoPi); };
    for (const auto db : {12.0, 0.0, -12.0, -24.0})
    {
        const float y = yMag(db);
        g.setColour(grid.withAlpha(db == 0.0 ? 0.9f : 0.45f));
        g.drawHorizontalLine(juce::roundToInt(y), magPlot.getX(), magPlot.getRight());
        g.setColour(text);
        g.drawText(juce::String(db, 0), 3, juce::roundToInt(y) - 5, 24, 10, juce::Justification::centredRight);
    }
    for (const auto angle : {180.0, 0.0, -180.0})
    {
        const float y = yAngle(angle * juce::MathConstants<double>::pi / 180.0);
        g.setColour(grid.withAlpha(angle == 0.0 ? 0.9f : 0.45f));
        g.drawHorizontalLine(juce::roundToInt(y), anglePlot.getX(), anglePlot.getRight());
        g.setColour(text);
        g.drawText(juce::String(angle, 0), 3, juce::roundToInt(y) - 5, 24, 10, juce::Justification::centredRight);
    }
    for (const auto hz : {100.0, 1000.0, 10000.0})
    {
        if (hz > highHz) continue;
        const float x = xFor(hz);
        g.setColour(grid.withAlpha(0.6f));
        g.drawVerticalLine(juce::roundToInt(x), magPlot.getY(), magPlot.getBottom());
        g.drawVerticalLine(juce::roundToInt(x), anglePlot.getY(), anglePlot.getBottom());
        g.setColour(text);
        g.drawText(hz == 100.0 ? "100" : hz == 1000.0 ? "1k" : "10k",
            juce::roundToInt(x) - 15, 139, 30, 11, juce::Justification::centred);
    }

    juce::Path magnitude, angle, generated, wraps, magnitudeRange, angleRange;
    bool haveMagnitude = false, haveAngle = false, haveGenerated = false;
    double previousAngle = 0.0;
    float previousX = 0.0f;
    const bool showGenerated = mode == Phase::stereoPhase && !monoBypass;
    // Match the fractional delay response's supported delay range. Sampling
    // follows the actual frequency span of each pixel on the log axis.
    const double delaySeconds = mode == Phase::alignment && !monoBypass && settings.amount > 0.0f
        ? std::min(4094.0, std::abs(static_cast<double>(settings.delaySamples))) / std::max(1.0, sampleRate)
        : 0.0;
    const int columns = std::max(1, juce::roundToInt(magPlot.getWidth()));
    const auto hzAtColumn = [&](int column)
    { return 20.0 * std::pow(frequencyRatio, static_cast<double>(column) / columns); };
    for (int column = 0; column < columns; ++column)
    {
        const double lo = hzAtColumn(column), hi = hzAtColumn(column + 1);
        const auto sampling = radiancefx::phaseplot::columnSampling(hi - lo, delaySeconds);
        if (sampling.dense)
        {
            // A single pixel can span several response cycles. Display the
            // genuine magnitude and phase ranges, rather than a false zigzag.
            float minY = magPlot.getBottom(), maxY = magPlot.getY();
            double minAngle = radiancefx::phaseplot::pi, maxAngle = -minAngle;
            bool haveLocalAngle = false;
            double localPrevious = 0.0;
            for (int i = 0; i <= sampling.subdivisions; ++i)
            {
                const double hz = lo + (hi - lo) * i / sampling.subdivisions;
                const auto h = Phase::response(mode, settings, hz, sampleRate);
                const double amplitude = std::abs(h.main);
                const float ym = yMag(20.0 * std::log10(std::max(1e-8, amplitude)));
                minY = std::min(minY, ym);
                maxY = std::max(maxY, ym);
                if (amplitude < 1e-8) { haveLocalAngle = false; continue; }
                const double a = std::arg(h.main);
                minAngle = std::min(minAngle, a);
                maxAngle = std::max(maxAngle, a);
                if (haveLocalAngle && radiancefx::phaseplot::crossing(localPrevious, a).crosses)
                {
                    minAngle = -radiancefx::phaseplot::pi;
                    maxAngle = radiancefx::phaseplot::pi;
                }
                localPrevious = a;
                haveLocalAngle = true;
            }
            const float x = magPlot.getX() + (static_cast<float>(column) + 0.5f)
                * magPlot.getWidth() / static_cast<float>(columns);
            magnitudeRange.startNewSubPath(x, minY);
            magnitudeRange.lineTo(x, std::max(maxY, minY + 0.1f));
            if (minAngle <= maxAngle)
            {
                angleRange.startNewSubPath(x, yAngle(maxAngle));
                angleRange.lineTo(x, std::max(yAngle(minAngle), yAngle(maxAngle) + 0.1f));
            }
            haveMagnitude = haveAngle = haveGenerated = false;
            continue;
        }

        for (int i = 0; i <= sampling.subdivisions; ++i)
        {
            // The previous column already provided its last endpoint.
            if (i == 0 && haveMagnitude) continue;
            const double hz = lo + (hi - lo) * i / sampling.subdivisions;
            const auto h = monoBypass ? Phase::Response {} : Phase::response(mode, settings, hz, sampleRate);
            const float x = xFor(hz);
            const double amplitude = std::abs(h.main);
            const float ym = yMag(20.0 * std::log10(std::max(1e-8, amplitude)));
            if (!haveMagnitude) magnitude.startNewSubPath(x, ym); else magnitude.lineTo(x, ym);
            haveMagnitude = true;
            if (amplitude < 1e-8)
                haveAngle = false; // Phase is undefined at a true null.
            else
            {
                const double a = std::arg(h.main);
                if (!haveAngle) angle.startNewSubPath(x, yAngle(a));
                else
                {
                    const auto wrap = radiancefx::phaseplot::crossing(previousAngle, a);
                    if (wrap.crosses)
                    {
                        // Complete both sides of the wrap at the same x.
                        // A dim vertical stroke marks the +/-180 reset.
                        const float edgeX = previousX + (x - previousX) * static_cast<float>(wrap.fraction);
                        angle.lineTo(edgeX, yAngle(wrap.boundary));
                        wraps.startNewSubPath(edgeX, anglePlot.getY());
                        wraps.lineTo(edgeX, anglePlot.getBottom());
                        angle.startNewSubPath(edgeX, yAngle(-wrap.boundary));
                    }
                    angle.lineTo(x, yAngle(a));
                }
                previousAngle = a;
                previousX = x;
                haveAngle = true;
            }
            if (showGenerated)
            {
                const float yg = yMag(20.0 * std::log10(std::max(1e-8, std::abs(h.generatedSide))));
                if (!haveGenerated) generated.startNewSubPath(x, yg); else generated.lineTo(x, yg);
                haveGenerated = true;
            }
        }
    }
    g.setColour(magnitudeColour.withAlpha(0.8f));
    g.strokePath(magnitudeRange, juce::PathStrokeType(1.0f));
    g.setColour(phaseColour.withAlpha(0.55f));
    g.strokePath(angleRange, juce::PathStrokeType(1.0f));
    g.setColour(phaseColour.withAlpha(0.4f));
    g.strokePath(wraps, juce::PathStrokeType(0.7f));
    g.setColour(magnitudeColour);
    g.strokePath(magnitude, juce::PathStrokeType(1.4f));
    if (mode == Phase::stereoPhase && !monoBypass)
    {
        g.setColour(generatedColour.withAlpha(0.65f));
        g.strokePath(generated, juce::PathStrokeType(1.0f));
    }
    g.setColour(phaseColour);
    g.strokePath(angle, juce::PathStrokeType(1.25f));
    g.setColour(magnitudeColour);
    g.drawText("dB", 3, 4, 24, 10, juce::Justification::centredRight);
    g.setColour(phaseColour);
    g.drawText("DEG", 3, 139, 24, 11, juce::Justification::centredRight);
    g.setColour(text.withAlpha(0.8f));
    g.drawText(showingLiveResponse ? "LIVE" : "PREVIEW", getWidth() - 54, 75, 46, 10,
               juce::Justification::centredRight);
}

void RadianceAudioProcessorEditor::paint(juce::Graphics& g)
{
    const int designHeight = activeDesignHeight();
    g.fillAll(templateTheme::ink(*this, juce::Colour(0xff1b2026)));
    const float scale = juce::jmin(
        static_cast<float>(getWidth()) / static_cast<float>(designWidth),
        static_cast<float>(getHeight()) / static_cast<float>(designHeight));
    const float offsetX = 0.5f * (static_cast<float>(getWidth())
        - static_cast<float>(designWidth) * scale);
    const float offsetY = 0.5f * (static_cast<float>(getHeight())
        - static_cast<float>(designHeight) * scale);
    g.saveState();
    g.addTransform(
        juce::AffineTransform::scale(scale).translated(offsetX, offsetY));

    paintPanelSurround(g, { 8.0f, 52.0f,
                           static_cast<float>(designWidth - 16), 216.0f }, 0.0f);

    const auto drawControlPanel = [this, &g](float x, float y,
                                       float width, float height)
    {
        g.setColour(templateTheme::colour(processor.componentPalette(), templateTheme::mainPanelBackground));
        g.fillRoundedRectangle(x, y, width, height, 8.0f);
        g.setColour(templateTheme::ink(*this, knobTrackColour));
        g.drawRoundedRectangle(x, y, width, height, 8.0f, 1.0f);
    };

    if (presetBrowserOpen)
    {
        drawControlPanel(18.0f, 62.0f, 890.0f, 196.0f);
        g.setColour(templateTheme::ink(*this, knobTrackColour));
        g.drawLine(288.0f, 70.0f, 288.0f, 250.0f, 1.0f);
    }
    else
    {
        drawControlPanel(18.0f, 62.0f, 188.0f, 170.0f);
        drawControlPanel(212.0f, 62.0f, 624.0f, 170.0f);
        drawControlPanel(842.0f, 62.0f, 66.0f, 170.0f);
    }

    const juce::Rectangle<float> typeStrip(
        18.0f, 53.0f, static_cast<float>(designWidth - 36), 7.0f);
    templateTheme::paintColourBar(g,typeStrip,processor.componentPalette());

    if (logoDrawable != nullptr)
        logoDrawable->drawWithin(
            g, juce::Rectangle<float>(22.0f, 5.0f, 280.0f, 43.0f),
            juce::RectanglePlacement::xLeft
                | juce::RectanglePlacement::yMid
                | juce::RectanglePlacement::onlyReduceInSize,
            1.0f);
    else
    {
        g.setColour(templateTheme::ink(*this, juce::Colours::lightgrey));
        g.setFont(juce::FontOptions(20.0f, juce::Font::bold));
        g.drawText(juce::String(JucePlugin_Name).toUpperCase(),
                   22, 5, 280, 43, juce::Justification::centredLeft);
    }
    g.restoreState();
}

void RadianceAudioProcessorEditor::resized()
{
    if (zoomReady)
        processor.setInstanceZoom(juce::roundToInt(100.0f * getWidth() / designWidth));
    const int designHeight = activeDesignHeight();
    content.setTransform(juce::AffineTransform());
    content.setBounds(0, 0, designWidth, designHeight);
    const float scale = juce::jmin(
        static_cast<float>(getWidth()) / static_cast<float>(designWidth),
        static_cast<float>(getHeight()) / static_cast<float>(designHeight));
    const float offsetX = 0.5f * (static_cast<float>(getWidth())
        - static_cast<float>(designWidth) * scale);
    const float offsetY = 0.5f * (static_cast<float>(getHeight())
        - static_cast<float>(designHeight) * scale);
    content.setTransform(
        juce::AffineTransform::scale(scale).translated(offsetX, offsetY));
    if (componentThemeEditor != nullptr) componentThemeEditor->setZoomScale(scale);

    constexpr int knobWidth = 60;
    constexpr int labelWidth = 80;
    constexpr int valueWindowWidth = 76;
    const auto placeDial = [knobWidth, labelWidth, valueWindowWidth](
        Dial* dial, int knobX, int labelY)
    {
        if (dial == nullptr)
            return;
        const int width = knobX >= 845 ? 70 : labelWidth;
        dial->label.setCaptionBounds({ knobX - (width - knobWidth) / 2,
            labelY, width, 13 });
        // The old 60 px parent clipped even a requested 72 px text box.
        // Widen both the slider container and editable value window about
        // the original rotary centre. The rotary is height-limited (39 px),
        // so its radius, centre, and vertical placement remain unchanged.
        const int centreX = knobX + knobWidth / 2;
        if (dial->slider.getTextBoxWidth() != valueWindowWidth)
            dial->slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false,
                                         valueWindowWidth, 18);
        dial->slider.setBounds(centreX - valueWindowWidth / 2,
                               labelY + 13, valueWindowWidth, 57);
    };

    constexpr int fxDropdownHeight = 20;
    const auto placeMode = [fxDropdownHeight](juce::Label& label, SteppedComboBox& box, int x, int labelY, int width)
    {
        label.setBounds(x, labelY, width, 13);
        box.setBounds(x, labelY + 13, width, fxDropdownHeight);
    };

    // Template MIX/OUT positions are retained.

    placeDial(mixDial, 845, 67);
    placeDial(outputDial, 845, 154);

    // Match the actual fitted drawable, not the full available logo space.
    const juce::Rectangle<float> logoArea(22.0f, 5.0f, 280.0f, 43.0f);
    const juce::RectanglePlacement placement(
        juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid
        | juce::RectanglePlacement::onlyReduceInSize);
    if (logoDrawable != nullptr)
    {
        const auto fitted = placement.appliedTo(logoDrawable->getDrawableBounds(), logoArea);
        logoHitArea.setBounds(juce::Rectangle<float>(
            fitted.getX() + fitted.getWidth() * logoVisibleFraction.getX(),
            fitted.getY() + fitted.getHeight() * logoVisibleFraction.getY(),
            fitted.getWidth() * logoVisibleFraction.getWidth(),
            fitted.getHeight() * logoVisibleFraction.getHeight()).getSmallestIntegerContainer());
    }
    else
    {
        const juce::Font fallbackFont(juce::FontOptions(20.0f, juce::Font::bold));
        const auto width = juce::GlyphArrangement::getStringWidth(fallbackFont, juce::String(JucePlugin_Name).toUpperCase());
        logoHitArea.setBounds(logoArea.withWidth(juce::jmin(logoArea.getWidth(), width)).getSmallestIntegerContainer());
    }
    for (std::size_t i = 0; i < moduleCount; ++i)
    {
        // Two columns of six row positions; KICK occupies the last left slot.
        // Keep the existing 188 x 170 panel and LED hit areas.
        const int x = 24 + static_cast<int>(i % 2) * 91;
        const int y = 66 + static_cast<int>(i / 2) * 28;
        moduleSelectors[i].setBounds(x, y, 85, 23);
        modulePowerButtons[i].setBounds(x + 5, y + 4, 14, 14);
    }
    const juce::Rectangle<int> standardFxDisplayBounds(220, 70, 234, 154);
    if (exciteSpectrum != nullptr) exciteSpectrum->setBounds(standardFxDisplayBounds);
    // Shared five-column compact FX grid. The actual value box and its
    // parent use the same width; only the height limits the rotary body.
    // Hidden contextual controls always keep their assigned grid cell.
    constexpr int compactFirstCentre = 492;
    constexpr int compactPitch = 72;
    constexpr int compactValueWidth = 72;
    // Middle FX panel ends at x=836. Keep the entire menu within its
    // eight-pixel right inset; do not move the rotary grid to make room.
    constexpr int compactMenuX = 738;
    constexpr int compactMenuWidth = 90;
    const auto placeCompactMenu = [compactMenuX, compactMenuWidth, fxDropdownHeight](
        juce::Label& label, SteppedComboBox& box, int labelY, int boxY)
    {
        label.setBounds(compactMenuX, labelY, compactMenuWidth, 13);
        box.setBounds(compactMenuX, boxY, compactMenuWidth, fxDropdownHeight);
    };
    const auto placeCompactFx = [compactFirstCentre, compactPitch, compactValueWidth](
        Dial* dial, int column, int row)
    {
        if (dial == nullptr) return;
        const int centre = compactFirstCentre + column * compactPitch;
        const int y = row == 0 ? 78 : 154;
        dial->label.setCaptionBounds({ centre - compactValueWidth / 2, y, compactValueWidth, 13 });
        if (dial->slider.getTextBoxWidth() != compactValueWidth || dial->slider.getTextBoxHeight() != 14)
            dial->slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, compactValueWidth, 14);
        dial->slider.setBounds(centre - compactValueWidth / 2, y + 13, compactValueWidth, 49);
    };
    placeCompactFx(exciteDial, 0, 0);
    placeCompactFx(exciteFocusDial, 1, 0);
    placeCompactFx(exciteBandFrequencyDial, 1, 0);
    placeCompactFx(exciteDriveDial, 2, 0);
    placeCompactFx(exciteBandwidthDial, 3, 0);
    placeCompactFx(exciteOrderDial, 0, 1);
    placeCompactFx(exciteSecondDial, 0, 1);
    placeCompactFx(exciteThirdDial, 1, 1);
    placeCompactFx(exciteFourthDial, 2, 1);
    placeCompactFx(exciteToneDial, 3, 1);
    placeCompactFx(exciteDynamicsDial, 4, 1);
    placeCompactMenu(exciteModeLabel, exciteModeBox, 76, 89);
    placeCompactMenu(exciteOversamplingLabel, exciteOversamplingBox, 111, 124);
    if (bassSpectrum != nullptr) bassSpectrum->setBounds(standardFxDisplayBounds);
    // Compact six-column BASS grid. The upper row and MIX/COMP remain
    // accessible on both pages; only the contextual lower controls change.
    const auto placeBass = [](Dial* dial, int column, int row)
    {
        const int centre = 503 + column * 59;
        const int y = row == 0 ? 76 : 159;
        dial->label.setCaptionBounds({ centre - 26, y, 52, 13 });
        dial->slider.setBounds(centre - 26, y + 13, 52, 49);
    };
    placeBass(bassAmountDial, 0, 0);
    placeBass(bassFrequencyDial, 1, 0);
    placeBass(bassShapeDial, 2, 0);
    placeBass(bassDriveDial, 3, 0);
    placeBass(bassLowCutDial, 0, 1);
    placeBass(bassDynamicsDial, 1, 1);
    placeBass(bassResponseDial, 2, 1);
    placeBass(bassHarmonicDial, 3, 1);
    placeBass(bassSubBlendDial, 3, 1);
    placeBass(bassBodyDial, 3, 1);
    placeBass(bassSoftenDial, 3, 1);
    placeBass(bassCrossDial, 0, 1);
    placeBass(bassShelfDial, 1, 1);
    placeBass(bassClarityDial, 2, 1);
    placeBass(bassMixDial, 4, 1);
    placeBass(bassCompDial, 5, 1);
    // Match the compact selector height and preserve the existing BASS width/inset.
    bassModeLabel.setBounds(714, 76, 114, 13);
    bassModeBox.setBounds(714, 89, 114, fxDropdownHeight);
    bassOversamplingLabel.setBounds(714, 111, 114, 13);
    bassOversamplingBox.setBounds(714, 124, 114, fxDropdownHeight);
    bassPageLabel.setBounds(464,141,85,13);
    for(std::size_t i=0;i<bassPageRadios.size();++i)
        bassPageRadios[i].setBounds(456,174+static_cast<int>(i)*18,17,18);
    bassPageRail.setBounds(464,154,2,49);
    for(std::size_t i=0;i<bassManagementButtons.size();++i)
        bassManagementButtons[i].setBounds(654,154+static_cast<int>(i)*18,52,16);
    if (airSpectrum != nullptr) airSpectrum->setBounds(standardFxDisplayBounds);
    placeDial(airAmountDial, 470, 74);
    placeDial(airFrequencyDial, 550, 74);
    placeDial(airShapeDial, 630, 74);
    placeDial(airToneDial, 470, 150);
    placeDial(airDynamicsDial, 550, 150);
    placeDial(airResponseDial, 630, 150);
    placeDial(airHarmonicDial, 710, 150);
    placeDial(airGuardDial, 710, 150);
    // Shared OS rail, right of the last large rotary. No grid changes.
    const auto placeQualityRadios = [](juce::Label& heading, std::array<juce::ToggleButton, 3>& radios)
    {
        heading.setBounds(788, 150, 38, 13);
        for (std::size_t i = 0; i < radios.size(); ++i)
            radios[i].setBounds(784, 163 + static_cast<int>(i) * 17, 42, 17);
    };
    airModeLabel.setBounds(704, 74, 122, 13);
    airModeBox.setBounds(704, 87, 122, fxDropdownHeight);
    placeQualityRadios(airOversamplingLabel, airOversamplingRadios);
    if (warmthSpectrum != nullptr) warmthSpectrum->setBounds(standardFxDisplayBounds);
    placeDial(warmthAmountDial, 470, 74);
    placeDial(warmthFrequencyDial, 550, 74);
    placeDial(warmthDriveDial, 630, 74);
    placeDial(warmthShapeDial, 470, 150);
    placeDial(warmthToneDial, 550, 150);
    placeDial(warmthDynamicsDial, 630, 150);
    placeDial(warmthCompDial, 710, 150);
    placeDial(warmthBiasDial, 710, 150);
    placeDial(warmthBodyDial, 710, 150);
    // Match AIR’s radio rail and mode selector.
    warmthModeLabel.setBounds(704, 74, 122, 13);
    warmthModeBox.setBounds(704, 87, 122, fxDropdownHeight);
    placeQualityRadios(warmthOversamplingLabel, warmthOversamplingRadios);
    if (presenceSpectrum != nullptr) presenceSpectrum->setBounds(standardFxDisplayBounds);
    placeDial(presenceAmountDial, 470, 74);
    placeDial(presenceFrequencyDial, 550, 74);
    placeDial(presenceShapeDial, 630, 74);
    placeDial(presenceToneDial, 470, 150);
    placeDial(presenceDynamicsDial, 550, 150);
    placeDial(presenceResponseDial, 630, 150);
    placeDial(presenceAttackDial, 710, 150);
    placeDial(presenceMaskDial, 710, 150);
    placeDial(presenceGuardDial, 710, 150);
    placeDial(presenceHarmonicDial, 710, 150);
    placeMode(presenceModeLabel, presenceModeBox, 704, 74, 122);
    placeQualityRadios(presenceOversamplingLabel, presenceOversamplingRadios);
    if (spectralSpectrum != nullptr) spectralSpectrum->setBounds(standardFxDisplayBounds);
    placeCompactFx(spectralAmountDial, 0, 0);
    placeCompactFx(spectralResponseDial, 1, 0);
    placeCompactFx(spectralRangeDial, 2, 0);
    placeCompactFx(spectralBoostFloorDial, 3, 0);
    placeCompactFx(spectralTiltDial, 0, 1);
    placeCompactFx(spectralFocusDial, 1, 1);
    placeCompactFx(spectralWidthDial, 2, 1);
    placeCompactFx(spectralLiftDial, 3, 1);
    placeCompactFx(spectralCutDial, 3, 1);
    placeCompactFx(spectralAttackDial, 3, 1);
    placeCompactFx(spectralDynamicAttackDial, 3, 1);
    placeCompactFx(spectralSensitivityDial, 4, 1);
    placeCompactFx(spectralSustainDial, 4, 1);
    placeCompactMenu(spectralModeLabel, spectralModeBox, 76, 89);
    if (transientEnvelope != nullptr) transientEnvelope->setBounds(standardFxDisplayBounds);
    if (drumsEnvelope != nullptr) drumsEnvelope->setBounds(standardFxDisplayBounds);
    const std::array<Dial*, 9> drumsDials {
        drumsPunchDial, drumsBodyDial, drumsSnapDial, drumsSizzleDial, drumsRoomDial,
        drumsAttackDial, drumsReleaseDial, drumsSensitivityDial, drumsMixDial };
    for (std::size_t i = 0; i < drumsDials.size(); ++i)
        placeCompactFx(drumsDials[i], static_cast<int>(i % 5), static_cast<int>(i / 5));

    placeCompactFx(transientAttackDial, 0, 0);
    placeCompactFx(transientSustainDial, 1, 0);
    placeCompactFx(transientSensitivityDial, 2, 0);
    placeCompactFx(transientDetectorFrequencyDial, 3, 0);
    placeCompactFx(transientDecayTimeDial, 3, 0);
    placeCompactFx(transientBodyWeightDial, 3, 0);
    placeCompactFx(transientAttackTimeDial, 0, 1);
    placeCompactFx(transientSustainTimeDial, 1, 1);
    placeCompactFx(transientSoftnessDial, 2, 1);
    placeCompactFx(transientHighAttackDial, 3, 1);
    placeCompactFx(transientHighSustainDial, 4, 1);
    // The fifth column in the upper row is reserved for the two dropdowns.
    // Preserve the right inset without narrowing the dropdowns or moving the grid.
    placeCompactMenu(transientModeLabel, transientModeBox, 76, 89);
    placeCompactMenu(transientAuditionLabel, transientAuditionBox, 111, 124);
    if (stereoScope != nullptr) stereoScope->setBounds(standardFxDisplayBounds);
    placeDial(stereoWidthDial, 470, 74);
    placeDial(stereoLowCutDial, 550, 74);
    placeDial(stereoGuardDial, 630, 74);
    placeDial(stereoFrequencyDial, 470, 150);
    placeDial(stereoResponseDial, 550, 150);
    placeDial(stereoFocusQDial, 630, 150);
    placeDial(stereoSpreadDial, 630, 150);
    placeDial(stereoTargetDial, 630, 150);
    placeDial(stereoDiffusionDial, 710, 150);
    placeDial(stereoDelayDial, 710, 150);
    placeDial(stereoLowWidthDial, 630, 150);
    placeMode(stereoModeLabel, stereoModeBox, 704, 74, 122);
    // Contextual display is left of the control cluster, not above it.
    if (phaseResponse != nullptr) phaseResponse->setBounds(standardFxDisplayBounds);
    placeDial(phaseAmountDial, 470, 74);
    placeDial(phaseFrequencyDial, 550, 74);
    placeDial(phaseQDial, 630, 74);
    placeDial(phaseColourDial, 470, 150);
    placeDial(phaseStagesDial, 550, 150);
    placeDial(phaseSpreadDial, 550, 150);
    placeDial(phaseSpacingDial, 630, 150);
    placeDial(phaseLowCutDial, 630, 150);
    placeDial(phaseOffsetDial, 550, 74);
    placeMode(phaseModeLabel, phaseModeBox, 704, 74, 122);
    // MAXIMIZE uses one equidistant grid for both rows and every mode.
    // Use the largest measured neighbour footprint as the common pitch;
    // keep the natural inline captions and the rightmost column anchored.
    using radiancefx::captionLayout::Extents;
    std::array<Extents, 7> maxExtents{};
    const auto reserveMax = [&maxExtents](Dial* dial, int column)
    {
        radiancefx::captionLayout::include(maxExtents[static_cast<std::size_t>(column)],
            dial->label.naturalInlineExtents());
    };
    reserveMax(maximizeAmountDial, 0); reserveMax(maximizeCeilingDial, 1);
    reserveMax(maximizeReleaseDial, 2); reserveMax(maximizeHoldDial, 3);
    reserveMax(maximizePumpDial, 4); reserveMax(maximizeLinkDial, 5);
    reserveMax(maximizeTargetDial, 6);
    reserveMax(maximizeKneeDial, 0); reserveMax(maximizeDensityDial, 1);
    reserveMax(maximizeResponseDial, 0); reserveMax(maximizeAdaptDial, 1);
    reserveMax(maximizeClipMixDial, 1);
    reserveMax(maximizeTransientProtectDial, 2); reserveMax(maximizeBassProtectDial, 3);
    // Rotaries and labels do not share a horizontal band: require at least
    // the rotary width between centres and measure caption collision separately.
    // Include the rotary footprint at the two outer edges only.
    const auto maxCentres = radiancefx::captionLayout::equidistantFromRight(
        803, 52, maxExtents, 829);
    // Match all standard FX display panels exactly, independently of the knob grid.
    if (maximizeMeter != nullptr) maximizeMeter->setBounds(standardFxDisplayBounds);
    const auto placeMax = [&maxCentres](Dial* dial, int column, int row)
    {
        const int centre = maxCentres[static_cast<std::size_t>(column)];
        const int y = row == 0 ? 78 : 154;
        dial->label.setCaptionBounds({ centre - 26, y, 52, 13 });
        dial->slider.setBounds(centre - 26, y + 13, 52, 49);
    };
    placeMax(maximizeAmountDial, 0, 0); placeMax(maximizeCeilingDial, 1, 0);
    placeMax(maximizeReleaseDial, 2, 0); placeMax(maximizeHoldDial, 3, 0);
    placeMax(maximizePumpDial, 4, 0); placeMax(maximizeLinkDial, 5, 0);
    placeMax(maximizeTargetDial, 6, 0);
    placeMax(maximizeKneeDial, 0, 1); placeMax(maximizeDensityDial, 1, 1);
    placeMax(maximizeResponseDial, 0, 1); placeMax(maximizeAdaptDial, 1, 1);
    placeMax(maximizeClipMixDial, 1, 1);
    placeMax(maximizeTransientProtectDial, 2, 1);
    placeMax(maximizeBassProtectDial, 3, 1);
    // Both dropdown rows use the same left edge. Match LOOK to MODE,
    // align OS to the combined TP/Delta footprint and use the lower FX
    // header baseline for both quality labels.
    constexpr int maxMenuX = 684, maxMenuWidth = 76;
    constexpr int maxToggleX = 771, maxToggleWidth = 26, maxToggleGap = 6;
    constexpr int maxQualityWidth = 2 * maxToggleWidth + maxToggleGap;
    constexpr int maxQualityY = 154;
    maximizeLookLabel.setBounds(maxMenuX, maxQualityY, maxMenuWidth, 13);
    maximizeLookBox.setBounds(maxMenuX, maxQualityY + 13, maxMenuWidth, fxDropdownHeight);
    maximizeOversamplingLabel.setBounds(maxToggleX, maxQualityY, maxQualityWidth, 13);
    maximizeOversamplingBox.setBounds(maxToggleX, maxQualityY + 13, maxQualityWidth, fxDropdownHeight);
    maximizeModeLabel.setBounds(maxMenuX, 188, maxMenuWidth, 13);
    maximizeModeBox.setBounds(maxMenuX, 201, maxMenuWidth, fxDropdownHeight);
    maximizeTruePeakButton.setBounds(maxToggleX, 198, maxToggleWidth, maxToggleWidth);
    maximizeDeltaButton.setBounds(maxToggleX + maxToggleWidth + maxToggleGap, 198, maxToggleWidth, maxToggleWidth);
    const std::array<Dial*, 6> kickShapeDials { kickFrequencyDial, kickSubDial, kickTailDial,
        kickDeboomDial, kickThumpDial, kickClickDial };
    const std::array<Dial*, 6> kickToneDials { kickLowCutDial, kickLowDial, kickMidDial,
        kickAirDial, kickDepthDial, kickHeatDial };
    const std::array<Dial*, 6> kickEnhanceDials { kickPressureDial, kickCompDial, kickPunchDial,
        kickClipDial, kickWidthDial, kickMixDial };
    std::array<Extents, 6> kickExtents{};
    for (const auto* row : { &kickShapeDials, &kickToneDials, &kickEnhanceDials })
        for (std::size_t i = 0; i < row->size(); ++i)
            radiancefx::captionLayout::include(kickExtents[i],
                (*row)[i]->label.naturalInlineExtents(26));
    const auto kickCentres = radiancefx::captionLayout::packFromRight(
        std::array<int, 6>{504, 564, 624, 684, 744, 804}, kickExtents, 834);
    const int kickShift = kickCentres.front() - 504;
    if (kickSpectrum != nullptr) kickSpectrum->setBounds(220, 70, 234 + kickShift, 154);
    const auto placeKickRow = [&kickCentres](const std::array<Dial*, 6>& row, int y)
    {
        for (std::size_t i = 0; i < row.size(); ++i)
        {
            const int centre = kickCentres[i];
            row[i]->label.setCaptionBounds({ centre - 26, y, 52, 13 });
            row[i]->slider.setBounds(centre - 26, y + 13, 52, 49);
        }
    };
    placeKickRow(kickShapeDials, 86);
    placeKickRow(kickToneDials, 165);
    placeKickRow(kickEnhanceDials, 165);
    kickPageLabel.setBounds(464 + kickShift, 70, 70, 16);
    // One compact horizontal quality rail in the free SHAPE heading space.
    kickOversamplingLabel.setBounds(676, 70, 24, 16);
    for (std::size_t i = 0; i < kickOversamplingRadios.size(); ++i)
        kickOversamplingRadios[i].setBounds(700 + static_cast<int>(i) * 42, 70, 42, 16);
    kickToneLabel.setBounds(464 + kickShift, 153, 70, 12);
    // Align to the actual rotary portion, excluding the unchanged value box.
    const auto rotaryCentreY = [](Dial* dial, int fallback)
    {
        if (dial == nullptr) return fallback;
        auto& slider = dial->slider;
        return slider.getY() + slider.getLookAndFeel().getSliderLayout(slider).sliderBounds.getCentreY();
    };
    const int kickRailCentreX = 466 + kickShift;
    const int findCentreY = rotaryCentreY(kickFrequencyDial, 116);
    const int radioCentreY = rotaryCentreY(kickLowCutDial, 195);
    kickFindButton.setBounds(kickRailCentreX - 10, findCentreY - 10, 20, 20);
    kickNoteLabel.setBounds(kickRailCentreX - 11, kickFindButton.getBottom() + 1, 22, 14);
    // Existing compact radio renderer uses x=9 for the 10 px ring.
    for (std::size_t i = 0; i < kickPageRadios.size(); ++i)
        kickPageRadios[i].setBounds(kickRailCentreX - 9,
            radioCentreY - 18 + static_cast<int>(i) * 18, 17, 18);
    kickPageRail.setBounds(kickRailCentreX - 1, kickToneLabel.getBottom(),
        2, kickPageRadios.back().getBounds().getCentreY() - kickToneLabel.getBottom());

    updateEngineControlVisibility();
    dca::sharedHeader::layout(currentPresetLabel, previousPresetButton,
        nextPresetButton, presetBrowserButton, componentThemeButton,
        bypassButton, versionLabel,
        themeDial != nullptr ? &themeDial->label : nullptr,
        themeDial != nullptr ? &themeDial->slider : nullptr,
        browserMixDial != nullptr ? &browserMixDial->label : nullptr,
        browserMixDial != nullptr ? &browserMixDial->slider : nullptr);
    mixLockButton.setBounds(891, 66, 14, 14);

    presetFolderLabel.setBounds(28, 66, 252, 14);
    presetListLabel.setBounds(298, 66, 544, 14);
    presetFolderTree.setBounds(26, 82, 256, 168);
    presetList.setBounds(296, 82, 548, 168);
    presetSaveButton.setBounds(870, 85, 26, 26);
    presetSaveAsButton.setBounds(870, 130, 26, 26);
    presetOpenFolderButton.setBounds(870, 175, 26, 26);

    information.setBounds(25, 236, 676, 28);
    midiLearnButton.setBounds(790, 236, 26, 26);
    randomButton.setBounds(826, 236, 26, 26);
    sequencerButton.setBounds(presetBrowserOpen ? 855 : 862,
                              presetBrowserOpen ? 220 : 236,
                              46, 26);
    sequencerPowerButton.setBounds(2, 3, 16, 20);
    for (auto& panel : sequencerPanels)
        if (panel != nullptr) panel->setBounds(
            8, collapsedDesignHeight, designWidth - 16,
            expandedDesignHeight - collapsedDesignHeight - 8);

    if (midiLearnOverlay != nullptr)
    {
        midiLearnOverlay->setBounds(content.getLocalBounds());
        if (midiLearnOverlay->isVisible()) midiLearnOverlay->refresh();
    }

    if (isShowing() && ! presetBrowserOpen
        && getWidth() != observedEditorWidth)
    {
        const int scalePercent = juce::jlimit(
            75, 300, juce::roundToInt(
                100.0f * static_cast<float>(getWidth())
                    / static_cast<float>(designWidth)));
        information.setText(
            "ZOOM | " + juce::String(scalePercent) + "%",
            juce::dontSendNotification);
    }
}

void RadianceAudioProcessorEditor::updateDisplayActivity()
{
    const auto update = [this](auto* view, std::size_t module, auto setter, bool extra = false)
    {
        const bool showing = view != nullptr && view->isShowing();
        const bool powered = processor.isModulePowered(module) || extra;
        const bool run = showing && powered;
        (processor.*setter)(run);
        if (view != nullptr)
        {
            if (view->isEnabled() != powered) view->setEnabled(powered);
            if (run) view->refresh();
        }
    };
    const bool kickShowing = kickSpectrum != nullptr && kickSpectrum->isShowing();
    const bool kickFinding = kickShowing && kickFindDeadline != 0.0;
    processor.setKickFindCaptureRequested(kickFinding);
    update(exciteSpectrum.get(), 0, &RadianceAudioProcessor::setExciteDisplayEnabled);
    update(bassSpectrum.get(), 1, &RadianceAudioProcessor::setBassDisplayEnabled);
    update(airSpectrum.get(), 2, &RadianceAudioProcessor::setAirDisplayEnabled);
    update(warmthSpectrum.get(), 3, &RadianceAudioProcessor::setWarmthDisplayEnabled);
    update(presenceSpectrum.get(), 4, &RadianceAudioProcessor::setPresenceDisplayEnabled);
    update(spectralSpectrum.get(), 5, &RadianceAudioProcessor::setSpectralDisplayEnabled);
    update(transientEnvelope.get(), 6, &RadianceAudioProcessor::setTransientDisplayEnabled);
    update(stereoScope.get(), 7, &RadianceAudioProcessor::setStereoDisplayEnabled);
    update(phaseResponse.get(), 8, &RadianceAudioProcessor::setPhaseDisplayEnabled);
    update(maximizeMeter.get(), 9, &RadianceAudioProcessor::setMaximizeDisplayEnabled);
    if (maximizeMeter == nullptr || !maximizeMeter->isShowing()) {processor.setMaximizeDeltaMonitor(false);processor.setMaximizeMatchMonitor(false);}
    processor.serviceMaximizeQuality();
    const int quality = processor.getAppliedMaximizeQuality();
    const auto qualityLabel = [](juce::Label& label, SteppedComboBox& box, int applied, const juce::String& name)
    {
        const auto caption = name + (box.getSelectedId() > 0 && box.getSelectedId()-1 != applied ? "*" : "");
        if (label.getText() != caption) label.setText(caption,juce::dontSendNotification);
    };
    qualityLabel(maximizeLookLabel,maximizeLookBox,quality & 7,"LOOK");
    qualityLabel(maximizeOversamplingLabel,maximizeOversamplingBox,(quality >> 3) & 3,"OS");
    const bool tpPending=maximizeTruePeakButton.getToggleState()!=(((quality>>5)&1)!=0);
    const juce::String tpText=tpPending?"TP*":"TP";
    if(maximizeTruePeakButton.getButtonText()!=tpText) maximizeTruePeakButton.setButtonText(tpText);
    maximizeDeltaButton.setEnabled(processor.isModulePowered(9));
    maximizeDeltaButton.setToggleState(processor.getMaximizeDeltaMonitor(), juce::dontSendNotification);
    update(kickSpectrum.get(), 10, &RadianceAudioProcessor::setKickDisplayEnabled, kickFinding);
    update(drumsEnvelope.get(), 11, &RadianceAudioProcessor::setDrumsDisplayEnabled);
    if (kickShowing) refreshKickFind();
    else if (kickFindDeadline != 0.0)
    {
        kickFindDeadline = 0.0;
        setKickFindStatus(false);
    }
}

void RadianceAudioProcessorEditor::timerCallback()
{
    // Also handle DAW-state restoration while an existing editor is open.
    const auto restoredModule = static_cast<std::size_t>(processor.getInstanceEffectPage());
    const bool restoredEnhance = processor.getInstanceKickEnhancePage();
    const bool restoredManage = processor.getInstanceBassManagePage();
    if (restoredModule != selectedModule || restoredEnhance != kickEnhancePage || restoredManage != bassManagePage)
    {
        kickEnhancePage = restoredEnhance;
        bassManagePage = restoredManage;
        selectModule(restoredModule);
    }
    processor.serviceComponentTheme();
    if (observedThemeRevision != processor.componentThemeRevision())
    {
        refreshComponentTheme();
        if (componentThemeEditor != nullptr) componentThemeEditor->refresh(true);
    }


    updateDisplayActivity();
    if (componentThemeEditor != nullptr)
        componentThemeEditor->setExternalDialogActive(presetChooserActive || presetOverwriteWindow != nullptr
            || presetDeleteWindow != nullptr || presetFolderNameWindow != nullptr
            || (sequencerPanel != nullptr && sequencerPanel->isSequenceChooserActive()));
    if (zoomReady && processor.getInstanceZoom() != juce::jlimit(75, 300, juce::roundToInt(100.0f * getWidth() / designWidth)))
        setZoomPercent(processor.getInstanceZoom());
    if (midiLearnOverlay != nullptr && midiLearnOverlay->isVisible()) midiLearnOverlay->refresh();
    const bool leftKeyDown = isShowing()
        && juce::KeyPress::isKeyCurrentlyDown(juce::KeyPress::leftKey);
    const bool rightKeyDown = isShowing()
        && juce::KeyPress::isKeyCurrentlyDown(juce::KeyPress::rightKey);
    if (leftKeyDown && ! previousPresetKeyDown)
        stepPreset(-1);
    if (rightKeyDown && ! nextPresetKeyDown)
        stepPreset(1);
    previousPresetKeyDown = leftKeyDown;
    nextPresetKeyDown = rightKeyDown;

    updateSequencerTargetHighlights();
    if (sequencerOpen && sequencerPanel != nullptr)
        sequencerPanel->timerTick();
    updateAnimatedParameterDisplays();

    const auto processorPresetFile = processor.getCurrentPresetFile();
    if (processorPresetFile != currentPresetFile)
    {
        const auto root = RadianceAudioProcessor::getPresetsDirectory();
        const auto parent = processorPresetFile.getParentDirectory();
        if (processorPresetFile != juce::File()
            && (parent == root || parent.isAChildOf(root)))
        {
            currentPresetFile = processorPresetFile;
            selectedPresetFolder = parent;
        }
        else
            currentPresetFile = juce::File();
        if (presetBrowserOpen)
            rebuildPresetFolderTree();
        else
            updatePresetNavigationDisplay();
    }

    const int currentWidth = getWidth();
    if (currentWidth != observedEditorWidth)
    {
        observedEditorWidth = currentWidth;
        stableSettingsTicks = 0;
        settingsDirty = true;
    }
    else if (settingsDirty && ++stableSettingsTicks >= 5)
    {
        saveInterfaceSettings();
        stableSettingsTicks = 0;
        settingsDirty = false;
    }
}

void RadianceAudioProcessorEditor::saveInterfaceSettings() const
{
    const auto directory = RadianceAudioProcessor::getSettingsDirectory();
    if (! directory.isDirectory() && directory.createDirectory().failed())
        return;
    juce::String text;
    text << "; Radiance interface settings\r\n"
         << "[GUI]\r\n"
         << "SequencerOpen=" << (sequencerOpen ? 1 : 0) << "\r\n"
         << "SequencerAnimate="
         << (sequencerPanel != nullptr && sequencerPanel->getAnimate()
                 ? 1 : 0)
         << "\r\n";
    directory.getChildFile("Settings.ini").replaceWithText(text);
}



