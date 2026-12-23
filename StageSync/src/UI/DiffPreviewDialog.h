#pragma once

#include "Core/SyncTypes.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace stagesync
{

class DiffPreviewDialog : public juce::Component,
                          private juce::TableListBoxModel
{
public:
    DiffPreviewDialog(const juce::String& targetTitle,
                      const DiffPlan& plan,
                      bool syncActionMode,
                      const juce::String& customConfirmButtonText = {});

    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void(const juce::String& userNote)> onConfirmSync;
    std::function<void()> onCancel;

    static void showModal(juce::Component* parent,
                          const juce::String& targetTitle,
                          const DiffPlan& plan,
                          bool syncActionMode,
                          std::function<void(const juce::String& userNote)> onStartSync,
                          const juce::String& customConfirmButtonText = {});

private:
    int getNumRows() override;
    void paintRowBackground(juce::Graphics& g, int rowNumber, int width, int height, bool rowIsSelected) override;
    void paintCell(juce::Graphics& g, int rowNumber, int columnId, int width, int height, bool rowIsSelected) override;

    void rebuildFilteredIndices();

    DiffPlan diffPlan;
    std::vector<size_t> filteredIndices;

    juce::Label summaryLabel;
    juce::Label warningsLabel;
    juce::TextEditor filterEditor;
    juce::ComboBox actionFilterCombo;
    juce::TableListBox table;

    juce::Label noteLabel;
    juce::TextEditor noteEditor;
    juce::TextButton startSyncBtn;
    juce::TextButton closeBtn;
};

} // namespace stagesync
