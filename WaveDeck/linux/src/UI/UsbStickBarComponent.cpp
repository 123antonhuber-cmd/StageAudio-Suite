#include "UI/UsbStickBarComponent.h"

#include <array>
#include <cmath>

namespace wavedeck
{

namespace
{

juce::Colour getStickDotColour(size_t index)
{
    static const std::array<uint32_t, 6> kPalette = {{
        0xff38bdf8, // Cyan
        0xff34d399, // Emerald
        0xfffbbf24, // Amber
        0xfffb7185, // Rose
        0xffc084fc, // Violet
        0xff60a5fa  // Sky
    }};
    return juce::Colour(kPalette[index % kPalette.size()]);
}

juce::String formatBytesCompact(int64_t bytes)
{
    if (bytes <= 0) return {};
    const double gb = static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0);
    if (gb >= 1.0) return juce::String(gb, 1) + " GB";
    const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
    return juce::String(mb, 0) + " MB";
}

} // namespace

class UsbStickBarComponent::StickChipComponent : public juce::Component,
                                                 public juce::SettableTooltipClient
{
public:
    StickChipComponent(UsbStickBarComponent& ownerRef,
                       UsbDriveInfo info,
                       juce::Colour dotCol,
                       bool cached,
                       int plRefs,
                       bool playing,
                       bool activeInLeft)
        : owner_(ownerRef),
          drive_(std::move(info)),
          dotColour_(dotCol),
          isCached_(cached),
          playlistRefs_(plRefs),
          isPlaying_(playing),
          isActiveLeft_(activeInLeft)
    {
        setRepaintsOnMouseActivity(true);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);

        juce::String tip;
        tip << drive_.getDisplayName();
        if (drive_.alias.isNotEmpty() && drive_.volumeLabel.isNotEmpty() && drive_.alias != drive_.volumeLabel)
            tip << "  (Label: " << drive_.volumeLabel << ")";
        tip << "\nPfad: " << drive_.mountPath;
        if (drive_.deviceNode.isNotEmpty())
            tip << "  [" << drive_.deviceNode << "]";
        if (drive_.audioFileCount >= 0)
            tip << "\nAudio-Dateien: " << juce::String(drive_.audioFileCount)
                << "  |  Playlists: " << juce::String(drive_.playlistFileCount);
        if (drive_.totalBytes > 0)
            tip << "\nSpeicher: " << formatBytesCompact(drive_.freeBytes) << " frei / " << formatBytesCompact(drive_.totalBytes);
        if (isCached_)
            tip << u8("\nStatus: \xe2\x9c\x93 Lokal gesichert (Stick kann abgezogen werden)");
        if (playlistRefs_ > 0)
            tip << "\nIn Playlist: " << juce::String(playlistRefs_) << " Track(s)";
        tip << u8("\n\nLinksklick: In Dateifenster 1 \xc3\xb6" "ffnen\nRechtsklick: Fenster 2 / Playlist / Kopieren / Alias / Auswerfen");
        setTooltip(tip);
    }

    int getPreferredWidth() const
    {
        const juce::String text = buildLabelText();
        const juce::Font font(juce::FontOptions(11.5f, juce::Font::bold));
        const int textW = static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(font, text)));
        int badgeW = 0;
        if (isPlaying_) badgeW += 16;
        if (playlistRefs_ > 0) badgeW += 24;
        if (isCached_) badgeW += 16;
        return juce::jlimit(96, 300, 26 + textW + badgeW + 12);
    }

    void paint(juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced(0.5f);
        const bool hovered = isMouseOver();

        juce::Colour bg = owner_.theme_.getBgHeader();
        if (isActiveLeft_)
            bg = owner_.theme_.getAccentSoft();
        else if (hovered)
            bg = owner_.theme_.getBgHeader().brighter(0.14f);

        juce::Colour border = dotColour_.withAlpha(hovered ? 0.95f : (isActiveLeft_ ? 0.95f : 0.50f));
        if (isPlaying_)
            border = juce::Colour(0xff34d399);

        g.setColour(bg);
        g.fillRoundedRectangle(r, 5.0f);
        g.setColour(border);
        g.drawRoundedRectangle(r, 5.0f, (isActiveLeft_ || isPlaying_) ? 1.6f : 1.0f);

        // Farbpunkt links
        const float midY = r.getCentreY();
        g.setColour(dotColour_);
        g.fillEllipse(8.0f, midY - 4.0f, 8.0f, 8.0f);

        // Badges rechts
        float rightX = r.getRight() - 6.0f;
        const juce::Font badgeFont(juce::FontOptions(9.5f, juce::Font::bold));
        if (isCached_)
        {
            const juce::String ok = u8("\xe2\x9c\x93");
            g.setColour(juce::Colour(0xff34d399));
            g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
            g.drawText(ok, static_cast<int>(rightX - 13), 0, 13, getHeight(), juce::Justification::centred);
            rightX -= 15.0f;
        }
        if (playlistRefs_ > 0)
        {
            const juce::String plTxt = "PL";
            const auto br = juce::Rectangle<float>(rightX - 20.0f, midY - 7.0f, 20.0f, 14.0f);
            g.setColour(owner_.theme_.getAccentDark().withAlpha(0.75f));
            g.fillRoundedRectangle(br, 3.0f);
            g.setColour(juce::Colour(0xfff8fafc));
            g.setFont(badgeFont);
            g.drawText(plTxt, br.toNearestInt(), juce::Justification::centred);
            rightX -= 23.0f;
        }
        if (isPlaying_)
        {
            const juce::String pTxt = u8("\xe2\x96\xb6");
            g.setColour(juce::Colour(0xff34d399));
            g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
            g.drawText(pTxt, static_cast<int>(rightX - 13), 0, 13, getHeight(), juce::Justification::centred);
            rightX -= 15.0f;
        }

        // Stick-Name + Track-Anzahl
        g.setColour(juce::Colour(0xfff1f5f9));
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        const int textX = 21;
        const int textW = juce::jmax(10, static_cast<int>(rightX) - textX - 2);
        g.drawText(buildLabelText(), textX, 0, textW, getHeight(), juce::Justification::centredLeft, true);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        if (!contains(e.getPosition()))
            return;
        if (e.mods.isPopupMenu())
            owner_.showChipContextMenu(drive_, e.getScreenPosition());
        else if (owner_.onOpenInLeftBrowser)
            owner_.onOpenInLeftBrowser(drive_);
    }

private:
    juce::String buildLabelText() const
    {
        if (drive_.audioFileCount >= 0)
            return drive_.getDisplayName() + " (" + juce::String(drive_.audioFileCount) + ")";
        return drive_.getDisplayName();
    }

    UsbStickBarComponent& owner_;
    UsbDriveInfo drive_;
    juce::Colour dotColour_;
    bool isCached_ = false;
    int playlistRefs_ = 0;
    bool isPlaying_ = false;
    bool isActiveLeft_ = false;
};

UsbStickBarComponent::UsbStickBarComponent()
{
    headerLabel_.setText("USB-Sticks (0)", juce::dontSendNotification);
    headerLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    addAndMakeVisible(headerLabel_);

    refreshBtn_.setButtonText(u8("\xe2\x86\xbb"));
    refreshBtn_.setTooltip("USB-Sticks neu einlesen");
    refreshBtn_.onClick = [this] { if (onRefreshRequested) onRefreshRequested(); };
    addAndMakeVisible(refreshBtn_);

    emptyLabel_.setText("Keine USB-Sticks eingesteckt (automatische Erkennung aktiv)", juce::dontSendNotification);
    emptyLabel_.setFont(juce::FontOptions(10.8f));
    emptyLabel_.setColour(juce::Label::textColourId, juce::Colour(0xff64748b));
    addAndMakeVisible(emptyLabel_);

    viewport_.setViewedComponent(&chipStrip_, false);
    viewport_.setScrollBarsShown(false, true, false, false);
    addAndMakeVisible(viewport_);

    dismissWarningBtn_.setTooltip("Warnung ausblenden");
    dismissWarningBtn_.onClick = [this] { clearUnplugWarning(); };
    addChildComponent(dismissWarningBtn_);
}

UsbStickBarComponent::~UsbStickBarComponent() = default;

void UsbStickBarComponent::setTheme(const ThemeDefinition& theme)
{
    theme_ = theme;
    headerLabel_.setColour(juce::Label::textColourId, drives_.empty() ? juce::Colour(0xff94a3b8) : theme_.getAccent());
    repaint();
    for (auto& c : chips_)
        c->repaint();
}

void UsbStickBarComponent::updateDrives(const std::vector<UsbDriveInfo>& drives,
                                        const std::set<juce::String>& cachedStickIds,
                                        const std::map<juce::String, int>& playlistRefCounts,
                                        const juce::String& playingStickMount,
                                        const juce::String& activeLeftBrowserPath)
{
    drives_ = drives;
    chips_.clear();
    chipStrip_.removeAllChildren();

    headerLabel_.setText("USB-Sticks (" + juce::String(static_cast<int>(drives_.size())) + ")",
                         juce::dontSendNotification);
    headerLabel_.setColour(juce::Label::textColourId, drives_.empty() ? juce::Colour(0xff94a3b8) : theme_.getAccent());

    emptyLabel_.setVisible(drives_.empty());
    viewport_.setVisible(!drives_.empty());

    for (size_t i = 0; i < drives_.size(); ++i)
    {
        const auto& d = drives_[i];
        const bool cached = (cachedStickIds.count(d.id) != 0);
        int plRefs = 0;
        if (const auto it = playlistRefCounts.find(d.mountPath); it != playlistRefCounts.end())
            plRefs = it->second;
        const bool playing = playingStickMount.isNotEmpty() && playingStickMount == d.mountPath;
        const bool activeLeft = UsbDriveService::isPathOnMount(activeLeftBrowserPath, d.mountPath);

        auto chip = std::make_unique<StickChipComponent>(*this, d, getStickDotColour(i), cached, plRefs, playing, activeLeft);
        chipStrip_.addAndMakeVisible(*chip);
        chips_.push_back(std::move(chip));
    }

    layoutChips();
    repaint();
}

void UsbStickBarComponent::showUnplugWarning(const juce::String& message)
{
    warningText_ = message;
    const bool changed = !warningVisible_;
    warningVisible_ = true;
    dismissWarningBtn_.setVisible(true);
    resized();
    repaint();
    if (changed && onWarningVisibilityChanged)
        onWarningVisibilityChanged();
}

void UsbStickBarComponent::clearUnplugWarning()
{
    if (!warningVisible_)
        return;
    warningVisible_ = false;
    warningText_.clear();
    dismissWarningBtn_.setVisible(false);
    resized();
    repaint();
    if (onWarningVisibilityChanged)
        onWarningVisibilityChanged();
}

void UsbStickBarComponent::layoutChips()
{
    int x = 2;
    const int chipH = 24;
    const int chipY = 1;
    for (auto& chip : chips_)
    {
        const int w = chip->getPreferredWidth();
        chip->setBounds(x, chipY, w, chipH);
        x += w + 5;
    }
    chipStrip_.setSize(juce::jmax(viewport_.getWidth(), x), 26);
}

void UsbStickBarComponent::showChipContextMenu(const UsbDriveInfo& drive, juce::Point<int> screenPos)
{
    juce::PopupMenu menu;
    menu.addItem(1, u8("In Dateifenster 1 \xc3\xb6" "ffnen"));
    menu.addItem(2, u8("In Dateifenster 2 \xc3\xb6" "ffnen"));
    menu.addSeparator();
    menu.addItem(3, u8("Alle Audio-Tracks in Playlist hinzuf\xc3\xbcgen"), drive.audioFileCount != 0);
    menu.addItem(4, u8("Sicher lokal kopieren & in Playlist \xc3\xbc" "bernehmen"), drive.audioFileCount != 0);
    menu.addSeparator();
    menu.addItem(5, "Tanzgruppen-Name / Alias vergeben...");
    const juce::String resetTxt = drive.volumeLabel.isNotEmpty()
        ? (u8("Alias zur\xc3\xbc" "cksetzen (") + drive.volumeLabel + ")")
        : juce::String(u8("Alias zur\xc3\xbc" "cksetzen"));
    menu.addItem(6, resetTxt, drive.alias.isNotEmpty());
    menu.addSeparator();
    menu.addItem(7, "Sicher auswerfen");

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screenPos.x, screenPos.y, 1, 1 }),
        [this, drive](int choice)
        {
            switch (choice)
            {
                case 1: if (onOpenInLeftBrowser) onOpenInLeftBrowser(drive); break;
                case 2: if (onOpenInRightBrowser) onOpenInRightBrowser(drive); break;
                case 3: if (onAddAllToPlaylist) onAddAllToPlaylist(drive); break;
                case 4: if (onSafeCopyToPlaylist) onSafeCopyToPlaylist(drive); break;
                case 5: if (onRenameAlias) onRenameAlias(drive); break;
                case 6: if (onResetAlias) onResetAlias(drive); break;
                case 7: if (onSafeEject) onSafeEject(drive); break;
                default: break;
            }
        });
}

void UsbStickBarComponent::paint(juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour(theme_.getBgPanel().darker(0.28f));
    g.fillRoundedRectangle(r, 6.0f);
    g.setColour(theme_.getBorder().withAlpha(0.75f));
    g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);

    if (warningVisible_)
    {
        auto wr = juce::Rectangle<float>(4.0f, static_cast<float>(kNormalHeight - 2), r.getWidth() - 8.0f, 24.0f);
        g.setColour(juce::Colour(0xff7f1d1d).withAlpha(0.85f));
        g.fillRoundedRectangle(wr, 4.0f);
        g.setColour(juce::Colour(0xfffbbf24));
        g.drawRoundedRectangle(wr, 4.0f, 1.2f);
        g.setColour(juce::Colour(0xfffef3c7));
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText(warningText_, wr.toNearestInt().reduced(8, 0).withTrimmedRight(26),
                   juce::Justification::centredLeft, true);
    }
}

void UsbStickBarComponent::resized()
{
    auto top = getLocalBounds().removeFromTop(kNormalHeight).reduced(6, 5);
    headerLabel_.setBounds(top.removeFromLeft(94));
    refreshBtn_.setBounds(top.removeFromLeft(26));
    top.removeFromLeft(8);
    emptyLabel_.setBounds(top);
    viewport_.setBounds(top);
    layoutChips();

    if (warningVisible_)
    {
        dismissWarningBtn_.setBounds(getWidth() - 28, kNormalHeight, 20, 20);
    }
}

} // namespace wavedeck
