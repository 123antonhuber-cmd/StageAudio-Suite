#pragma once

#include "Core/SyncConfig.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include <vector>

namespace stagesync
{

class SourceSettingsDialog : public juce::Component
{
public:
    explicit SourceSettingsDialog(const SyncConfig& initialConfig);

    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void(const std::vector<SourceGroup>&, const std::map<juce::String, juce::String>& customBackupPcPaths)> onSave;
    std::function<void()> onCancel;

    static void showModal(juce::Component* parent,
                          const SyncConfig& config,
                          std::function<void(const std::vector<SourceGroup>&, const std::map<juce::String, juce::String>&)> onApply);

private:
    struct GroupRowUI
    {
        SourceGroup group;
        juce::Label nameLabel;
        juce::TextEditor sourceEditor;
        juce::TextButton browseBtn;
        juce::TextEditor backupPcDestEditor;
        juce::TextButton removeBtn;
    };

    std::vector<SourceGroup> workingGroups;
    std::map<juce::String, juce::String> workingCustomBackupPcPaths;

    juce::Label titleLabel;
    juce::Label quickAddLabel;
    juce::TextButton addCustomFolderBtn;
    juce::TextButton addMixingStationBtn;
    juce::TextButton addDmxControlBtn;
    juce::TextButton addReaperBtn;

    juce::Viewport listViewport;
    juce::Component listContent;
    std::vector<std::unique_ptr<GroupRowUI>> rows;

    juce::TextButton saveBtn;
    juce::TextButton cancelBtn;

    std::shared_ptr<juce::FileChooser> activeChooser;

    void syncEditorsToWorkingData();
    void rebuildRows();
    void addExtraFolderGroup(const juce::String& displayName, const juce::String& folderPath, const juce::String& slug);
};

} // namespace stagesync
