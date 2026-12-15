#include "ProfileEditorDialog.h"
#include <algorithm>

namespace stagerec
{

ProfileEditorContent::ProfileEditorContent(const RecProfile& initialProfile,
                                           std::function<void(const RecProfile&)> onSaveCallback)
    : workingProfile(initialProfile), onSave(std::move(onSaveCallback))
{
    addAndMakeVisible(nameLbl);
    addAndMakeVisible(nameEdit);
    addAndMakeVisible(lockedToggle);

    addAndMakeVisible(rootDirLbl);
    addAndMakeVisible(rootDirEdit);
    browseDirBtn.onClick = [this]()
    {
        activeChooser = std::make_unique<juce::FileChooser>(
            utf8("Aufnahme-Hauptordner wählen"),
            juce::File(rootDirEdit.getText().trim()),
            "*");
        activeChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                   [this](const juce::FileChooser& fc)
        {
            const auto dir = fc.getResult();
            if (dir.isDirectory())
                rootDirEdit.setText(dir.getFullPathName());
        });
    };
    addAndMakeVisible(browseDirBtn);

    addAndMakeVisible(sourceLbl);
    sourceBox.addItem("StagePlayer Pro ASIO-Bridge (Empfohlen)", 1);
    sourceBox.addItem("Direct ASIO (Eigenes Interface / VSC)", 2);
    addAndMakeVisible(sourceBox);

    addAndMakeVisible(formatLbl);
    formatBox.addItem("WAV 24-Bit (Einzelspuren)", 1);
    formatBox.addItem("WAV 16-Bit (Einzelspuren)", 2);
    formatBox.addItem("FLAC 24-Bit (Verlustfrei, Einzelspuren)", 3);
    formatBox.addItem("Poly-WAV 24-Bit RF64 (Multitrack-Datei)", 4);
    addAndMakeVisible(formatBox);

    addAndMakeVisible(stereoModeLbl);
    stereoModeBox.addItem("1 Stereo-Datei (.wav/.flac)", 1);
    stereoModeBox.addItem("2 Mono-Dateien (_L / _R)", 2);
    addAndMakeVisible(stereoModeBox);

    addAndMakeVisible(preRollLbl);
    for (int s = 0; s <= 10; ++s)
        preRollBox.addItem(s == 0 ? "Aus" : (juce::String(s) + " s"), s + 1);
    addAndMakeVisible(preRollBox);

    addAndMakeVisible(postRollLbl);
    for (int s = 0; s <= 15; ++s)
        postRollBox.addItem(s == 0 ? "Aus" : (juce::String(s) + " s"), s + 1);
    addAndMakeVisible(postRollBox);

    addAndMakeVisible(wingOscToggle);
    addAndMakeVisible(wingHostEdit);
    addAndMakeVisible(wingPortEdit);
    addAndMakeVisible(timeoutLbl);
    timeoutBox.addItem("Aus", 999);
    timeoutBox.addItem("5 Min", 5);
    timeoutBox.addItem("10 Min", 10);
    timeoutBox.addItem("15 Min", 15);
    timeoutBox.addItem("30 Min", 30);
    addAndMakeVisible(timeoutBox);

    trackListContainer = std::make_unique<juce::Component>();
    trackViewport.setViewedComponent(trackListContainer.get(), false);
    trackViewport.setScrollBarsShown(true, false);
    addAndMakeVisible(trackViewport);

    addTrackBtn.onClick = [this]()
    {
        workingProfile = buildProfileFromFields();
        RecTrackDef t;
        t.id = "custom_" + juce::String(juce::Time::currentTimeMillis());
        t.name = "Spur " + juce::String(workingProfile.tracks.size() + 1);
        t.isStereo = false;
        t.recInputChannel = std::min(kMaxUsbChannels - 1, static_cast<int>(workingProfile.tracks.size()));
        t.vscOutputChannel = -1;
        t.wingChannelNumber = 0;
        t.armed = true;
        workingProfile.tracks.push_back(std::move(t));
        rebuildTrackRows();
    };
    addAndMakeVisible(addTrackBtn);

    loadDefaultPlanBtn.setColour(juce::TextButton::buttonColourId, StageRecColours::accentCyan.darker(0.45f));
    loadDefaultPlanBtn.onClick = [this]()
    {
        auto def = createSoundCelebrationWingDefaultProfile();
        def.id = workingProfile.id;
        def.name = nameEdit.getText().trim().isNotEmpty() ? nameEdit.getText().trim() : def.name;
        workingProfile.tracks = def.tracks;
        workingProfile.wingHost = def.wingHost;
        workingProfile.wingPort = def.wingPort;
        wingHostEdit.setText(def.wingHost);
        wingPortEdit.setText(juce::String(def.wingPort));
        rebuildTrackRows();
    };
    addAndMakeVisible(loadDefaultPlanBtn);

    cancelBtn.onClick = [this]()
    {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(0);
    };
    addAndMakeVisible(cancelBtn);

    saveBtn.setColour(juce::TextButton::buttonColourId, StageRecColours::liveGreen.darker(0.25f));
    saveBtn.onClick = [this]()
    {
        const auto res = buildProfileFromFields();
        if (onSave)
            onSave(res);
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState(1);
    };
    addAndMakeVisible(saveBtn);

    loadProfileToFields(workingProfile);
    setSize(960, 680);
}

void ProfileEditorContent::loadProfileToFields(const RecProfile& p)
{
    nameEdit.setText(p.name, false);
    lockedToggle.setToggleState(p.locked, juce::dontSendNotification);
    rootDirEdit.setText(p.recordingRootDir, false);
    sourceBox.setSelectedId(static_cast<int>(p.audioSourceMode) + 1, juce::dontSendNotification);
    formatBox.setSelectedId(static_cast<int>(p.outputFormat) + 1, juce::dontSendNotification);
    stereoModeBox.setSelectedId(static_cast<int>(p.stereoPairMode) + 1, juce::dontSendNotification);
    preRollBox.setSelectedId(juce::jlimit(0, 10, p.preRollSeconds) + 1, juce::dontSendNotification);
    postRollBox.setSelectedId(juce::jlimit(0, 15, p.postRollSeconds) + 1, juce::dontSendNotification);
    wingOscToggle.setToggleState(p.wingOscEnabled, juce::dontSendNotification);
    wingHostEdit.setText(p.wingHost, false);
    wingPortEdit.setText(juce::String(p.wingPort), false);
    timeoutBox.setSelectedId(p.vscSafetyTimeoutMinutes == 0 ? 999 : p.vscSafetyTimeoutMinutes, juce::dontSendNotification);
    rebuildTrackRows();
}

RecProfile ProfileEditorContent::buildProfileFromFields() const
{
    RecProfile p = workingProfile;
    p.name = nameEdit.getText().trim().isNotEmpty() ? nameEdit.getText().trim() : juce::String("Profil");
    p.locked = lockedToggle.getToggleState();
    p.recordingRootDir = rootDirEdit.getText().trim().isNotEmpty()
        ? rootDirEdit.getText().trim()
        : juce::String("C:\\Daten\\Recordings");
    p.audioSourceMode = static_cast<AudioSourceMode>(juce::jlimit(0, 1, sourceBox.getSelectedId() - 1));
    p.outputFormat = static_cast<RecOutputFormat>(juce::jlimit(0, 3, formatBox.getSelectedId() - 1));
    p.stereoPairMode = static_cast<StereoPairMode>(juce::jlimit(0, 1, stereoModeBox.getSelectedId() - 1));
    p.preRollSeconds = juce::jlimit(0, 10, preRollBox.getSelectedId() - 1);
    p.postRollSeconds = juce::jlimit(0, 15, postRollBox.getSelectedId() - 1);
    p.wingOscEnabled = wingOscToggle.getToggleState();
    p.wingHost = wingHostEdit.getText().trim().isNotEmpty() ? wingHostEdit.getText().trim() : juce::String("192.168.1.50");
    p.wingPort = juce::jlimit(1024, 65535, wingPortEdit.getText().getIntValue() > 0 ? wingPortEdit.getText().getIntValue() : 2223);
    p.vscSafetyTimeoutMinutes = (timeoutBox.getSelectedId() == 999) ? 0 : juce::jlimit(1, 60, timeoutBox.getSelectedId());

    for (size_t i = 0; i < rowWidgets.size() && i < p.tracks.size(); ++i)
    {
        auto& t = p.tracks[i];
        const auto& w = rowWidgets[i];
        const auto nm = w.nameEdit->getText().trim();
        if (nm.isNotEmpty())
            t.name = nm;
        t.isStereo = w.stereoBtn->getToggleState();
        t.recInputChannel = juce::jlimit(0, kMaxUsbChannels - 1, w.recInBox->getSelectedId() - 100);
        if (t.isStereo && t.recInputChannel >= kMaxUsbChannels - 1)
            t.recInputChannel = kMaxUsbChannels - 2;
        const int vscId = w.vscOutBox->getSelectedId();
        t.vscOutputChannel = (vscId == 1) ? -1 : juce::jlimit(0, kMaxUsbChannels - 1, vscId - 100);
        if (t.isStereo && t.vscOutputChannel >= kMaxUsbChannels - 1)
            t.vscOutputChannel = kMaxUsbChannels - 2;
        const int wingId = w.wingChBox->getSelectedId();
        t.wingChannelNumber = (wingId == 1) ? 0 : juce::jlimit(1, kMaxWingChannels, wingId - 100);
        t.armed = w.armBtn->getToggleState();
    }
    return p;
}

void ProfileEditorContent::updateChannelComboOptions(size_t rowIdx)
{
    if (rowIdx >= rowWidgets.size() || rowIdx >= workingProfile.tracks.size())
        return;

    auto& w = rowWidgets[rowIdx];
    const bool stereo = w.stereoBtn->getToggleState();
    const int curRec = juce::jlimit(0, kMaxUsbChannels - (stereo ? 2 : 1), workingProfile.tracks[rowIdx].recInputChannel);
    const int curVsc = workingProfile.tracks[rowIdx].vscOutputChannel;

    w.recInBox->clear(juce::dontSendNotification);
    w.vscOutBox->clear(juce::dontSendNotification);
    w.vscOutBox->addItem("Aus", 1);

    const int maxStart = stereo ? (kMaxUsbChannels - 1) : kMaxUsbChannels;
    for (int ch = 0; ch < maxStart; ++ch)
    {
        const auto label = stereo
            ? ("USB " + juce::String(ch + 1) + "-" + juce::String(ch + 2))
            : ("USB " + juce::String(ch + 1));
        w.recInBox->addItem(label, 100 + ch);
        w.vscOutBox->addItem(label, 100 + ch);
    }
    w.recInBox->setSelectedId(100 + curRec, juce::dontSendNotification);
    w.vscOutBox->setSelectedId(curVsc < 0 ? 1 : (100 + juce::jlimit(0, maxStart - 1, curVsc)), juce::dontSendNotification);
    w.stereoBtn->setButtonText(stereo ? "ST" : "M");
}

void ProfileEditorContent::rebuildTrackRows()
{
    trackListContainer->removeAllChildren();
    rowWidgets.clear();
    rowWidgets.resize(workingProfile.tracks.size());

    for (size_t i = 0; i < workingProfile.tracks.size(); ++i)
    {
        auto& t = workingProfile.tracks[i];
        auto& w = rowWidgets[i];

        w.idxLabel = std::make_unique<juce::Label>();
        w.idxLabel->setText(juce::String(i + 1).paddedLeft('0', 2), juce::dontSendNotification);
        w.idxLabel->setJustificationType(juce::Justification::centred);
        w.idxLabel->setColour(juce::Label::textColourId, StageRecColours::textMuted);
        trackListContainer->addAndMakeVisible(*w.idxLabel);

        w.nameEdit = std::make_unique<juce::TextEditor>();
        w.nameEdit->setText(t.name, false);
        trackListContainer->addAndMakeVisible(*w.nameEdit);

        w.stereoBtn = std::make_unique<juce::TextButton>(t.isStereo ? "ST" : "M");
        w.stereoBtn->setClickingTogglesState(true);
        w.stereoBtn->setToggleState(t.isStereo, juce::dontSendNotification);
        w.stereoBtn->onClick = [this, i]()
        {
            workingProfile.tracks[i].isStereo = rowWidgets[i].stereoBtn->getToggleState();
            updateChannelComboOptions(i);
        };
        trackListContainer->addAndMakeVisible(*w.stereoBtn);

        w.recInBox = std::make_unique<juce::ComboBox>();
        w.vscOutBox = std::make_unique<juce::ComboBox>();
        trackListContainer->addAndMakeVisible(*w.recInBox);
        trackListContainer->addAndMakeVisible(*w.vscOutBox);
        updateChannelComboOptions(i);

        w.wingChBox = std::make_unique<juce::ComboBox>();
        w.wingChBox->addItem("Aus", 1);
        for (int c = 1; c <= kMaxWingChannels; ++c)
            w.wingChBox->addItem("CH " + juce::String(c), 100 + c);
        w.wingChBox->setSelectedId(t.wingChannelNumber <= 0 ? 1 : (100 + t.wingChannelNumber), juce::dontSendNotification);
        trackListContainer->addAndMakeVisible(*w.wingChBox);

        w.armBtn = std::make_unique<juce::ToggleButton>("ARM");
        w.armBtn->setToggleState(t.armed, juce::dontSendNotification);
        trackListContainer->addAndMakeVisible(*w.armBtn);

        w.upBtn = std::make_unique<juce::TextButton>(utf8("↑"));
        w.upBtn->setEnabled(i > 0);
        w.upBtn->onClick = [this, i]()
        {
            if (i == 0) return;
            workingProfile = buildProfileFromFields();
            std::swap(workingProfile.tracks[i], workingProfile.tracks[i - 1]);
            juce::MessageManager::callAsync([this]() { rebuildTrackRows(); });
        };
        trackListContainer->addAndMakeVisible(*w.upBtn);

        w.downBtn = std::make_unique<juce::TextButton>(utf8("↓"));
        w.downBtn->setEnabled(i + 1 < workingProfile.tracks.size());
        w.downBtn->onClick = [this, i]()
        {
            if (i + 1 >= workingProfile.tracks.size()) return;
            workingProfile = buildProfileFromFields();
            std::swap(workingProfile.tracks[i], workingProfile.tracks[i + 1]);
            juce::MessageManager::callAsync([this]() { rebuildTrackRows(); });
        };
        trackListContainer->addAndMakeVisible(*w.downBtn);

        w.delBtn = std::make_unique<juce::TextButton>("x");
        w.delBtn->setColour(juce::TextButton::textColourOffId, StageRecColours::recRed);
        w.delBtn->onClick = [this, i]()
        {
            workingProfile = buildProfileFromFields();
            if (i < workingProfile.tracks.size())
                workingProfile.tracks.erase(workingProfile.tracks.begin() + static_cast<ptrdiff_t>(i));
            juce::MessageManager::callAsync([this]() { rebuildTrackRows(); });
        };
        trackListContainer->addAndMakeVisible(*w.delBtn);
    }

    layoutTrackRows();
}

void ProfileEditorContent::layoutTrackRows()
{
    constexpr int kRowH = 32;
    const int contentW = std::max(880, trackViewport.getWidth() - 18);

    for (size_t i = 0; i < rowWidgets.size(); ++i)
    {
        auto& w = rowWidgets[i];
        auto row = juce::Rectangle<int>(4, static_cast<int>(i) * kRowH + 2, contentW - 8, kRowH - 4);
        w.idxLabel->setBounds(row.removeFromLeft(34));
        row.removeFromLeft(4);
        w.delBtn->setBounds(row.removeFromRight(28));
        row.removeFromRight(4);
        w.downBtn->setBounds(row.removeFromRight(28));
        row.removeFromRight(3);
        w.upBtn->setBounds(row.removeFromRight(28));
        row.removeFromRight(6);
        w.armBtn->setBounds(row.removeFromRight(60));
        row.removeFromRight(6);
        w.wingChBox->setBounds(row.removeFromRight(86));
        row.removeFromRight(6);
        w.vscOutBox->setBounds(row.removeFromRight(120));
        row.removeFromRight(6);
        w.recInBox->setBounds(row.removeFromRight(120));
        row.removeFromRight(6);
        w.stereoBtn->setBounds(row.removeFromRight(42));
        row.removeFromRight(6);
        w.nameEdit->setBounds(row);
    }

    trackListContainer->setSize(contentW, std::max(100, static_cast<int>(rowWidgets.size()) * kRowH + 8));
}

void ProfileEditorContent::paint(juce::Graphics& g)
{
    g.fillAll(StageRecColours::bgPanel);

    auto area = getLocalBounds().reduced(14);
    area.removeFromTop(126);
    auto hdr = area.removeFromTop(22);
    g.setColour(StageRecColours::textMuted);
    g.setFont(juce::Font(juce::FontOptions(11.5f).withStyle("Bold")));
    g.drawText("  #    Spur-Name                                                   M/ST     Rec In (USB)       VSC Out (USB)      WING CH    ARM",
               hdr, juce::Justification::centredLeft, false);
}

void ProfileEditorContent::resized()
{
    auto area = getLocalBounds().reduced(14);

    auto r1 = area.removeFromTop(28);
    nameLbl.setBounds(r1.removeFromLeft(95));
    nameEdit.setBounds(r1.removeFromLeft(260));
    r1.removeFromLeft(12);
    lockedToggle.setBounds(r1.removeFromLeft(280));

    area.removeFromTop(6);
    auto r2 = area.removeFromTop(28);
    rootDirLbl.setBounds(r2.removeFromLeft(115));
    browseDirBtn.setBounds(r2.removeFromRight(120));
    r2.removeFromRight(6);
    rootDirEdit.setBounds(r2);

    area.removeFromTop(6);
    auto r3 = area.removeFromTop(28);
    sourceLbl.setBounds(r3.removeFromLeft(90));
    sourceBox.setBounds(r3.removeFromLeft(250));
    r3.removeFromLeft(10);
    formatLbl.setBounds(r3.removeFromLeft(95));
    formatBox.setBounds(r3.removeFromLeft(230));
    r3.removeFromLeft(10);
    stereoModeLbl.setBounds(r3.removeFromLeft(92));
    stereoModeBox.setBounds(r3);

    area.removeFromTop(6);
    auto r4 = area.removeFromTop(28);
    preRollLbl.setBounds(r4.removeFromLeft(62));
    preRollBox.setBounds(r4.removeFromLeft(76));
    r4.removeFromLeft(10);
    postRollLbl.setBounds(r4.removeFromLeft(68));
    postRollBox.setBounds(r4.removeFromLeft(76));
    r4.removeFromLeft(12);
    wingOscToggle.setBounds(r4.removeFromLeft(175));
    wingHostEdit.setBounds(r4.removeFromLeft(120));
    r4.removeFromLeft(4);
    wingPortEdit.setBounds(r4.removeFromLeft(56));
    r4.removeFromLeft(10);
    timeoutLbl.setBounds(r4.removeFromLeft(110));
    timeoutBox.setBounds(r4.removeFromLeft(90));

    area.removeFromTop(26);
    auto bot = area.removeFromBottom(34);
    saveBtn.setBounds(bot.removeFromRight(110));
    bot.removeFromRight(8);
    cancelBtn.setBounds(bot.removeFromRight(100));
    addTrackBtn.setBounds(bot.removeFromLeft(150));
    bot.removeFromLeft(8);
    loadDefaultPlanBtn.setBounds(bot.removeFromLeft(245));

    area.removeFromBottom(8);
    trackViewport.setBounds(area);
    layoutTrackRows();
}

void ProfileEditorDialog::show(juce::Component* parentComponent,
                               const RecProfile& profile,
                               std::function<void(const RecProfile&)> onSave)
{
    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned(new ProfileEditorContent(profile, std::move(onSave)));
    opts.dialogTitle = utf8("StageRec – Aufnahme- & VSC-Profil bearbeiten");
    opts.dialogBackgroundColour = StageRecColours::bgPanel;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;
    opts.componentToCentreAround = parentComponent;

    if (auto* w = opts.launchAsync())
        w->setResizeLimits(880, 540, 1400, 1000);
}

} // namespace stagerec
