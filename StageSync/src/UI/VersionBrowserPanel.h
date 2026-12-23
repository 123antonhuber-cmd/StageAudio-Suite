#pragma once

#include "Core/SyncConfig.h"
#include "Core/SyncTypes.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace stagesync
{

class VersionBrowserPanel : public juce::Component
{
public:
    explicit VersionBrowserPanel(const SyncConfig& configRef);

    void refreshRuns();

    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void(const juce::String&)> onLogMessage;
    std::function<void(const juce::File& snapshotFolder)> onSyncFullSnapshotToLocal;

private:
    class RunsTableModel : public juce::TableListBoxModel
    {
    public:
        explicit RunsTableModel(VersionBrowserPanel& o) : owner(o) {}
        int getNumRows() override;
        void paintRowBackground(juce::Graphics& g, int rowNumber, int width, int height, bool rowIsSelected) override;
        void paintCell(juce::Graphics& g, int rowNumber, int columnId, int width, int height, bool rowIsSelected) override;
        void selectedRowsChanged(int lastRowSelected) override;
    private:
        VersionBrowserPanel& owner;
    };

    class FilesTableModel : public juce::TableListBoxModel
    {
    public:
        explicit FilesTableModel(VersionBrowserPanel& o) : owner(o) {}
        int getNumRows() override;
        void paintRowBackground(juce::Graphics& g, int rowNumber, int width, int height, bool rowIsSelected) override;
        void paintCell(juce::Graphics& g, int rowNumber, int columnId, int width, int height, bool rowIsSelected) override;
        void selectedRowsChanged(int lastRowSelected) override;
    private:
        VersionBrowserPanel& owner;
    };

    const SyncConfig& config;
    std::vector<VersionRunInfo> runs;
    std::vector<VersionFileEntry> filesInRun;
    int selectedRunIdx { -1 };
    int selectedFileIdx { -1 };

    RunsTableModel runsModel { *this };
    FilesTableModel filesModel { *this };

    juce::Label targetLabel;
    juce::ComboBox targetCombo;
    juce::TextButton refreshBtn;
    juce::TextButton openExplorerBtn;
    juce::TextButton syncSnapshotToPcBtn;

    juce::Label runsHeaderLabel;
    juce::TableListBox runsTable;

    juce::Label filesHeaderLabel;
    juce::TextEditor searchEditor;
    juce::TableListBox filesTable;

    juce::Label infoHintLabel;
    juce::TextButton restoreFileBtn;
    juce::TextButton restoreFolderBtn;

    void refreshFilesForSelectedRun();
    void updateSnapshotSyncButtonState();
    void performRestore(bool entireSongFolder);
    TargetKind getSelectedTargetKind() const noexcept;
};

} // namespace stagesync
