#include "UI/FileBrowserPane.h"
#include "Core/PlaylistModel.h"

#include <algorithm>

namespace wavedeck
{

FileBrowserPane::FileBrowserPane(const juce::String& title, Mode mode)
    : mode_(mode)
{
    titleLabel_.setText(title, juce::dontSendNotification);
    titleLabel_.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    addAndMakeVisible(titleLabel_);

    pathEdit_.onReturnKey = [this] { navigateTo(juce::File(pathEdit_.getText().trim())); };
    addAndMakeVisible(pathEdit_);

    upBtn_.setButtonText(u8("\xe2\x86\x91"));
    upBtn_.setTooltip("Eine Ordnerebene hoch");
    upBtn_.onClick = [this]
    {
        const auto parent = currentDir_.getParentDirectory();
        if (parent != currentDir_)
            navigateTo(parent);
    };
    addAndMakeVisible(upBtn_);

    refreshBtn_.setTooltip("Ordner neu einlesen");
    refreshBtn_.onClick = [this] { reloadEntries(); };
    addAndMakeVisible(refreshBtn_);

    quickMusicBtn_.onClick = [this] { navigateTo(juce::File::getSpecialLocation(juce::File::userMusicDirectory)); };
    quickDocsBtn_.onClick = [this] { navigateTo(juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)); };
    quickHomeBtn_.onClick = [this] { navigateTo(juce::File::getSpecialLocation(juce::File::userHomeDirectory)); };
    addAndMakeVisible(quickMusicBtn_);
    addAndMakeVisible(quickDocsBtn_);
    addAndMakeVisible(quickHomeBtn_);

    filterEdit_.setTextToShowWhenEmpty("Filter ...", juce::Colour(0xff64748b));
    filterEdit_.onTextChange = [this] { reloadEntries(); };
    addAndMakeVisible(filterEdit_);

    actionBtn_.setButtonText(mode_ == Mode::AudioFiles ? "+ Playlist" : "Laden");
    actionBtn_.onClick = [this]
    {
        const auto files = collectSelectedFiles(mode_ == Mode::AudioFiles);
        if (files.isEmpty())
            return;

        if (onFilesAddRequested)
        {
            onFilesAddRequested(files);
        }
        else if (files.size() == 1)
        {
            if (onFileAddRequested) onFileAddRequested(files[0]);
            else if (onFileActivated) onFileActivated(files[0]);
        }
    };
    addAndMakeVisible(actionBtn_);

    if (mode_ == Mode::Playlists)
    {
        saveHereBtn_.onClick = [this]
        {
            if (onSavePlaylistHere) onSavePlaylistHere(currentDir_);
        };
        addAndMakeVisible(saveHereBtn_);
    }

    listBox_.setModel(this);
    listBox_.setRowHeight(22);
    listBox_.setMultipleSelectionEnabled(true);
    addAndMakeVisible(listBox_);

    footerLabel_.setFont(juce::FontOptions(10.5f));
    footerLabel_.setColour(juce::Label::textColourId, juce::Colour(0xff64748b));
    addAndMakeVisible(footerLabel_);
}

void FileBrowserPane::setTheme(const ThemeDefinition& theme)
{
    theme_ = theme;
    titleLabel_.setColour(juce::Label::textColourId, theme_.getAccent());
    listBox_.setColour(juce::ListBox::backgroundColourId, theme_.getBgInset());
    repaint();
    listBox_.repaint();
}

void FileBrowserPane::navigateTo(const juce::File& dir)
{
    juce::File target = dir;
    if (!target.exists() || !target.isDirectory())
    {
        target = juce::File::getSpecialLocation(mode_ == Mode::Playlists
            ? juce::File::userDocumentsDirectory
            : juce::File::userMusicDirectory);
        if (!target.isDirectory())
            target = juce::File::getSpecialLocation(juce::File::userHomeDirectory);
    }

    currentDir_ = target;
    pathEdit_.setText(currentDir_.getFullPathName(), false);
    reloadEntries();
    if (onDirectoryChanged) onDirectoryChanged(currentDir_);
}

void FileBrowserPane::reloadEntries()
{
    entries_.clear();
    const juce::String filter = filterEdit_.getText().trim().toLowerCase();

    const auto parent = currentDir_.getParentDirectory();
    if (parent != currentDir_)
        entries_.push_back({ parent, true, true, "..", "Ordner" });

    juce::Array<juce::File> subDirs;
    currentDir_.findChildFiles(subDirs, juce::File::findDirectories, false);
    subDirs.sort();
    for (const auto& d : subDirs)
    {
        if (d.getFileName().startsWithChar('.')) continue;
        if (filter.isNotEmpty() && !d.getFileName().toLowerCase().contains(filter)) continue;
        entries_.push_back({ d, true, false, d.getFileName(), "ORDNER" });
    }

    int fileCount = 0;
    juce::Array<juce::File> files;
    currentDir_.findChildFiles(files, juce::File::findFiles, false);
    files.sort();
    for (const auto& f : files)
    {
        const bool match = (mode_ == Mode::AudioFiles)
            ? PlaylistModel::isSupportedAudioFile(f)
            : PlaylistModel::isSupportedPlaylistFile(f);
        if (!match) continue;
        if (filter.isNotEmpty() && !f.getFileName().toLowerCase().contains(filter)) continue;

        const juce::String ext = f.getFileExtension().trimCharactersAtStart(".").toUpperCase();
        const juce::String meta = ext + "  " + PlaylistModel::formatFileSize(f.getSize());
        entries_.push_back({ f, false, false, f.getFileName(), meta });
        ++fileCount;
    }

    listBox_.updateContent();
    listBox_.repaint();
    footerLabel_.setText(
        juce::String(fileCount) + (mode_ == Mode::AudioFiles ? " Audiodatei(en)" : " Playlist(s)") +
        u8("  \xc2\xb7  Drag & Drop oder Doppelklick"),
        juce::dontSendNotification);
}

void FileBrowserPane::paint(juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour(theme_.getBgPanel().darker(0.22f));
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour(theme_.getBorder().withAlpha(0.75f));
    g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
}

void FileBrowserPane::resized()
{
    auto r = getLocalBounds().reduced(6);

    auto top = r.removeFromTop(23);
    titleLabel_.setBounds(top.removeFromLeft(88));
    refreshBtn_.setBounds(top.removeFromRight(38)); top.removeFromRight(3);
    upBtn_.setBounds(top.removeFromRight(26)); top.removeFromRight(3);
    pathEdit_.setBounds(top);

    r.removeFromTop(3);
    auto mid = r.removeFromTop(22);
    quickMusicBtn_.setBounds(mid.removeFromLeft(52)); mid.removeFromLeft(3);
    quickDocsBtn_.setBounds(mid.removeFromLeft(48)); mid.removeFromLeft(3);
    quickHomeBtn_.setBounds(mid.removeFromLeft(48)); mid.removeFromLeft(5);
    actionBtn_.setBounds(mid.removeFromRight(mode_ == Mode::AudioFiles ? 70 : 54)); mid.removeFromRight(3);
    if (mode_ == Mode::Playlists)
    {
        saveHereBtn_.setBounds(mid.removeFromRight(98));
        mid.removeFromRight(3);
    }
    filterEdit_.setBounds(mid);

    r.removeFromTop(3);
    footerLabel_.setBounds(r.removeFromBottom(16));
    r.removeFromBottom(2);
    listBox_.setBounds(r);
}

int FileBrowserPane::getNumRows()
{
    return static_cast<int>(entries_.size());
}

void FileBrowserPane::paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected)
{
    if (rowNumber < 0 || rowNumber >= static_cast<int>(entries_.size())) return;
    const auto& e = entries_[static_cast<size_t>(rowNumber)];

    if (rowIsSelected)
        g.fillAll(theme_.getAccentSoft());
    else if (rowNumber % 2 == 1)
        g.fillAll(theme_.getBgPanel().withAlpha(0.35f));

    g.setColour(e.isDirectory ? theme_.getAccent() : juce::Colour(0xffe2e8f0));
    g.setFont(juce::FontOptions(12.0f, e.isDirectory ? juce::Font::bold : juce::Font::plain));
    const juce::String prefix = e.isDirectory ? "[+] " : "    ";
    g.drawText(prefix + e.label, 6, 0, width - 110, height, juce::Justification::centredLeft, true);

    g.setColour(juce::Colour(0xff94a3b8));
    g.setFont(juce::FontOptions(10.5f));
    g.drawText(e.meta, width - 104, 0, 98, height, juce::Justification::centredRight);
}

juce::Array<juce::File> FileBrowserPane::collectSelectedFiles(bool includeDirectories) const
{
    juce::Array<juce::File> out;
    const auto selected = listBox_.getSelectedRows();
    for (int i = 0; i < selected.size(); ++i)
    {
        const int row = selected[i];
        if (row < 0 || row >= static_cast<int>(entries_.size()))
            continue;
        const auto& e = entries_[static_cast<size_t>(row)];
        if (e.isParent)
            continue;
        if (e.isDirectory && !includeDirectories)
            continue;
        out.add(e.file);
    }
    return out;
}

juce::var FileBrowserPane::getDragSourceDescription(const juce::SparseSet<int>& selectedRows)
{
    juce::Array<juce::var> pathArr;
    for (int i = 0; i < selectedRows.size(); ++i)
    {
        const int row = selectedRows[i];
        if (row < 0 || row >= static_cast<int>(entries_.size()))
            continue;
        const auto& e = entries_[static_cast<size_t>(row)];
        if (e.isParent)
            continue;
        pathArr.add(e.file.getFullPathName());
    }
    if (pathArr.isEmpty())
        return {};
    return juce::String("wavedeck-browser-files:") + juce::JSON::toString(juce::var(pathArr), true);
}

void FileBrowserPane::listBoxItemClicked(int row, const juce::MouseEvent& e)
{
    if (!e.mods.isPopupMenu() || row < 0 || row >= static_cast<int>(entries_.size()))
        return;

    if (!listBox_.isRowSelected(row))
        listBox_.selectRow(row, false, true);

    const auto& clicked = entries_[static_cast<size_t>(row)];
    if (clicked.isParent)
        return;

    juce::PopupMenu menu;
    if (mode_ == Mode::AudioFiles)
    {
        const auto files = collectSelectedFiles(true);
        const bool canPlaySingle = (!clicked.isDirectory && listBox_.getNumSelectedRows() <= 1);
        menu.addItem(1, "Jetzt abspielen", canPlaySingle);
        menu.addItem(2, u8("Zur Playlist hinzuf\xc3\xbcgen"), !files.isEmpty());
        menu.addItem(3, u8("Als N\xc3\xa4" "chstes einreihen"), !files.isEmpty() && static_cast<bool>(onFilesQueueNextRequested));

        menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ e.getScreenX(), e.getScreenY(), 1, 1 }),
            [this, clickedFile = clicked.file, files](int choice)
            {
                if (choice == 1 && onFileActivated)
                    onFileActivated(clickedFile);
                else if (choice == 2)
                {
                    if (onFilesAddRequested) onFilesAddRequested(files);
                    else if (files.size() == 1 && onFileAddRequested) onFileAddRequested(files[0]);
                }
                else if (choice == 3 && onFilesQueueNextRequested)
                {
                    onFilesQueueNextRequested(files);
                }
            });
    }
    else
    {
        const auto files = collectSelectedFiles(false);
        menu.addItem(1, "Playlist laden (ersetzen)", !clicked.isDirectory);
        menu.addItem(2, u8("Tracks an Playlist anh\xc3\xa4ngen"), !files.isEmpty());

        menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ e.getScreenX(), e.getScreenY(), 1, 1 }),
            [this, clickedFile = clicked.file, files](int choice)
            {
                if (choice == 1 && onFileActivated)
                    onFileActivated(clickedFile);
                else if (choice == 2)
                {
                    if (onFilesAddRequested) onFilesAddRequested(files);
                    else if (files.size() == 1 && onFileAddRequested) onFileAddRequested(files[0]);
                }
            });
    }
}

void FileBrowserPane::listBoxItemDoubleClicked(int row, const juce::MouseEvent&)
{
    if (row < 0 || row >= static_cast<int>(entries_.size())) return;
    const auto& e = entries_[static_cast<size_t>(row)];
    if (e.isDirectory)
        navigateTo(e.file);
    else if (onFileActivated)
        onFileActivated(e.file);
}

} // namespace wavedeck
