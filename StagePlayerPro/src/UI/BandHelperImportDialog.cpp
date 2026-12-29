#include "BandHelperImportDialog.h"
#include <algorithm>

namespace stage
{

namespace
{

juce::String matchSourceLabel(BandHelperMatchSource src)
{
    switch (src)
    {
        case BandHelperMatchSource::OscPreset:      return "OSC";
        case BandHelperMatchSource::ExactName:      return "Name";
        case BandHelperMatchSource::NormalizedName: return utf8("Ähnlich");
        case BandHelperMatchSource::Unmatched:      break;
    }
    return "FEHLT";
}

juce::String formatIsoDateShort(const juce::String& dateTime)
{
    const juce::String t = dateTime.trim();
    if (t.length() >= 10 && t[4] == '-' && t[7] == '-')
        return t.substring(0, 10);
    return t;
}

} // namespace

// =============================================================================
// Linke Liste: BandHelper-Setlisten mit Checkbox & Match-Status
// =============================================================================
class BandHelperImportContent::SetlistListBox : public juce::ListBox,
                                                public juce::ListBoxModel
{
public:
    explicit SetlistListBox(BandHelperImportContent& o)
        : juce::ListBox("BandHelperSetlists", nullptr), owner(o)
    {
        setModel(this);
        setRowHeight(42);
        setColour(juce::ListBox::backgroundColourId, StageColours::bgMain);
        setColour(juce::ListBox::outlineColourId, StageColours::border);
        setOutlineThickness(1);
    }

    int getNumRows() override
    {
        return static_cast<int>(owner.filteredIndices.size());
    }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool rowIsSelected) override
    {
        if (row < 0 || static_cast<size_t>(row) >= owner.filteredIndices.size())
            return;

        const size_t slIdx = owner.filteredIndices[static_cast<size_t>(row)];
        const auto& sl = owner.parsed.setlists[slIdx];
        const bool isChecked = owner.checkedFlags[slIdx];
        const bool isPreviewed = owner.hasPreviewSetlist && owner.previewSetlistIndex == slIdx;

        auto b = juce::Rectangle<float>(3.0f, 2.0f, static_cast<float>(width - 6), static_cast<float>(height - 4));
        if (isPreviewed || rowIsSelected)
        {
            g.setColour(StageColours::accentCyan.withAlpha(0.18f));
            g.fillRoundedRectangle(b, 5.0f);
            g.setColour(StageColours::accentCyan.withAlpha(0.85f));
            g.drawRoundedRectangle(b, 5.0f, 1.2f);
        }
        else if ((row % 2) == 1)
        {
            g.setColour(StageColours::bgPanel.withAlpha(0.55f));
            g.fillRoundedRectangle(b, 4.5f);
        }
        else
        {
            g.setColour(StageColours::bgCard.withAlpha(0.32f));
            g.fillRoundedRectangle(b, 4.5f);
        }

        // Checkbox links
        const auto cbRect = juce::Rectangle<float>(12.0f, (static_cast<float>(height) - 16.0f) * 0.5f, 16.0f, 16.0f);
        g.setColour(isChecked ? StageColours::startGreen.darker(0.15f) : StageColours::bgMain);
        g.fillRoundedRectangle(cbRect, 3.5f);
        g.setColour(isChecked ? StageColours::startGreen : StageColours::border);
        g.drawRoundedRectangle(cbRect, 3.5f, 1.3f);
        if (isChecked)
        {
            g.setColour(juce::Colours::white);
            juce::Path check;
            check.startNewSubPath(cbRect.getX() + 3.5f, cbRect.getCentreY() + 0.5f);
            check.lineTo(cbRect.getCentreX() - 0.8f, cbRect.getBottom() - 4.0f);
            check.lineTo(cbRect.getRight() - 3.2f, cbRect.getY() + 4.0f);
            g.strokePath(check, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        auto inner = juce::Rectangle<int>(36, 3, width - 46, height - 6);

        // Rechte Match-Badge
        const juce::String matchText = juce::String(sl.matchedSongs) + " / " + juce::String(sl.totalSongs) + " Songs";
        juce::Colour badgeCol = StageColours::stopRed;
        if (sl.totalSongs > 0 && sl.matchedSongs == sl.totalSongs)
            badgeCol = StageColours::startGreen;
        else if (sl.matchedSongs > 0)
            badgeCol = StageColours::warningAmber;
        else if (sl.totalSongs == 0)
            badgeCol = StageColours::textMuted;

        auto rightArea = inner.removeFromRight(92);
        auto badgeRect = rightArea.withSizeKeepingCentre(88, 19).toFloat();
        g.setColour(badgeCol.withAlpha(0.18f));
        g.fillRoundedRectangle(badgeRect, 4.0f);
        g.setColour(badgeCol);
        g.setFont(juce::Font(juce::FontOptions(10.8f).withStyle("Bold")));
        g.drawText(matchText, badgeRect, juce::Justification::centred, false);

        inner.removeFromRight(6);

        // Titelzeile + Datum / Runden
        auto topLine = inner.removeFromTop(19);
        auto bottomLine = inner;

        const juce::String titleText = (sl.favorite ? utf8("★ ") : juce::String()) + sl.name;
        g.setColour(sl.favorite ? StageColours::warningAmber.brighter(0.25f) : StageColours::textPrimary);
        g.setFont(juce::Font(juce::FontOptions(13.2f).withStyle(isChecked ? "Bold" : "Regular")));
        g.drawText(titleText, topLine, juce::Justification::centredLeft, true);

        juce::String meta;
        const juce::String dateStr = formatIsoDateShort(sl.dateUpdated);
        if (dateStr.isNotEmpty())
            meta << dateStr;
        if (sl.setBreakCount > 0)
        {
            if (meta.isNotEmpty())
                meta << utf8(" · ");
            meta << juce::String(sl.setBreakCount) << (sl.setBreakCount == 1 ? " Set" : " Sets");
        }
        if (meta.isEmpty())
            meta = utf8("BandHelper-Setlist");

        g.setColour(StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(10.8f)));
        g.drawText(meta, bottomLine, juce::Justification::centredLeft, true);
    }

    void listBoxItemClicked(int row, const juce::MouseEvent& e) override
    {
        if (row < 0 || static_cast<size_t>(row) >= owner.filteredIndices.size())
            return;

        const size_t slIdx = owner.filteredIndices[static_cast<size_t>(row)];
        owner.setActivePreviewSetlist(slIdx);
        if (e.x <= 34)
            owner.toggleSetlistChecked(slIdx);
    }

    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override
    {
        if (row < 0 || static_cast<size_t>(row) >= owner.filteredIndices.size())
            return;
        owner.toggleSetlistChecked(owner.filteredIndices[static_cast<size_t>(row)]);
    }

    void selectedRowsChanged(int newSelectedRow) override
    {
        if (newSelectedRow >= 0 && static_cast<size_t>(newSelectedRow) < owner.filteredIndices.size())
            owner.setActivePreviewSetlist(owner.filteredIndices[static_cast<size_t>(newSelectedRow)]);
    }

private:
    BandHelperImportContent& owner;
};

// =============================================================================
// Rechte Liste: Live-Vorschau der ausgewählten Setlist
// =============================================================================
class BandHelperImportContent::PreviewListBox : public juce::ListBox,
                                                public juce::ListBoxModel
{
public:
    explicit PreviewListBox(BandHelperImportContent& o)
        : juce::ListBox("BandHelperPreview", nullptr), owner(o)
    {
        setModel(this);
        setRowHeight(30);
        setColour(juce::ListBox::backgroundColourId, StageColours::bgMain);
        setColour(juce::ListBox::outlineColourId, StageColours::border);
        setOutlineThickness(1);
    }

    int getNumRows() override
    {
        return static_cast<int>(owner.previewRows.size());
    }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool) override
    {
        if (row < 0 || static_cast<size_t>(row) >= owner.previewRows.size())
            return;

        const auto& pr = owner.previewRows[static_cast<size_t>(row)];
        auto b = juce::Rectangle<float>(3.0f, 1.5f, static_cast<float>(width - 6), static_cast<float>(height - 3));

        if (pr.isRoundMarker)
        {
            g.setColour(StageColours::warningAmber.withAlpha(pr.isPause ? 0.14f : 0.22f));
            g.fillRoundedRectangle(b, 4.5f);
            g.setColour(StageColours::warningAmber.withAlpha(pr.isPause ? 0.70f : 0.95f));
            g.drawRoundedRectangle(b, 4.5f, 1.1f);

            g.setColour(StageColours::warningAmber.brighter(0.25f));
            g.setFont(juce::Font(juce::FontOptions(12.0f).withStyle("Bold")));
            g.drawText(utf8("━━  ") + pr.title.toUpperCase() + utf8("  ━━"),
                       b.reduced(10.0f, 0.0f), juce::Justification::centredLeft, true);
            return;
        }

        if ((row % 2) == 1)
        {
            g.setColour(StageColours::bgPanel.withAlpha(0.55f));
            g.fillRoundedRectangle(b, 4.0f);
        }

        auto inner = juce::Rectangle<int>(10, 0, width - 20, height);

        // Status-Symbol & Nummer
        const juce::Colour statusCol = pr.matched ? StageColours::startGreen : StageColours::stopRed.withAlpha(0.90f);
        g.setColour(statusCol);
        g.setFont(juce::Font(juce::FontOptions(12.0f).withStyle("Bold")));
        g.drawText(pr.matched ? utf8("✓") : utf8("✗"), inner.removeFromLeft(18), juce::Justification::centredLeft, false);

        g.setColour(pr.matched ? StageColours::textMuted : StageColours::stopRed.withAlpha(0.65f));
        g.setFont(juce::Font(juce::FontOptions(11.0f)));
        g.drawText(pr.songOrdinal > 0 ? juce::String::formatted("%03d", pr.songOrdinal) : juce::String(),
                   inner.removeFromLeft(34), juce::Justification::centredLeft, false);

        // Match-Typ-Tag rechts
        const juce::String tagText = matchSourceLabel(pr.matchSource);
        juce::Colour tagCol = StageColours::stopRed;
        if (pr.matchSource == BandHelperMatchSource::OscPreset)
            tagCol = StageColours::accentCyan;
        else if (pr.matchSource == BandHelperMatchSource::ExactName)
            tagCol = StageColours::startGreen;
        else if (pr.matchSource == BandHelperMatchSource::NormalizedName)
            tagCol = StageColours::warningAmber;

        auto tagRect = inner.removeFromRight(58).withSizeKeepingCentre(54, 18).toFloat();
        g.setColour(tagCol.withAlpha(0.18f));
        g.fillRoundedRectangle(tagRect, 3.5f);
        g.setColour(tagCol);
        g.setFont(juce::Font(juce::FontOptions(9.8f).withStyle("Bold")));
        g.drawText(tagText, tagRect, juce::Justification::centred, false);

        inner.removeFromRight(8);

        if (pr.matched)
        {
            const bool sameName = pr.title.equalsIgnoreCase(pr.matchedTitle);
            g.setColour(StageColours::textPrimary);
            g.setFont(juce::Font(juce::FontOptions(12.4f)));
            const juce::String text = sameName
                ? pr.matchedTitle
                : (pr.title + utf8("  →  ") + pr.matchedTitle);
            g.drawText(text, inner, juce::Justification::centredLeft, true);
        }
        else
        {
            g.setColour(StageColours::stopRed.brighter(0.20f));
            g.setFont(juce::Font(juce::FontOptions(12.0f)));
            g.drawText(pr.title + utf8("  (nicht in Bibliothek)"),
                       inner, juce::Justification::centredLeft, true);
        }
    }

private:
    BandHelperImportContent& owner;
};

// =============================================================================
// BandHelperImportContent Implementierung
// =============================================================================
BandHelperImportContent::BandHelperImportContent(SongLibraryManager& libraryRef,
                                                 BandHelperParseResult parsedResult,
                                                 std::function<void(const juce::String& statusSummary)> onImportedCallback)
    : library(libraryRef),
      parsed(std::move(parsedResult)),
      onImported(std::move(onImportedCallback))
{
    checkedFlags.assign(parsed.setlists.size(), false);

    // Sinnvolle Vorauswahl: Wenn Favoriten vorhanden -> alle Favoriten; sonst einzelne Setlist direkt markieren
    bool anyFavorite = false;
    for (size_t i = 0; i < parsed.setlists.size(); ++i)
    {
        if (parsed.setlists[i].favorite)
        {
            checkedFlags[i] = true;
            anyFavorite = true;
        }
    }
    if (!anyFavorite && parsed.setlists.size() == 1)
        checkedFlags[0] = true;

    searchBox.setTextToShowWhenEmpty("Setlist suchen...", StageColours::textMuted);
    searchBox.setColour(juce::TextEditor::backgroundColourId, StageColours::bgMain);
    searchBox.setColour(juce::TextEditor::outlineColourId, StageColours::border);
    searchBox.setColour(juce::TextEditor::textColourId, StageColours::textPrimary);
    searchBox.onTextChange = [this]()
    {
        clearSearchBtn.setEnabled(searchBox.getText().isNotEmpty());
        rebuildFilteredSetlists();
        setlistList->updateContent();
        setlistList->repaint();
    };
    addAndMakeVisible(searchBox);

    clearSearchBtn.setTooltip(utf8("Suchbegriff löschen"));
    clearSearchBtn.setEnabled(false);
    clearSearchBtn.onClick = [this]()
    {
        if (searchBox.getText().isNotEmpty())
            searchBox.setText({}, true);
        searchBox.grabKeyboardFocus();
    };
    addAndMakeVisible(clearSearchBtn);

    selectAllBtn.onClick = [this]()
    {
        for (size_t idx : filteredIndices)
            checkedFlags[idx] = true;
        updateSelectionButtons();
        setlistList->repaint();
    };
    addAndMakeVisible(selectAllBtn);

    selectNoneBtn.onClick = [this]()
    {
        std::fill(checkedFlags.begin(), checkedFlags.end(), false);
        updateSelectionButtons();
        setlistList->repaint();
    };
    addAndMakeVisible(selectNoneBtn);

    selectFavBtn.setEnabled(anyFavorite);
    selectFavBtn.onClick = [this]()
    {
        for (size_t i = 0; i < parsed.setlists.size(); ++i)
            checkedFlags[i] = parsed.setlists[i].favorite;
        updateSelectionButtons();
        setlistList->repaint();
    };
    addAndMakeVisible(selectFavBtn);

    setlistList = std::make_unique<SetlistListBox>(*this);
    addAndMakeVisible(*setlistList);

    previewList = std::make_unique<PreviewListBox>(*this);
    addAndMakeVisible(*previewList);

    includeRoundsToggle.setToggleState(true, juce::dontSendNotification);
    includeRoundsToggle.setTooltip(utf8("Importiert BandHelper-Sets (- / Set-Namen) als Runden-Marken"));
    includeRoundsToggle.onClick = [this]()
    {
        const bool roundsOn = includeRoundsToggle.getToggleState();
        includePausesToggle.setEnabled(roundsOn);
        skipEmptyRoundsToggle.setEnabled(roundsOn);
        rebuildPreview();
    };
    addAndMakeVisible(includeRoundsToggle);

    includePausesToggle.setToggleState(false, juce::dontSendNotification);
    includePausesToggle.setTooltip(utf8("Importiert BandHelper-Pausen (~) ebenfalls als Runden-Marke"));
    includePausesToggle.onClick = [this]() { rebuildPreview(); };
    addAndMakeVisible(includePausesToggle);

    skipEmptyRoundsToggle.setToggleState(true, juce::dontSendNotification);
    skipEmptyRoundsToggle.setTooltip(utf8("Lässt Runden weg, die keine gefundenen Songs enthalten"));
    skipEmptyRoundsToggle.onClick = [this]() { rebuildPreview(); };
    addAndMakeVisible(skipEmptyRoundsToggle);

    overwriteByNameToggle.setToggleState(true, juce::dontSendNotification);
    overwriteByNameToggle.setTooltip(utf8("Aktualisiert bestehende Playlists mit gleichem Namen statt Kopien anzulegen"));
    addAndMakeVisible(overwriteByNameToggle);

    cancelBtn.onClick = [this]() { closeDialog(); };
    addAndMakeVisible(cancelBtn);

    importBtn.setColour(juce::TextButton::buttonColourId, StageColours::startGreen.darker(0.25f));
    importBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    importBtn.onClick = [this]() { performImport(); };
    addAndMakeVisible(importBtn);

    rebuildFilteredSetlists();
    setlistList->updateContent();
    if (!filteredIndices.empty())
    {
        previewSetlistIndex = filteredIndices[0];
        hasPreviewSetlist = true;
        setlistList->selectRow(0, false, false);
    }
    setlistList->repaint();

    updateSelectionButtons();
    rebuildPreview();
    setSize(980, 660);
}

BandHelperImportContent::~BandHelperImportContent() = default;

BandHelperImportOptions BandHelperImportContent::currentOptions() const noexcept
{
    BandHelperImportOptions opts;
    opts.includeRounds = includeRoundsToggle.getToggleState();
    opts.includePauses = includePausesToggle.getToggleState();
    opts.skipEmptyRounds = skipEmptyRoundsToggle.getToggleState();
    opts.overwriteExistingByName = overwriteByNameToggle.getToggleState();
    return opts;
}

void BandHelperImportContent::rebuildFilteredSetlists()
{
    filteredIndices.clear();
    const juce::String filter = searchBox.getText().trim().toLowerCase();

    for (size_t i = 0; i < parsed.setlists.size(); ++i)
    {
        const auto& sl = parsed.setlists[i];
        if (filter.isEmpty() || sl.name.toLowerCase().contains(filter))
            filteredIndices.push_back(i);
    }
}

void BandHelperImportContent::setActivePreviewSetlist(size_t setlistIndex)
{
    if (setlistIndex >= parsed.setlists.size())
        return;
    if (hasPreviewSetlist && previewSetlistIndex == setlistIndex)
        return;
    previewSetlistIndex = setlistIndex;
    hasPreviewSetlist = true;
    rebuildPreview();
    setlistList->repaint();
}

void BandHelperImportContent::toggleSetlistChecked(size_t setlistIndex)
{
    if (setlistIndex >= checkedFlags.size())
        return;
    checkedFlags[setlistIndex] = !checkedFlags[setlistIndex];
    updateSelectionButtons();
    setlistList->repaint();
}

void BandHelperImportContent::updateSelectionButtons()
{
    int count = 0;
    for (bool c : checkedFlags)
        if (c)
            ++count;

    importBtn.setButtonText(utf8("Ausgewählte importieren (") + juce::String(count) + ")");
    importBtn.setEnabled(count > 0);
}

void BandHelperImportContent::rebuildPreview()
{
    previewRows.clear();
    previewMatchedCount = 0;
    previewUnmatchedCount = 0;
    previewRoundCount = 0;

    if (!hasPreviewSetlist || previewSetlistIndex >= parsed.setlists.size())
    {
        previewList->updateContent();
        previewList->repaint();
        repaint();
        return;
    }

    const auto& sl = parsed.setlists[previewSetlistIndex];
    const auto opts = currentOptions();

    int totalSetBreaks = 0;
    int totalPauses = 0;
    bool onlySetBreakIsUnnamed = false;
    for (const auto& t : sl.tokens)
    {
        if (t.kind == BandHelperSetlistToken::Kind::SetBreak)
        {
            ++totalSetBreaks;
            onlySetBreakIsUnnamed = t.label.isEmpty();
        }
        else if (t.kind == BandHelperSetlistToken::Kind::Pause)
        {
            ++totalPauses;
        }
    }

    const bool suppressLoneUnnamedLeadSet =
        (totalSetBreaks == 1 && onlySetBreakIsUnnamed && (!opts.includePauses || totalPauses == 0));

    int unnamedRoundIdx = 0;
    int songOrd = 0;

    // Vorschau aufbauen inkl. nicht gefundener Songs, damit der Benutzer genau sieht, was übersprungen wird
    std::vector<PreviewRow> raw;
    raw.reserve(sl.tokens.size());
    for (const auto& t : sl.tokens)
    {
        if (t.kind == BandHelperSetlistToken::Kind::SetBreak)
        {
            if (opts.includeRounds && !suppressLoneUnnamedLeadSet)
            {
                PreviewRow pr;
                pr.isRoundMarker = true;
                pr.title = t.label.isNotEmpty() ? t.label : ("Runde " + juce::String(++unnamedRoundIdx));
                raw.push_back(std::move(pr));
            }
        }
        else if (t.kind == BandHelperSetlistToken::Kind::Pause)
        {
            if (opts.includeRounds && opts.includePauses)
            {
                PreviewRow pr;
                pr.isRoundMarker = true;
                pr.isPause = true;
                pr.title = t.label.isNotEmpty() ? t.label : juce::String("Pause");
                raw.push_back(std::move(pr));
            }
        }
        else if (t.kind == BandHelperSetlistToken::Kind::Song)
        {
            PreviewRow pr;
            pr.isRoundMarker = false;
            pr.title = t.label;
            pr.matchedTitle = t.matchedTitle;
            pr.matchSource = t.matchSource;
            pr.matched = t.matchedFolderName.isNotEmpty();
            if (pr.matched)
            {
                pr.songOrdinal = ++songOrd;
                ++previewMatchedCount;
            }
            else
            {
                ++previewUnmatchedCount;
            }
            raw.push_back(std::move(pr));
        }
    }

    if (opts.skipEmptyRounds && !raw.empty())
    {
        previewRows.reserve(raw.size());
        for (size_t i = 0; i < raw.size(); ++i)
        {
            if (!raw[i].isRoundMarker)
            {
                previewRows.push_back(std::move(raw[i]));
                continue;
            }

            bool hasMatchedSongBeforeNextRound = false;
            for (size_t j = i + 1; j < raw.size(); ++j)
            {
                if (raw[j].isRoundMarker)
                    break;
                if (raw[j].matched)
                {
                    hasMatchedSongBeforeNextRound = true;
                    break;
                }
            }
            if (hasMatchedSongBeforeNextRound)
            {
                ++previewRoundCount;
                previewRows.push_back(std::move(raw[i]));
            }
        }
    }
    else
    {
        for (const auto& r : raw)
            if (r.isRoundMarker)
                ++previewRoundCount;
        previewRows = std::move(raw);
    }

    previewList->updateContent();
    previewList->repaint();
    repaint();
}

void BandHelperImportContent::performImport()
{
    const auto opts = currentOptions();
    int importedSetlists = 0;
    int importedSongs = 0;
    int skippedSongs = 0;
    int firstImportedIndex = -1;

    for (size_t i = 0; i < parsed.setlists.size(); ++i)
    {
        if (!checkedFlags[i])
            continue;

        const auto& sl = parsed.setlists[i];
        PlaylistData pl = BandHelperImporter::buildPlaylistData(sl, opts);
        for (const auto& e : pl.entries)
            if (!e.isRoundMarker)
                ++importedSongs;
        skippedSongs += std::max(0, sl.totalSongs - sl.matchedSongs);

        const int idx = library.upsertPlaylist(std::move(pl), opts.overwriteExistingByName);
        if (firstImportedIndex < 0)
            firstImportedIndex = idx;
        ++importedSetlists;
    }

    if (importedSetlists == 0)
        return;

    if (firstImportedIndex >= 0)
        library.setActivePlaylistIndex(firstImportedIndex);
    library.setPlaylistViewActive(true);

    juce::String summary = "BandHelper-Import: " + juce::String(importedSetlists)
                         + (importedSetlists == 1 ? " Setlist (" : " Setlisten (")
                         + juce::String(importedSongs) + utf8(" Songs) übernommen");
    if (skippedSongs > 0)
        summary += ", " + juce::String(skippedSongs) + " nicht gefunden";
    summary += ".";

    if (onImported)
        onImported(summary);

    closeDialog();
}

void BandHelperImportContent::closeDialog()
{
    juce::Component::SafePointer<BandHelperImportContent> safeThis(this);
    juce::MessageManager::callAsync([safeThis]()
    {
        if (safeThis == nullptr)
            return;
        if (auto* dw = safeThis->findParentComponentOfClass<juce::DialogWindow>())
            dw->closeButtonPressed();
    });
}

void BandHelperImportContent::resized()
{
    auto area = getLocalBounds().reduced(14, 12);

    headerBounds = area.removeFromTop(40);
    area.removeFromTop(8);

    footerBounds = area.removeFromBottom(68);
    area.removeFromBottom(10);

    const int leftW = static_cast<int>(area.getWidth() * 0.44f);
    leftPaneBounds = area.removeFromLeft(leftW);
    area.removeFromLeft(12);
    rightPaneBounds = area;

    // Linkes Fenster
    auto lInner = leftPaneBounds.reduced(12, 10);
    lInner.removeFromTop(24); // Titel
    auto searchRow = lInner.removeFromTop(26);
    clearSearchBtn.setBounds(searchRow.removeFromRight(26));
    searchRow.removeFromRight(4);
    searchBox.setBounds(searchRow);
    lInner.removeFromTop(6);

    auto quickRow = lInner.removeFromTop(24);
    selectAllBtn.setBounds(quickRow.removeFromLeft(56));
    quickRow.removeFromLeft(4);
    selectNoneBtn.setBounds(quickRow.removeFromLeft(62));
    quickRow.removeFromLeft(4);
    selectFavBtn.setBounds(quickRow.removeFromLeft(102));
    lInner.removeFromTop(6);
    setlistList->setBounds(lInner);

    // Rechtes Fenster
    auto rInner = rightPaneBounds.reduced(12, 10);
    rInner.removeFromTop(24); // Titel
    rInner.removeFromTop(18); // Untertitel / Match-Zusammenfassung
    rInner.removeFromTop(6);
    previewList->setBounds(rInner);

    // Footer: Optionen oben, Buttons unten
    auto fInner = footerBounds.reduced(12, 8);
    auto optRow = fInner.removeFromTop(24);
    includeRoundsToggle.setBounds(optRow.removeFromLeft(198));
    optRow.removeFromLeft(8);
    includePausesToggle.setBounds(optRow.removeFromLeft(170));
    optRow.removeFromLeft(8);
    skipEmptyRoundsToggle.setBounds(optRow.removeFromLeft(186));
    optRow.removeFromLeft(8);
    overwriteByNameToggle.setBounds(optRow);

    fInner.removeFromTop(6);
    auto btnRow = fInner.removeFromTop(28);
    importBtn.setBounds(btnRow.removeFromRight(216));
    btnRow.removeFromRight(8);
    cancelBtn.setBounds(btnRow.removeFromRight(104));
}

void BandHelperImportContent::paint(juce::Graphics& g)
{
    g.fillAll(StageColours::bgMain);

    // Header
    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(headerBounds.toFloat(), 8.0f);
    g.setColour(StageColours::border);
    g.drawRoundedRectangle(headerBounds.toFloat().reduced(0.5f), 8.0f, 1.0f);

    auto hInner = headerBounds.reduced(12, 4);
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(14.5f).withStyle("Bold")));
    g.drawText(utf8("BandHelper Setlisten-Import: ") + parsed.sourceName,
               hInner.removeFromTop(18), juce::Justification::centredLeft, true);

    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.5f)));
    g.drawText(juce::String(parsed.setlists.size())
                   + (parsed.setlists.size() == 1 ? " Setlist gefunden" : " Setlisten gefunden")
                   + utf8("  ·  StagePlayer-Bibliothek: ")
                   + juce::String(library.getLibraryItems().size()) + " Songs",
               hInner, juce::Justification::centredLeft, true);

    // Karten
    g.setColour(StageColours::bgPanel);
    g.fillRoundedRectangle(leftPaneBounds.toFloat(), 10.0f);
    g.fillRoundedRectangle(rightPaneBounds.toFloat(), 10.0f);
    g.fillRoundedRectangle(footerBounds.toFloat(), 8.0f);

    g.setColour(StageColours::border);
    g.drawRoundedRectangle(leftPaneBounds.toFloat().reduced(0.5f), 10.0f, 1.2f);
    g.drawRoundedRectangle(rightPaneBounds.toFloat().reduced(0.5f), 10.0f, 1.2f);
    g.drawRoundedRectangle(footerBounds.toFloat().reduced(0.5f), 8.0f, 1.0f);

    // Linke Überschrift
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(13.5f).withStyle("Bold")));
    g.drawText(utf8("1. SETLISTEN AUSWÄHLEN (") + juce::String(filteredIndices.size()) + ")",
               leftPaneBounds.reduced(12, 10).removeFromTop(20),
               juce::Justification::centredLeft, false);

    // Rechte Überschrift & Zusammenfassung
    auto rHeader = rightPaneBounds.reduced(12, 10);
    const juce::String previewTitle = hasPreviewSetlist
        ? ("2. VORSCHAU: " + parsed.setlists[previewSetlistIndex].name)
        : juce::String("2. VORSCHAU");
    g.drawText(previewTitle, rHeader.removeFromTop(20), juce::Justification::centredLeft, true);

    juce::String sub;
    if (hasPreviewSetlist)
    {
        sub = juce::String(previewMatchedCount) + " gefunden"
            + utf8("  ·  ") + juce::String(previewUnmatchedCount) + " nicht gefunden"
            + utf8("  ·  ") + juce::String(previewRoundCount) + " Runden";
    }
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.3f)));
    g.drawText(sub, rHeader.removeFromTop(18), juce::Justification::centredLeft, true);
}

void BandHelperImportDialog::show(juce::Component* parentComponent,
                                  SongLibraryManager& library,
                                  BandHelperParseResult parsedResult,
                                  std::function<void(const juce::String& statusSummary)> onImported)
{
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(new BandHelperImportContent(library, std::move(parsedResult), std::move(onImported)));
    opts.dialogTitle = utf8("BandHelper Setlisten importieren");
    opts.dialogBackgroundColour = StageColours::bgMain;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;
    opts.componentToCentreAround = parentComponent;

    if (auto* window = opts.launchAsync())
        window->setResizeLimits(820, 520, 1800, 1200);
}

} // namespace stage
