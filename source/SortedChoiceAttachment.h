#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <numeric>
#include <vector>

namespace dca
{
// Sort the visible menu, never the parameter's stored choice indices.
inline void addSortedChoices(juce::ComboBox& box, const juce::StringArray& choices)
{
    std::vector<int> order(static_cast<std::size_t>(choices.size()));
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b)
    {
        return choices[a].compareIgnoreCase(choices[b]) < 0;
    });
    for (const int index : order)
        box.addItem(choices[index], index + 1);
}

// Alphabetical visual order; choice index remains item ID minus one.
// A listener leaves the editor's own onChange callbacks available for
// context-sensitive control visibility, including host-driven changes.
class SortedChoiceAttachment final : private juce::ComboBox::Listener
{
public:
    SortedChoiceAttachment(juce::RangedAudioParameter& parameter, juce::ComboBox& boxToUse)
        : box(boxToUse), attachment(parameter, [this](float value)
          {
              const juce::ScopedValueSetter<bool> guard(ignoringCallback, true);
              box.setSelectedId(juce::roundToInt(value) + 1, juce::sendNotificationSync);
          })
    {
        box.addListener(this);
        attachment.sendInitialUpdate();
    }
    ~SortedChoiceAttachment() override { box.removeListener(this); }
private:
    void comboBoxChanged(juce::ComboBox*) override
    {
        if (ignoringCallback) return;
        if (const int id = box.getSelectedId(); id > 0)
            attachment.setValueAsCompleteGesture(static_cast<float>(id - 1));
    }
    juce::ComboBox& box;
    bool ignoringCallback = false;
    juce::ParameterAttachment attachment;
};
}
