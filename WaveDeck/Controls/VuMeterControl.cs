using System.Windows;
using System.Windows.Media;
using WaveDeck.Services;

namespace WaveDeck.Controls;

/// <summary>
/// Smooth stereo peak + peak-hold LED-style VU meter.
/// </summary>
public sealed class VuMeterControl : FrameworkElement
{
    private double _leftLevel;
    private double _rightLevel;
    private double _leftPeakHold;
    private double _rightPeakHold;
    private int _leftHoldFrames;
    private int _rightHoldFrames;

    private SolidColorBrush _trackBg = Freeze(new SolidColorBrush(Color.FromRgb(12, 16, 24)));
    private SolidColorBrush _normalBrush = Freeze(new SolidColorBrush(Color.FromRgb(56, 189, 248)));
    private SolidColorBrush _warnBrush = Freeze(new SolidColorBrush(Color.FromRgb(45, 212, 191)));
    private static readonly SolidColorBrush ClipBrush = Freeze(new SolidColorBrush(Color.FromRgb(255, 42, 85)));
    private static readonly SolidColorBrush PeakBrush = Freeze(new SolidColorBrush(Color.FromRgb(248, 250, 252)));

    public void ApplyTheme(ThemeDefinition theme)
    {
        _trackBg = Freeze(new SolidColorBrush(theme.BgInset));
        _normalBrush = Freeze(new SolidColorBrush(theme.Accent));
        _warnBrush = Freeze(new SolidColorBrush(theme.Accent2));
        InvalidateVisual();
    }

    public void UpdateLevels(float leftLinear, float rightLinear)
    {
        double l = LinearToMeter01(leftLinear);
        double r = LinearToMeter01(rightLinear);

        // Fast attack, smooth decay
        _leftLevel = l > _leftLevel ? l : Math.Max(0, _leftLevel * 0.84);
        _rightLevel = r > _rightLevel ? r : Math.Max(0, _rightLevel * 0.84);

        if (_leftLevel >= _leftPeakHold)
        {
            _leftPeakHold = _leftLevel;
            _leftHoldFrames = 24;
        }
        else if (_leftHoldFrames > 0)
        {
            _leftHoldFrames--;
        }
        else
        {
            _leftPeakHold = Math.Max(_leftLevel, _leftPeakHold - 0.025);
        }

        if (_rightLevel >= _rightPeakHold)
        {
            _rightPeakHold = _rightLevel;
            _rightHoldFrames = 24;
        }
        else if (_rightHoldFrames > 0)
        {
            _rightHoldFrames--;
        }
        else
        {
            _rightPeakHold = Math.Max(_rightLevel, _rightPeakHold - 0.025);
        }

        InvalidateVisual();
    }

    private static double LinearToMeter01(float linear)
    {
        if (linear <= 0.0005f) return 0;
        double db = 20.0 * Math.Log10(linear);
        // Map -48 dB .. 0 dB -> 0 .. 1
        return Math.Clamp((db + 48.0) / 48.0, 0.0, 1.0);
    }

    protected override void OnRender(DrawingContext dc)
    {
        double w = ActualWidth;
        double h = ActualHeight;
        if (w <= 4 || h <= 4) return;

        double barH = Math.Max(4, (h - 4) * 0.5);
        DrawChannelBar(dc, new Rect(0, 0, w, barH), _leftLevel, _leftPeakHold);
        DrawChannelBar(dc, new Rect(0, barH + 4, w, barH), _rightLevel, _rightPeakHold);
    }

    private void DrawChannelBar(DrawingContext dc, Rect rect, double level, double peakHold)
    {
        dc.DrawRoundedRectangle(_trackBg, null, rect, 2, 2);

        const int segments = 24;
        double gap = 1.5;
        double segW = Math.Max(2, (rect.Width - gap * (segments - 1)) / segments);
        int litSegments = (int)Math.Round(level * segments);

        for (int i = 0; i < litSegments; i++)
        {
            double frac = (double)i / segments;
            var brush = frac >= 0.88 ? ClipBrush : (frac >= 0.68 ? _warnBrush : _normalBrush);
            double x = rect.Left + i * (segW + gap);
            dc.DrawRoundedRectangle(brush, null, new Rect(x, rect.Top, segW, rect.Height), 1, 1);
        }

        if (peakHold > 0.03)
        {
            int peakIdx = Math.Clamp((int)Math.Round(peakHold * (segments - 1)), 0, segments - 1);
            double px = rect.Left + peakIdx * (segW + gap);
            dc.DrawRectangle(PeakBrush, null, new Rect(px, rect.Top, Math.Max(2, segW), rect.Height));
        }
    }

    private static T Freeze<T>(T f) where T : Freezable
    {
        if (f.CanFreeze) f.Freeze();
        return f;
    }
}
