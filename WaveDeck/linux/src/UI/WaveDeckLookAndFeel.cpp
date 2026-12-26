#include "UI/WaveDeckLookAndFeel.h"

namespace wavedeck
{

void drawVectorIcon(juce::Graphics& g, VectorIcon icon, juce::Rectangle<float> area, juce::Colour colour, float strokeWidth)
{
    g.setColour(colour);
    const auto r = area.reduced(1.0f);
    const float cx = r.getCentreX();
    const float cy = r.getCentreY();
    const float s = juce::jmin(r.getWidth(), r.getHeight());
    const float h = s * 0.42f;
    juce::Path p;

    switch (icon)
    {
        case VectorIcon::Play:
            p.addTriangle(cx - h * 0.65f, cy - h, cx - h * 0.65f, cy + h, cx + h * 0.95f, cy);
            g.fillPath(p);
            break;

        case VectorIcon::Pause:
            g.fillRoundedRectangle(cx - h * 0.85f, cy - h * 0.9f, h * 0.58f, h * 1.8f, 1.5f);
            g.fillRoundedRectangle(cx + h * 0.27f, cy - h * 0.9f, h * 0.58f, h * 1.8f, 1.5f);
            break;

        case VectorIcon::Stop:
            g.fillRoundedRectangle(cx - h * 0.78f, cy - h * 0.78f, h * 1.56f, h * 1.56f, 2.0f);
            break;

        case VectorIcon::Prev:
            g.fillRect(cx - h * 0.95f, cy - h * 0.85f, h * 0.28f, h * 1.7f);
            p.addTriangle(cx + h * 0.95f, cy - h * 0.85f, cx + h * 0.95f, cy + h * 0.85f, cx - h * 0.52f, cy);
            g.fillPath(p);
            break;

        case VectorIcon::Next:
            p.addTriangle(cx - h * 0.95f, cy - h * 0.85f, cx - h * 0.95f, cy + h * 0.85f, cx + h * 0.52f, cy);
            g.fillPath(p);
            g.fillRect(cx + h * 0.67f, cy - h * 0.85f, h * 0.28f, h * 1.7f);
            break;

        case VectorIcon::Crossfade:
            p.startNewSubPath(cx - h, cy - h * 0.6f);
            p.lineTo(cx + h * 0.3f, cy - h * 0.6f);
            p.lineTo(cx + h, cy + h * 0.6f);
            p.startNewSubPath(cx - h, cy + h * 0.6f);
            p.lineTo(cx + h * 0.3f, cy + h * 0.6f);
            p.lineTo(cx + h, cy - h * 0.6f);
            g.strokePath(p, juce::PathStrokeType(strokeWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            break;

        case VectorIcon::FadeOut:
            p.startNewSubPath(cx - h * 0.9f, cy - h * 0.65f);
            p.lineTo(cx + h * 0.85f, cy + h * 0.65f);
            p.startNewSubPath(cx + h * 0.2f, cy + h * 0.65f);
            p.lineTo(cx + h * 0.85f, cy + h * 0.65f);
            p.lineTo(cx + h * 0.85f, cy);
            g.strokePath(p, juce::PathStrokeType(strokeWidth, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
            break;

        case VectorIcon::Mic:
            g.drawRoundedRectangle(cx - h * 0.38f, cy - h * 0.9f, h * 0.76f, h * 1.1f, h * 0.38f, strokeWidth * 0.85f);
            p.addArc(cx - h * 0.68f, cy - h * 0.4f, h * 1.36f, h * 1.0f, juce::MathConstants<float>::pi * 0.5f, juce::MathConstants<float>::pi * 1.5f, true);
            p.startNewSubPath(cx, cy + h * 0.6f);
            p.lineTo(cx, cy + h * 0.95f);
            p.startNewSubPath(cx - h * 0.42f, cy + h * 0.95f);
            p.lineTo(cx + h * 0.42f, cy + h * 0.95f);
            g.strokePath(p, juce::PathStrokeType(strokeWidth * 0.85f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            break;

        case VectorIcon::Sun:
            g.fillEllipse(cx - h * 0.42f, cy - h * 0.42f, h * 0.84f, h * 0.84f);
            for (int i = 0; i < 8; ++i)
            {
                const float a = static_cast<float>(i) * juce::MathConstants<float>::pi * 0.25f;
                p.startNewSubPath(cx + std::cos(a) * h * 0.62f, cy + std::sin(a) * h * 0.62f);
                p.lineTo(cx + std::cos(a) * h * 0.95f, cy + std::sin(a) * h * 0.95f);
            }
            g.strokePath(p, juce::PathStrokeType(strokeWidth * 0.85f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
            break;

        case VectorIcon::MusicNote:
            g.fillEllipse(cx - h * 0.85f, cy + h * 0.25f, h * 0.62f, h * 0.48f);
            g.fillEllipse(cx + h * 0.15f, cy + h * 0.05f, h * 0.62f, h * 0.48f);
            p.startNewSubPath(cx - h * 0.28f, cy + h * 0.42f);
            p.lineTo(cx - h * 0.28f, cy - h * 0.72f);
            p.lineTo(cx + h * 0.72f, cy - h * 0.92f);
            p.lineTo(cx + h * 0.72f, cy + h * 0.22f);
            g.strokePath(p, juce::PathStrokeType(strokeWidth * 0.9f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
            break;

        case VectorIcon::Refresh:
            p.addArc(cx - h * 0.75f, cy - h * 0.75f, h * 1.5f, h * 1.5f, 0.35f, juce::MathConstants<float>::twoPi - 0.85f, true);
            g.strokePath(p, juce::PathStrokeType(strokeWidth * 0.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            {
                juce::Path arr;
                arr.addTriangle(cx + h * 0.35f, cy - h * 0.95f, cx + h * 0.95f, cy - h * 0.45f, cx + h * 0.25f, cy - h * 0.25f);
                g.fillPath(arr);
            }
            break;

        case VectorIcon::Shuffle:
            p.startNewSubPath(cx - h * 0.9f, cy - h * 0.55f);
            p.lineTo(cx - h * 0.2f, cy - h * 0.55f);
            p.lineTo(cx + h * 0.35f, cy + h * 0.55f);
            p.lineTo(cx + h * 0.9f, cy + h * 0.55f);
            p.startNewSubPath(cx - h * 0.9f, cy + h * 0.55f);
            p.lineTo(cx - h * 0.2f, cy + h * 0.55f);
            p.lineTo(cx + h * 0.35f, cy - h * 0.55f);
            p.lineTo(cx + h * 0.9f, cy - h * 0.55f);
            g.strokePath(p, juce::PathStrokeType(strokeWidth * 0.85f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            break;

        case VectorIcon::Repeat:
            g.drawRoundedRectangle(cx - h * 0.85f, cy - h * 0.55f, h * 1.7f, h * 1.1f, h * 0.35f, strokeWidth * 0.85f);
            break;

        case VectorIcon::Speaker:
        case VectorIcon::Mute:
            p.startNewSubPath(cx - h * 0.85f, cy - h * 0.32f);
            p.lineTo(cx - h * 0.42f, cy - h * 0.32f);
            p.lineTo(cx + h * 0.05f, cy - h * 0.78f);
            p.lineTo(cx + h * 0.05f, cy + h * 0.78f);
            p.lineTo(cx - h * 0.42f, cy + h * 0.32f);
            p.lineTo(cx - h * 0.85f, cy + h * 0.32f);
            p.closeSubPath();
            g.fillPath(p);
            if (icon == VectorIcon::Speaker)
            {
                juce::Path w;
                w.addArc(cx + h * 0.08f, cy - h * 0.45f, h * 0.48f, h * 0.9f, -0.9f, 0.9f, true);
                w.addArc(cx + h * 0.15f, cy - h * 0.72f, h * 0.72f, h * 1.44f, -0.9f, 0.9f, true);
                g.strokePath(w, juce::PathStrokeType(strokeWidth * 0.8f));
            }
            else
            {
                juce::Path x;
                x.startNewSubPath(cx + h * 0.28f, cy - h * 0.42f);
                x.lineTo(cx + h * 0.9f, cy + h * 0.42f);
                x.startNewSubPath(cx + h * 0.9f, cy - h * 0.42f);
                x.lineTo(cx + h * 0.28f, cy + h * 0.42f);
                g.strokePath(x, juce::PathStrokeType(strokeWidth * 0.9f));
            }
            break;

        case VectorIcon::Undock:
            g.drawRoundedRectangle(cx - h * 0.8f, cy - h * 0.35f, h * 1.15f, h * 1.0f, 1.5f, strokeWidth * 0.8f);
            g.drawRoundedRectangle(cx - h * 0.35f, cy - h * 0.78f, h * 1.15f, h * 1.0f, 1.5f, strokeWidth * 0.8f);
            break;

        case VectorIcon::Dock:
            g.drawRoundedRectangle(cx - h * 0.8f, cy - h * 0.7f, h * 1.6f, h * 1.4f, 2.0f, strokeWidth * 0.85f);
            g.fillRect(cx - h * 0.6f, cy + h * 0.1f, h * 1.2f, h * 0.38f);
            break;

        case VectorIcon::FolderUp:
            p.startNewSubPath(cx, cy + h * 0.75f);
            p.lineTo(cx, cy - h * 0.65f);
            p.startNewSubPath(cx - h * 0.55f, cy - h * 0.12f);
            p.lineTo(cx, cy - h * 0.68f);
            p.lineTo(cx + h * 0.55f, cy - h * 0.12f);
            g.strokePath(p, juce::PathStrokeType(strokeWidth * 0.9f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
            break;

        case VectorIcon::Gear:
            g.drawEllipse(cx - h * 0.48f, cy - h * 0.48f, h * 0.96f, h * 0.96f, strokeWidth * 0.95f);
            for (int i = 0; i < 6; ++i)
            {
                const float a = static_cast<float>(i) * juce::MathConstants<float>::twoPi / 6.0f;
                p.startNewSubPath(cx + std::cos(a) * h * 0.52f, cy + std::sin(a) * h * 0.52f);
                p.lineTo(cx + std::cos(a) * h * 0.88f, cy + std::sin(a) * h * 0.88f);
            }
            g.strokePath(p, juce::PathStrokeType(strokeWidth * 1.0f));
            break;

        case VectorIcon::Flag:
            p.startNewSubPath(cx - h * 0.5f, cy + h * 0.85f);
            p.lineTo(cx - h * 0.5f, cy - h * 0.85f);
            g.strokePath(p, juce::PathStrokeType(strokeWidth * 0.9f));
            {
                juce::Path fl;
                fl.addTriangle(cx - h * 0.45f, cy - h * 0.82f, cx + h * 0.78f, cy - h * 0.35f, cx - h * 0.45f, cy + h * 0.12f);
                g.fillPath(fl);
            }
            break;

        case VectorIcon::Sliders:
            for (int i = -1; i <= 1; ++i)
            {
                const float x = cx + static_cast<float>(i) * h * 0.62f;
                g.drawLine(x, cy - h * 0.8f, x, cy + h * 0.8f, strokeWidth * 0.8f);
                const float ky = cy + (i == 0 ? -0.25f : (i < 0 ? 0.2f : 0.0f)) * h;
                g.fillEllipse(x - 2.8f, ky - 2.8f, 5.6f, 5.6f);
            }
            break;
    }
}

WaveDeckLookAndFeel::WaveDeckLookAndFeel()
{
    applyTheme(findThemeByKey("Cyan"));
}

void WaveDeckLookAndFeel::applyTheme(const ThemeDefinition& theme)
{
    theme_ = theme;
    setColour(juce::ResizableWindow::backgroundColourId, theme.getBgPrimary());
    setColour(juce::TextButton::buttonColourId, theme.getBgHeader());
    setColour(juce::TextButton::buttonOnColourId, theme.getAccentDark());
    setColour(juce::TextButton::textColourOffId, juce::Colour(0xffe2e8f0));
    setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    setColour(juce::ComboBox::backgroundColourId, theme.getBgInset());
    setColour(juce::ComboBox::outlineColourId, theme.getBorder());
    setColour(juce::ComboBox::textColourId, juce::Colour(0xfff1f5f9));
    setColour(juce::ComboBox::arrowColourId, juce::Colour(0xff94a3b8));
    setColour(juce::PopupMenu::backgroundColourId, theme.getBgPanel());
    setColour(juce::PopupMenu::highlightedBackgroundColourId, theme.getAccentSoft());
    setColour(juce::PopupMenu::textColourId, juce::Colour(0xfff1f5f9));
    setColour(juce::TextEditor::backgroundColourId, theme.getBgInset());
    setColour(juce::TextEditor::outlineColourId, theme.getBorder());
    setColour(juce::TextEditor::focusedOutlineColourId, theme.getAccent());
    setColour(juce::TextEditor::textColourId, juce::Colour(0xfff1f5f9));
    setColour(juce::Label::textColourId, juce::Colour(0xffe2e8f0));
    setColour(juce::ListBox::backgroundColourId, theme.getBgInset());
    setColour(juce::ListBox::outlineColourId, theme.getBorder());
    setColour(juce::Slider::trackColourId, theme.getAccent());
    setColour(juce::Slider::thumbColourId, theme.getAccent());
    setColour(juce::Slider::backgroundColourId, theme.getBgInset());
    setColour(juce::ToggleButton::textColourId, juce::Colour(0xffcbd5e1));
    setColour(juce::ToggleButton::tickColourId, theme.getAccent());
    setColour(juce::ToggleButton::tickDisabledColourId, theme.getBorder());
}

void WaveDeckLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                               juce::Button& button,
                                               const juce::Colour& backgroundColour,
                                               bool shouldDrawButtonAsHighlighted,
                                               bool shouldDrawButtonAsDown)
{
    auto r = button.getLocalBounds().toFloat().reduced(0.75f);
    juce::Colour bg = backgroundColour;
    if (shouldDrawButtonAsDown)
        bg = bg.brighter(0.18f);
    else if (shouldDrawButtonAsHighlighted)
        bg = bg.interpolatedWith(theme_.getAccent(), 0.22f);

    const bool toggledOn = button.getToggleState();
    if (toggledOn)
        bg = theme_.getAccentDark();

    g.setColour(bg);
    g.fillRoundedRectangle(r, 5.0f);

    g.setColour(toggledOn || shouldDrawButtonAsHighlighted ? theme_.getAccent() : theme_.getBorder());
    g.drawRoundedRectangle(r, 5.0f, 1.0f);
}

void WaveDeckLookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool /*isButtonDown*/,
                                       int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
                                       juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float>(0.5f, 0.5f, static_cast<float>(width) - 1.0f, static_cast<float>(height) - 1.0f);
    g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(box.hasKeyboardFocus(true) ? theme_.getAccent() : theme_.getBorder());
    g.drawRoundedRectangle(r, 5.0f, 1.0f);

    juce::Path arrow;
    const float ax = static_cast<float>(width) - 13.0f;
    const float ay = static_cast<float>(height) * 0.5f;
    arrow.addTriangle(ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour(juce::Colour(0xff94a3b8));
    g.fillPath(arrow);
}

void WaveDeckLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float /*minSliderPos*/, float /*maxSliderPos*/,
                                           juce::Slider::SliderStyle style, juce::Slider& slider)
{
    const bool enabled = slider.isEnabled();
    const juce::Colour trackCol = enabled ? theme_.getAccent() : theme_.getBorder();
    const juce::Colour bgCol = theme_.getBgInset().brighter(0.12f);

    if (style == juce::Slider::LinearHorizontal)
    {
        const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
        const float left = static_cast<float>(x);
        const float w = static_cast<float>(width);
        g.setColour(bgCol);
        g.fillRoundedRectangle(left, cy - 2.5f, w, 5.0f, 2.5f);
        g.setColour(trackCol);
        g.fillRoundedRectangle(left, cy - 2.5f, juce::jmax(0.0f, sliderPos - left), 5.0f, 2.5f);

        g.setColour(enabled ? juce::Colours::white : juce::Colour(0xff64748b));
        g.fillEllipse(sliderPos - 6.0f, cy - 6.0f, 12.0f, 12.0f);
        g.setColour(trackCol);
        g.drawEllipse(sliderPos - 6.0f, cy - 6.0f, 12.0f, 12.0f, 1.5f);
    }
    else if (style == juce::Slider::LinearVertical)
    {
        const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
        const float top = static_cast<float>(y);
        const float bot = static_cast<float>(y + height);
        g.setColour(bgCol);
        g.fillRoundedRectangle(cx - 2.5f, top, 5.0f, static_cast<float>(height), 2.5f);
        g.setColour(trackCol);
        g.fillRoundedRectangle(cx - 2.5f, sliderPos, 5.0f, juce::jmax(0.0f, bot - sliderPos), 2.5f);

        g.setColour(enabled ? juce::Colours::white : juce::Colour(0xff64748b));
        g.fillEllipse(cx - 6.0f, sliderPos - 6.0f, 12.0f, 12.0f);
        g.setColour(trackCol);
        g.drawEllipse(cx - 6.0f, sliderPos - 6.0f, 12.0f, 12.0f, 1.5f);
    }
}

void WaveDeckLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                                           bool shouldDrawButtonAsHighlighted, bool /*shouldDrawButtonAsDown*/)
{
    const float boxSize = 15.0f;
    const float cy = static_cast<float>(button.getHeight()) * 0.5f;
    const juce::Rectangle<float> box(2.0f, cy - boxSize * 0.5f, boxSize, boxSize);

    g.setColour(button.getToggleState() ? theme_.getAccentDark() : theme_.getBgInset());
    g.fillRoundedRectangle(box, 3.0f);
    g.setColour((button.getToggleState() || shouldDrawButtonAsHighlighted) ? theme_.getAccent() : theme_.getBorder());
    g.drawRoundedRectangle(box, 3.0f, 1.2f);

    if (button.getToggleState())
    {
        juce::Path tick;
        tick.startNewSubPath(box.getX() + 3.2f, box.getCentreY());
        tick.lineTo(box.getX() + 6.2f, box.getBottom() - 3.6f);
        tick.lineTo(box.getRight() - 3.0f, box.getY() + 3.6f);
        g.setColour(juce::Colours::white);
        g.strokePath(tick, juce::PathStrokeType(2.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    }

    g.setColour(button.findColour(juce::ToggleButton::textColourId).withAlpha(button.isEnabled() ? 1.0f : 0.45f));
    g.setFont(juce::FontOptions(12.5f));
    g.drawText(button.getButtonText(), 22, 0, button.getWidth() - 24, button.getHeight(), juce::Justification::centredLeft, true);
}

void WaveDeckLookAndFeel::drawScrollbar(juce::Graphics& g, juce::ScrollBar& /*scrollbar*/,
                                        int x, int y, int width, int height,
                                        bool isScrollbarVertical, int thumbStartPosition, int thumbSize,
                                        bool isMouseOver, bool isMouseDown)
{
    g.setColour(theme_.getBgInset());
    g.fillRect(x, y, width, height);
    if (thumbSize <= 0) return;

    const juce::Colour thumbCol = (isMouseDown || isMouseOver) ? theme_.getAccent() : theme_.getBorder().brighter(0.25f);
    g.setColour(thumbCol);
    if (isScrollbarVertical)
        g.fillRoundedRectangle(static_cast<float>(x) + 2.0f, static_cast<float>(thumbStartPosition),
                               static_cast<float>(width) - 4.0f, static_cast<float>(thumbSize), 3.0f);
    else
        g.fillRoundedRectangle(static_cast<float>(thumbStartPosition), static_cast<float>(y) + 2.0f,
                               static_cast<float>(thumbSize), static_cast<float>(height) - 4.0f, 3.0f);
}

HeroIconButton::HeroIconButton(const juce::String& name, VectorIcon icon)
    : juce::Button(name), icon_(icon), title_(name)
{
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void HeroIconButton::setLabels(const juce::String& title, const juce::String& subtitle)
{
    title_ = title;
    subtitle_ = subtitle;
    repaint();
}

void HeroIconButton::setIcon(VectorIcon icon)
{
    icon_ = icon;
    repaint();
}

void HeroIconButton::setStyleColours(juce::Colour bg, juce::Colour border, juce::Colour iconCol, juce::Colour textCol, juce::Colour subCol)
{
    bg_ = bg;
    border_ = border;
    iconCol_ = iconCol;
    textCol_ = textCol;
    subCol_ = subCol;
    repaint();
}

void HeroIconButton::paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown)
{
    auto r = getLocalBounds().toFloat().reduced(1.0f);
    juce::Colour fill = bg_;
    if (activeState_)
        fill = fill.brighter(0.18f);
    if (shouldDrawButtonAsDown)
        fill = fill.brighter(0.22f);
    else if (shouldDrawButtonAsHighlighted)
        fill = fill.interpolatedWith(border_, 0.2f);

    if (neonGlow_)
    {
        g.setColour(border_.withAlpha(0.18f));
        g.drawRoundedRectangle(r.expanded(1.0f), 7.0f, 2.5f);
    }

    g.setColour(fill);
    g.fillRoundedRectangle(r, 6.0f);

    g.setColour((activeState_ || shouldDrawButtonAsHighlighted) ? border_.brighter(0.25f) : border_);
    g.drawRoundedRectangle(r, 6.0f, 1.5f);

    const float w = r.getWidth();
    const float h = r.getHeight();

    if (horizontal_ || subtitle_.isEmpty())
    {
        const float iconSize = juce::jlimit(13.0f, 20.0f, h * 0.44f);
        const float fontSize = juce::jlimit(12.0f, 16.0f, h * 0.30f);
        juce::Font f(juce::FontOptions(fontSize, juce::Font::bold));
        g.setFont(f);
        const float textW = juce::GlyphArrangement::getStringWidth(f, title_);
        const float totalW = iconSize + 7.0f + textW;
        const float startX = r.getCentreX() - juce::jmin(totalW, w - 12.0f) * 0.5f;

        drawVectorIcon(g, icon_, { startX, r.getCentreY() - iconSize * 0.5f, iconSize, iconSize }, iconCol_, 2.0f);
        g.setColour(textCol_);
        g.drawText(title_, static_cast<int>(startX + iconSize + 7.0f), static_cast<int>(r.getY()),
                   static_cast<int>(juce::jmax(10.0f, r.getRight() - (startX + iconSize + 10.0f))), static_cast<int>(h),
                   juce::Justification::centredLeft, true);
    }
    else
    {
        const float titleFont = juce::jlimit(11.5f, 15.0f, h * 0.27f);
        const float subFont = juce::jlimit(9.5f, 11.5f, h * 0.20f);
        const float iconSize = juce::jlimit(12.0f, 16.0f, h * 0.30f);
        juce::Font fTitle(juce::FontOptions(titleFont, juce::Font::bold));
        const float textW = juce::GlyphArrangement::getStringWidth(fTitle, title_);
        const float topRowW = iconSize + 6.0f + textW;
        const float startX = r.getCentreX() - juce::jmin(topRowW, w - 12.0f) * 0.5f;
        const float topRowY = r.getCentreY() - titleFont * 0.65f;

        drawVectorIcon(g, icon_, { startX, topRowY + (titleFont - iconSize) * 0.5f, iconSize, iconSize }, iconCol_, 1.8f);
        g.setFont(fTitle);
        g.setColour(textCol_);
        g.drawText(title_, static_cast<int>(startX + iconSize + 6.0f), static_cast<int>(topRowY - 2.0f),
                   static_cast<int>(juce::jmax(10.0f, r.getRight() - (startX + iconSize + 10.0f))), static_cast<int>(titleFont + 4.0f),
                   juce::Justification::centredLeft, true);

        g.setFont(juce::FontOptions(subFont));
        g.setColour(subCol_);
        g.drawText(subtitle_, static_cast<int>(r.getX() + 4.0f), static_cast<int>(r.getCentreY() + 3.0f),
                   static_cast<int>(w - 8.0f), static_cast<int>(subFont + 5.0f),
                   juce::Justification::centred, true);
    }
}

} // namespace wavedeck
