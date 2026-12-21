using System.Globalization;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using WaveDeck.Models;
using WaveDeck.Services;

namespace WaveDeck.Controls;

public partial class TransportBarControl : UserControl
{
    private double _scale = 1.0;
    private bool _isUndocked;
    private bool _isCompactTwoRow;
    private bool _suppressEvents;
    private double _moderationDuckDb = -14.0;

    // Dock configuration cache
    private bool _dockShowPlayPause = true;
    private bool _dockShowCrossfade = true;
    private bool _dockShowFadeOut = true;
    private bool _dockShowModeration = true;
    private bool _dockShowPauseEnd = true;
    private bool _dockShowSetEnd = true;
    private bool _dockShowStageLightConfig = true;
    private bool _dockShowUtilityBar;
    private int _dockHeroColumns;

    public event Action? PrevRequested;
    public event Action? PlayPauseRequested;
    public event Action? StopRequested;
    public event Action? NextRequested;
    public event Action? RepeatCycleRequested;
    public event Action<bool>? ShuffleChanged;
    public event Action<TrackEndAction>? TrackEndActionChanged;
    public event Action? FadeOutRequested;
    public event Action<double>? FadeOutDurationChanged;
    public event Action<bool>? CrossfadeEnabledChanged;
    public event Action<double>? CrossfadeDurationChanged;
    public event Action? CrossfadeNextRequested;
    public event Action<bool>? ModerationChanged;
    public event Action<double>? ScaleChanged;
    public event Action? DockToggleRequested;
    public event Action? PauseEndRequested;
    public event Action? SetEndRequested;
    public event Action? StageLightSettingsChanged;
    public event Action? StageLightRefreshRequested;

    public double TransportScale
    {
        get => _scale;
        set
        {
            double clamped = Math.Clamp(value, 0.75, 2.20);
            if (Math.Abs(_scale - clamped) > 0.005)
            {
                _scale = clamped;
                if (!_isUndocked)
                {
                    BarScaleTransform.ScaleX = _scale;
                    BarScaleTransform.ScaleY = _scale;
                }
                ScaleResetButton.Content = $"{(int)Math.Round(_scale * 100)}%";
                UpdateCompactModeFromWidth();
                ScaleChanged?.Invoke(_scale);
            }
        }
    }

    public bool IsUndocked
    {
        get => _isUndocked;
        set
        {
            if (_isUndocked == value) return;
            _isUndocked = value;
            DockToggleButton.Content = _isUndocked ? "⤓ Andocken" : "⧉ Abdocken";
            ApplyDockLayoutMode();
        }
    }

    public bool IsShuffleEnabled
    {
        get => ShuffleToggle.IsChecked == true;
        set
        {
            _suppressEvents = true;
            ShuffleToggle.IsChecked = value;
            _suppressEvents = false;
        }
    }

    public TrackEndAction TrackEndAction
    {
        get
        {
            if (TrackEndCombo.SelectedItem is ComboBoxItem item &&
                int.TryParse(item.Tag?.ToString(), out int val) &&
                Enum.IsDefined(typeof(TrackEndAction), val))
            {
                return (TrackEndAction)val;
            }
            return TrackEndAction.AutoPlayNext;
        }
        set
        {
            _suppressEvents = true;
            int idx = (int)value;
            if (idx >= 0 && idx < TrackEndCombo.Items.Count)
                TrackEndCombo.SelectedIndex = idx;
            _suppressEvents = false;
        }
    }

    public bool IsCrossfadeEnabled
    {
        get => CrossfadeAutoCheck.IsChecked == true;
        set
        {
            _suppressEvents = true;
            CrossfadeAutoCheck.IsChecked = value;
            UpdateCrossfadeReadouts();
            _suppressEvents = false;
        }
    }

    public double FadeOutSeconds
    {
        get => FadeOutSlider.Value;
        set
        {
            _suppressEvents = true;
            FadeOutSlider.Value = Math.Clamp(value, FadeOutSlider.Minimum, FadeOutSlider.Maximum);
            UpdateFadeOutReadouts();
            _suppressEvents = false;
        }
    }

    public double CrossfadeSeconds
    {
        get => CrossfadeSlider.Value;
        set
        {
            _suppressEvents = true;
            CrossfadeSlider.Value = Math.Clamp(value, CrossfadeSlider.Minimum, CrossfadeSlider.Maximum);
            UpdateCrossfadeReadouts();
            _suppressEvents = false;
        }
    }

    public bool IsModerationActive
    {
        get => ModerationToggle.IsChecked == true;
        set
        {
            _suppressEvents = true;
            ModerationToggle.IsChecked = value;
            UpdateModerationVisual();
            _suppressEvents = false;
        }
    }

    public string StageLightHost
    {
        get => string.IsNullOrWhiteSpace(StageLightHostBox.Text) ? StageLightClient.DefaultHost : StageLightHostBox.Text.Trim();
        set
        {
            _suppressEvents = true;
            StageLightHostBox.Text = string.IsNullOrWhiteSpace(value) ? StageLightClient.DefaultHost : value.Trim();
            _suppressEvents = false;
        }
    }

    public int StageLightPort
    {
        get => int.TryParse(StageLightPortBox.Text?.Trim(), out int p) && p is >= 1 and <= 65535
            ? p
            : StageLightClient.DefaultPort;
        set
        {
            _suppressEvents = true;
            StageLightPortBox.Text = (value is >= 1 and <= 65535 ? value : StageLightClient.DefaultPort).ToString(CultureInfo.InvariantCulture);
            _suppressEvents = false;
        }
    }

    public string StageLightSetStartSceneId
        => SetStartSceneCombo.SelectedValue as string ?? StageLightClient.DefaultSetStartSceneId;

    public string StageLightPauseSceneId
        => PauseSceneCombo.SelectedValue as string ?? StageLightClient.DefaultPauseSceneId;

    public double StageLightTransitionSeconds
    {
        get => StageLightTransitionSlider.Value;
        set
        {
            _suppressEvents = true;
            StageLightTransitionSlider.Value = Math.Clamp(value, StageLightTransitionSlider.Minimum, StageLightTransitionSlider.Maximum);
            UpdateStageLightTimeReadouts();
            _suppressEvents = false;
        }
    }

    public TransportBarControl()
    {
        InitializeComponent();
        UpdateCrossfadeReadouts();
        UpdateFadeOutReadouts();
        UpdateModerationVisual();
        UpdateStageLightTimeReadouts();
        SetStageLightScenes(StageLightClient.DefaultFallbackScenes,
            StageLightClient.DefaultSetStartSceneId,
            StageLightClient.DefaultPauseSceneId);
    }

    public void ApplyDockLayoutConfig(AppSettings settings)
    {
        _dockShowPlayPause = settings.DockShowPlayPause;
        _dockShowCrossfade = settings.DockShowCrossfade;
        _dockShowFadeOut = settings.DockShowFadeOut;
        _dockShowModeration = settings.DockShowModeration;
        _dockShowPauseEnd = settings.DockShowPauseEnd;
        _dockShowSetEnd = settings.DockShowSetEnd;
        _dockShowStageLightConfig = settings.DockShowStageLightConfig;
        _dockShowUtilityBar = settings.DockShowUtilityBar;
        _dockHeroColumns = settings.DockHeroColumns;

        if (_isUndocked)
            RebuildUndockedLayout();
    }

    public void RefreshUndockedResponsiveLayout()
    {
        if (!_isUndocked) return;
        UpdateUndockedGridColumns();
        UpdateUndockedTypography();
    }

    private void TransportBar_SizeChanged(object sender, SizeChangedEventArgs e)
    {
        if (_isUndocked)
        {
            RefreshUndockedResponsiveLayout();
            return;
        }

        if (e.WidthChanged)
            UpdateCompactModeFromWidth();
    }

    private void UpdateCompactModeFromWidth()
    {
        if (_isUndocked || ActualWidth <= 0)
            return;

        double effectiveWidth = ActualWidth / Math.Max(0.75, _scale);
        bool nextCompact = _isCompactTwoRow
            ? effectiveWidth < 1320
            : effectiveWidth < 1280;

        if (nextCompact != _isCompactTwoRow)
        {
            _isCompactTwoRow = nextCompact;
            ApplyDockedUtilityPlacement();
        }
    }

    private static void DetachFromParent(UIElement element)
    {
        if (element is FrameworkElement fe)
        {
            DetachFromNode(fe.Parent, element);
        }

        // Also guard against stale Visual parents (e.g. ContentPresenter)
        var visualParent = VisualTreeHelper.GetParent(element);
        if (visualParent != null)
        {
            DetachFromNode(visualParent, element);
        }
    }

    private static void DetachFromNode(DependencyObject? parent, UIElement element)
    {
        switch (parent)
        {
            case Panel p:
                p.Children.Remove(element);
                break;
            case ContentPresenter cp when ReferenceEquals(cp.Content, element):
                cp.Content = null;
                break;
            case ContentControl cc when ReferenceEquals(cc.Content, element):
                cc.Content = null;
                break;
            case Decorator dec when ReferenceEquals(dec.Child, element):
                dec.Child = null;
                break;
        }
    }

    private void ApplyDockedUtilityPlacement()
    {
        if (_isUndocked) return;

        CompactUtilityHost.Children.Clear();
        DetachFromParent(DockedUtilityPanel);
        DockedUtilityPanel.Visibility = Visibility.Visible;
        ScaleControlBorder.Visibility = Visibility.Visible;
        DockToggleButton.Visibility = Visibility.Visible;
        DockToggleButton.Content = "⧉ Abdocken";

        if (_isCompactTwoRow)
        {
            DockedUtilityPanel.Margin = new Thickness(0);
            DockedUtilityPanel.HorizontalAlignment = HorizontalAlignment.Center;
            CompactUtilityHost.Children.Add(DockedUtilityPanel);
            UndockedUtilityHost.Visibility = Visibility.Visible;
        }
        else
        {
            DockedUtilityPanel.Margin = new Thickness(8, 0, 0, 0);
            DockedUtilityPanel.HorizontalAlignment = HorizontalAlignment.Right;
            DockPanel.SetDock(DockedUtilityPanel, Dock.Right);
            if (!DockedTopDock.Children.Contains(DockedUtilityPanel))
                DockedTopDock.Children.Insert(0, DockedUtilityPanel);
            UndockedUtilityHost.Visibility = Visibility.Collapsed;
        }
    }

    private void ApplyDockLayoutMode()
    {
        if (_isUndocked)
        {
            // Native 1:1 scaling & Display ClearType — zero Viewbox/ScaleTransform blur!
            BarScaleTransform.ScaleX = 1.0;
            BarScaleTransform.ScaleY = 1.0;
            TextOptions.SetTextFormattingMode(this, TextFormattingMode.Display);

            DockedRootPanel.Visibility = Visibility.Collapsed;
            UndockedRootGrid.Visibility = Visibility.Visible;
            RebuildUndockedLayout();
        }
        else
        {
            // Restore docked layout & controls
            UndockedHeroGrid.Children.Clear();
            UndockedBottomWrap.Children.Clear();
            CompactUtilityHost.Children.Clear();

            UndockedRootGrid.Visibility = Visibility.Collapsed;
            DockedRootPanel.Visibility = Visibility.Visible;

            BarScaleTransform.ScaleX = _scale;
            BarScaleTransform.ScaleY = _scale;
            ClearValue(TextOptions.TextFormattingModeProperty);

            // Reattach 4 hero groups to HeroGrid
            AttachToGrid(PlayPauseGroup, HeroGrid, 0, 44, new Thickness(0, 0, 6, 0));
            AttachToGrid(CrossfadeGroup, HeroGrid, 1, 44, new Thickness(0, 0, 6, 0));
            AttachToGrid(FadeOutGroup, HeroGrid, 2, 44, new Thickness(0, 0, 6, 0));
            AttachToGrid(ModerationToggle, HeroGrid, 3, 44, new Thickness(0));

            // Reattach StageLight row controls
            AttachToGrid(PauseEndButton, DockedStageLightRow, 0, 44, new Thickness(0, 0, 6, 0));
            AttachToGrid(SetEndButton, DockedStageLightRow, 1, 44, new Thickness(0, 0, 6, 0));
            AttachToGrid(StageLightConfigGroup, DockedStageLightRow, 2, 44, new Thickness(0));

            // Reset typography to docked crisp sizes
            ApplyTypographySizes(14, 13, 10, 16);

            DockedUtilityPanel.Visibility = Visibility.Visible;
            ScaleControlBorder.Visibility = Visibility.Visible;
            DockToggleButton.Visibility = Visibility.Visible;
            DockToggleButton.Content = "⧉ Abdocken";

            ApplyDockedUtilityPlacement();
            UpdateCompactModeFromWidth();
        }
    }

    private static void AttachToGrid(FrameworkElement el, Grid target, int col, double height, Thickness margin)
    {
        DetachFromParent(el);
        el.Visibility = Visibility.Visible;
        el.Height = height;
        el.MinHeight = 0;
        el.Margin = margin;
        el.HorizontalAlignment = HorizontalAlignment.Stretch;
        el.VerticalAlignment = VerticalAlignment.Stretch;
        Grid.SetColumn(el, col);
        if (!target.Children.Contains(el))
            target.Children.Add(el);
    }

    private void RebuildUndockedLayout()
    {
        // Clear both undocked hosts and compact host first so no element ever has two parents
        UndockedHeroGrid.Children.Clear();
        UndockedBottomWrap.Children.Clear();
        CompactUtilityHost.Children.Clear();

        var candidates = new (FrameworkElement Control, bool Enabled)[]
        {
            (PlayPauseGroup, _dockShowPlayPause),
            (CrossfadeGroup, _dockShowCrossfade),
            (FadeOutGroup, _dockShowFadeOut),
            (ModerationToggle, _dockShowModeration),
            (PauseEndButton, _dockShowPauseEnd),
            (SetEndButton, _dockShowSetEnd)
        };

        var active = candidates.Where(c => c.Enabled).Select(c => c.Control).ToList();
        if (active.Count == 0)
        {
            // Safety fallback: never leave the dock completely empty
            active.Add(PlayPauseGroup);
        }

        foreach (var item in candidates)
        {
            DetachFromParent(item.Control);
            if (!active.Contains(item.Control))
            {
                item.Control.Visibility = Visibility.Collapsed;
            }
        }

        foreach (var el in active)
        {
            el.Visibility = Visibility.Visible;
            el.Height = double.NaN; // Fill UniformGrid cell evenly — all buttons identical size!
            el.MinHeight = 46;
            el.Margin = new Thickness(3);
            el.HorizontalAlignment = HorizontalAlignment.Stretch;
            el.VerticalAlignment = VerticalAlignment.Stretch;
            UndockedHeroGrid.Children.Add(el);
        }

        // Bottom optional strip: StageLight config & utility transport controls
        DetachFromParent(StageLightConfigGroup);
        DetachFromParent(DockedUtilityPanel);

        bool showAnyBottom = false;
        if (_dockShowStageLightConfig)
        {
            StageLightConfigGroup.Visibility = Visibility.Visible;
            StageLightConfigGroup.Height = 34;
            StageLightConfigGroup.Margin = new Thickness(3, 2, 3, 2);
            StageLightConfigGroup.VerticalAlignment = VerticalAlignment.Center;
            UndockedBottomWrap.Children.Add(StageLightConfigGroup);
            showAnyBottom = true;
        }
        else
        {
            StageLightConfigGroup.Visibility = Visibility.Collapsed;
        }

        if (_dockShowUtilityBar)
        {
            ScaleControlBorder.Visibility = Visibility.Collapsed;
            DockToggleButton.Visibility = Visibility.Collapsed;
            DockedUtilityPanel.Visibility = Visibility.Visible;
            DockedUtilityPanel.Margin = new Thickness(3, 2, 3, 2);
            DockedUtilityPanel.HorizontalAlignment = HorizontalAlignment.Center;
            UndockedBottomWrap.Children.Add(DockedUtilityPanel);
            showAnyBottom = true;
        }
        else
        {
            DockedUtilityPanel.Visibility = Visibility.Collapsed;
        }

        UndockedBottomBar.Visibility = showAnyBottom ? Visibility.Visible : Visibility.Collapsed;

        UpdateUndockedGridColumns();
        UpdateUndockedTypography();
    }

    private void UpdateUndockedGridColumns()
    {
        int count = UndockedHeroGrid.Children.Count;
        if (count <= 0) return;

        int cols;
        if (_dockHeroColumns > 0)
        {
            cols = Math.Clamp(_dockHeroColumns, 1, count);
        }
        else
        {
            double w = ActualWidth > 0 ? ActualWidth : 700;
            double h = UndockedHeroGrid.ActualHeight > 0 ? UndockedHeroGrid.ActualHeight : 120;

            if (count == 1)
                cols = 1;
            else if (count == 2)
                cols = w < 300 ? 1 : 2;
            else if (count == 3)
                cols = w < 380 ? 1 : 3;
            else if (count == 4)
                cols = (w >= 580 && h < 145) ? 4 : 2;
            else if (count == 5)
                cols = (w >= 760 && h < 145) ? 5 : (w < 430 ? 2 : 3);
            else // 6
                cols = (w >= 880 && h < 145) ? 6 : (w < 430 ? 2 : 3);
        }

        int rows = (int)Math.Ceiling((double)count / cols);
        UndockedHeroGrid.Columns = cols;
        UndockedHeroGrid.Rows = rows;
    }

    private void UpdateUndockedTypography()
    {
        int cols = Math.Max(1, UndockedHeroGrid.Columns);
        int rows = Math.Max(1, UndockedHeroGrid.Rows);
        double gridH = UndockedHeroGrid.ActualHeight > 0 ? UndockedHeroGrid.ActualHeight : 120;
        double gridW = ActualWidth > 0 ? ActualWidth : 700;
        double cellH = gridH / rows;
        double cellW = gridW / cols;

        if (cellH >= 86 && cellW >= 180)
            ApplyTypographySizes(16, 15, 11, 18);
        else if (cellH >= 64 && cellW >= 145)
            ApplyTypographySizes(15, 13, 10, 16);
        else
            ApplyTypographySizes(13, 12, 9.5, 14);
    }

    private void ApplyTypographySizes(double playFont, double heroFont, double subFont, double iconFont)
    {
        PlayPauseIcon.FontSize = iconFont;
        PlayPauseLabel.FontSize = playFont;
        CrossfadeHeroLabel.FontSize = heroFont;
        FadeOutHeroLabel.FontSize = heroFont;
        ModerationHeroLabel.FontSize = heroFont;
        ModerationSubLabel.FontSize = subFont;
        PauseEndHeroLabel.FontSize = heroFont;
        PauseEndSubLabel.FontSize = subFont;
        SetEndHeroLabel.FontSize = heroFont;
        SetEndSubLabel.FontSize = subFont;
    }

    public void SetPlayingState(bool isPlaying)
    {
        PlayPauseIcon.Text = isPlaying ? "⏸" : "▶";
        PlayPauseLabel.Text = isPlaying ? "PAUSE" : "PLAY";
    }

    public void SetRepeatLabel(string label) => RepeatButton.Content = label;

    public void SetModerationState(bool active, double duckDb)
    {
        _moderationDuckDb = duckDb;
        IsModerationActive = active;
    }

    public void SetFadeOutProgress(bool isFading, float progress01)
    {
        if (isFading)
        {
            int pct = (int)Math.Round((1.0 - progress01) * 100);
            FadeOutHeroLabel.Text = $"FADING {pct}%";
        }
        else if (FadeOutHeroLabel.Text != "FADE OUT")
        {
            FadeOutHeroLabel.Text = "FADE OUT";
        }
    }

    private void UpdateCrossfadeReadouts()
    {
        if (CrossfadeValueText == null || CrossfadeSlider == null) return;
        CrossfadeValueText.Text = $"{CrossfadeSlider.Value:F1}s ▾";
        if (CrossfadePopupValue != null)
            CrossfadePopupValue.Text = $"{CrossfadeSlider.Value:F1} s";
        if (CrossfadeAutoDot != null)
        {
            bool auto = CrossfadeAutoCheck.IsChecked == true;
            CrossfadeAutoDot.Text = auto ? "AUTO" : "MAN.";
            CrossfadeAutoDot.Opacity = auto ? 1.0 : 0.45;
        }
    }

    private void UpdateFadeOutReadouts()
    {
        if (FadeOutValueText == null || FadeOutSlider == null) return;
        FadeOutValueText.Text = $"{FadeOutSlider.Value:F1}s ▾";
        if (FadeOutPopupValue != null)
            FadeOutPopupValue.Text = $"{FadeOutSlider.Value:F1} s";
    }

    private void UpdateModerationVisual()
    {
        if (ModerationSubLabel == null) return;
        bool active = ModerationToggle.IsChecked == true;
        if (active)
        {
            ModerationHeroLabel.Text = "🎙 REDUZIERT";
            ModerationSubLabel.Text = $"Aktiv ({_moderationDuckDb:F0} dB)";
            ModerationSubLabel.Foreground = TryFindResource("ThemeAccent2Text") as Brush
                ?? new SolidColorBrush(Color.FromRgb(254, 240, 138));
        }
        else
        {
            ModerationHeroLabel.Text = "🎙 MODERATION";
            ModerationSubLabel.Text = $"Normal (→ {_moderationDuckDb:F0} dB)";
            ModerationSubLabel.Foreground = new SolidColorBrush(Color.FromRgb(148, 163, 184));
        }
    }

    private void Prev_Click(object sender, RoutedEventArgs e) => PrevRequested?.Invoke();
    private void PlayPause_Click(object sender, RoutedEventArgs e) => PlayPauseRequested?.Invoke();
    private void Stop_Click(object sender, RoutedEventArgs e) => StopRequested?.Invoke();
    private void Next_Click(object sender, RoutedEventArgs e) => NextRequested?.Invoke();
    private void Repeat_Click(object sender, RoutedEventArgs e) => RepeatCycleRequested?.Invoke();
    private void FadeOut_Click(object sender, RoutedEventArgs e) => FadeOutRequested?.Invoke();
    private void CrossfadeNext_Click(object sender, RoutedEventArgs e) => CrossfadeNextRequested?.Invoke();
    private void DockToggle_Click(object sender, RoutedEventArgs e) => DockToggleRequested?.Invoke();

    private void Shuffle_Changed(object sender, RoutedEventArgs e)
    {
        if (!_suppressEvents) ShuffleChanged?.Invoke(ShuffleToggle.IsChecked == true);
    }

    private void TrackEndCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (!_suppressEvents) TrackEndActionChanged?.Invoke(TrackEndAction);
    }

    private void FadeOutSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        UpdateFadeOutReadouts();
        if (!_suppressEvents) FadeOutDurationChanged?.Invoke(FadeOutSlider.Value);
    }

    private void FadeOutPreset_Click(object sender, RoutedEventArgs e)
    {
        if (sender is Button b && double.TryParse(b.Tag?.ToString(), CultureInfo.InvariantCulture, out double secs))
        {
            FadeOutSlider.Value = secs;
            FadeOutTimeToggle.IsChecked = false;
        }
    }

    private void CrossfadeAuto_Changed(object sender, RoutedEventArgs e)
    {
        UpdateCrossfadeReadouts();
        if (!_suppressEvents) CrossfadeEnabledChanged?.Invoke(CrossfadeAutoCheck.IsChecked == true);
    }

    private void CrossfadeSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        UpdateCrossfadeReadouts();
        if (!_suppressEvents) CrossfadeDurationChanged?.Invoke(CrossfadeSlider.Value);
    }

    private void CrossfadePreset_Click(object sender, RoutedEventArgs e)
    {
        if (sender is Button b && double.TryParse(b.Tag?.ToString(), CultureInfo.InvariantCulture, out double secs))
        {
            CrossfadeSlider.Value = secs;
            CrossfadeTimeToggle.IsChecked = false;
        }
    }

    private void ModerationToggle_Changed(object sender, RoutedEventArgs e)
    {
        UpdateModerationVisual();
        if (!_suppressEvents) ModerationChanged?.Invoke(ModerationToggle.IsChecked == true);
    }

    private void ScaleDown_Click(object sender, RoutedEventArgs e) => TransportScale = Math.Round(_scale - 0.10, 2);
    private void ScaleUp_Click(object sender, RoutedEventArgs e) => TransportScale = Math.Round(_scale + 0.10, 2);
    private void ScaleReset_Click(object sender, RoutedEventArgs e) => TransportScale = 1.0;

    // ==================== STAGELIGHT SHOW-ÜBERGÄNGE ====================
    public void SetStageLightConnectionState(bool connected, string? detail = null)
    {
        var brush = new SolidColorBrush(connected
            ? Color.FromRgb(34, 197, 94)
            : Color.FromRgb(239, 68, 68));
        brush.Freeze();
        StageLightStatusDot.Fill = brush;
        StageLightPopupDot.Fill = brush;

        if (connected)
        {
            StageLightStatusText.Text = string.IsNullOrWhiteSpace(detail)
                ? $"Verbunden mit http://{StageLightHost}:{StageLightPort}"
                : $"Verbunden — {detail}";
            StageLightStatusText.Foreground = new SolidColorBrush(Color.FromRgb(134, 239, 172));
        }
        else
        {
            StageLightStatusText.Text = string.IsNullOrWhiteSpace(detail)
                ? $"Offline ({StageLightHost}:{StageLightPort})"
                : $"Offline — {detail}";
            StageLightStatusText.Foreground = new SolidColorBrush(Color.FromRgb(252, 165, 165));
        }
    }

    public void SetStageLightScenes(
        IReadOnlyList<StageLightSceneItem> scenes,
        string selectedSetStartId,
        string selectedPauseId)
    {
        var list = scenes.Count > 0
            ? scenes.ToList()
            : StageLightClient.DefaultFallbackScenes.ToList();

        EnsureScenePresent(list, selectedSetStartId);
        EnsureScenePresent(list, selectedPauseId);

        _suppressEvents = true;
        try
        {
            SetStartSceneCombo.ItemsSource = list;
            PauseSceneCombo.ItemsSource = list;
            SetStartSceneCombo.SelectedValue = selectedSetStartId;
            PauseSceneCombo.SelectedValue = selectedPauseId;
            if (SetStartSceneCombo.SelectedIndex < 0 && list.Count > 0)
                SetStartSceneCombo.SelectedIndex = 0;
            if (PauseSceneCombo.SelectedIndex < 0 && list.Count > 0)
                PauseSceneCombo.SelectedIndex = Math.Min(1, list.Count - 1);
        }
        finally
        {
            _suppressEvents = false;
        }
    }

    private static void EnsureScenePresent(List<StageLightSceneItem> list, string sceneId)
    {
        if (string.IsNullOrWhiteSpace(sceneId)) return;
        if (list.Any(s => string.Equals(s.Id, sceneId, StringComparison.OrdinalIgnoreCase))) return;
        var fallback = StageLightClient.DefaultFallbackScenes
            .FirstOrDefault(s => string.Equals(s.Id, sceneId, StringComparison.OrdinalIgnoreCase));
        list.Insert(0, fallback ?? new StageLightSceneItem(sceneId, sceneId, "Manuell"));
    }

    private void UpdateStageLightTimeReadouts()
    {
        if (StageLightTimeText == null || StageLightTransitionSlider == null) return;
        StageLightTimeText.Text = $"{StageLightTransitionSlider.Value:F1}s ▾";
        if (StageLightPopupTimeValue != null)
            StageLightPopupTimeValue.Text = $"{StageLightTransitionSlider.Value:F1} s";
    }

    private void PauseEnd_Click(object sender, RoutedEventArgs e) => PauseEndRequested?.Invoke();
    private void SetEnd_Click(object sender, RoutedEventArgs e) => SetEndRequested?.Invoke();
    private void StageLightRefresh_Click(object sender, RoutedEventArgs e) => StageLightRefreshRequested?.Invoke();

    private void StageLightEndpoint_Changed(object sender, RoutedEventArgs e)
    {
        if (_suppressEvents) return;
        if (!int.TryParse(StageLightPortBox.Text?.Trim(), out int p) || p is < 1 or > 65535)
            StageLightPortBox.Text = StageLightClient.DefaultPort.ToString(CultureInfo.InvariantCulture);
        if (string.IsNullOrWhiteSpace(StageLightHostBox.Text))
            StageLightHostBox.Text = StageLightClient.DefaultHost;
        StageLightSettingsChanged?.Invoke();
    }

    private void StageLightEndpoint_KeyDown(object sender, KeyEventArgs e)
    {
        if (e.Key == Key.Enter)
        {
            StageLightEndpoint_Changed(sender, e);
            StageLightRefreshRequested?.Invoke();
        }
    }

    private void StageLightSceneCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (!_suppressEvents) StageLightSettingsChanged?.Invoke();
    }

    private void StageLightTransitionSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        UpdateStageLightTimeReadouts();
        if (!_suppressEvents) StageLightSettingsChanged?.Invoke();
    }

    private void StageLightTransitionPreset_Click(object sender, RoutedEventArgs e)
    {
        if (sender is Button b && double.TryParse(b.Tag?.ToString(), CultureInfo.InvariantCulture, out double secs))
        {
            StageLightTransitionSlider.Value = secs;
        }
    }
}
