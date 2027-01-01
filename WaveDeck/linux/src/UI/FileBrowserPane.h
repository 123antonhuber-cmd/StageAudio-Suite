#pragma once

#include "Core/ThemePalette.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace wavedeck
{

class FileBrowserPane : public juce::Component,
                        private juce::ListBoxModel
{
public:
    enum class Mode { AudioFiles, Playlists };

    std::function<void(const juce::File&)> onFileActivated; // Double click: play audio or load playlist
    std::function<void(const juce::File&)> onFileAddRequested; // Add button (single)
    std::function<void(const juce::Array<juce::File>&)> onFilesAddRequested; // Add button / context menu (multi)
    std::function<void(const juce::Array<juce::File>&)> onFilesQueueNextRequested; // Context menu: queue next
    std::function<void(const juce::File&)> onSavePlaylistHere; // Playlist mode only
    std::function<void(const juce::File&)> onDirectoryChanged;

    FileBrowserPane(const juce::String& title, Mode mode);

    void setTheme(const ThemeDefinition& theme);
    void navigateTo(const juce::File& dir);
    juce::File getCurrentDirectory() const noexcept { return currentDir_; }

    void paint(juce::Graphics& g) override;
    void resized() override;

    int getNumRows() override;
    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent& e) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override;
    juce::var getDragSourceDescription(const juce::SparseSet<int>& selectedRows) override;

private:
    juce::Array<juce::File> collectSelectedFiles(bool includeDirectories) const;
    struct Entry
    {
        juce::File file;
        bool isDirectory = false;
        bool isParent = false;
        juce::String label;
        juce::String meta;
    };

    void reloadEntries();

    Mode mode_;
    ThemeDefinition theme_ = findThemeByKey("Cyan");
    juce::File currentDir_;
    std::vector<Entry> entries_;

    juce::Label titleLabel_;
    juce::TextEditor pathEdit_;
    juce::TextButton upBtn_{ "^" };
    juce::TextButton refreshBtn_{ "Neu" };
    juce::TextButton quickMusicBtn_{ "Musik" };
    juce::TextButton quickDocsBtn_{ "Doku." };
    juce::TextButton quickHomeBtn_{ "Home" };
    juce::TextEditor filterEdit_;
    juce::TextButton actionBtn_;
    juce::TextButton saveHereBtn_{ "Hier speichern" };
    juce::ListBox listBox_;
    juce::Label footerLabel_;
};

} // namespace wavedeck
