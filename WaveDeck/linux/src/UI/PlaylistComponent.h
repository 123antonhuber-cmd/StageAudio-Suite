#pragma once

#include "Core/PlaylistModel.h"
#include "Core/ThemePalette.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <set>
#include <vector>

namespace wavedeck
{

class PlaylistComponent : public juce::Component,
                          public juce::DragAndDropTarget,
                          public juce::FileDragAndDropTarget,
                          private juce::ListBoxModel,
                          private juce::Timer
{
public:
    static constexpr int kRowHeight = 28;
    static constexpr int kHandleWidth = 24;

    std::function<void(int row)> onTrackDoubleClicked;
    std::function<void(int row)> onPlayCrossfade;
    std::function<void()> onQueueNext;
    std::function<void()> onMoveUp;
    std::function<void()> onMoveDown;
    std::function<void()> onMoveTop;
    std::function<void()> onMoveBottom;
    std::function<void()> onResetCue;
    std::function<void()> onRemoveSelected;
    std::function<void(const std::vector<int>& indices, int insertBeforeIndex)> onInternalReorder;
    std::function<void(const juce::Array<juce::File>& files, int insertBeforeIndex)> onFilesDroppedAt;

    explicit PlaylistComponent(PlaylistModel& modelRef);
    ~PlaylistComponent() override;

    void setTheme(const ThemeDefinition& theme);
    void updateContent();
    void selectSingleRow(int row);
    void selectRows(int startIdx, int count);
    void setSelectedIndices(const std::vector<int>& indices);
    std::vector<int> getSelectedIndices() const;
    void clearDraggingState();

    void paint(juce::Graphics& g) override;
    void paintOverChildren(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

    // juce::DragAndDropTarget
    bool isInterestedInDragSource(const SourceDetails& dragSourceDetails) override;
    void itemDragEnter(const SourceDetails& dragSourceDetails) override;
    void itemDragMove(const SourceDetails& dragSourceDetails) override;
    void itemDragExit(const SourceDetails& dragSourceDetails) override;
    void itemDropped(const SourceDetails& dragSourceDetails) override;

    // juce::FileDragAndDropTarget
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragMove(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    class RowComponent;
    friend class RowComponent;

    class PlaylistListBox : public juce::ListBox
    {
    public:
        explicit PlaylistListBox(PlaylistComponent& ownerRef) : owner_(ownerRef) {}
        bool keyPressed(const juce::KeyPress& key) override
        {
            if (owner_.handleShortcutKey(key))
                return true;
            return juce::ListBox::keyPressed(key);
        }

    private:
        PlaylistComponent& owner_;
    };

    // juce::ListBoxModel
    int getNumRows() override;
    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    juce::Component* refreshComponentForRow(int rowNumber, bool isRowSelected, juce::Component* existingComponentToUpdate) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override;

    void timerCallback() override;
    bool handleShortcutKey(const juce::KeyPress& key);
    void computeDropTarget(juce::Point<int> localPos, bool isInternal, const std::vector<int>& draggedIndices);
    void hideDropIndicator();
    void updateAutoScrollState();
    void beginInternalDrag(juce::Component* sourceComp, int rowIndex);
    void showContextMenu(int rowIndex, juce::Point<int> screenPos);

    static bool parseInternalDragRows(const juce::var& desc, std::vector<int>& outIndices);
    static bool parseBrowserDragFiles(const juce::var& desc, juce::Array<juce::File>& outFiles);

    PlaylistModel& model_;
    ThemeDefinition theme_ = findThemeByKey("Cyan");
    PlaylistListBox listBox_;

    std::set<int> draggingRows_;
    bool dropActive_ = false;
    bool dropIsInternal_ = false;
    int dropInsertIndex_ = 0;
    int dropIndicatorY_ = 0;
    int dropDragCount_ = 0;
    bool dropIsNoOp_ = false;
    int dropDisplayDestIndex_ = 0;
    juce::Point<int> lastDragPos_;
    std::vector<int> activeInternalDragIndices_;
};

} // namespace wavedeck
