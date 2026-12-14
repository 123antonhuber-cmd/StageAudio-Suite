#include "ShowCheckDialog.h"
#include <algorithm>

namespace stage
{

namespace
{

juce::Colour severityColour(CheckSeverity sev)
{
    switch (sev)
    {
        case CheckSeverity::Ok:      return StageColours::startGreen;
        case CheckSeverity::Warning: return StageColours::warningAmber;
        case CheckSeverity::Error:   return StageColours::stopRed;
    }
    return StageColours::textMuted;
}

juce::String severityShortLabel(CheckSeverity sev)
{
    switch (sev)
    {
        case CheckSeverity::Ok:      return "OK";
        case CheckSeverity::Warning: return "WARN";
        case CheckSeverity::Error:   return "FEHLER";
    }
    return "-";
}

juce::String formatDurationMinSec(double seconds)
{
    if (seconds <= 0.0)
        return "0:00";
    const int totalSec = static_cast<int>(std::round(seconds));
    return juce::String(totalSec / 60) + ":" + juce::String(totalSec % 60).paddedLeft('0', 2);
}

juce::String formatChannelLabel(int firstPhysCh, bool isStereo)
{
    if (firstPhysCh < 0)
        return utf8("Kein Ausgang");
    const int ch1 = firstPhysCh + 1;
    if (isStereo)
        return "Out " + juce::String(ch1) + "/" + juce::String(ch1 + 1) + " (Stereo)";
    return "Out " + juce::String(ch1) + " (Mono)";
}

} // namespace

// ============================================================================
// Hilfskomponenten für Spurenerwartungs-Checkboxes (Tab 1 rechts)
// ============================================================================

class ShowCheckContent::TrackExpectationRow : public juce::Component
{
public:
    TrackExpectationRow(const TrackCheckStatus& st,
                        std::function<void(bool expected)> onToggleCallback)
        : status(st),
          onToggle(std::move(onToggleCallback))
    {
        expectedCheck.setButtonText(st.displayName + (st.isMidi ? "  [MIDI]" : "  [Audio]"));
        expectedCheck.setToggleState(st.expected, juce::dontSendNotification);
        expectedCheck.setColour(juce::ToggleButton::textColourId, StageColours::textPrimary);
        expectedCheck.onClick = [this]()
        {
            if (onToggle)
                onToggle(expectedCheck.getToggleState());
        };
        addAndMakeVisible(expectedCheck);
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(StageColours::bgMain.withAlpha(0.75f));
        g.fillRoundedRectangle(b, 5.0f);
        g.setColour(StageColours::border.withAlpha(0.65f));
        g.drawRoundedRectangle(b, 5.0f, 1.0f);

        auto rightArea = getLocalBounds().reduced(8, 2);
        rightArea.removeFromLeft(190);

        juce::String rightText;
        juce::Colour rightColour = StageColours::textMuted;

        if (status.foundOnDisk)
        {
            if (status.readable)
            {
                rightColour = status.expected ? StageColours::startGreen : StageColours::warningAmber;
                rightText = status.fileName;
                if (status.durationSeconds > 0.0)
                    rightText += "  (" + formatDurationMinSec(status.durationSeconds) + ")";
                if (!status.expected)
                    rightText += utf8("  • nicht reg.");
            }
            else
            {
                rightColour = StageColours::stopRed;
                rightText = status.issueText.isNotEmpty() ? status.issueText : utf8("Beschädigt");
            }
        }
        else
        {
            if (status.expected)
            {
                rightColour = StageColours::stopRed;
                rightText = "FEHLT IM ORDNER!";
            }
            else
            {
                rightColour = StageColours::textMuted;
                rightText = "nicht vorhanden";
            }
        }

        g.setColour(rightColour);
        g.setFont(juce::Font(juce::FontOptions(11.6f).withStyle(status.expected && !status.foundOnDisk ? "Bold" : "Plain")));
        g.drawText(rightText, rightArea, juce::Justification::centredRight, true);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced(6, 2);
        expectedCheck.setBounds(r.removeFromLeft(185));
    }

private:
    TrackCheckStatus status;
    juce::ToggleButton expectedCheck;
    std::function<void(bool)> onToggle;
};

class ShowCheckContent::TrackExpectationContainer : public juce::Component
{
public:
    void setRows(std::vector<std::unique_ptr<TrackExpectationRow>> newRows)
    {
        rows = std::move(newRows);
        for (auto& r : rows)
            addAndMakeVisible(*r);
        const int h = std::max(40, static_cast<int>(rows.size()) * 34 + 6);
        setSize(std::max(320, getWidth()), h);
        resized();
        repaint();
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(2, 3);
        for (auto& r : rows)
        {
            r->setBounds(area.removeFromTop(30));
            area.removeFromTop(4);
        }
    }

private:
    std::vector<std::unique_ptr<TrackExpectationRow>> rows;
};

// ============================================================================
// Hilfskomponenten für Bühnentest-Audio-Pilottöne (Tab 2 links)
// ============================================================================

class ShowCheckContent::PilotTrackRow : public juce::Component
{
public:
    PilotTrackRow(int trackIdx,
                  const AudioTrackDefinition& def,
                  int firstPhysOutCh,
                  std::function<void(int)> onToggleCallback)
        : trackIndex(trackIdx),
          trackDef(def),
          firstPhysCh(firstPhysOutCh),
          onToggle(std::move(onToggleCallback))
    {
        toggleBtn.onClick = [this]()
        {
            if (onToggle)
                onToggle(trackIndex);
        };
        addAndMakeVisible(toggleBtn);
        setActiveState(false, false);
    }

    void setPhysicalOutputChannel(int ch)
    {
        if (firstPhysCh != ch)
        {
            firstPhysCh = ch;
            repaint();
        }
    }

    void setActiveState(bool active, bool playbackRunning)
    {
        isActive = active;
        playbackBlocked = playbackRunning;
        toggleBtn.setEnabled(!playbackRunning);
        toggleBtn.setButtonText(active ? "PILOTTON STOP" : "1 kHz Test AN");
        toggleBtn.setColour(juce::TextButton::buttonColourId,
                            active ? StageColours::stopRed.darker(0.15f)
                                   : StageColours::accentCyan.darker(0.45f));
        toggleBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(isActive ? StageColours::startGreen.withAlpha(0.16f) : StageColours::bgMain.withAlpha(0.85f));
        g.fillRoundedRectangle(b, 6.0f);
        g.setColour(isActive ? StageColours::startGreen : StageColours::border);
        g.drawRoundedRectangle(b, 6.0f, isActive ? 1.6f : 1.0f);

        auto r = getLocalBounds().reduced(10, 4);
        r.removeFromRight(126);

        // Status-LED links
        auto led = r.removeFromLeft(16).withSizeKeepingCentre(10, 10).toFloat();
        g.setColour(isActive ? StageColours::startGreen : StageColours::border.brighter(0.2f));
        g.fillEllipse(led);
        r.removeFromLeft(6);

        g.setColour(StageColours::textPrimary);
        g.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
        g.drawText(trackDef.displayName, r.removeFromTop(18), juce::Justification::centredLeft, true);

        g.setColour(isActive ? StageColours::startGreen.brighter(0.2f) : StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(11.4f)));
        g.drawText(formatChannelLabel(firstPhysCh, trackDef.isStereo)
                   + (isActive ? utf8("  •  1 kHz aktiv") : juce::String()),
                   r,
                   juce::Justification::centredLeft,
                   true);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced(8, 6);
        toggleBtn.setBounds(r.removeFromRight(118));
    }

private:
    int trackIndex { -1 };
    AudioTrackDefinition trackDef;
    int firstPhysCh { 0 };
    bool isActive { false };
    bool playbackBlocked { false };
    juce::TextButton toggleBtn;
    std::function<void(int)> onToggle;
};

class ShowCheckContent::PilotTrackContainer : public juce::Component
{
public:
    void setRows(std::vector<std::unique_ptr<PilotTrackRow>> newRows)
    {
        rows = std::move(newRows);
        for (auto& r : rows)
            addAndMakeVisible(*r);
        const int h = std::max(80, static_cast<int>(rows.size()) * 46 + 6);
        setSize(std::max(300, getWidth()), h);
        resized();
        repaint();
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(2, 3);
        for (auto& r : rows)
        {
            r->setBounds(area.removeFromTop(42));
            area.removeFromTop(4);
        }
    }

private:
    std::vector<std::unique_ptr<PilotTrackRow>> rows;
};

// ============================================================================
// ListBox Models
// ============================================================================

void ShowCheckContent::SongReportModel::paintListBoxItem(int rowNumber,
                                                          juce::Graphics& g,
                                                          int width,
                                                          int height,
                                                          bool rowIsSelected)
{
    if (rowNumber < 0 || static_cast<size_t>(rowNumber) >= owner.filteredIndices.size())
        return;

    const auto& report = owner.currentSummary.reports[owner.filteredIndices[static_cast<size_t>(rowNumber)]];
    const auto rowBg = rowIsSelected
        ? StageColours::accentCyan.withAlpha(0.18f)
        : (rowNumber % 2 == 0 ? StageColours::bgPanel : StageColours::bgCard.withAlpha(0.55f));

    g.setColour(rowBg);
    g.fillRect(0, 0, width, height);

    if (rowIsSelected)
    {
        g.setColour(StageColours::accentCyan);
        g.fillRect(0, 0, 3, height);
    }

    g.setColour(StageColours::border.withAlpha(0.55f));
    g.drawLine(0.0f, static_cast<float>(height - 1), static_cast<float>(width), static_cast<float>(height - 1));

    auto area = juce::Rectangle<int>(8, 4, width - 16, height - 8);

    // Status-Pill links
    const auto sevCol = severityColour(report.severity);
    auto badge = area.removeFromLeft(58).withSizeKeepingCentre(54, 22).toFloat();
    g.setColour(sevCol.withAlpha(0.20f));
    g.fillRoundedRectangle(badge, 4.0f);
    g.setColour(sevCol);
    g.drawRoundedRectangle(badge, 4.0f, 1.0f);
    g.setFont(juce::Font(juce::FontOptions(10.5f).withStyle("Bold")));
    g.drawText(severityShortLabel(report.severity), badge, juce::Justification::centred, false);

    area.removeFromLeft(8);

    // Rechte Spalte: Spuren-Zusammenfassung
    auto rightArea = area.removeFromRight(175);
    int audioFound = 0, audioExpected = 0, audioMissing = 0;
    for (const auto& t : report.audioTracks)
    {
        if (t.expected) ++audioExpected;
        if (t.foundOnDisk && t.readable) ++audioFound;
        if (t.expected && !t.foundOnDisk) ++audioMissing;
    }
    int midiFound = 0, midiExpected = 0, midiMissing = 0;
    for (const auto& t : report.midiTracks)
    {
        if (t.expected) ++midiExpected;
        if (t.foundOnDisk && t.readable) ++midiFound;
        if (t.expected && !t.foundOnDisk) ++midiMissing;
    }

    juce::String trackSummary;
    if (report.registeredInDb)
        trackSummary = "A: " + juce::String(audioFound) + "/" + juce::String(audioExpected)
                     + "  |  M: " + juce::String(midiFound) + "/" + juce::String(midiExpected);
    else
        trackSummary = "Gefunden: " + juce::String(audioFound) + "A / " + juce::String(midiFound) + "M";

    if (audioMissing > 0 || midiMissing > 0)
        trackSummary = "Fehlt: " + juce::String(audioMissing + midiMissing) + " Spur(en)";

    g.setColour((audioMissing > 0 || midiMissing > 0 || !report.folderExists) ? StageColours::stopRed : StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.3f).withStyle((audioMissing + midiMissing) > 0 ? "Bold" : "Plain")));
    g.drawText(trackSummary, rightArea, juce::Justification::centredRight, true);

    // Mitte: Songtitel + Ordner + DB/PL Badges
    auto topLine = area.removeFromTop(18);
    juce::String title = report.displayTitle.isNotEmpty() ? report.displayTitle : report.folderName;
    if (report.effectiveSongId > 0)
        title = "#" + juce::String(report.effectiveSongId).paddedLeft('0', 3) + "  " + title;

    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
    g.drawText(title, topLine, juce::Justification::centredLeft, true);

    juce::String subLine = report.folderName;
    subLine += report.registeredInDb ? utf8("  •  [In Show-DB]") : utf8("  •  [Nicht registriert]");
    if (report.inAnyPlaylist)
        subLine += utf8("  •  [Playlist]");
    if (!report.folderExists)
        subLine += utf8("  •  ORDNER FEHLT!");

    g.setColour(!report.folderExists ? StageColours::stopRed : StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    g.drawText(subLine, area, juce::Justification::centredLeft, true);
}

void ShowCheckContent::SongReportModel::selectedRowsChanged(int lastRowSelected)
{
    if (lastRowSelected >= 0 && static_cast<size_t>(lastRowSelected) < owner.filteredIndices.size())
    {
        const size_t idx = owner.filteredIndices[static_cast<size_t>(lastRowSelected)];
        owner.selectedFolderName = owner.currentSummary.reports[idx].folderName;
    }
    else
    {
        owner.selectedFolderName.clear();
    }
    owner.rebuildDetailPanel();
}

void ShowCheckContent::SongReportModel::listBoxItemDoubleClicked(int row, const juce::MouseEvent&)
{
    selectedRowsChanged(row);
}

void ShowCheckContent::MidiLogModel::paintListBoxItem(int rowNumber,
                                                       juce::Graphics& g,
                                                       int width,
                                                       int height,
                                                       bool)
{
    if (rowNumber < 0 || static_cast<size_t>(rowNumber) >= owner.midiLogSnapshot.size())
        return;

    const auto& e = owner.midiLogSnapshot[static_cast<size_t>(rowNumber)];
    g.setColour(rowNumber % 2 == 0 ? StageColours::bgPanel : StageColours::bgCard.withAlpha(0.55f));
    g.fillRect(0, 0, width, height);
    g.setColour(StageColours::border.withAlpha(0.45f));
    g.drawLine(0.0f, static_cast<float>(height - 1), static_cast<float>(width), static_cast<float>(height - 1));

    auto area = juce::Rectangle<int>(8, 2, width - 16, height - 4);
    const juce::Time t(e.timestampMs);
    const juce::String timeStr = t.formatted("%H:%M:%S");

    auto left = area.removeFromLeft(70);
    g.setColour(StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    g.drawText(timeStr, left, juce::Justification::centredLeft, false);

    if (e.dryRunBlocked)
    {
        auto badge = area.removeFromRight(68).withSizeKeepingCentre(64, 18).toFloat();
        g.setColour(StageColours::warningAmber.withAlpha(0.22f));
        g.fillRoundedRectangle(badge, 4.0f);
        g.setColour(StageColours::warningAmber);
        g.setFont(juce::Font(juce::FontOptions(9.8f).withStyle("Bold")));
        g.drawText("DRY-RUN", badge, juce::Justification::centred, false);
        area.removeFromRight(6);
    }

    auto rawArea = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.44f));
    g.setColour(StageColours::accentCyan);
    g.setFont(juce::Font(juce::FontOptions(11.8f).withStyle("Bold")));
    g.drawText(e.rawMessageText, rawArea, juce::Justification::centredLeft, true);

    g.setColour(e.matchedAction ? StageColours::startGreen : StageColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.6f).withStyle(e.matchedAction ? "Bold" : "Plain")));
    g.drawText(e.resolvedActionText + "  (" + e.portName + ")", area, juce::Justification::centredLeft, true);
}

// ============================================================================
// ShowCheckContent
// ============================================================================

ShowCheckContent::ShowCheckContent(SongLibraryManager& libraryRef,
                                   StageEngine& engineRef,
                                   MidiRemoteController& midiRemoteRef,
                                   const std::vector<AudioTrackDefinition>& audioDefsIn,
                                   const std::vector<MidiTrackDefinition>& midiDefsIn,
                                   int initialTabIndex,
                                   std::function<void()> onDataChangedCallback)
    : library(libraryRef),
      engine(engineRef),
      midiRemote(midiRemoteRef),
      audioDefs(audioDefsIn),
      midiDefs(midiDefsIn),
      onDataChanged(std::move(onDataChangedCallback))
{
    tabCheckBtn.onClick = [this]() { setActiveTab(0); };
    tabStageTestBtn.onClick = [this]() { setActiveTab(1); };
    addAndMakeVisible(tabCheckBtn);
    addAndMakeVisible(tabStageTestBtn);

    // --- Tab 1 Widgets ---
    searchBox.setTextToShowWhenEmpty("Song oder Ordner suchen...", StageColours::textMuted);
    searchBox.setColour(juce::TextEditor::backgroundColourId, StageColours::bgMain);
    searchBox.setColour(juce::TextEditor::outlineColourId, StageColours::border);
    searchBox.setColour(juce::TextEditor::textColourId, StageColours::textPrimary);
    searchBox.onTextChange = [this]() { applyFilterAndPopulate(); };
    addAndMakeVisible(searchBox);

    filterAllBtn.onClick = [this]()     { filterMode = FilterMode::All;                 applyFilterAndPopulate(); };
    filterIssuesBtn.onClick = [this]()  { filterMode = FilterMode::IssuesOnly;          applyFilterAndPopulate(); };
    filterMissingBtn.onClick = [this]() { filterMode = FilterMode::MissingExpectedOnly; applyFilterAndPopulate(); };
    filterUnregBtn.onClick = [this]()   { filterMode = FilterMode::UnregisteredOnly;    applyFilterAndPopulate(); };
    addAndMakeVisible(filterAllBtn);
    addAndMakeVisible(filterIssuesBtn);
    addAndMakeVisible(filterMissingBtn);
    addAndMakeVisible(filterUnregBtn);

    registerAllBtn.setColour(juce::TextButton::buttonColourId, StageColours::startGreen.darker(0.35f));
    registerAllBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    registerAllBtn.onClick = [this]()
    {
        ShowIntegrityChecker::registerAllLibrarySongsFromDisk(library, audioDefs, midiDefs);
        notifyDataChanged();
        runIntegrityCheck(true);
    };
    addAndMakeVisible(registerAllBtn);

    rescanBtn.setColour(juce::TextButton::buttonColourId, StageColours::accentCyan.darker(0.40f));
    rescanBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    rescanBtn.onClick = [this]()
    {
        if (library.getRootFolder().isDirectory())
            library.scanRootFolder(library.getRootFolder());
        runIntegrityCheck(true);
    };
    addAndMakeVisible(rescanBtn);

    songListBox.setRowHeight(44);
    songListBox.setColour(juce::ListBox::backgroundColourId, StageColours::bgMain);
    songListBox.setColour(juce::ListBox::outlineColourId, StageColours::border);
    songListBox.setOutlineThickness(1);
    addAndMakeVisible(songListBox);

    detailTitleLabel.setFont(juce::Font(juce::FontOptions(15.0f).withStyle("Bold")));
    detailTitleLabel.setColour(juce::Label::textColourId, StageColours::textPrimary);
    addAndMakeVisible(detailTitleLabel);

    detailMetaLabel.setFont(juce::Font(juce::FontOptions(11.5f)));
    detailMetaLabel.setColour(juce::Label::textColourId, StageColours::textMuted);
    addAndMakeVisible(detailMetaLabel);

    registerSongBtn.setColour(juce::TextButton::buttonColourId, StageColours::startGreen.darker(0.35f));
    registerSongBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    registerSongBtn.onClick = [this]()
    {
        if (selectedFolderName.isNotEmpty()
            && ShowIntegrityChecker::registerSongFromDisk(library, selectedFolderName, audioDefs, midiDefs))
        {
            notifyDataChanged();
            runIntegrityCheck(true);
        }
    };
    addAndMakeVisible(registerSongBtn);

    unregisterSongBtn.setColour(juce::TextButton::textColourOffId, StageColours::stopRed);
    unregisterSongBtn.onClick = [this]()
    {
        if (selectedFolderName.isEmpty())
            return;

        const bool folderExistsOnDisk =
            library.findByFolderName(selectedFolderName) != nullptr
            || (library.getRootFolder().isDirectory()
                && library.getRootFolder().getChildFile(selectedFolderName).isDirectory());

        if (!folderExistsOnDisk)
        {
            library.removeSongCompletely(selectedFolderName);
        }
        else
        {
            auto s = library.getSettingsForSong(selectedFolderName);
            s.registeredInShowDb = false;
            s.expectedAudioTrackIds.clear();
            s.expectedMidiTrackIds.clear();
            library.setSettingsForSong(selectedFolderName, s);
        }

        notifyDataChanged();
        runIntegrityCheck(true);
    };
    addAndMakeVisible(unregisterSongBtn);

    detailTracksContainer = std::make_unique<TrackExpectationContainer>();
    detailTracksViewport = std::make_unique<juce::Viewport>();
    detailTracksViewport->setViewedComponent(detailTracksContainer.get(), false);
    detailTracksViewport->setScrollBarsShown(true, false);
    addAndMakeVisible(*detailTracksViewport);

    detailMessagesBox.setMultiLine(true);
    detailMessagesBox.setReadOnly(true);
    detailMessagesBox.setScrollbarsShown(true);
    detailMessagesBox.setColour(juce::TextEditor::backgroundColourId, StageColours::bgMain);
    detailMessagesBox.setColour(juce::TextEditor::outlineColourId, StageColours::border);
    detailMessagesBox.setColour(juce::TextEditor::textColourId, StageColours::textPrimary);
    detailMessagesBox.setFont(juce::Font(juce::FontOptions(11.8f)));
    addAndMakeVisible(detailMessagesBox);

    // --- Tab 2 Widgets ---
    auto setLevel = [this](float db)
    {
        pilotLevelDb = db;
        const int activeTrack = engine.getActivePilotToneTrackIndex();
        if (activeTrack >= 0)
            engine.startTrackPilotTone(activeTrack, pilotLevelDb);
        refreshPilotToneStates();
    };
    levelMinus24Btn.onClick = [setLevel]() { setLevel(-24.0f); };
    levelMinus18Btn.onClick = [setLevel]() { setLevel(-18.0f); };
    levelMinus12Btn.onClick = [setLevel]() { setLevel(-12.0f); };
    addAndMakeVisible(levelMinus24Btn);
    addAndMakeVisible(levelMinus18Btn);
    addAndMakeVisible(levelMinus12Btn);

    stopAllPilotBtn.setColour(juce::TextButton::buttonColourId, StageColours::stopRed.darker(0.18f));
    stopAllPilotBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    stopAllPilotBtn.onClick = [this]()
    {
        engine.stopTrackPilotTone();
        refreshPilotToneStates();
    };
    addAndMakeVisible(stopAllPilotBtn);

    pilotContainer = std::make_unique<PilotTrackContainer>();
    pilotViewport = std::make_unique<juce::Viewport>();
    pilotViewport->setViewedComponent(pilotContainer.get(), false);
    pilotViewport->setScrollBarsShown(true, false);
    addAndMakeVisible(*pilotViewport);

    dryRunToggle.setColour(juce::ToggleButton::textColourId, StageColours::warningAmber);
    dryRunToggle.onClick = [this]()
    {
        midiRemote.setDryRunMonitorMode(dryRunToggle.getToggleState());
        refreshMidiMonitorState(true);
    };
    addAndMakeVisible(dryRunToggle);

    midiPortsLabel.setFont(juce::Font(juce::FontOptions(11.8f)));
    midiPortsLabel.setColour(juce::Label::textColourId, StageColours::textPrimary);
    addAndMakeVisible(midiPortsLabel);

    rescanMidiBtn.onClick = [this]()
    {
        midiRemote.rescanAndReopenInputs();
        refreshMidiMonitorState(true);
    };
    addAndMakeVisible(rescanMidiBtn);

    clearMidiLogBtn.onClick = [this]()
    {
        midiRemote.clearInputLog();
        refreshMidiMonitorState(true);
    };
    addAndMakeVisible(clearMidiLogBtn);

    midiLogListBox.setRowHeight(28);
    midiLogListBox.setColour(juce::ListBox::backgroundColourId, StageColours::bgMain);
    midiLogListBox.setColour(juce::ListBox::outlineColourId, StageColours::border);
    midiLogListBox.setOutlineThickness(1);
    addAndMakeVisible(midiLogListBox);

    rebuildPilotToneRows();
    runIntegrityCheck(false);
    setActiveTab(juce::jlimit(0, 1, initialTabIndex));
    startTimerHz(12);
    setSize(1020, 680);
}

ShowCheckContent::~ShowCheckContent()
{
    stopTimer();
    engine.stopTrackPilotTone();
    midiRemote.setDryRunMonitorMode(false);
}

void ShowCheckContent::setActiveTab(int tabIdx)
{
    activeTabIndex = juce::jlimit(0, 1, tabIdx);

    const bool isTab0 = (activeTabIndex == 0);
    const bool isTab1 = (activeTabIndex == 1);

    tabCheckBtn.setColour(juce::TextButton::buttonColourId,
                          isTab0 ? StageColours::accentCyan.darker(0.35f) : StageColours::bgCard);
    tabCheckBtn.setColour(juce::TextButton::textColourOffId,
                          isTab0 ? juce::Colours::white : StageColours::textPrimary);
    tabStageTestBtn.setColour(juce::TextButton::buttonColourId,
                              isTab1 ? StageColours::accentCyan.darker(0.35f) : StageColours::bgCard);
    tabStageTestBtn.setColour(juce::TextButton::textColourOffId,
                              isTab1 ? juce::Colours::white : StageColours::textPrimary);

    // Beim Verlassen von Tab 2 Pilotton & Dry-Run sicherheitshalber abschalten;
    // Beim Betreten von Tab 2 Dry-Run standardmäßig sicherheitshalber aktivieren.
    if (isTab1)
    {
        dryRunToggle.setToggleState(true, juce::dontSendNotification);
        midiRemote.setDryRunMonitorMode(true);
        refreshPilotToneStates();
        refreshMidiMonitorState(true);
    }
    else
    {
        engine.stopTrackPilotTone();
        midiRemote.setDryRunMonitorMode(false);
        dryRunToggle.setToggleState(false, juce::dontSendNotification);
    }

    searchBox.setVisible(isTab0);
    filterAllBtn.setVisible(isTab0);
    filterIssuesBtn.setVisible(isTab0);
    filterMissingBtn.setVisible(isTab0);
    filterUnregBtn.setVisible(isTab0);
    registerAllBtn.setVisible(isTab0);
    rescanBtn.setVisible(isTab0);
    songListBox.setVisible(isTab0);
    detailTitleLabel.setVisible(isTab0);
    detailMetaLabel.setVisible(isTab0);
    registerSongBtn.setVisible(isTab0);
    unregisterSongBtn.setVisible(isTab0);
    detailTracksViewport->setVisible(isTab0);
    detailMessagesBox.setVisible(isTab0);

    levelMinus24Btn.setVisible(isTab1);
    levelMinus18Btn.setVisible(isTab1);
    levelMinus12Btn.setVisible(isTab1);
    stopAllPilotBtn.setVisible(isTab1);
    pilotViewport->setVisible(isTab1);
    dryRunToggle.setVisible(isTab1);
    midiPortsLabel.setVisible(isTab1);
    rescanMidiBtn.setVisible(isTab1);
    clearMidiLogBtn.setVisible(isTab1);
    midiLogListBox.setVisible(isTab1);

    resized();
    repaint();
}

void ShowCheckContent::runIntegrityCheck(bool keepSelection)
{
    if (!keepSelection)
        selectedFolderName.clear();

    currentSummary = ShowIntegrityChecker::runCheck(library, audioDefs, midiDefs);
    applyFilterAndPopulate();
    repaint();
}

void ShowCheckContent::applyFilterAndPopulate()
{
    filteredIndices.clear();
    const juce::String query = searchBox.getText().trim().toLowerCase();

    for (size_t i = 0; i < currentSummary.reports.size(); ++i)
    {
        const auto& r = currentSummary.reports[i];
        if (filterMode == FilterMode::IssuesOnly && r.severity == CheckSeverity::Ok)
            continue;
        if (filterMode == FilterMode::UnregisteredOnly && r.registeredInDb)
            continue;
        if (filterMode == FilterMode::MissingExpectedOnly)
        {
            bool anyMissing = !r.folderExists;
            for (const auto& t : r.audioTracks)
                anyMissing = anyMissing || (t.expected && !t.foundOnDisk);
            for (const auto& t : r.midiTracks)
                anyMissing = anyMissing || (t.expected && !t.foundOnDisk);
            if (!anyMissing)
                continue;
        }

        if (query.isNotEmpty())
        {
            if (!r.folderName.toLowerCase().contains(query)
                && !r.displayTitle.toLowerCase().contains(query))
            {
                continue;
            }
        }

        filteredIndices.push_back(i);
    }

    auto markFilter = [](juce::TextButton& btn, bool active)
    {
        btn.setColour(juce::TextButton::buttonColourId,
                      active ? StageColours::accentCyan.darker(0.35f) : StageColours::bgCard);
        btn.setColour(juce::TextButton::textColourOffId,
                      active ? juce::Colours::white : StageColours::textPrimary);
    };
    markFilter(filterAllBtn, filterMode == FilterMode::All);
    markFilter(filterIssuesBtn, filterMode == FilterMode::IssuesOnly);
    markFilter(filterMissingBtn, filterMode == FilterMode::MissingExpectedOnly);
    markFilter(filterUnregBtn, filterMode == FilterMode::UnregisteredOnly);

    songListBox.updateContent();

    int newSelection = -1;
    if (selectedFolderName.isNotEmpty())
    {
        for (size_t row = 0; row < filteredIndices.size(); ++row)
        {
            if (currentSummary.reports[filteredIndices[row]].folderName == selectedFolderName)
            {
                newSelection = static_cast<int>(row);
                break;
            }
        }
    }
    if (newSelection < 0 && !filteredIndices.empty())
    {
        newSelection = 0;
        selectedFolderName = currentSummary.reports[filteredIndices[0]].folderName;
    }

    if (newSelection >= 0)
        songListBox.selectRow(newSelection, false, true);
    else
        selectedFolderName.clear();

    rebuildDetailPanel();
    songListBox.repaint();
}

void ShowCheckContent::rebuildDetailPanel()
{
    const SongCheckReport* selReport = nullptr;
    for (const auto& r : currentSummary.reports)
    {
        if (r.folderName == selectedFolderName)
        {
            selReport = &r;
            break;
        }
    }

    if (selReport == nullptr)
    {
        detailTitleLabel.setText(utf8("Kein Song ausgewählt"), juce::dontSendNotification);
        detailMetaLabel.setText(utf8("Wähle links einen Song aus, um erwartete Spuren festzulegen oder Details zu prüfen."),
                                juce::dontSendNotification);
        registerSongBtn.setEnabled(false);
        unregisterSongBtn.setEnabled(false);
        detailTracksContainer->setRows({});
        detailMessagesBox.setText("");
        return;
    }

    const SongCheckReport report = *selReport;
    detailTitleLabel.setText(report.displayTitle.isNotEmpty() ? report.displayTitle : report.folderName,
                             juce::dontSendNotification);

    juce::String meta = "Ordner: " + report.folderName;
    if (report.effectiveSongId > 0)
        meta += utf8("  •  ID #") + juce::String(report.effectiveSongId);
    meta += report.registeredInDb ? utf8("  •  In Show-DB registriert") : utf8("  •  Noch nicht in Show-DB");
    if (!report.playlistNames.isEmpty())
        meta += utf8("  •  Playlists: ") + report.playlistNames.joinIntoString(", ");
    detailMetaLabel.setText(meta, juce::dontSendNotification);

    registerSongBtn.setEnabled(report.folderExists);
    if (!report.folderExists)
    {
        unregisterSongBtn.setButtonText(utf8("Eintrag löschen"));
        unregisterSongBtn.setEnabled(true);
    }
    else
    {
        unregisterSongBtn.setButtonText(utf8("Aus DB entfernen"));
        unregisterSongBtn.setEnabled(report.registeredInDb);
    }

    std::vector<std::unique_ptr<TrackExpectationRow>> rows;
    for (const auto& t : report.audioTracks)
    {
        const juce::String folder = report.folderName;
        const juce::String trackId = t.trackId;
        rows.push_back(std::make_unique<TrackExpectationRow>(t, [this, folder, trackId](bool expected)
        {
            auto s = library.getSettingsForSong(folder);
            s.registeredInShowDb = true;
            s.setAudioTrackExpected(trackId, expected);
            library.setSettingsForSong(folder, s);
            notifyDataChanged();
            runIntegrityCheck(true);
        }));
    }
    for (const auto& t : report.midiTracks)
    {
        const juce::String folder = report.folderName;
        const juce::String trackId = t.trackId;
        rows.push_back(std::make_unique<TrackExpectationRow>(t, [this, folder, trackId](bool expected)
        {
            auto s = library.getSettingsForSong(folder);
            s.registeredInShowDb = true;
            s.setMidiTrackExpected(trackId, expected);
            library.setSettingsForSong(folder, s);
            notifyDataChanged();
            runIntegrityCheck(true);
        }));
    }

    detailTracksContainer->setRows(std::move(rows));
    detailTracksContainer->setSize(std::max(280, detailTracksViewport->getWidth() - 14),
                                   detailTracksContainer->getHeight());

    if (report.messages.isEmpty())
        detailMessagesBox.setText(utf8("Alle geprüften Kriterien für diesen Song sind in Ordnung."));
    else
        detailMessagesBox.setText(report.messages.joinIntoString("\n"));
}

void ShowCheckContent::rebuildPilotToneRows()
{
    pilotRowPtrs.clear();
    std::vector<std::unique_ptr<PilotTrackRow>> rows;

    const size_t count = std::min(audioDefs.size(), kMaxAudioTrackSlots);
    rows.reserve(count);
    pilotRowPtrs.reserve(count);

    for (size_t i = 0; i < count; ++i)
    {
        const int physCh = engine.getAudioTrackOutputChannel(i);
        auto row = std::make_unique<PilotTrackRow>(
            static_cast<int>(i),
            audioDefs[i],
            physCh,
            [this](int trackIdx)
            {
                if (engine.isPlaying())
                    return;

                if (engine.getActivePilotToneTrackIndex() == trackIdx)
                    engine.stopTrackPilotTone();
                else
                    engine.startTrackPilotTone(trackIdx, pilotLevelDb);

                refreshPilotToneStates();
            });
        pilotRowPtrs.push_back(row.get());
        rows.push_back(std::move(row));
    }

    pilotContainer->setRows(std::move(rows));
    refreshPilotToneStates();
}

void ShowCheckContent::refreshPilotToneStates()
{
    const int activeTrack = engine.getActivePilotToneTrackIndex();
    const bool playing = engine.isPlaying();

    lastObservedPilotTrack = activeTrack;
    lastObservedPlaying = playing;

    for (size_t i = 0; i < pilotRowPtrs.size(); ++i)
    {
        pilotRowPtrs[i]->setPhysicalOutputChannel(engine.getAudioTrackOutputChannel(i));
        pilotRowPtrs[i]->setActiveState(static_cast<int>(i) == activeTrack && !playing, playing);
    }

    auto markLvl = [](juce::TextButton& b, bool active)
    {
        b.setColour(juce::TextButton::buttonColourId,
                    active ? StageColours::accentCyan.darker(0.32f) : StageColours::bgCard);
        b.setColour(juce::TextButton::textColourOffId,
                    active ? juce::Colours::white : StageColours::textPrimary);
    };
    markLvl(levelMinus24Btn, std::abs(pilotLevelDb + 24.0f) < 1.0f);
    markLvl(levelMinus18Btn, std::abs(pilotLevelDb + 18.0f) < 1.0f);
    markLvl(levelMinus12Btn, std::abs(pilotLevelDb + 12.0f) < 1.0f);

    stopAllPilotBtn.setEnabled(activeTrack >= 0);
}

void ShowCheckContent::refreshMidiMonitorState(bool forceRepaint)
{
    const int openCount = midiRemote.getOpenInputCount();
    const auto openNames = midiRemote.getOpenInputNames();

    juce::String portText;
    if (openCount <= 0)
    {
        portText = utf8("Geöffnete MIDI-In Ports: Keine (unter Setup -> MIDI & Learn konfigurieren)");
        midiPortsLabel.setColour(juce::Label::textColourId, StageColours::warningAmber);
    }
    else
    {
        portText = utf8("Aktive MIDI-In Ports (") + juce::String(openCount) + "): " + openNames.joinIntoString(utf8("  •  "));
        midiPortsLabel.setColour(juce::Label::textColourId, StageColours::startGreen);
    }
    midiPortsLabel.setText(portText, juce::dontSendNotification);

    auto log = midiRemote.getRecentInputLog();
    std::reverse(log.begin(), log.end()); // Neueste Einträge oben anzeigen

    const bool changed = forceRepaint
        || log.size() != midiLogSnapshot.size()
        || (!log.empty() && !midiLogSnapshot.empty() && log.front().timestampMs != midiLogSnapshot.front().timestampMs);

    if (changed)
    {
        midiLogSnapshot = std::move(log);
        midiLogListBox.updateContent();
        midiLogListBox.repaint();
    }
}

void ShowCheckContent::timerCallback()
{
    if (activeTabIndex != 1)
        return;

    const int activeTrack = engine.getActivePilotToneTrackIndex();
    const bool playing = engine.isPlaying();
    if (activeTrack != lastObservedPilotTrack || playing != lastObservedPlaying)
        refreshPilotToneStates();

    refreshMidiMonitorState(false);
}

void ShowCheckContent::notifyDataChanged()
{
    if (onDataChanged)
        onDataChanged();
}

void ShowCheckContent::paint(juce::Graphics& g)
{
    g.fillAll(StageColours::bgPanel);

    auto area = getLocalBounds().reduced(14, 12);
    auto topBanner = area.removeFromTop(52);

    // Status-Banner oben
    const auto sevCol = severityColour(currentSummary.overallSeverity);
    g.setColour(StageColours::bgCard);
    g.fillRoundedRectangle(topBanner.toFloat(), 8.0f);
    g.setColour(sevCol.withAlpha(0.75f));
    g.drawRoundedRectangle(topBanner.toFloat(), 8.0f, 1.3f);

    auto badge = topBanner.reduced(10, 10).removeFromLeft(152).toFloat();
    g.setColour(sevCol.withAlpha(0.22f));
    g.fillRoundedRectangle(badge, 6.0f);
    g.setColour(sevCol);
    g.setFont(juce::Font(juce::FontOptions(12.2f).withStyle("Bold")));
    juce::String badgeText = "SHOW-CHECK OK";
    if (currentSummary.overallSeverity == CheckSeverity::Warning)
        badgeText = "WARNUNGEN";
    else if (currentSummary.overallSeverity == CheckSeverity::Error)
        badgeText = "FEHLER GEFUNDEN";
    g.drawText(badgeText, badge, juce::Justification::centred, false);

    auto summaryArea = topBanner.reduced(10, 8).withTrimmedLeft(166);
    const juce::String stats = utf8("Geprüft: ") + juce::String(currentSummary.totalSongsChecked) + utf8(" Songs  •  ")
                             + "In Show-DB: " + juce::String(currentSummary.registeredCount) + utf8("  •  ")
                             + "OK: " + juce::String(currentSummary.okCount) + utf8("  •  ")
                             + "Warnungen: " + juce::String(currentSummary.warningCount) + utf8("  •  ")
                             + "Fehler: " + juce::String(currentSummary.errorCount);
    g.setColour(StageColours::textPrimary);
    g.setFont(juce::Font(juce::FontOptions(13.0f).withStyle("Bold")));
    g.drawText(stats, summaryArea.removeFromTop(20), juce::Justification::centredLeft, true);

    juce::String subNote = utf8("Erwartete Audio- & MIDI-Spuren pro Song prüfen  •  Live-Bühnentest für Audio-Ausgänge & MIDI-In");
    if (!currentSummary.globalMessages.isEmpty())
        subNote = currentSummary.globalMessages.joinIntoString(" | ");
    g.setColour(currentSummary.globalMessages.isEmpty() ? StageColours::textMuted : StageColours::stopRed);
    g.setFont(juce::Font(juce::FontOptions(11.3f)));
    g.drawText(subNote, summaryArea, juce::Justification::centredLeft, true);

    area.removeFromTop(42); // Tab-Leiste

    if (activeTabIndex == 0)
    {
        auto content = area.withTrimmedTop(38);
        auto rightPane = content.withTrimmedLeft(static_cast<int>(content.getWidth() * 0.56f) + 10);
        g.setColour(StageColours::bgCard.withAlpha(0.60f));
        g.fillRoundedRectangle(rightPane.toFloat(), 8.0f);
        g.setColour(StageColours::border);
        g.drawRoundedRectangle(rightPane.toFloat(), 8.0f, 1.0f);

        auto rightHeader = rightPane.reduced(12, 10);
        rightHeader.removeFromTop(78);
        g.setColour(StageColours::accentCyan);
        g.setFont(juce::Font(juce::FontOptions(11.5f).withStyle("Bold")));
        g.drawText(utf8("ERWARTETE SPUREN (SHOW-DB) & DATEI-STATUS"),
                   rightHeader.removeFromTop(18),
                   juce::Justification::centredLeft,
                   false);
    }
    else
    {
        auto content = area;
        auto leftPane = content.removeFromLeft(static_cast<int>(content.getWidth() * 0.47f));
        content.removeFromLeft(12);
        auto rightPane = content;

        g.setColour(StageColours::bgCard.withAlpha(0.65f));
        g.fillRoundedRectangle(leftPane.toFloat(), 8.0f);
        g.fillRoundedRectangle(rightPane.toFloat(), 8.0f);
        g.setColour(StageColours::border);
        g.drawRoundedRectangle(leftPane.toFloat(), 8.0f, 1.0f);
        g.drawRoundedRectangle(rightPane.toFloat(), 8.0f, 1.0f);

        auto lHead = leftPane.reduced(12, 10);
        g.setColour(StageColours::textPrimary);
        g.setFont(juce::Font(juce::FontOptions(14.5f).withStyle("Bold")));
        g.drawText(utf8("Audio-Pilotton (1 kHz Sinus pro Spur)"),
                   lHead.removeFromTop(20),
                   juce::Justification::centredLeft,
                   false);
        g.setColour(engine.isPlaying() ? StageColours::stopRed : StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(11.3f)));
        g.drawText(engine.isPlaying()
                       ? utf8("Playback läuft – Pilotton sicherheitshalber gesperrt!")
                       : utf8("Sendet im Stopp-Zustand direkt an den konfigurierten physischen Audio-Ausgang."),
                   lHead.removeFromTop(18),
                   juce::Justification::centredLeft,
                   true);

        auto rHead = rightPane.reduced(12, 10);
        g.setColour(StageColours::textPrimary);
        g.setFont(juce::Font(juce::FontOptions(14.5f).withStyle("Bold")));
        g.drawText(utf8("MIDI-In Live-Monitor & Trigger-Check"),
                   rHead.removeFromTop(20),
                   juce::Justification::centredLeft,
                   false);
        g.setColour(StageColours::textMuted);
        g.setFont(juce::Font(juce::FontOptions(11.3f)));
        g.drawText(utf8("Zeigt alle eingehenden MIDI-In-Signale und die zugehörige StagePlayer-Aktion in Echtzeit."),
                   rHead.removeFromTop(18),
                   juce::Justification::centredLeft,
                   true);
    }
}

void ShowCheckContent::resized()
{
    auto area = getLocalBounds().reduced(14, 12);
    area.removeFromTop(52 + 8);

    auto tabsRow = area.removeFromTop(30);
    tabCheckBtn.setBounds(tabsRow.removeFromLeft(250));
    tabsRow.removeFromLeft(8);
    tabStageTestBtn.setBounds(tabsRow.removeFromLeft(270));
    area.removeFromTop(8);

    if (activeTabIndex == 0)
    {
        auto toolbar = area.removeFromTop(30);
        searchBox.setBounds(toolbar.removeFromLeft(210));
        toolbar.removeFromLeft(8);
        filterAllBtn.setBounds(toolbar.removeFromLeft(56));
        toolbar.removeFromLeft(4);
        filterIssuesBtn.setBounds(toolbar.removeFromLeft(94));
        toolbar.removeFromLeft(4);
        filterMissingBtn.setBounds(toolbar.removeFromLeft(122));
        toolbar.removeFromLeft(4);
        filterUnregBtn.setBounds(toolbar.removeFromLeft(88));

        rescanBtn.setBounds(toolbar.removeFromRight(114));
        toolbar.removeFromRight(6);
        registerAllBtn.setBounds(toolbar.removeFromRight(202));

        area.removeFromTop(8);

        const int leftW = static_cast<int>(area.getWidth() * 0.56f);
        songListBox.setBounds(area.removeFromLeft(leftW));
        area.removeFromLeft(10);

        auto rightInner = area.reduced(12, 10);
        detailTitleLabel.setBounds(rightInner.removeFromTop(22));
        detailMetaLabel.setBounds(rightInner.removeFromTop(18));
        rightInner.removeFromTop(6);

        auto btnRow = rightInner.removeFromTop(28);
        registerSongBtn.setBounds(btnRow.removeFromLeft(210));
        btnRow.removeFromLeft(8);
        unregisterSongBtn.setBounds(btnRow.removeFromLeft(144));

        rightInner.removeFromTop(26); // Überschrift "ERWARTETE SPUREN..."

        auto msgArea = rightInner.removeFromBottom(88);
        rightInner.removeFromBottom(8);

        detailTracksViewport->setBounds(rightInner);
        detailTracksContainer->setSize(std::max(260, rightInner.getWidth() - 14),
                                       detailTracksContainer->getHeight());
        detailMessagesBox.setBounds(msgArea);
    }
    else
    {
        auto leftPane = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.47f)).reduced(12, 10);
        area.removeFromLeft(12);
        auto rightPane = area.reduced(12, 10);

        // Links: Pilotton-Steuerung
        leftPane.removeFromTop(42);
        auto ctrlRow = leftPane.removeFromTop(28);
        levelMinus24Btn.setBounds(ctrlRow.removeFromLeft(64));
        ctrlRow.removeFromLeft(4);
        levelMinus18Btn.setBounds(ctrlRow.removeFromLeft(64));
        ctrlRow.removeFromLeft(4);
        levelMinus12Btn.setBounds(ctrlRow.removeFromLeft(64));
        ctrlRow.removeFromLeft(10);
        stopAllPilotBtn.setBounds(ctrlRow);

        leftPane.removeFromTop(10);
        pilotViewport->setBounds(leftPane);
        pilotContainer->setSize(std::max(260, leftPane.getWidth() - 14),
                                pilotContainer->getHeight());

        // Rechts: MIDI-In Monitor & Dry-Run
        rightPane.removeFromTop(42);
        dryRunToggle.setBounds(rightPane.removeFromTop(26));
        rightPane.removeFromTop(6);

        auto portsRow = rightPane.removeFromTop(26);
        clearMidiLogBtn.setBounds(portsRow.removeFromRight(94));
        portsRow.removeFromRight(6);
        rescanMidiBtn.setBounds(portsRow.removeFromRight(126));
        portsRow.removeFromRight(8);
        midiPortsLabel.setBounds(portsRow);

        rightPane.removeFromTop(8);
        midiLogListBox.setBounds(rightPane);
    }
}

void ShowCheckDialog::show(juce::Component* parentComponent,
                           SongLibraryManager& library,
                           StageEngine& engine,
                           MidiRemoteController& midiRemote,
                           const std::vector<AudioTrackDefinition>& audioDefs,
                           const std::vector<MidiTrackDefinition>& midiDefs,
                           int initialTabIndex,
                           std::function<void()> onDataChanged)
{
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(new ShowCheckContent(library,
                                               engine,
                                               midiRemote,
                                               audioDefs,
                                               midiDefs,
                                               initialTabIndex,
                                               std::move(onDataChanged)));
    opts.dialogTitle = utf8("Show-Check, Song-Datenbank & Bühnentest");
    opts.dialogBackgroundColour = StageColours::bgPanel;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;
    opts.componentToCentreAround = parentComponent;

    if (auto* window = opts.launchAsync())
        window->setResizeLimits(880, 560, 1600, 1080);
}

} // namespace stage
