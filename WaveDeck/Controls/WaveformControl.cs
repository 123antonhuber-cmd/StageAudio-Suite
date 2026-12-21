using System.Globalization;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using WaveDeck.Models;
using WaveDeck.Services;

namespace WaveDeck.Controls;

/// <summary>
/// High-precision interactive zoomable waveform control with multi-cue timeline:
/// - Top time ruler
/// - Main waveform canvas:
///     * Left-click / drag = Seek (or click a Cue tag pill to jump to that Cue)
///     * Double-click a Cue tag pill = Rename Cue
///     * Right-click on empty waveform or Shift+Left-click = Add new Cue point at cursor
///     * Right-click on a Cue tag pill = Jump / Rename / Delete menu
///     * MouseWheel = Zoom at cursor (1x - 32x), Shift+Wheel or Middle-drag = Pan
/// - Bottom full-track Overview Minimap showing all Cue ticks and viewport frame
/// </summary>
public sealed class WaveformControl : FrameworkElement
{
    private const double RulerHeight = 20.0;
    private const double OverviewHeight = 26.0;
    private const double GapHeight = 4.0;

    private WaveformData? _waveform;
    private double _durationSeconds;
    private double _positionSeconds;
    private List<CuePoint> _cues = [];
    private string? _activeCueId;

    private double _zoomLevel = 1.0;
    private double _viewStartFraction;

    private bool _isLoading;
    private bool _isSeeking;
    private bool _isPanningMain;
    private bool _isDraggingOverview;
    private double _panAnchorX;
    private double _panAnchorViewStart;

    private bool _isHovering;
    private Point _hoverPoint;

    private readonly List<(Rect HitRect, CuePoint Cue)> _cuePillHits = [];

    private SolidColorBrush _bgBrush = Freeze(new SolidColorBrush(Color.FromRgb(13, 17, 23)));
    private SolidColorBrush _rulerBgBrush = Freeze(new SolidColorBrush(Color.FromRgb(20, 25, 35)));
    private SolidColorBrush _overviewBgBrush = Freeze(new SolidColorBrush(Color.FromRgb(17, 22, 31)));
    private SolidColorBrush _playedWaveBrush = Freeze(new SolidColorBrush(Color.FromRgb(56, 189, 248)));
    private SolidColorBrush _playedWaveCoreBrush = Freeze(new SolidColorBrush(Color.FromRgb(125, 211, 252)));
    private SolidColorBrush _overviewViewportFill = Freeze(new SolidColorBrush(Color.FromArgb(45, 56, 189, 248)));
    private Pen _playheadGlowPen = Freeze(new Pen(new SolidColorBrush(Color.FromArgb(90, 56, 189, 248)), 5.0));
    private Pen _overviewViewportPen = Freeze(new Pen(new SolidColorBrush(Color.FromRgb(56, 189, 248)), 1.4));

    private static readonly SolidColorBrush PreCueShadeBrush = Freeze(new SolidColorBrush(Color.FromArgb(95, 0, 0, 0)));
    private static readonly SolidColorBrush UnplayedWaveBrush = Freeze(new SolidColorBrush(Color.FromRgb(71, 85, 105)));
    private static readonly SolidColorBrush UnplayedWaveCoreBrush = Freeze(new SolidColorBrush(Color.FromRgb(100, 116, 139)));
    private static readonly SolidColorBrush OverviewWaveBrush = Freeze(new SolidColorBrush(Color.FromRgb(82, 102, 130)));
    private SolidColorBrush _cueBrush = Freeze(new SolidColorBrush(Color.FromRgb(45, 212, 191)));
    private SolidColorBrush _activeCueBrush = Freeze(new SolidColorBrush(Color.FromRgb(110, 240, 224)));
    private static readonly SolidColorBrush PlayheadBrush = Freeze(new SolidColorBrush(Color.FromRgb(248, 250, 252)));
    private static readonly SolidColorBrush HoverTooltipBg = Freeze(new SolidColorBrush(Color.FromArgb(225, 15, 23, 42)));
    private static readonly SolidColorBrush MutedTextBrush = Freeze(new SolidColorBrush(Color.FromRgb(148, 163, 184)));
    private static readonly SolidColorBrush BrightTextBrush = Freeze(new SolidColorBrush(Color.FromRgb(241, 245, 249)));

    private static readonly Pen CenterLinePen = Freeze(new Pen(new SolidColorBrush(Color.FromArgb(65, 148, 163, 184)), 1.0));
    private static readonly Pen GridLinePen = Freeze(new Pen(new SolidColorBrush(Color.FromArgb(32, 148, 163, 184)), 1.0));
    private Pen _borderPen = Freeze(new Pen(new SolidColorBrush(Color.FromRgb(38, 48, 66)), 1.0));
    private static readonly Pen PlayheadPen = Freeze(new Pen(PlayheadBrush, 1.8));
    private Pen _cuePen = Freeze(new Pen(new SolidColorBrush(Color.FromRgb(45, 212, 191)), 1.6));
    private Pen _activeCuePen = Freeze(new Pen(new SolidColorBrush(Color.FromRgb(110, 240, 224)), 2.2));
    private static readonly Pen ActivePillBorderPen = Freeze(new Pen(Brushes.White, 1.1));
    private static readonly Pen HoverPen = Freeze(new Pen(new SolidColorBrush(Color.FromArgb(140, 226, 232, 240)), 1.0) { DashStyle = DashStyles.Dash });

    private static readonly Typeface UiTypeface = new(new FontFamily("Segoe UI"), FontStyles.Normal, FontWeights.SemiBold, FontStretches.Normal);
    private static readonly Typeface MonoTypeface = new(new FontFamily("Consolas"), FontStyles.Normal, FontWeights.SemiBold, FontStretches.Normal);

    public event Action<double>? SeekRequested;
    public event Action<double>? CueAddedRequested;
    public event Action<CuePoint>? CueSelectedRequested;
    public event Action<CuePoint>? CueRenameRequested;
    public event Action<CuePoint>? CueDeleteRequested;
    public event Action<double>? ZoomChanged;

    public double ZoomLevel
    {
        get => _zoomLevel;
        set
        {
            double clamped = Math.Clamp(value, 1.0, 32.0);
            if (Math.Abs(_zoomLevel - clamped) > 0.001)
            {
                double center = _viewStartFraction + VisibleSpanFraction * 0.5;
                _zoomLevel = clamped;
                SetViewStartFraction(center - VisibleSpanFraction * 0.5);
                ZoomChanged?.Invoke(_zoomLevel);
                InvalidateVisual();
            }
        }
    }

    public double VisibleSpanFraction => 1.0 / _zoomLevel;

    public WaveformControl()
    {
        Focusable = false;
        ClipToBounds = true;
        Cursor = Cursors.Hand;
    }

    public void ApplyTheme(ThemeDefinition theme)
    {
        _bgBrush = Freeze(new SolidColorBrush(theme.BgInset));
        _rulerBgBrush = Freeze(new SolidColorBrush(theme.BgPanel));
        _overviewBgBrush = Freeze(new SolidColorBrush(theme.BgPrimary));
        _playedWaveBrush = Freeze(new SolidColorBrush(theme.WavePlayed));
        _playedWaveCoreBrush = Freeze(new SolidColorBrush(theme.WaveCore));
        _overviewViewportFill = Freeze(new SolidColorBrush(Color.FromArgb(theme.IsNeonGlow ? (byte)68 : (byte)48, theme.WavePlayed.R, theme.WavePlayed.G, theme.WavePlayed.B)));
        _playheadGlowPen = Freeze(new Pen(new SolidColorBrush(Color.FromArgb(theme.IsNeonGlow ? (byte)155 : (byte)95, theme.WavePlayed.R, theme.WavePlayed.G, theme.WavePlayed.B)), theme.IsNeonGlow ? 8.0 : 5.0));
        _overviewViewportPen = Freeze(new Pen(_playedWaveBrush, theme.IsNeonGlow ? 2.0 : 1.4));

        _cueBrush = Freeze(new SolidColorBrush(ThemeService.Blend(theme.BgInset, theme.Accent2, 0.78)));
        _activeCueBrush = Freeze(new SolidColorBrush(theme.Accent2));
        _cuePen = Freeze(new Pen(_cueBrush, 1.6));
        _activeCuePen = Freeze(new Pen(_activeCueBrush, theme.IsNeonGlow ? 2.6 : 2.2));
        _borderPen = Freeze(new Pen(new SolidColorBrush(theme.Border), 1.0));

        InvalidateVisual();
    }

    public void SetLoading(bool loading)
    {
        _isLoading = loading;
        if (loading) _waveform = null;
        InvalidateVisual();
    }

    public void SetWaveform(WaveformData? data, double durationSeconds, IEnumerable<CuePoint> cues, string? activeCueId = null)
    {
        _waveform = data;
        _durationSeconds = Math.Max(durationSeconds, data?.DurationSeconds ?? 0);
        _cues = cues.OrderBy(c => c.PositionSeconds).ToList();
        _activeCueId = activeCueId ?? _cues.FirstOrDefault()?.Id;
        _isLoading = false;
        _zoomLevel = 1.0;
        _viewStartFraction = 0.0;
        ZoomChanged?.Invoke(_zoomLevel);
        InvalidateVisual();
    }

    public void UpdateCues(IEnumerable<CuePoint> cues, string? activeCueId = null)
    {
        _cues = cues.OrderBy(c => c.PositionSeconds).ToList();
        _activeCueId = activeCueId;
        InvalidateVisual();
    }

    public void UpdatePosition(double positionSeconds, double durationSeconds)
    {
        _positionSeconds = positionSeconds;
        if (durationSeconds > 0)
            _durationSeconds = durationSeconds;

        if (_zoomLevel > 1.01 && _durationSeconds > 0 && !_isPanningMain && !_isDraggingOverview)
        {
            double posFrac = Math.Clamp(_positionSeconds / _durationSeconds, 0.0, 1.0);
            double endFrac = _viewStartFraction + VisibleSpanFraction;
            if (posFrac > endFrac - VisibleSpanFraction * 0.08 || posFrac < _viewStartFraction)
            {
                SetViewStartFraction(posFrac - VisibleSpanFraction * 0.15);
            }
        }

        InvalidateVisual();
    }

    public void ResetZoom()
    {
        _zoomLevel = 1.0;
        _viewStartFraction = 0.0;
        ZoomChanged?.Invoke(_zoomLevel);
        InvalidateVisual();
    }

    public void ZoomByFactor(double factor, double anchorFraction = 0.5)
    {
        double oldZoom = _zoomLevel;
        double newZoom = Math.Clamp(oldZoom * factor, 1.0, 32.0);
        if (Math.Abs(newZoom - oldZoom) < 0.001) return;

        double timeAtAnchor = _viewStartFraction + anchorFraction * (1.0 / oldZoom);
        _zoomLevel = newZoom;
        SetViewStartFraction(timeAtAnchor - anchorFraction * (1.0 / newZoom));
        ZoomChanged?.Invoke(_zoomLevel);
        InvalidateVisual();
    }

    private void SetViewStartFraction(double start)
    {
        double maxStart = Math.Max(0.0, 1.0 - VisibleSpanFraction);
        _viewStartFraction = Math.Clamp(start, 0.0, maxStart);
    }

    private Rect GetMainWaveRect()
    {
        double h = Math.Max(20, ActualHeight - RulerHeight - OverviewHeight - GapHeight);
        return new Rect(0, RulerHeight, Math.Max(1, ActualWidth), h);
    }

    private Rect GetOverviewRect()
    {
        double y = Math.Max(RulerHeight + 20, ActualHeight - OverviewHeight);
        return new Rect(0, y, Math.Max(1, ActualWidth), OverviewHeight);
    }

    private double XToTimeSeconds(double x, bool isOverview)
    {
        if (_durationSeconds <= 0 || ActualWidth <= 1) return 0;
        double relX = Math.Clamp(x / ActualWidth, 0.0, 1.0);
        double frac = isOverview
            ? relX
            : _viewStartFraction + relX * VisibleSpanFraction;
        return Math.Clamp(frac * _durationSeconds, 0.0, _durationSeconds);
    }

    private double TimeSecondsToMainX(double seconds)
    {
        if (_durationSeconds <= 0 || ActualWidth <= 1) return -100;
        double frac = seconds / _durationSeconds;
        double rel = (frac - _viewStartFraction) / VisibleSpanFraction;
        return rel * ActualWidth;
    }

    private CuePoint? HitTestCuePill(Point pt)
    {
        for (int i = _cuePillHits.Count - 1; i >= 0; i--)
        {
            if (_cuePillHits[i].HitRect.Contains(pt))
                return _cuePillHits[i].Cue;
        }
        return null;
    }

    protected override void OnMouseDown(MouseButtonEventArgs e)
    {
        base.OnMouseDown(e);
        var pos = e.GetPosition(this);
        var overviewRect = GetOverviewRect();

        if (_durationSeconds <= 0) return;

        if (e.ChangedButton == MouseButton.Middle)
        {
            _isPanningMain = true;
            _panAnchorX = pos.X;
            _panAnchorViewStart = _viewStartFraction;
            CaptureMouse();
            e.Handled = true;
            return;
        }

        // Check Cue Pill interaction first!
        var hitCue = HitTestCuePill(pos);
        if (hitCue != null)
        {
            if (e.ChangedButton == MouseButton.Left)
            {
                if (e.ClickCount >= 2)
                {
                    CueRenameRequested?.Invoke(hitCue);
                }
                else
                {
                    _activeCueId = hitCue.Id;
                    CueSelectedRequested?.Invoke(hitCue);
                    InvalidateVisual();
                }
                e.Handled = true;
                return;
            }
            else if (e.ChangedButton == MouseButton.Right)
            {
                ShowCuePillContextMenu(hitCue);
                e.Handled = true;
                return;
            }
        }

        // Overview bar interaction
        if (overviewRect.Contains(pos))
        {
            if (e.ChangedButton == MouseButton.Left)
            {
                if (_zoomLevel > 1.01)
                {
                    _isDraggingOverview = true;
                    double frac = Math.Clamp(pos.X / ActualWidth, 0.0, 1.0);
                    SetViewStartFraction(frac - VisibleSpanFraction * 0.5);
                    CaptureMouse();
                    InvalidateVisual();
                }
                else
                {
                    SeekRequested?.Invoke(XToTimeSeconds(pos.X, true));
                }
                e.Handled = true;
            }
            else if (e.ChangedButton == MouseButton.Right)
            {
                CueAddedRequested?.Invoke(XToTimeSeconds(pos.X, true));
                e.Handled = true;
            }
            return;
        }

        // Right-Click OR Shift+Left-Click on main waveform adds a new Cue point!
        if (e.ChangedButton == MouseButton.Right ||
            (e.ChangedButton == MouseButton.Left && (Keyboard.Modifiers & ModifierKeys.Shift) == ModifierKeys.Shift))
        {
            double sec = XToTimeSeconds(pos.X, false);
            CueAddedRequested?.Invoke(sec);
            e.Handled = true;
            return;
        }

        // Left-Click / Drag seeks immediately
        if (e.ChangedButton == MouseButton.Left)
        {
            _isSeeking = true;
            CaptureMouse();
            double sec = XToTimeSeconds(pos.X, false);
            _positionSeconds = sec;
            SeekRequested?.Invoke(sec);
            InvalidateVisual();
            e.Handled = true;
        }
    }

    private void ShowCuePillContextMenu(CuePoint cue)
    {
        var menu = new ContextMenu();
        var jump = new MenuItem { Header = $"▶ Zu „{cue.Name}“ ({cue.TimeDisplay}) springen" };
        jump.Click += (_, _) => CueSelectedRequested?.Invoke(cue);

        var rename = new MenuItem { Header = "✏ Cue umbenennen…" };
        rename.Click += (_, _) => CueRenameRequested?.Invoke(cue);

        var del = new MenuItem { Header = "🗑 Diesen Cue löschen" };
        del.Click += (_, _) => CueDeleteRequested?.Invoke(cue);

        menu.Items.Add(jump);
        menu.Items.Add(rename);
        menu.Items.Add(new Separator());
        menu.Items.Add(del);
        menu.PlacementTarget = this;
        menu.IsOpen = true;
    }

    protected override void OnMouseMove(MouseEventArgs e)
    {
        base.OnMouseMove(e);
        var pos = e.GetPosition(this);
        _hoverPoint = pos;
        _isHovering = true;

        if (_isPanningMain && ActualWidth > 1)
        {
            double dxFrac = (pos.X - _panAnchorX) / ActualWidth;
            SetViewStartFraction(_panAnchorViewStart - dxFrac * VisibleSpanFraction);
            InvalidateVisual();
            return;
        }

        if (_isDraggingOverview && ActualWidth > 1)
        {
            double frac = Math.Clamp(pos.X / ActualWidth, 0.0, 1.0);
            SetViewStartFraction(frac - VisibleSpanFraction * 0.5);
            InvalidateVisual();
            return;
        }

        if (_isSeeking && _durationSeconds > 0)
        {
            double sec = XToTimeSeconds(pos.X, false);
            _positionSeconds = sec;
            SeekRequested?.Invoke(sec);
            InvalidateVisual();
            return;
        }

        InvalidateVisual();
    }

    protected override void OnMouseUp(MouseButtonEventArgs e)
    {
        base.OnMouseUp(e);
        if (_isSeeking || _isPanningMain || _isDraggingOverview)
        {
            _isSeeking = false;
            _isPanningMain = false;
            _isDraggingOverview = false;
            ReleaseMouseCapture();
        }
    }

    protected override void OnMouseLeave(MouseEventArgs e)
    {
        base.OnMouseLeave(e);
        _isHovering = false;
        InvalidateVisual();
    }

    protected override void OnMouseWheel(MouseWheelEventArgs e)
    {
        base.OnMouseWheel(e);
        if (_durationSeconds <= 0 || ActualWidth <= 1) return;

        var pos = e.GetPosition(this);
        double anchor = Math.Clamp(pos.X / ActualWidth, 0.0, 1.0);

        if ((Keyboard.Modifiers & ModifierKeys.Shift) == ModifierKeys.Shift && _zoomLevel > 1.01)
        {
            double panStep = VisibleSpanFraction * 0.18 * (e.Delta > 0 ? -1 : 1);
            SetViewStartFraction(_viewStartFraction + panStep);
            InvalidateVisual();
        }
        else
        {
            double factor = e.Delta > 0 ? 1.35 : (1.0 / 1.35);
            ZoomByFactor(factor, anchor);
        }

        e.Handled = true;
    }

    protected override void OnRender(DrawingContext dc)
    {
        double w = ActualWidth;
        double h = ActualHeight;
        if (w <= 2 || h <= 2) return;

        _cuePillHits.Clear();

        var mainRect = GetMainWaveRect();
        var overviewRect = GetOverviewRect();
        double dpi = VisualTreeHelper.GetDpi(this).PixelsPerDip;

        dc.DrawRectangle(_bgBrush, null, new Rect(0, 0, w, h));
        dc.DrawRectangle(_rulerBgBrush, null, new Rect(0, 0, w, RulerHeight));
        dc.DrawRectangle(_overviewBgBrush, null, overviewRect);

        dc.DrawLine(_borderPen, new Point(0, RulerHeight), new Point(w, RulerHeight));
        dc.DrawLine(_borderPen, new Point(0, overviewRect.Top), new Point(w, overviewRect.Top));

        if (_isLoading)
        {
            DrawCenteredMessage(dc, mainRect, "Wellenform wird analysiert …", dpi);
            return;
        }

        if (_waveform == null || _waveform.MaxPeaks.Length == 0 || _durationSeconds <= 0)
        {
            DrawCenteredMessage(dc, mainRect, "Track aus Playlist oder Dateifenstern laden  ·  Linksklick: Springen  ·  Rechtsklick: Cue hinzufügen  ·  Mausrad: Zoom", dpi);
            return;
        }

        DrawTimeRulerAndGrid(dc, mainRect, dpi);

        double midY = mainRect.Top + mainRect.Height * 0.5;
        dc.DrawLine(CenterLinePen, new Point(0, midY), new Point(w, midY));

        DrawMainWaveform(dc, mainRect);

        // Pre-Cue dimmed region before the earliest Start Cue
        if (_cues.Count > 0 && _cues[0].PositionSeconds > 0.05)
        {
            double firstCueX = TimeSecondsToMainX(_cues[0].PositionSeconds);
            if (firstCueX > 0)
            {
                double clampedW = Math.Min(w, firstCueX);
                dc.DrawRectangle(PreCueShadeBrush, null, new Rect(0, mainRect.Top, clampedW, mainRect.Height));
            }
        }

        // Draw ALL Cue Points with smart label staggering (up to 3 rows)
        DrawAllCueMarkers(dc, mainRect, w, dpi);

        // Playhead Line
        double playX = TimeSecondsToMainX(_positionSeconds);
        if (playX >= -2 && playX <= w + 2)
        {
            dc.DrawLine(_playheadGlowPen, new Point(playX, RulerHeight), new Point(playX, mainRect.Bottom));
            dc.DrawLine(PlayheadPen, new Point(playX, RulerHeight), new Point(playX, mainRect.Bottom));

            var tri = new StreamGeometry();
            using (var ctx = tri.Open())
            {
                ctx.BeginFigure(new Point(playX - 5, RulerHeight - 7), true, true);
                ctx.LineTo(new Point(playX + 5, RulerHeight - 7), true, false);
                ctx.LineTo(new Point(playX, RulerHeight), true, false);
            }
            tri.Freeze();
            dc.DrawGeometry(_playedWaveBrush, null, tri);
        }

        DrawOverview(dc, overviewRect);

        // Hover Crosshair & Timestamp Tooltip
        if (_isHovering && mainRect.Contains(_hoverPoint))
        {
            double hx = _hoverPoint.X;
            dc.DrawLine(HoverPen, new Point(hx, mainRect.Top), new Point(hx, mainRect.Bottom));

            var hoverCue = HitTestCuePill(_hoverPoint);
            string tipText = hoverCue != null
                ? $"⚑ {hoverCue.Name} ({hoverCue.TimeDisplay})  ·  Klick: Springen · Doppelklick: Umbenennen · Rechtsklick: Menü"
                : $"{TrackItem.FormatTimePrecise(TimeSpan.FromSeconds(XToTimeSeconds(hx, false)))}  (Rechtsklick = Neuen Cue setzen)";

            var ft = new FormattedText(tipText, CultureInfo.InvariantCulture, FlowDirection.LeftToRight,
                MonoTypeface, 10, BrightTextBrush, dpi);
            double boxW = ft.Width + 12;
            double boxH = ft.Height + 6;
            double boxX = hx + 10 + boxW > w ? Math.Max(4, hx - boxW - 10) : hx + 10;
            double boxY = mainRect.Bottom - boxH - 5;

            dc.DrawRoundedRectangle(HoverTooltipBg, _borderPen, new Rect(boxX, boxY, boxW, boxH), 4, 4);
            dc.DrawText(ft, new Point(boxX + 6, boxY + 3));
        }
    }

    private void DrawAllCueMarkers(DrawingContext dc, Rect mainRect, double w, double dpi)
    {
        if (_cues.Count == 0) return;

        // Track right-edge X per row so nearby pills stack vertically cleanly instead of overlapping
        double[] rowRightEdge = [-1000, -1000, -1000];

        foreach (var cue in _cues)
        {
            double cueX = TimeSecondsToMainX(cue.PositionSeconds);
            if (cueX < -4 || cueX > w + 4) continue;

            bool isActive = string.Equals(cue.Id, _activeCueId, StringComparison.Ordinal);
            dc.DrawLine(isActive ? _activeCuePen : _cuePen, new Point(cueX, RulerHeight), new Point(cueX, mainRect.Bottom));

            string label = $"{cue.Name} {cue.TimeDisplay}";
            var ft = new FormattedText(label, CultureInfo.InvariantCulture, FlowDirection.LeftToRight,
                MonoTypeface, 9.8, Brushes.Black, dpi);

            double pillW = ft.Width + 10;
            double pillH = 16;
            double pillX = Math.Clamp(cueX, 0, Math.Max(0, w - pillW));

            int chosenRow = 0;
            for (int r = 0; r < rowRightEdge.Length; r++)
            {
                if (pillX > rowRightEdge[r] + 3)
                {
                    chosenRow = r;
                    break;
                }
                if (r == rowRightEdge.Length - 1)
                    chosenRow = r;
            }
            rowRightEdge[chosenRow] = pillX + pillW;

            double pillY = mainRect.Top + 3 + chosenRow * (pillH + 2);
            var pillRect = new Rect(pillX, pillY, pillW, pillH);

            dc.DrawRoundedRectangle(isActive ? _activeCueBrush : _cueBrush, isActive ? ActivePillBorderPen : null, pillRect, 3, 3);
            dc.DrawText(ft, new Point(pillX + 5, pillY + 1.5));

            _cuePillHits.Add((pillRect, cue));
        }
    }

    private void DrawTimeRulerAndGrid(DrawingContext dc, Rect mainRect, double dpi)
    {
        double visibleSecs = _durationSeconds * VisibleSpanFraction;
        if (visibleSecs <= 0.01) return;

        double[] intervals = [0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600];
        double targetTicks = Math.Max(3, ActualWidth / 110.0);
        double step = intervals[^1];
        foreach (var iv in intervals)
        {
            if (visibleSecs / iv <= targetTicks)
            {
                step = iv;
                break;
            }
        }

        double startSec = _viewStartFraction * _durationSeconds;
        double endSec = (_viewStartFraction + VisibleSpanFraction) * _durationSeconds;
        double firstTick = Math.Ceiling(startSec / step) * step;

        for (double t = firstTick; t <= endSec; t += step)
        {
            double x = TimeSecondsToMainX(t);
            if (x < 0 || x > ActualWidth) continue;

            dc.DrawLine(GridLinePen, new Point(x, mainRect.Top), new Point(x, mainRect.Bottom));
            dc.DrawLine(CenterLinePen, new Point(x, RulerHeight - 5), new Point(x, RulerHeight));

            string lbl = step < 1.0
                ? TrackItem.FormatTimePrecise(TimeSpan.FromSeconds(t))
                : TrackItem.FormatTime(TimeSpan.FromSeconds(t));
            var ft = new FormattedText(lbl, CultureInfo.InvariantCulture, FlowDirection.LeftToRight,
                MonoTypeface, 10, MutedTextBrush, dpi);
            dc.DrawText(ft, new Point(x + 3, 3));
        }
    }

    private void DrawMainWaveform(DrawingContext dc, Rect mainRect)
    {
        if (_waveform == null) return;
        var mins = _waveform.MinPeaks;
        var maxs = _waveform.MaxPeaks;
        int totalBins = maxs.Length;
        if (totalBins == 0) return;

        double w = mainRect.Width;
        double midY = mainRect.Top + mainRect.Height * 0.5;
        double halfH = mainRect.Height * 0.45;

        double startBinF = _viewStartFraction * totalBins;
        double endBinF = (_viewStartFraction + VisibleSpanFraction) * totalBins;
        double playX = TimeSecondsToMainX(_positionSeconds);

        const double barStep = 2.0;
        const double barWidth = 1.5;

        int barCount = (int)(w / barStep);
        for (int b = 0; b < barCount; b++)
        {
            double x = b * barStep;
            double bin0F = startBinF + (x / w) * (endBinF - startBinF);
            double bin1F = startBinF + ((x + barStep) / w) * (endBinF - startBinF);

            int i0 = Math.Clamp((int)Math.Floor(bin0F), 0, totalBins - 1);
            int i1 = Math.Clamp((int)Math.Ceiling(bin1F), i0, totalBins - 1);

            float peakPos = 0f;
            float peakNeg = 0f;
            for (int i = i0; i <= i1; i++)
            {
                if (maxs[i] > peakPos) peakPos = maxs[i];
                if (mins[i] < peakNeg) peakNeg = mins[i];
            }

            double topH = Math.Max(1.0, peakPos * halfH);
            double botH = Math.Max(1.0, Math.Abs(peakNeg) * halfH);

            bool isPlayed = x <= playX;
            var outerBrush = isPlayed ? _playedWaveBrush : UnplayedWaveBrush;
            var innerBrush = isPlayed ? _playedWaveCoreBrush : UnplayedWaveCoreBrush;

            dc.DrawRectangle(outerBrush, null, new Rect(x, midY - topH, barWidth, topH + botH));

            double coreTop = topH * 0.52;
            double coreBot = botH * 0.52;
            dc.DrawRectangle(innerBrush, null, new Rect(x, midY - coreTop, barWidth, coreTop + coreBot));
        }
    }

    private void DrawOverview(DrawingContext dc, Rect rect)
    {
        if (_waveform == null) return;
        var mins = _waveform.MinPeaks;
        var maxs = _waveform.MaxPeaks;
        int totalBins = maxs.Length;
        if (totalBins == 0) return;

        double w = rect.Width;
        double midY = rect.Top + rect.Height * 0.5;
        double halfH = rect.Height * 0.42;

        const double step = 2.0;
        int bars = (int)(w / step);
        for (int b = 0; b < bars; b++)
        {
            double x = b * step;
            int i0 = Math.Clamp((int)((x / w) * totalBins), 0, totalBins - 1);
            int i1 = Math.Clamp((int)(((x + step) / w) * totalBins), i0, totalBins - 1);

            float pMax = 0f;
            float pMin = 0f;
            for (int i = i0; i <= i1; i++)
            {
                if (maxs[i] > pMax) pMax = maxs[i];
                if (mins[i] < pMin) pMin = mins[i];
            }

            double topH = Math.Max(0.8, pMax * halfH);
            double botH = Math.Max(0.8, Math.Abs(pMin) * halfH);
            dc.DrawRectangle(OverviewWaveBrush, null, new Rect(x, midY - topH, 1.4, topH + botH));
        }

        // All Cue ticks on Overview Minimap
        if (_durationSeconds > 0)
        {
            foreach (var cue in _cues)
            {
                double cx = Math.Clamp(cue.PositionSeconds / _durationSeconds, 0, 1) * w;
                bool isActive = string.Equals(cue.Id, _activeCueId, StringComparison.Ordinal);
                dc.DrawLine(isActive ? _activeCuePen : _cuePen, new Point(cx, rect.Top), new Point(cx, rect.Bottom));
            }

            double px = Math.Clamp(_positionSeconds / _durationSeconds, 0, 1) * w;
            dc.DrawLine(PlayheadPen, new Point(px, rect.Top), new Point(px, rect.Bottom));
        }

        double vx = _viewStartFraction * w;
        double vw = Math.Max(8, VisibleSpanFraction * w);
        var vpRect = new Rect(vx, rect.Top + 1, Math.Min(vw, w - vx), rect.Height - 2);
        dc.DrawRectangle(_overviewViewportFill, _overviewViewportPen, vpRect);
    }

    private static void DrawCenteredMessage(DrawingContext dc, Rect rect, string text, double dpi)
    {
        var ft = new FormattedText(text, CultureInfo.InvariantCulture, FlowDirection.LeftToRight,
            UiTypeface, 12.5, MutedTextBrush, dpi);
        double x = rect.Left + Math.Max(8, (rect.Width - ft.Width) * 0.5);
        double y = rect.Top + Math.Max(8, (rect.Height - ft.Height) * 0.5);
        dc.DrawText(ft, new Point(x, y));
    }

    private static T Freeze<T>(T freezable) where T : Freezable
    {
        if (freezable.CanFreeze) freezable.Freeze();
        return freezable;
    }
}
