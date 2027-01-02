#include "UI/PlaylistComponent.h"
#include "UI/WaveDeckLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace wavedeck
{

namespace
{

constexpr const char* kInternalDragPrefix = "wavedeck-playlist-rows:";
constexpr const char* kBrowserDragPrefix  = "wavedeck-browser-files:";

} // namespace

class PlaylistComponent::RowComponent : public juce::Component
{
public:
    explicit RowComponent(PlaylistComponent& ownerRef)
        : owner_(ownerRef)
    {
        setRepaintsOnMouseActivity(true);
    }

    void update(int rowIndex, bool selected)
    {
        rowIndex_ = rowIndex;
        selected_ = selected;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto* t = owner_.model_.get(rowIndex_);
        if (t == nullptr)
            return;

        const int w = getWidth();
        const int h = getHeight();
        const bool isDragging = (owner_.draggingRows_.count(rowIndex_) != 0);

        if (isDragging)
        {
            g.fillAll(owner_.theme_.getAccentSoft().withAlpha(0.45f));
            g.setColour(owner_.theme_.getAccent().withAlpha(0.55f));
            g.drawRect(0, 0, w, h, 1);
        }
        else if (selected_)
        {
            g.fillAll(owner_.theme_.getAccentSoft());
        }
        else if (t->isPlaying)
        {
            g.fillAll(owner_.theme_.getAccentSoft().withAlpha(0.65f));
        }
        else
        {
            g.fillAll((rowIndex_ % 2 == 0) ? owner_.theme_.getBgInset() : owner_.theme_.getBgPanel());
        }

        const float rowAlpha = isDragging ? 0.55f : 1.0f;

        // 6-Punkt-Drag-Handle in eigener linker Spalte (24 px)
        const bool highlightHandle = handleHovered_ || isDragging;
        if (highlightHandle)
        {
            g.setColour(owner_.theme_.getAccent().withAlpha(isDragging ? 0.25f : 0.14f));
            g.fillRoundedRectangle(2.0f, 3.0f, static_cast<float>(kHandleWidth - 4), static_cast<float>(h - 6), 3.0f);
        }
        const juce::Colour dotColour = highlightHandle
            ? owner_.theme_.getAccent()
            : juce::Colour(0xff64748b).withAlpha(0.75f * rowAlpha);
        g.setColour(dotColour);
        const float cx1 = 8.0f;
        const float cx2 = 14.0f;
        const float midY = static_cast<float>(h) * 0.5f;
        const float dy = 5.0f;
        for (int r = -1; r <= 1; ++r)
        {
            const float cy = midY + static_cast<float>(r) * dy;
            g.fillEllipse(cx1 - 1.3f, cy - 1.3f, 2.6f, 2.6f);
            g.fillEllipse(cx2 - 1.3f, cy - 1.3f, 2.6f, 2.6f);
        }

        int textLeft = kHandleWidth + 4;
        if (t->isPlaying)
        {
            drawVectorIcon(g, VectorIcon::Play,
                           { static_cast<float>(textLeft), (static_cast<float>(h) - 10.0f) * 0.5f, 10.0f, 10.0f },
                           owner_.theme_.getAccent().withAlpha(rowAlpha), 1.5f);
            textLeft += 14;
        }

        g.setColour((t->isPlaying ? owner_.theme_.getAccent() : juce::Colour(0xffe2e8f0)).withAlpha(rowAlpha));
        g.setFont(juce::FontOptions(12.5f, t->isPlaying ? juce::Font::bold : juce::Font::plain));
        g.drawText(juce::String(rowIndex_ + 1) + ". " + t->getDisplayTitle(),
                   textLeft, 0, juce::jmax(10, w - textLeft - 140), h, juce::Justification::centredLeft, true);

        g.setColour(juce::Colour(0xff94a3b8).withAlpha(rowAlpha));
        g.setFont(juce::FontOptions(10.5f));
        const juce::String cueBadge = (!t->cues.empty() || t->cuePointSeconds > 0.01)
            ? (juce::String("[CUE] "))
            : juce::String();
        const juce::String meta = cueBadge + t->formatLabel + "  " + TrackItem::formatTime(t->durationSeconds);
        g.drawText(meta, w - 138, 0, 130, h, juce::Justification::centredRight);

        // Dezente untere Trennlinie
        g.setColour(owner_.theme_.getBorder().withAlpha(0.28f));
        g.drawHorizontalLine(h - 1, 0.0f, static_cast<float>(w));
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        const bool overHandle = (e.x < kHandleWidth);
        if (overHandle != handleHovered_)
        {
            handleHovered_ = overHandle;
            setMouseCursor(overHandle ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (handleHovered_)
        {
            handleHovered_ = false;
            setMouseCursor(juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        owner_.listBox_.grabKeyboardFocus();
        dragStarted_ = false;
        deferSingleSelectOnMouseUp_ = false;
        startedOnHandle_ = (e.x < kHandleWidth);
        dragDownPos_ = e.getPosition();

        if (e.mods.isPopupMenu())
        {
            if (!owner_.listBox_.isRowSelected(rowIndex_))
                owner_.listBox_.selectRow(rowIndex_, false, true);
            owner_.showContextMenu(rowIndex_, e.getScreenPosition());
            return;
        }

        const bool ctrlOrCmd = e.mods.isCommandDown() || e.mods.isCtrlDown();
        const bool shift = e.mods.isShiftDown();
        if (owner_.listBox_.isRowSelected(rowIndex_) && !ctrlOrCmd && !shift)
        {
            // Multi-Auswahl für direktes Drag & Drop erhalten; erst bei mouseUp ohne Drag kollabieren
            deferSingleSelectOnMouseUp_ = true;
        }
        else
        {
            owner_.listBox_.selectRowsBasedOnModifierKeys(rowIndex_, e.mods, false);
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || dragStarted_)
            return;

        const int threshold = startedOnHandle_ ? 2 : 5;
        if (e.getPosition().getDistanceFrom(dragDownPos_) < threshold)
            return;

        dragStarted_ = true;
        deferSingleSelectOnMouseUp_ = false;
        owner_.beginInternalDrag(this, rowIndex_);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (!e.mods.isPopupMenu() && !dragStarted_ && deferSingleSelectOnMouseUp_)
            owner_.listBox_.selectRow(rowIndex_, false, true);
        deferSingleSelectOnMouseUp_ = false;
        dragStarted_ = false;
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            return;
        if (owner_.onTrackDoubleClicked)
            owner_.onTrackDoubleClicked(rowIndex_);
    }

private:
    PlaylistComponent& owner_;
    int rowIndex_ = -1;
    bool selected_ = false;
    bool handleHovered_ = false;
    bool startedOnHandle_ = false;
    bool dragStarted_ = false;
    bool deferSingleSelectOnMouseUp_ = false;
    juce::Point<int> dragDownPos_;
};

PlaylistComponent::PlaylistComponent(PlaylistModel& modelRef)
    : model_(modelRef), listBox_(*this)
{
    listBox_.setModel(this);
    listBox_.setRowHeight(kRowHeight);
    listBox_.setMultipleSelectionEnabled(true);
    setWantsKeyboardFocus(true);
    addAndMakeVisible(listBox_);
}

PlaylistComponent::~PlaylistComponent()
{
    stopTimer();
}

void PlaylistComponent::setTheme(const ThemeDefinition& theme)
{
    theme_ = theme;
    listBox_.setColour(juce::ListBox::backgroundColourId, theme_.getBgInset());
    repaint();
    listBox_.repaint();
}

void PlaylistComponent::updateContent()
{
    listBox_.updateContent();
    listBox_.repaint();
    repaint();
}

void PlaylistComponent::selectSingleRow(int row)
{
    if (row >= 0 && row < model_.size())
        listBox_.selectRow(row, false, true);
    else
        listBox_.deselectAllRows();
    listBox_.repaint();
}

void PlaylistComponent::selectRows(int startIdx, int count)
{
    if (count <= 0 || model_.isEmpty())
        return;

    juce::SparseSet<int> set;
    const int lo = juce::jlimit(0, model_.size() - 1, startIdx);
    const int hi = juce::jlimit(lo, model_.size() - 1, startIdx + count - 1);
    set.addRange({ lo, hi + 1 });
    listBox_.setSelectedRows(set, juce::dontSendNotification);
    listBox_.scrollToEnsureRowIsOnscreen(lo);
    listBox_.repaint();
}

void PlaylistComponent::setSelectedIndices(const std::vector<int>& indices)
{
    juce::SparseSet<int> set;
    for (int idx : indices)
    {
        if (idx >= 0 && idx < model_.size())
            set.addRange({ idx, idx + 1 });
    }
    listBox_.setSelectedRows(set, juce::dontSendNotification);
    listBox_.repaint();
}

std::vector<int> PlaylistComponent::getSelectedIndices() const
{
    std::vector<int> out;
    const auto sel = listBox_.getSelectedRows();
    out.reserve(static_cast<size_t>(sel.size()));
    for (int i = 0; i < sel.size(); ++i)
    {
        const int r = sel[i];
        if (r >= 0 && r < model_.size())
            out.push_back(r);
    }
    return out;
}

void PlaylistComponent::clearDraggingState()
{
    draggingRows_.clear();
    activeInternalDragIndices_.clear();
    hideDropIndicator();
    listBox_.repaint();
}

void PlaylistComponent::resized()
{
    listBox_.setBounds(getLocalBounds());
}

void PlaylistComponent::paint(juce::Graphics& g)
{
    g.fillAll(theme_.getBgInset());
}

void PlaylistComponent::paintOverChildren(juce::Graphics& g)
{
    if (!dropActive_)
        return;

    const float w = static_cast<float>(getWidth());
    const float h = static_cast<float>(getHeight());
    const float accentStroke = 2.0f;
    g.setColour(theme_.getAccent().withAlpha(0.70f));
    g.drawRoundedRectangle(1.0f, 1.0f, w - 2.0f, h - 2.0f, 4.0f, accentStroke);

    if (model_.isEmpty() && !dropIsInternal_)
    {
        g.setColour(theme_.getAccentSoft().withAlpha(0.45f));
        g.fillRoundedRectangle(6.0f, 6.0f, w - 12.0f, h - 12.0f, 6.0f);
        g.setColour(theme_.getAccent());
        g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        g.drawText(u8("+ Hier ablegen zum Einf\xc3\xbcgen"), getLocalBounds(), juce::Justification::centred);
        return;
    }

    const float y = juce::jlimit(6.0f, juce::jmax(6.0f, h - 6.0f), static_cast<float>(dropIndicatorY_));
    const juce::Colour accent = dropIsNoOp_ ? juce::Colour(0xff94a3b8) : theme_.getAccent();

    // 1. Glow-Band
    g.setColour(accent.withAlpha(0.24f));
    g.fillRect(0.0f, y - 5.0f, w, 10.0f);

    // 2. Akzentbalken
    g.setColour(accent);
    g.fillRect(0.0f, y - 1.5f, w, 3.0f);

    // 3. Heller Kern
    g.setColour(juce::Colour(0xfff8fafc).withAlpha(dropIsNoOp_ ? 0.55f : 0.92f));
    g.fillRect(0.0f, y - 0.5f, w, 1.0f);

    // 4. Runder Pfeil-Marker links
    const float circleSz = 16.0f;
    const float cx = 12.0f;
    g.setColour(accent);
    g.fillEllipse(cx - circleSz * 0.5f, y - circleSz * 0.5f, circleSz, circleSz);
    juce::Path arrow;
    arrow.addTriangle(cx - 2.5f, y - 4.0f, cx - 2.5f, y + 4.0f, cx + 4.0f, y);
    g.setColour(juce::Colour(0xff0f172a));
    g.fillPath(arrow);

    // 5. Live-Zielpositions-Pill rechts
    juce::String pillText;
    if (dropIsInternal_)
    {
        if (dropIsNoOp_)
            pillText = "Aktuelle Position";
        else if (dropDragCount_ > 1)
            pillText = juce::String(dropDragCount_) + u8(" Tracks \xe2\x86\x92 Pos. #") + juce::String(dropDisplayDestIndex_ + 1);
        else
            pillText = u8("\xe2\x86\x92 Pos. #") + juce::String(dropDisplayDestIndex_ + 1);
    }
    else
    {
        pillText = u8("+ Einf\xc3\xbcgen bei Pos. #") + juce::String(dropInsertIndex_ + 1);
    }

    const juce::Font pillFont(juce::FontOptions(11.0f, juce::Font::bold));
    const int textW = static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(pillFont, pillText)));
    const float pillW = static_cast<float>(textW + 16);
    const float pillH = 20.0f;
    const float pillX = juce::jmax(28.0f, w - pillW - 10.0f);
    const float pillY = juce::jlimit(2.0f, juce::jmax(2.0f, h - pillH - 2.0f), y - pillH * 0.5f);

    g.setColour(juce::Colour(0xf00f172a));
    g.fillRoundedRectangle(pillX, pillY, pillW, pillH, 10.0f);
    g.setColour(accent);
    g.drawRoundedRectangle(pillX, pillY, pillW, pillH, 10.0f, 1.3f);
    g.setColour(juce::Colour(0xfff8fafc));
    g.setFont(pillFont);
    g.drawText(pillText, static_cast<int>(pillX), static_cast<int>(pillY),
               static_cast<int>(pillW), static_cast<int>(pillH), juce::Justification::centred);
}

bool PlaylistComponent::keyPressed(const juce::KeyPress& key)
{
    return handleShortcutKey(key);
}

bool PlaylistComponent::handleShortcutKey(const juce::KeyPress& key)
{
    if (key.getModifiers().isAltDown())
    {
        if (key.isKeyCode(juce::KeyPress::upKey))   { if (onMoveUp) onMoveUp(); return true; }
        if (key.isKeyCode(juce::KeyPress::downKey)) { if (onMoveDown) onMoveDown(); return true; }
        if (key.isKeyCode(juce::KeyPress::homeKey)) { if (onMoveTop) onMoveTop(); return true; }
        if (key.isKeyCode(juce::KeyPress::endKey))  { if (onMoveBottom) onMoveBottom(); return true; }
    }
    if (key.isKeyCode(juce::KeyPress::deleteKey) || key.isKeyCode(juce::KeyPress::backspaceKey))
    {
        if (onRemoveSelected) onRemoveSelected();
        return true;
    }
    return false;
}

int PlaylistComponent::getNumRows()
{
    return model_.size();
}

void PlaylistComponent::paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected)
{
    juce::ignoreUnused(rowNumber, g, width, height, rowIsSelected);
}

juce::Component* PlaylistComponent::refreshComponentForRow(int rowNumber,
                                                             bool isRowSelected,
                                                             juce::Component* existingComponentToUpdate)
{
    if (rowNumber < 0 || rowNumber >= model_.size())
    {
        delete existingComponentToUpdate;
        return nullptr;
    }

    auto* rowComp = dynamic_cast<RowComponent*>(existingComponentToUpdate);
    if (rowComp == nullptr)
    {
        delete existingComponentToUpdate;
        rowComp = new RowComponent(*this);
    }
    rowComp->update(rowNumber, isRowSelected);
    return rowComp;
}

void PlaylistComponent::listBoxItemDoubleClicked(int row, const juce::MouseEvent&)
{
    if (onTrackDoubleClicked)
        onTrackDoubleClicked(row);
}

void PlaylistComponent::beginInternalDrag(juce::Component* sourceComp, int rowIndex)
{
    auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this);
    if (container == nullptr)
        return;

    auto selected = getSelectedIndices();
    if (selected.empty() || std::find(selected.begin(), selected.end(), rowIndex) == selected.end())
    {
        listBox_.selectRow(rowIndex, false, true);
        selected = { rowIndex };
    }

    draggingRows_.clear();
    juce::Array<juce::var> idxArr;
    for (int idx : selected)
    {
        draggingRows_.insert(idx);
        idxArr.add(idx);
    }
    activeInternalDragIndices_ = selected;
    listBox_.repaint();

    const juce::String desc = juce::String(kInternalDragPrefix) + juce::JSON::toString(juce::var(idxArr), true);

    // Kompaktes Drag-Preview-Image
    const juce::String label = (selected.size() > 1)
        ? (juce::String(static_cast<int>(selected.size())) + " Tracks verschieben")
        : (model_.get(rowIndex) != nullptr ? model_.get(rowIndex)->getDisplayTitle() : juce::String("Track"));
    const juce::Font font(juce::FontOptions(12.0f, juce::Font::bold));
    const int imgW = juce::jlimit(120, 320, static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(font, label))) + 28);
    const int imgH = 26;
    juce::Image img(juce::Image::ARGB, imgW, imgH, true);
    {
        juce::Graphics g(img);
        g.setColour(juce::Colour(0xe60f172a));
        g.fillRoundedRectangle(0.5f, 0.5f, static_cast<float>(imgW - 1), static_cast<float>(imgH - 1), 6.0f);
        g.setColour(theme_.getAccent());
        g.drawRoundedRectangle(0.5f, 0.5f, static_cast<float>(imgW - 1), static_cast<float>(imgH - 1), 6.0f, 1.5f);
        g.setColour(juce::Colour(0xfff8fafc));
        g.setFont(font);
        g.drawText(label, 12, 0, imgW - 24, imgH, juce::Justification::centredLeft, true);
    }

    startTimerHz(30);
    container->startDragging(desc, sourceComp, juce::ScaledImage(img), true);
}

void PlaylistComponent::showContextMenu(int rowIndex, juce::Point<int> screenPos)
{
    const auto selected = getSelectedIndices();
    const bool hasSelection = !selected.empty();
    const bool singleOrLead = (rowIndex >= 0 && rowIndex < model_.size());

    juce::PopupMenu menu;
    menu.addItem(1, "Jetzt abspielen", singleOrLead);
    menu.addItem(2, "Mit Crossfade abspielen", singleOrLead);
    menu.addItem(3, u8("Als N\xc3\xa4" "chstes einreihen"), hasSelection);
    menu.addSeparator();
    menu.addItem(4, u8("Nach oben  (Alt+\xe2\x86\x91)"), hasSelection);
    menu.addItem(5, u8("Nach unten  (Alt+\xe2\x86\x93)"), hasSelection);
    menu.addItem(6, "An den Anfang  (Alt+Pos1)", hasSelection);
    menu.addItem(7, "Ans Ende  (Alt+Ende)", hasSelection);
    menu.addSeparator();
    menu.addItem(8, u8("Start-/Cue-Punkt zur\xc3\xbc" "cksetzen"), hasSelection);
    menu.addItem(9, "Aus Playlist entfernen  (Entf)", hasSelection);

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screenPos.x, screenPos.y, 1, 1 }),
        [this, rowIndex](int choice)
        {
            switch (choice)
            {
                case 1: if (onTrackDoubleClicked) onTrackDoubleClicked(rowIndex); break;
                case 2: if (onPlayCrossfade) onPlayCrossfade(rowIndex); break;
                case 3: if (onQueueNext) onQueueNext(); break;
                case 4: if (onMoveUp) onMoveUp(); break;
                case 5: if (onMoveDown) onMoveDown(); break;
                case 6: if (onMoveTop) onMoveTop(); break;
                case 7: if (onMoveBottom) onMoveBottom(); break;
                case 8: if (onResetCue) onResetCue(); break;
                case 9: if (onRemoveSelected) onRemoveSelected(); break;
                default: break;
            }
        });
}

void PlaylistComponent::computeDropTarget(juce::Point<int> localPos,
                                          bool isInternal,
                                          const std::vector<int>& draggedIndices)
{
    const int n = model_.size();
    const int viewY = (listBox_.getViewport() != nullptr) ? listBox_.getViewport()->getViewPositionY() : 0;
    const int contentY = viewY + localPos.y;
    const int rawIdx = (n == 0) ? 0 : static_cast<int>(std::floor(static_cast<double>(contentY) / kRowHeight + 0.5));
    const int clampedInsert = juce::jlimit(0, n, rawIdx);

    dropActive_ = true;
    dropIsInternal_ = isInternal;
    dropInsertIndex_ = clampedInsert;
    dropIndicatorY_ = clampedInsert * kRowHeight - viewY;
    dropDragCount_ = static_cast<int>(draggedIndices.size());
    dropIsNoOp_ = false;
    dropDisplayDestIndex_ = clampedInsert;
    lastDragPos_ = localPos;

    if (isInternal && !draggedIndices.empty())
    {
        std::vector<int> sorted = draggedIndices;
        std::sort(sorted.begin(), sorted.end());
        int removedBefore = 0;
        for (int idx : sorted)
        {
            if (idx < clampedInsert)
                ++removedBefore;
        }
        const int destIndex = clampedInsert - removedBefore;
        dropDisplayDestIndex_ = destIndex;

        bool same = true;
        for (size_t i = 0; i < sorted.size(); ++i)
        {
            if (sorted[i] != destIndex + static_cast<int>(i))
            {
                same = false;
                break;
            }
        }
        dropIsNoOp_ = same;
    }

    repaint();
}

void PlaylistComponent::hideDropIndicator()
{
    if (dropActive_)
    {
        dropActive_ = false;
        repaint();
    }
}

void PlaylistComponent::updateAutoScrollState()
{
    if (dropActive_)
    {
        if (!isTimerRunning())
            startTimerHz(30);
    }
    else if (draggingRows_.empty())
    {
        stopTimer();
    }
}

void PlaylistComponent::timerCallback()
{
    // Sicherheits-Aufräumen, falls der User den internen Drag mit Esc / außerhalb abbricht
    if (!draggingRows_.empty())
    {
        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this))
        {
            if (!container->isDragAndDropActive())
            {
                clearDraggingState();
                stopTimer();
                return;
            }
        }
    }

    if (!dropActive_)
    {
        if (draggingRows_.empty())
            stopTimer();
        return;
    }

    auto* vp = listBox_.getViewport();
    if (vp == nullptr)
        return;

    const int h = listBox_.getHeight();
    const int margin = 28;
    int deltaY = 0;
    if (lastDragPos_.y < margin)
        deltaY = -juce::jlimit(6, 18, (margin - lastDragPos_.y) / 2 + 6);
    else if (lastDragPos_.y > h - margin)
        deltaY = juce::jlimit(6, 18, (lastDragPos_.y - (h - margin)) / 2 + 6);

    if (deltaY != 0)
    {
        const int maxY = juce::jmax(0, model_.size() * kRowHeight - vp->getViewHeight());
        const int nextY = juce::jlimit(0, maxY, vp->getViewPositionY() + deltaY);
        if (nextY != vp->getViewPositionY())
        {
            vp->setViewPosition(vp->getViewPositionX(), nextY);
            computeDropTarget(lastDragPos_, dropIsInternal_, activeInternalDragIndices_);
        }
    }
}

bool PlaylistComponent::parseInternalDragRows(const juce::var& desc, std::vector<int>& outIndices)
{
    outIndices.clear();
    const juce::String s = desc.toString();
    const juce::String prefix(kInternalDragPrefix);
    if (!s.startsWith(prefix))
        return false;
    const auto parsed = juce::JSON::parse(s.substring(prefix.length()));
    if (const auto* arr = parsed.getArray())
    {
        for (const auto& v : *arr)
            outIndices.push_back(static_cast<int>(v));
    }
    return !outIndices.empty();
}

bool PlaylistComponent::parseBrowserDragFiles(const juce::var& desc, juce::Array<juce::File>& outFiles)
{
    outFiles.clear();
    const juce::String s = desc.toString();
    const juce::String prefix(kBrowserDragPrefix);
    if (!s.startsWith(prefix))
        return false;
    const auto parsed = juce::JSON::parse(s.substring(prefix.length()));
    if (const auto* arr = parsed.getArray())
    {
        for (const auto& v : *arr)
        {
            const juce::String p = v.toString();
            if (p.isNotEmpty())
                outFiles.add(juce::File(p));
        }
    }
    return !outFiles.isEmpty();
}

bool PlaylistComponent::isInterestedInDragSource(const SourceDetails& dragSourceDetails)
{
    const juce::String s = dragSourceDetails.description.toString();
    return s.startsWith(kInternalDragPrefix) || s.startsWith(kBrowserDragPrefix);
}

void PlaylistComponent::itemDragEnter(const SourceDetails& dragSourceDetails)
{
    itemDragMove(dragSourceDetails);
}

void PlaylistComponent::itemDragMove(const SourceDetails& dragSourceDetails)
{
    std::vector<int> indices;
    const bool isInternal = parseInternalDragRows(dragSourceDetails.description, indices);
    if (isInternal)
        activeInternalDragIndices_ = indices;
    else
        activeInternalDragIndices_.clear();

    computeDropTarget(dragSourceDetails.localPosition, isInternal, indices);
    updateAutoScrollState();
}

void PlaylistComponent::itemDragExit(const SourceDetails&)
{
    hideDropIndicator();
    updateAutoScrollState();
}

void PlaylistComponent::itemDropped(const SourceDetails& dragSourceDetails)
{
    const int insertIdx = dropInsertIndex_;
    std::vector<int> indices;
    juce::Array<juce::File> files;

    if (parseInternalDragRows(dragSourceDetails.description, indices))
    {
        clearDraggingState();
        if (onInternalReorder)
            onInternalReorder(indices, insertIdx);
    }
    else if (parseBrowserDragFiles(dragSourceDetails.description, files))
    {
        clearDraggingState();
        if (onFilesDroppedAt)
            onFilesDroppedAt(files, insertIdx);
    }
    else
    {
        clearDraggingState();
    }
    stopTimer();
}

bool PlaylistComponent::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& p : files)
    {
        const juce::File f(p);
        if (f.isDirectory() || PlaylistModel::isSupportedAudioFile(f) || PlaylistModel::isSupportedPlaylistFile(f))
            return true;
    }
    return false;
}

void PlaylistComponent::fileDragEnter(const juce::StringArray& files, int x, int y)
{
    fileDragMove(files, x, y);
}

void PlaylistComponent::fileDragMove(const juce::StringArray&, int x, int y)
{
    activeInternalDragIndices_.clear();
    computeDropTarget({ x, y }, false, {});
    updateAutoScrollState();
}

void PlaylistComponent::fileDragExit(const juce::StringArray&)
{
    hideDropIndicator();
    updateAutoScrollState();
}

void PlaylistComponent::filesDropped(const juce::StringArray& files, int x, int y)
{
    activeInternalDragIndices_.clear();
    computeDropTarget({ x, y }, false, {});
    const int insertIdx = dropInsertIndex_;
    hideDropIndicator();
    stopTimer();

    juce::Array<juce::File> fileArr;
    for (const auto& p : files)
        fileArr.add(juce::File(p));
    if (onFilesDroppedAt && !fileArr.isEmpty())
        onFilesDroppedAt(fileArr, insertIdx);
}

} // namespace wavedeck
