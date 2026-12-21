using System.ComponentModel;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using WaveDeck.Models;

namespace WaveDeck.Controls;

public partial class TransportDockWindow : Window
{
    private TransportBarControl? _transportBar;
    private bool _isShuttingDownParent;
    private bool _isClosingOrClosed;
    private bool _suppressConfigEvents;
    private int _selectedColumns;

    private static readonly SolidColorBrush WarnAmberBrush = Freeze(new SolidColorBrush(Color.FromRgb(251, 191, 36)));
    private static readonly SolidColorBrush WarnRedBrush = Freeze(new SolidColorBrush(Color.FromRgb(248, 113, 113)));

    public event Action? RedockRequested;
    public event Action<KeyEventArgs>? ForwardedKeyDown;
    public event Action? DockConfigChanged;

    public bool IsTopmostEnabled
    {
        get => TopmostCheck.IsChecked == true;
        set
        {
            TopmostCheck.IsChecked = value;
            Topmost = value;
        }
    }

    public TransportDockWindow()
    {
        InitializeComponent();
        UpdateHeaderVisibility();
        SelectColumnsRadio(0);
    }

    public void AttachTransportBar(TransportBarControl bar)
    {
        _transportBar = bar;
        DirectPresenter.Content = _transportBar;
        _transportBar.ApplyDockLayoutConfig(BuildTempSettingsSnapshot());
    }

    public TransportBarControl? DetachTransportBar()
    {
        var bar = _transportBar;
        _transportBar = null;
        DirectPresenter.Content = null;
        return bar;
    }

    public void LoadDockConfig(AppSettings settings)
    {
        _suppressConfigEvents = true;
        try
        {
            ChkRemaining.IsChecked = settings.DockShowRemainingTime;
            ChkCurrentTrack.IsChecked = settings.DockShowCurrentTrack;
            ChkNextTrack.IsChecked = settings.DockShowNextTrack;
            ChkPlayPause.IsChecked = settings.DockShowPlayPause;
            ChkCrossfade.IsChecked = settings.DockShowCrossfade;
            ChkFadeOut.IsChecked = settings.DockShowFadeOut;
            ChkModeration.IsChecked = settings.DockShowModeration;
            ChkPauseEnd.IsChecked = settings.DockShowPauseEnd;
            ChkSetEnd.IsChecked = settings.DockShowSetEnd;
            ChkStageLightConfig.IsChecked = settings.DockShowStageLightConfig;
            ChkUtilityBar.IsChecked = settings.DockShowUtilityBar;
            _selectedColumns = settings.DockHeroColumns is 0 or 1 or 2 or 3 or 4 or 6 ? settings.DockHeroColumns : 0;
            SelectColumnsRadio(_selectedColumns);
        }
        finally
        {
            _suppressConfigEvents = false;
        }

        UpdateHeaderVisibility();
        _transportBar?.ApplyDockLayoutConfig(settings);
    }

    public void SaveDockConfigTo(AppSettings settings)
    {
        settings.DockShowRemainingTime = ChkRemaining.IsChecked == true;
        settings.DockShowCurrentTrack = ChkCurrentTrack.IsChecked == true;
        settings.DockShowNextTrack = ChkNextTrack.IsChecked == true;
        settings.DockShowPlayPause = ChkPlayPause.IsChecked == true;
        settings.DockShowCrossfade = ChkCrossfade.IsChecked == true;
        settings.DockShowFadeOut = ChkFadeOut.IsChecked == true;
        settings.DockShowModeration = ChkModeration.IsChecked == true;
        settings.DockShowPauseEnd = ChkPauseEnd.IsChecked == true;
        settings.DockShowSetEnd = ChkSetEnd.IsChecked == true;
        settings.DockShowStageLightConfig = ChkStageLightConfig.IsChecked == true;
        settings.DockShowUtilityBar = ChkUtilityBar.IsChecked == true;
        settings.DockHeroColumns = _selectedColumns;
    }

    private AppSettings BuildTempSettingsSnapshot()
    {
        var s = new AppSettings();
        SaveDockConfigTo(s);
        return s;
    }

    private void SelectColumnsRadio(int cols)
    {
        ColAuto.IsChecked = cols == 0;
        Col1.IsChecked = cols == 1;
        Col2.IsChecked = cols == 2;
        Col3.IsChecked = cols == 3;
        Col4.IsChecked = cols == 4;
        Col6.IsChecked = cols == 6;
    }

    private void UpdateHeaderVisibility()
    {
        bool showRem = ChkRemaining.IsChecked == true;
        bool showCur = ChkCurrentTrack.IsChecked == true;
        bool showNext = ChkNextTrack.IsChecked == true;

        RemainingTimePanel.Visibility = showRem ? Visibility.Visible : Visibility.Collapsed;
        CurrentTrackPanel.Visibility = showCur ? Visibility.Visible : Visibility.Collapsed;
        NextTrackPanel.Visibility = showNext ? Visibility.Visible : Visibility.Collapsed;
        NextTrackSeparator.Visibility = (showNext && showCur) ? Visibility.Visible : Visibility.Collapsed;
        CompactHeaderLabel.Visibility = (!showRem && !showCur && !showNext) ? Visibility.Visible : Visibility.Collapsed;
    }

    private void ApplyAndNotifyConfig()
    {
        UpdateHeaderVisibility();
        _transportBar?.ApplyDockLayoutConfig(BuildTempSettingsSnapshot());
        DockConfigChanged?.Invoke();
    }

    private void DockOption_Changed(object sender, RoutedEventArgs e)
    {
        if (_suppressConfigEvents) return;
        ApplyAndNotifyConfig();
    }

    private void ColumnsRadio_Changed(object sender, RoutedEventArgs e)
    {
        if (_suppressConfigEvents) return;
        if (sender is RadioButton rb && int.TryParse(rb.Tag?.ToString(), out int cols))
        {
            _selectedColumns = cols;
            ApplyAndNotifyConfig();
        }
    }

    private void PresetLiveTouch_Click(object sender, RoutedEventArgs e)
    {
        _suppressConfigEvents = true;
        try
        {
            ChkRemaining.IsChecked = true;
            ChkCurrentTrack.IsChecked = true;
            ChkNextTrack.IsChecked = false;
            ChkPlayPause.IsChecked = true;
            ChkCrossfade.IsChecked = false;
            ChkFadeOut.IsChecked = true;
            ChkModeration.IsChecked = false;
            ChkPauseEnd.IsChecked = true;
            ChkSetEnd.IsChecked = true;
            ChkStageLightConfig.IsChecked = true;
            ChkUtilityBar.IsChecked = false;
            _selectedColumns = 0;
            SelectColumnsRadio(0);
        }
        finally
        {
            _suppressConfigEvents = false;
        }
        ApplyAndNotifyConfig();
    }

    private void PresetMinimal4_Click(object sender, RoutedEventArgs e)
    {
        _suppressConfigEvents = true;
        try
        {
            ChkRemaining.IsChecked = true;
            ChkCurrentTrack.IsChecked = false;
            ChkNextTrack.IsChecked = false;
            ChkPlayPause.IsChecked = true;
            ChkCrossfade.IsChecked = true;
            ChkFadeOut.IsChecked = false;
            ChkModeration.IsChecked = false;
            ChkPauseEnd.IsChecked = true;
            ChkSetEnd.IsChecked = true;
            ChkStageLightConfig.IsChecked = false;
            ChkUtilityBar.IsChecked = false;
            _selectedColumns = 2;
            SelectColumnsRadio(2);
        }
        finally
        {
            _suppressConfigEvents = false;
        }
        ApplyAndNotifyConfig();
    }

    private void PresetAll_Click(object sender, RoutedEventArgs e)
    {
        _suppressConfigEvents = true;
        try
        {
            ChkRemaining.IsChecked = true;
            ChkCurrentTrack.IsChecked = true;
            ChkNextTrack.IsChecked = true;
            ChkPlayPause.IsChecked = true;
            ChkCrossfade.IsChecked = true;
            ChkFadeOut.IsChecked = true;
            ChkModeration.IsChecked = true;
            ChkPauseEnd.IsChecked = true;
            ChkSetEnd.IsChecked = true;
            ChkStageLightConfig.IsChecked = true;
            ChkUtilityBar.IsChecked = true;
            _selectedColumns = 0;
            SelectColumnsRadio(0);
        }
        finally
        {
            _suppressConfigEvents = false;
        }
        ApplyAndNotifyConfig();
    }

    public void CloseWithParent()
    {
        _isShuttingDownParent = true;
        DetachTransportBar();
        if (!_isClosingOrClosed)
        {
            _isClosingOrClosed = true;
            Close();
        }
    }

    public void UpdateTrackInfo(
        string currentTitle,
        string remainingDisplay,
        double remainingSeconds,
        bool hasActiveTrack,
        string nextTitle,
        string nextMeta)
    {
        CurrentTrackTitleText.Text = currentTitle;
        RemainingTimeText.Text = remainingDisplay;
        NextTrackTitleText.Text = nextTitle;
        NextTrackMetaText.Text = nextMeta;

        if (hasActiveTrack && remainingSeconds <= 10.0)
        {
            RemainingTimeText.Foreground = WarnRedBrush;
        }
        else if (hasActiveTrack && remainingSeconds <= 20.0)
        {
            RemainingTimeText.Foreground = WarnAmberBrush;
        }
        else
        {
            RemainingTimeText.SetResourceReference(TextBlock.ForegroundProperty, "ThemeAccent");
        }
    }

    private void Window_SizeChanged(object sender, SizeChangedEventArgs e)
    {
        _transportBar?.RefreshUndockedResponsiveLayout();
    }

    private void Topmost_Changed(object sender, RoutedEventArgs e)
    {
        Topmost = TopmostCheck.IsChecked == true;
    }

    private void RedockButton_Click(object sender, RoutedEventArgs e)
    {
        Close();
    }

    private void Window_PreviewKeyDown(object sender, KeyEventArgs e)
    {
        ForwardedKeyDown?.Invoke(e);
    }

    private void Window_Closing(object? sender, CancelEventArgs e)
    {
        _isClosingOrClosed = true;
        if (_isShuttingDownParent) return;
        DetachTransportBar();
        RedockRequested?.Invoke();
    }

    private static SolidColorBrush Freeze(SolidColorBrush b) { b.Freeze(); return b; }
}
