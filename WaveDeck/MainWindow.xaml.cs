using System.Collections.ObjectModel;
using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Interop;
using System.Windows.Media;
using System.Windows.Threading;
using Microsoft.Win32;
using WaveDeck.Audio;
using WaveDeck.Controls;
using WaveDeck.Models;
using WaveDeck.Services;

namespace WaveDeck;

public partial class MainWindow : Window
{
    private enum RepeatMode { Off, Single, All }

    private const string InternalPlaylistDragFormat = "WaveDeck.PlaylistTrackItems";

    private readonly AudioEngine _audio = new();
    private readonly WaveformService _waveformService = new();
    private readonly ObservableCollection<TrackItem> _playlist = [];
    private readonly DispatcherTimer _uiTimer;
    private readonly DispatcherTimer _stageLightTimer;
    private readonly DispatcherTimer _usbTimer;
    private readonly StageLightClient _stageLight = new();
    private bool _stageLightConnected;
    private bool _stageLightPollBusy;
    private bool _usbScanBusy;
    private List<UsbDriveInfo> _connectedUsbDrives = [];
    private readonly HashSet<string> _cachedUsbStickIds = new(StringComparer.OrdinalIgnoreCase);
    private readonly Random _rng = new();
    private readonly TransportBarControl _transportBar = new();
    private RemoteApiServer? _remoteApi;
    private volatile RemoteStatusSnapshot _latestRemoteSnapshot = new();

    private TransportDockWindow? _floatingTransportWindow;
    private AppSettings _settings = new();
    private List<AudioDeviceInfo> _devices = [];
    private List<ChannelRoutingOption> _channelOptions = [];

    private TrackItem? _currentTrack;
    private string? _activeCueId;
    private CancellationTokenSource? _waveformCts;
    private RepeatMode _repeatMode = RepeatMode.Off;

    private bool _isInitializing = true;
    private bool _suppressDeviceEvents;
    private bool _suppressZoomSlider;
    private bool _suppressEqPreset;

    private Point _playlistDragStart;
    private TrackItem? _playlistDragItem;
    private bool _playlistDragFromHandle;
    private TrackItem? _deferredSingleSelectItem;
    private long _lastDragAutoScrollTick;
    private int _currentDropInsertIndex = -1;
    private GridLength _savedBrowserHeight = new(1, GridUnitType.Star);
    private GridLength _savedMixerWidth = new(320);
    private GridLength _savedPlaylistBrowserWidth = new(0.95, GridUnitType.Star);
    private bool _suppressUiScaleEvents;

    public MainWindow()
    {
        InitializeComponent();

        PlaylistView.ItemsSource = _playlist;

        // Attach scalable & dockable Transport Bar
        TransportDockHost.Content = _transportBar;
        WireTransportBarEvents();

        // Wire audio engine events
        _audio.TrackEnded += () => Dispatcher.BeginInvoke(OnAudioTrackEnded);
        _audio.AutoCrossfadeRequested += () => Dispatcher.BeginInvoke(OnAutoCrossfadeRequested);
        _audio.FadeOutFinished += () => Dispatcher.BeginInvoke(OnFadeOutFinished);
        _audio.PlaybackStateChanged += () => Dispatcher.BeginInvoke(UpdatePlaybackButtons);

        // Wire 2 audio file browsers + 1 playlist browser
        LeftBrowser.AddToPlaylistRequested += paths => _ = AddPathsToPlaylistAsync(paths);
        RightBrowser.AddToPlaylistRequested += paths => _ = AddPathsToPlaylistAsync(paths);
        LeftBrowser.PlayFileImmediatelyRequested += path => _ = AddAndPlayFileAsync(path);
        RightBrowser.PlayFileImmediatelyRequested += path => _ = AddAndPlayFileAsync(path);

        PlaylistBrowser.LoadPlaylistRequested += path => _ = LoadPlaylistFileAsync(path, replaceExisting: true);
        PlaylistBrowser.AppendPlaylistRequested += path => _ = LoadPlaylistFileAsync(path, replaceExisting: false);
        PlaylistBrowser.SavePlaylistToFolderRequested += SavePlaylistIntoFolder;

        // High-frequency UI timer (~30 FPS) for playhead, floating transport readout & VU meters
        _uiTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(33) };
        _uiTimer.Tick += UiTimer_Tick;

        // Non-blocking StageLight connectivity & scene sync timer (every 5 s)
        _stageLightTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(5) };
        _stageLightTimer.Tick += async (_, _) => await PollStageLightAsync();

        // USB-Stick live detection (fallback polling every 2 s + instant WM_DEVICECHANGE)
        _usbTimer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(2) };
        _usbTimer.Tick += async (_, _) => await RefreshUsbDrivesAsync();
        WireUsbStickBarEvents();

        LoadSettingsAndInit();
        _isInitializing = false;
        _uiTimer.Start();
        _stageLightTimer.Start();
        _usbTimer.Start();
        _ = PollStageLightAsync(forceLoadScenes: true);
        _ = RefreshUsbDrivesAsync();

        // Start built-in Remote API & Tablet Web Remote (Instanz 1 -> 18401, Instanz 2 -> 18402, ...)
        UpdateRemoteSnapshot();
        RestartRemoteApiServer(_settings.RemoteLanEnabled);

        // Restore undocked transport window after main window has loaded
        if (_settings.TransportUndocked)
        {
            Loaded += (_, _) => UndockTransportBar();
        }

        if (App.StartupFiles.Length > 0)
        {
            Loaded += async (_, _) => await OpenStartupFilesAsync(App.StartupFiles);
        }
    }

    private void WireTransportBarEvents()
    {
        _transportBar.PrevRequested += () => PrevTrack_Click(this, new RoutedEventArgs());
        _transportBar.PlayPauseRequested += () => PlayPause_Click(this, new RoutedEventArgs());
        _transportBar.StopRequested += () => Stop_Click(this, new RoutedEventArgs());
        _transportBar.NextRequested += () => NextTrack_Click(this, new RoutedEventArgs());
        _transportBar.RepeatCycleRequested += () => RepeatMode_Click(this, new RoutedEventArgs());
        _transportBar.FadeOutRequested += () => FadeOut_Click(this, new RoutedEventArgs());
        _transportBar.CrossfadeNextRequested += () => CrossfadeNext_Click(this, new RoutedEventArgs());
        _transportBar.CrossfadeEnabledChanged += _ =>
        {
            if (!_isInitializing) SyncCrossfadeAutoMode();
        };
        _transportBar.TrackEndActionChanged += action =>
        {
            if (_isInitializing) return;
            SyncCrossfadeAutoMode();
            StatusBarText.Text = action switch
            {
                TrackEndAction.AutoPlayNext => "Titelende: Nächsten Titel automatisch abspielen.",
                TrackEndAction.StopAtEnd => "Titelende: Wiedergabe am Ende des aktuellen Titels stoppen.",
                TrackEndAction.LoadNextPaused => "Titelende: Zum nächsten Titel wechseln (ohne automatischen Start).",
                _ => StatusBarText.Text
            };
        };
        _transportBar.CrossfadeDurationChanged += secs =>
        {
            if (!_isInitializing) _audio.CrossfadeSeconds = secs;
        };
        _transportBar.ModerationChanged += active =>
        {
            if (!_isInitializing) SetModerationMode(active);
        };
        _transportBar.DockToggleRequested += ToggleTransportDocking;
        _transportBar.ScaleChanged += scale =>
        {
            if (!_isInitializing)
                StatusBarText.Text = $"Transportleiste skaliert: {(int)Math.Round(scale * 100)}%";
        };
        _transportBar.PauseEndRequested += async () => await ExecutePauseEndAsync();
        _transportBar.SetEndRequested += async () => await ExecuteSetEndAsync();
        _transportBar.StageLightSettingsChanged += () =>
        {
            if (_isInitializing) return;
            SyncStageLightSettingsFromBar();
            _settings.Save(App.InstanceNumber);
        };
        _transportBar.StageLightRefreshRequested += async () =>
        {
            SyncStageLightSettingsFromBar();
            await RefreshStageLightScenesAsync(showStatusMessage: true);
        };
    }

    private void LoadSettingsAndInit()
    {
        int inst = App.InstanceNumber;
        Title = $"WaveDeck [{inst}] — Pro Audio Mediaplayer";
        InstanceBadgeText.Text = $"WD {inst}";
        InstanceSubtitleText.Text = $"INSTANZ {inst}";

        _settings = AppSettings.Load(inst);

        // Populate & apply color theme
        ThemeCombo.ItemsSource = ThemeService.Themes;
        var themeKey = string.IsNullOrWhiteSpace(_settings.ThemeKey)
            ? ThemeService.GetDefaultThemeKeyForInstance(inst)
            : _settings.ThemeKey;
        var activeTheme = ApplyColorTheme(themeKey);
        ThemeCombo.SelectedItem = activeTheme;

        if (_settings.WindowWidth >= MinWidth) Width = _settings.WindowWidth;
        if (_settings.WindowHeight >= MinHeight) Height = _settings.WindowHeight;
        if (!double.IsNaN(_settings.WindowLeft) && !double.IsNaN(_settings.WindowTop))
        {
            WindowStartupLocation = WindowStartupLocation.Manual;
            Left = _settings.WindowLeft;
            Top = _settings.WindowTop;
        }
        else if (inst > 1)
        {
            // Offset secondary instance slightly so both windows are immediately visible
            WindowStartupLocation = WindowStartupLocation.Manual;
            Left = 60 + (inst - 1) * 45;
            Top = 40 + (inst - 1) * 35;
        }

        // Populate soundcards & channels
        RefreshAudioDevices(_settings.SelectedDeviceId, _settings.SelectedChannelRoutingKey);

        // Apply saved DSP controls & activation checkboxes
        VolumeSlider.Value = Math.Clamp(_settings.Volume * 100.0, 0, 100);
        GainEnabledCheck.IsChecked = _settings.GainEnabled;
        GainSlider.Value = Math.Clamp(_settings.GainDb, -18, 12);
        ModerationDuckSlider.Value = Math.Clamp(_settings.ModerationDuckDb, -36, 0);
        LevelNormalToggle.IsChecked = true;
        LevelReducedToggle.IsChecked = false;
        _transportBar.SetModerationState(false, ModerationDuckSlider.Value);
        PanEnabledCheck.IsChecked = _settings.PanEnabled;
        PanSlider.Value = Math.Clamp(_settings.Pan * 100.0, -100, 100);
        TempoEnabledCheck.IsChecked = _settings.TempoEnabled;
        TempoSlider.Value = Math.Clamp(_settings.Tempo, 0.5, 2.0);
        PitchLockCheck.IsChecked = _settings.PitchLock;
        EqEnabledCheck.IsChecked = _settings.EqEnabled;

        var eqSliders = GetEqSliders();
        for (int i = 0; i < 5; i++)
            eqSliders[i].Value = Math.Clamp(_settings.EqGainsDb[i], -12, 12);

        // Transport bar settings
        _transportBar.FadeOutSeconds = Math.Clamp(_settings.FadeOutSeconds, 0.5, 20.0);
        _transportBar.IsCrossfadeEnabled = _settings.CrossfadeEnabled;
        _transportBar.CrossfadeSeconds = Math.Clamp(_settings.CrossfadeSeconds, 0.5, 15.0);
        _transportBar.TrackEndAction = _settings.TrackEndAction;
        _transportBar.TransportScale = Math.Clamp(_settings.TransportScale, 0.75, 2.20);
        _transportBar.StageLightHost = _settings.StageLightHost;
        _transportBar.StageLightPort = _settings.StageLightPort;
        _transportBar.StageLightTransitionSeconds = _settings.StageLightTransitionSeconds;
        _transportBar.SetStageLightScenes(
            StageLightClient.DefaultFallbackScenes,
            _settings.StageLightSetStartSceneId,
            _settings.StageLightPauseSceneId);
        _transportBar.SetStageLightConnectionState(false, "prüfe Verbindung…");

        SyncAllDspToEngine();

        // Initialize the 3 browser panes (quick slots, visible columns, paths)
        LeftBrowser.LoadQuickSlots(_settings.LeftBrowserQuickSlots);
        LeftBrowser.LoadVisibleColumns(_settings.LeftBrowserColumns);
        LeftBrowser.NavigateTo(_settings.LeftBrowserPath);

        RightBrowser.LoadQuickSlots(_settings.RightBrowserQuickSlots);
        RightBrowser.LoadVisibleColumns(_settings.RightBrowserColumns);
        RightBrowser.NavigateTo(_settings.RightBrowserPath ?? Environment.GetFolderPath(Environment.SpecialFolder.Desktop));

        PlaylistBrowser.LoadQuickSlots(_settings.PlaylistBrowserQuickSlots);
        PlaylistBrowser.LoadVisibleColumns(_settings.PlaylistBrowserColumns);
        PlaylistBrowser.NavigateTo(_settings.PlaylistBrowserPath ?? Environment.GetFolderPath(Environment.SpecialFolder.MyMusic));

        RemoteLanToggle.IsChecked = _settings.RemoteLanEnabled;
        ApplyUiScale(_settings.UiScale);
        ToggleMixerBtn.IsChecked = _settings.ShowMixerPanel;
        QuickMixerToggleBtn.IsChecked = _settings.ShowMixerPanel;
        ToggleLeftBrowserBtn.IsChecked = _settings.ShowLeftBrowser;
        ToggleRightBrowserBtn.IsChecked = _settings.ShowRightBrowser;
        TogglePlaylistBrowserBtn.IsChecked = _settings.ShowPlaylistBrowser;
        ApplyMiddleRowPaneVisibility();
        ApplyBrowserPaneVisibility();
    }

    private void SyncAllDspToEngine()
    {
        bool gainOn = GainEnabledCheck.IsChecked == true;
        bool panOn = PanEnabledCheck.IsChecked == true;
        bool tempoOn = TempoEnabledCheck.IsChecked == true;
        bool eqOn = EqEnabledCheck.IsChecked == true;

        _audio.SetVolume(VolumeSlider.Value / 100.0);
        _audio.SetMuted(MuteToggle.IsChecked == true);
        _audio.SetGainEnabled(gainOn);
        _audio.SetGainDb(GainSlider.Value);
        _audio.SetModerationDuckDb(ModerationDuckSlider.Value);
        _audio.SetModerationActive(LevelReducedToggle.IsChecked == true);
        _audio.SetPanEnabled(panOn);
        _audio.SetPan(PanSlider.Value / 100.0);
        _audio.SetTempoEnabled(tempoOn);
        _audio.SetTempo(TempoSlider.Value, PitchLockCheck.IsChecked == true);
        _audio.SetEqEnabled(eqOn);

        var eqSliders = GetEqSliders();
        for (int i = 0; i < 5; i++)
            _audio.SetEqBand(i, eqSliders[i].Value);

        SyncCrossfadeAutoMode();
        _audio.CrossfadeSeconds = _transportBar.CrossfadeSeconds;

        UpdateDspLabelsAndVisualState();
    }

    private void SyncCrossfadeAutoMode()
    {
        // Auto-Crossfade only triggers when TrackEndAction is AutoPlayNext
        _audio.CrossfadeEnabled = _transportBar.IsCrossfadeEnabled &&
                                  _transportBar.TrackEndAction == TrackEndAction.AutoPlayNext;
    }

    private Slider[] GetEqSliders() => [EqSlider0, EqSlider1, EqSlider2, EqSlider3, EqSlider4];
    private TextBlock[] GetEqValueLabels() => [EqVal0, EqVal1, EqVal2, EqVal3, EqVal4];

    private ThemeDefinition ApplyColorTheme(string? themeKey)
    {
        var theme = ThemeService.ApplyTheme(themeKey);
        WaveformView.ApplyTheme(theme);
        VuMeter.ApplyTheme(theme);
        LeftBrowser.ApplyTheme(theme);
        RightBrowser.ApplyTheme(theme);
        PlaylistBrowser.ApplyTheme(theme);
        UsbStickBar.ApplyTheme(theme);
        if (!_isInitializing)
            UpdateDspLabelsAndVisualState();
        return theme;
    }

    private void ThemeCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_isInitializing) return;
        if (ThemeCombo.SelectedItem is ThemeDefinition theme)
        {
            ApplyColorTheme(theme.Key);
            _settings.ThemeKey = theme.Key;
            StatusBarText.Text = $"Farbdesign für Instanz {App.InstanceNumber} gewechselt: {theme.DisplayName}";
        }
    }

    private void UpdateDspLabelsAndVisualState()
    {
        var activeBrush = TryFindResource("ThemeAccent") as Brush ?? new SolidColorBrush(Color.FromRgb(56, 189, 248));
        var secondaryBrush = TryFindResource("ThemeAccent2") as Brush ?? new SolidColorBrush(Color.FromRgb(45, 212, 191));
        var inactiveBrush = new SolidColorBrush(Color.FromRgb(100, 116, 139));

        VolumeValueText.Text = $"{(int)Math.Round(VolumeSlider.Value)}%";

        bool gainOn = GainEnabledCheck.IsChecked == true;
        bool modActive = LevelReducedToggle.IsChecked == true;
        GainSlider.Opacity = gainOn ? 1.0 : 0.4;
        GainValueText.Foreground = modActive ? secondaryBrush : (gainOn ? activeBrush : inactiveBrush);
        string gainBase = gainOn ? $"{GainSlider.Value:+0.0;-0.0;0.0} dB" : $"{GainSlider.Value:+0.0;-0.0;0.0} dB (aus)";
        GainValueText.Text = modActive ? $"{gainBase} · Mod {ModerationDuckSlider.Value:F0} dB" : gainBase;
        ModerationDuckValueText.Text = $"{ModerationDuckSlider.Value:F1} dB";

        bool panOn = PanEnabledCheck.IsChecked == true;
        PanSlider.Opacity = panOn ? 1.0 : 0.4;
        PanValueText.Foreground = panOn ? activeBrush : inactiveBrush;
        int panInt = (int)Math.Round(PanSlider.Value);
        string panTxt = panInt == 0 ? "Center" : (panInt < 0 ? $"L {-panInt}%" : $"R {panInt}%");
        PanValueText.Text = panOn ? panTxt : $"{panTxt} (aus)";

        bool tempoOn = TempoEnabledCheck.IsChecked == true;
        TempoSlider.Opacity = tempoOn ? 1.0 : 0.4;
        PitchLockCheck.IsEnabled = tempoOn;
        PitchLockCheck.Opacity = tempoOn ? 1.0 : 0.45;
        TempoValueText.Foreground = tempoOn ? activeBrush : inactiveBrush;
        TempoValueText.Text = tempoOn ? $"{TempoSlider.Value:F2}x" : $"{TempoSlider.Value:F2}x (aus)";

        bool eqOn = EqEnabledCheck.IsChecked == true;
        EqSlidersGrid.Opacity = eqOn ? 1.0 : 0.4;
        var sliders = GetEqSliders();
        var labels = GetEqValueLabels();
        for (int i = 0; i < 5; i++)
            labels[i].Text = $"{sliders[i].Value:+0.#;-0.#;0}";
    }

    // ==================== SCALABLE & DOCKABLE TRANSPORT BAR ====================

    private void TransportSplitter_DragDelta(object sender, DragDeltaEventArgs e)
    {
        if (_transportBar.IsUndocked) return;
        // Dragging splitter down enlarges TransportBar scale, dragging up shrinks it
        double deltaScale = e.VerticalChange / 110.0;
        _transportBar.TransportScale = Math.Round(Math.Clamp(_transportBar.TransportScale + deltaScale, 0.75, 2.0), 2);
    }

    private void ToggleTransportDocking()
    {
        if (_transportBar.IsUndocked)
            DockTransportBar();
        else
            UndockTransportBar();
    }

    private void UndockTransportBar()
    {
        if (_floatingTransportWindow != null) return;

        // Detach from MainWindow docked host
        TransportDockHost.Content = null;
        TransportRow.MinHeight = 0;
        TransportRow.Height = new GridLength(0);
        TransportSplitterRow.Height = new GridLength(0);
        TransportSplitter.Visibility = Visibility.Collapsed;

        _transportBar.IsUndocked = true;

        var win = new TransportDockWindow
        {
            Title = $"WaveDeck [{App.InstanceNumber}] — Transport (Abgedockt)",
            Width = Math.Max(260, _settings.TransportFloatWidth),
            Height = Math.Max(96, _settings.TransportFloatHeight),
            IsTopmostEnabled = _settings.TransportTopmost
        };

        if (!double.IsNaN(_settings.TransportFloatLeft) && !double.IsNaN(_settings.TransportFloatTop))
        {
            win.WindowStartupLocation = WindowStartupLocation.Manual;
            win.Left = _settings.TransportFloatLeft;
            win.Top = _settings.TransportFloatTop;
        }
        else
        {
            win.WindowStartupLocation = WindowStartupLocation.CenterOwner;
            win.Owner = this;
        }

        win.AttachTransportBar(_transportBar);
        win.LoadDockConfig(_settings);
        win.DockConfigChanged += () =>
        {
            win.SaveDockConfigTo(_settings);
            _settings.Save(App.InstanceNumber);
        };
        win.RedockRequested += () => Dispatcher.BeginInvoke(DockTransportBar);
        win.ForwardedKeyDown += e => Window_PreviewKeyDown(this, e);

        _floatingTransportWindow = win;
        win.Show();
        StatusBarText.Text = "Transportleiste abgedockt — Fenster frei skalierbar (Schließen dockt automatisch wieder an).";
    }

    private void DockTransportBar()
    {
        if (_floatingTransportWindow != null)
        {
            // Remember floating window geometry
            _settings.TransportFloatLeft = _floatingTransportWindow.Left;
            _settings.TransportFloatTop = _floatingTransportWindow.Top;
            _settings.TransportFloatWidth = _floatingTransportWindow.ActualWidth;
            _settings.TransportFloatHeight = _floatingTransportWindow.ActualHeight;
            _settings.TransportTopmost = _floatingTransportWindow.IsTopmostEnabled;
            _floatingTransportWindow.SaveDockConfigTo(_settings);

            var win = _floatingTransportWindow;
            _floatingTransportWindow = null;
            win.DetachTransportBar();
            win.CloseWithParent();
        }

        _transportBar.IsUndocked = false;
        if (!ReferenceEquals(TransportDockHost.Content, _transportBar))
            TransportDockHost.Content = _transportBar;
        TransportRow.MinHeight = 48;
        TransportRow.Height = GridLength.Auto;
        TransportSplitterRow.Height = new GridLength(6);
        TransportSplitter.Visibility = Visibility.Visible;
        StatusBarText.Text = "Transportleiste wieder angedockt.";
    }

    // ==================== AUDIO DEVICE & CHANNEL ROUTING ====================

    private void RefreshAudioDevices(string? preferredDeviceId = null, string? preferredChannelKey = null)
    {
        _suppressDeviceEvents = true;
        try
        {
            _devices = AudioEngine.GetPlaybackDevices();
            DeviceCombo.ItemsSource = _devices;

            if (_devices.Count == 0)
            {
                StatusBarText.Text = "Kein aktives Windows-Audiogerät gefunden.";
                return;
            }

            var selected = _devices.FirstOrDefault(d => d.Id == preferredDeviceId) ?? _devices[0];
            DeviceCombo.SelectedItem = selected;

            PopulateChannelOptions(selected.Channels, preferredChannelKey);
            var routing = ChannelCombo.SelectedItem as ChannelRoutingOption;

            _audio.InitializeDevice(selected, routing);
            StatusBarText.Text = $"Ausgabe aktiv: {selected.FriendlyName} ({selected.SampleRate / 1000.0:F1} kHz, {selected.Channels} Ch) → {routing?.DisplayName}";
        }
        catch (Exception ex)
        {
            StatusBarText.Text = $"Audio-Gerät konnte nicht initialisiert werden: {ex.Message}";
        }
        finally
        {
            _suppressDeviceEvents = false;
        }
    }

    private void PopulateChannelOptions(int deviceChannels, string? preferredKey)
    {
        _channelOptions = ChannelRoutingOption.BuildForChannelCount(deviceChannels);
        ChannelCombo.ItemsSource = _channelOptions;
        var chosen = _channelOptions.FirstOrDefault(c => c.Key == preferredKey) ?? _channelOptions[0];
        ChannelCombo.SelectedItem = chosen;
    }

    private void DeviceCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_suppressDeviceEvents || _isInitializing) return;
        if (DeviceCombo.SelectedItem is not AudioDeviceInfo dev) return;

        _suppressDeviceEvents = true;
        try
        {
            var prevKey = (ChannelCombo.SelectedItem as ChannelRoutingOption)?.Key;
            PopulateChannelOptions(dev.Channels, prevKey);
            var routing = ChannelCombo.SelectedItem as ChannelRoutingOption;
            _audio.InitializeDevice(dev, routing);
            StatusBarText.Text = $"Soundkarte gewechselt: {dev.FriendlyName} ({dev.Channels} Ch) → {routing?.DisplayName}";
        }
        catch (Exception ex)
        {
            MessageBox.Show($"Soundkarte konnte nicht gewechselt werden:\n{ex.Message}", "Audio-Ausgabe", MessageBoxButton.OK, MessageBoxImage.Warning);
        }
        finally
        {
            _suppressDeviceEvents = false;
        }
    }

    private void ChannelCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_suppressDeviceEvents || _isInitializing) return;
        if (ChannelCombo.SelectedItem is ChannelRoutingOption routing)
        {
            _audio.SetChannelRouting(routing);
            StatusBarText.Text = $"Kanal-Routing aktiv: {routing.DisplayName}";
        }
    }

    private void RefreshDevices_Click(object sender, RoutedEventArgs e)
    {
        var curDevId = (DeviceCombo.SelectedItem as AudioDeviceInfo)?.Id;
        var curChKey = (ChannelCombo.SelectedItem as ChannelRoutingOption)?.Key;
        RefreshAudioDevices(curDevId, curChKey);
    }

    // ==================== TRACK LOADING, PLAYBACK & WAVEFORM ====================

    private void LoadAndPlayTrack(TrackItem track, bool autoPlay, bool useCrossfade = false)
    {
        if (!File.Exists(track.FilePath))
        {
            StatusBarText.Text = $"Datei nicht gefunden: {track.FilePath}";
            return;
        }

        try
        {
            if (_currentTrack != null)
                _currentTrack.IsPlaying = false;

            _currentTrack = track;
            _currentTrack.IsPlaying = true;
            PlaylistView.SelectedItem = track;
            PlaylistView.ScrollIntoView(track);

            if (useCrossfade && _audio.IsPlaying)
            {
                _audio.CrossfadeToTrack(track, track.CuePointSeconds, _transportBar.CrossfadeSeconds);
                StatusBarText.Text = $"Crossfade ({_transportBar.CrossfadeSeconds:F1} s) → {track.Title}";
            }
            else
            {
                _audio.LoadTrack(track, autoPlay, track.CuePointSeconds);
                StatusBarText.Text = autoPlay
                    ? $"Spielt: {track.Artist} – {track.Title}"
                    : $"Geladen: {track.Artist} – {track.Title}";
            }

            UpdateNowPlayingHeader(track);
            UpdatePlaybackButtons();
            _ = LoadWaveformForTrackAsync(track);
        }
        catch (Exception ex)
        {
            MessageBox.Show($"Track konnte nicht abgespielt werden:\n{track.FileName}\n\n{ex.Message}",
                "Wiedergabefehler", MessageBoxButton.OK, MessageBoxImage.Warning);
        }
    }

    private void LoadAndPlayTrackWithFadeIn(TrackItem track, double fadeInSeconds)
    {
        if (!File.Exists(track.FilePath))
        {
            StatusBarText.Text = $"Datei nicht gefunden: {track.FilePath}";
            return;
        }

        try
        {
            if (_currentTrack != null)
                _currentTrack.IsPlaying = false;

            _currentTrack = track;
            _currentTrack.IsPlaying = true;
            PlaylistView.SelectedItem = track;
            PlaylistView.ScrollIntoView(track);

            _audio.LoadTrackWithFadeIn(track, fadeInSeconds, track.CuePointSeconds);
            UpdateNowPlayingHeader(track);
            UpdatePlaybackButtons();
            _ = LoadWaveformForTrackAsync(track);
        }
        catch (Exception ex)
        {
            MessageBox.Show($"Track konnte nicht abgespielt werden:\n{track.FileName}\n\n{ex.Message}",
                "Wiedergabefehler", MessageBoxButton.OK, MessageBoxImage.Warning);
        }
    }

    private void SyncStageLightSettingsFromBar()
    {
        _settings.StageLightHost = _transportBar.StageLightHost;
        _settings.StageLightPort = _transportBar.StageLightPort;
        _settings.StageLightSetStartSceneId = _transportBar.StageLightSetStartSceneId;
        _settings.StageLightPauseSceneId = _transportBar.StageLightPauseSceneId;
        _settings.StageLightTransitionSeconds = _transportBar.StageLightTransitionSeconds;
    }

    private async Task PollStageLightAsync(bool forceLoadScenes = false)
    {
        if (_stageLightPollBusy) return;
        _stageLightPollBusy = true;
        try
        {
            string host = _settings.StageLightHost;
            int port = _settings.StageLightPort;
            var (connected, err) = await _stageLight.CheckStatusAsync(host, port);
            bool becameOnline = connected && !_stageLightConnected;
            _stageLightConnected = connected;

            _transportBar.SetStageLightConnectionState(connected, err);
            if (connected && (becameOnline || forceLoadScenes))
            {
                await RefreshStageLightScenesAsync(showStatusMessage: false);
            }
        }
        finally
        {
            _stageLightPollBusy = false;
        }
    }

    private async Task RefreshStageLightScenesAsync(bool showStatusMessage)
    {
        var (connected, scenes, err) = await _stageLight.FetchScenesAsync(
            _settings.StageLightHost,
            _settings.StageLightPort);

        _stageLightConnected = connected;
        _transportBar.SetStageLightConnectionState(connected, connected ? $"{scenes.Count} Szenen geladen" : err);

        if (connected && scenes.Count > 0)
        {
            _transportBar.SetStageLightScenes(
                scenes,
                _settings.StageLightSetStartSceneId,
                _settings.StageLightPauseSceneId);

            if (showStatusMessage)
                StatusBarText.Text = $"StageLight: {scenes.Count} Szenen von {_settings.StageLightHost}:{_settings.StageLightPort} geladen.";
        }
        else if (showStatusMessage)
        {
            StatusBarText.Text = $"StageLight offline ({_settings.StageLightHost}:{_settings.StageLightPort}): {err ?? "nicht erreichbar"}";
        }
    }

    private async Task ExecutePauseEndAsync()
    {
        SyncStageLightSettingsFromBar();
        double sec = _settings.StageLightTransitionSeconds;
        int fadeMs = (int)Math.Round(sec * 1000.0);
        string sceneId = _settings.StageLightSetStartSceneId;

        bool audioFading = false;
        if (_audio.IsPlaying)
        {
            _audio.StartFadeOut(sec);
            audioFading = true;
        }

        var (ok, err) = await _stageLight.ActivateSceneAsync(
            _settings.StageLightHost,
            _settings.StageLightPort,
            sceneId,
            fadeMs);

        _stageLightConnected = ok;
        _transportBar.SetStageLightConnectionState(ok, ok ? $"Aktiv: {sceneId}" : err);

        if (ok)
        {
            StatusBarText.Text = audioFading
                ? $"Pause Ende ({sec:F1} s): Audio Fade-Out + StageLight „{sceneId}“."
                : $"Pause Ende ({sec:F1} s): StageLight „{sceneId}“ eingeblendet (kein Audio aktiv).";
        }
        else
        {
            StatusBarText.Text = audioFading
                ? $"Pause Ende ({sec:F1} s): Audio Fade-Out läuft — StageLight offline ({err ?? "nicht erreichbar"})."
                : $"Pause Ende: StageLight offline ({err ?? "nicht erreichbar"}).";
        }
    }

    private async Task ExecuteSetEndAsync()
    {
        SyncStageLightSettingsFromBar();
        double sec = _settings.StageLightTransitionSeconds;
        int fadeMs = (int)Math.Round(sec * 1000.0);
        string sceneId = _settings.StageLightPauseSceneId;

        string audioAction;
        if (_audio.IsPlaying && _audio.IsFadingOut)
        {
            _audio.CancelFadeOut();
            _audio.PlayWithFadeIn(sec);
            audioAction = $"Audio Fade-In ({_currentTrack?.Title ?? "Track"})";
        }
        else if (!_audio.IsPlaying && _currentTrack != null &&
                 _audio.PositionSeconds < Math.Max(0, _audio.DurationSeconds - 1.0))
        {
            _audio.PlayWithFadeIn(sec);
            audioAction = $"Audio Fade-In ({_currentTrack.Title})";
        }
        else
        {
            var nextTrack = GetNextTrack(allowWrap: true) ?? _playlist.FirstOrDefault();
            if (nextTrack != null)
            {
                LoadAndPlayTrackWithFadeIn(nextTrack, sec);
                audioAction = $"Audio Fade-In ({nextTrack.Title})";
            }
            else
            {
                audioAction = "keine Playlist-Tracks vorhanden";
            }
        }

        var (ok, err) = await _stageLight.ActivateSceneAsync(
            _settings.StageLightHost,
            _settings.StageLightPort,
            sceneId,
            fadeMs);

        _stageLightConnected = ok;
        _transportBar.SetStageLightConnectionState(ok, ok ? $"Aktiv: {sceneId}" : err);

        StatusBarText.Text = ok
            ? $"Set Ende ({sec:F1} s): {audioAction} + StageLight „{sceneId}“."
            : $"Set Ende ({sec:F1} s): {audioAction} — StageLight offline ({err ?? "nicht erreichbar"}).";
    }

    private void UpdateNowPlayingHeader(TrackItem track)
    {
        NowPlayingTitle.Text = track.Title;
        NowPlayingArtist.Text = string.IsNullOrWhiteSpace(track.Album)
            ? track.Artist
            : $"{track.Artist}  ·  {track.Album}";

        NowPlayingFormat.Text = track.FormatDetails;
        FormatBadgeBorder.Visibility = Visibility.Visible;

        if (track.AlbumArt != null)
        {
            CoverArtImage.Source = track.AlbumArt;
            CoverPlaceholder.Visibility = Visibility.Collapsed;
        }
        else
        {
            CoverArtImage.Source = null;
            CoverPlaceholder.Visibility = Visibility.Visible;
        }

        _activeCueId = track.CuePoints.FirstOrDefault()?.Id;
        RefreshCueUi();
        TotalTimeText.Text = track.DurationDisplay;
    }

    private async Task LoadWaveformForTrackAsync(TrackItem track)
    {
        _waveformCts?.Cancel();
        _waveformCts = new CancellationTokenSource();
        var ct = _waveformCts.Token;

        WaveformView.SetLoading(true);
        try
        {
            var data = await _waveformService.ExtractAsync(track.FilePath, ct);
            if (ct.IsCancellationRequested || !ReferenceEquals(_currentTrack, track))
                return;

            double dur = Math.Max(track.Duration.TotalSeconds, data.DurationSeconds);
            if (track.Duration <= TimeSpan.Zero && dur > 0)
                track.Duration = TimeSpan.FromSeconds(dur);

            WaveformView.SetWaveform(data, dur, track.CuePoints, _activeCueId);
            WaveformView.UpdatePosition(_audio.PositionSeconds, dur);
        }
        catch (OperationCanceledException) { }
        catch
        {
            if (!ct.IsCancellationRequested)
                WaveformView.SetLoading(false);
        }
    }

    private void UiTimer_Tick(object? sender, EventArgs e)
    {
        var (l, r) = _audio.GetPeakLevels();
        VuMeter.UpdateLevels(l, r);

        _transportBar.SetFadeOutProgress(_audio.IsFadingOut, _audio.FadeOutProgress);

        if (_currentTrack != null)
        {
            double pos = _audio.PositionSeconds;
            double dur = Math.Max(_audio.DurationSeconds, _currentTrack.Duration.TotalSeconds);
            double remaining = Math.Max(0, dur - pos);

            var elapsedStr = TrackItem.FormatTimePrecise(TimeSpan.FromSeconds(pos));
            var totalStr = TrackItem.FormatTime(TimeSpan.FromSeconds(dur));
            var remainingPreciseStr = $"-{TrackItem.FormatTimePrecise(TimeSpan.FromSeconds(remaining))}";

            ElapsedTimeText.Text = elapsedStr;
            TotalTimeText.Text = totalStr;
            RemainingTimeText.Text = $"  (-{TrackItem.FormatTime(TimeSpan.FromSeconds(remaining))})";

            WaveformView.UpdatePosition(pos, dur);
            UpdatePlaylistSummary(remaining);
            UpdateFloatingTransportInfo($"{_currentTrack.Artist} – {_currentTrack.Title}", remainingPreciseStr, remaining, hasActiveTrack: true);
        }
        else
        {
            UpdateFloatingTransportInfo("Kein Track geladen", "-00:00.0", 0, hasActiveTrack: false);
        }

        UpdateRemoteSnapshot();
    }

    private void UpdateRemoteSnapshot()
    {
        double pos = _audio.PositionSeconds;
        double dur = _currentTrack != null ? Math.Max(_audio.DurationSeconds, _currentTrack.Duration.TotalSeconds) : 0;
        double remaining = Math.Max(0, dur - pos);

        var (nextTitle, nextMeta) = PeekNextTrackDisplay();

        // Compute remaining playtime from current track onward
        double plRemSecs = 0;
        if (_currentTrack != null && _playlist.Count > 0)
        {
            plRemSecs = remaining;
            int curIdx = _playlist.IndexOf(_currentTrack);
            int startIdx = curIdx >= 0 ? curIdx + 1 : 0;
            for (int i = startIdx; i < _playlist.Count; i++)
                plRemSecs += Math.Max(0, _playlist[i].Duration.TotalSeconds - _playlist[i].CuePointSeconds);
        }
        else
        {
            for (int i = 0; i < _playlist.Count; i++)
                plRemSecs += _playlist[i].Duration.TotalSeconds;
        }

        var activeCue = _currentTrack?.CuePoints.FirstOrDefault(c => c.Id == _activeCueId)
                        ?? _currentTrack?.CuePoints.FirstOrDefault();

        _latestRemoteSnapshot = new RemoteStatusSnapshot
        {
            Instance = App.InstanceNumber,
            Theme = (ThemeCombo.SelectedItem as ThemeDefinition)?.Key ?? _settings.ThemeKey ?? "Cyan",
            IsPlaying = _audio.IsPlaying,
            IsFadingOut = _audio.IsFadingOut,
            IsCrossfading = _audio.IsCrossfading,
            IsModeration = LevelReducedToggle.IsChecked == true,
            IsMuted = MuteToggle.IsChecked == true,
            Volume = (int)Math.Round(VolumeSlider.Value),
            GainDb = Math.Round(GainSlider.Value, 1),
            ModerationDuckDb = Math.Round(ModerationDuckSlider.Value, 1),
            FadeOutSeconds = Math.Round(_transportBar.FadeOutSeconds, 1),
            CrossfadeSeconds = Math.Round(_transportBar.CrossfadeSeconds, 1),
            CrossfadeAuto = _transportBar.IsCrossfadeEnabled,
            TrackEndAction = _transportBar.TrackEndAction.ToString(),
            CurrentTitle = _currentTrack?.Title ?? "Kein Track geladen",
            CurrentArtist = _currentTrack?.Artist ?? "",
            CurrentDisplay = _currentTrack != null ? $"{_currentTrack.Artist} – {_currentTrack.Title}" : "Kein Track geladen",
            PositionSeconds = Math.Round(pos, 2),
            DurationSeconds = Math.Round(dur, 2),
            ElapsedDisplay = TrackItem.FormatTime(TimeSpan.FromSeconds(pos)),
            RemainingDisplay = _currentTrack != null ? $"-{TrackItem.FormatTime(TimeSpan.FromSeconds(remaining))}" : "-00:00",
            RemainingPreciseDisplay = _currentTrack != null ? $"-{TrackItem.FormatTimePrecise(TimeSpan.FromSeconds(remaining))}" : "-00:00.0",
            RemainingSeconds = Math.Round(remaining, 2),
            TotalDisplay = TrackItem.FormatTime(TimeSpan.FromSeconds(dur)),
            NextTitle = nextTitle,
            NextMeta = nextMeta,
            PlaylistRemainingDisplay = TrackItem.FormatTime(TimeSpan.FromSeconds(plRemSecs)),
            PlaylistCount = _playlist.Count,
            ActiveCueName = activeCue?.Name ?? "—",
            ActiveCueTime = activeCue?.TimeDisplay ?? "00:00.0",
            CueCount = _currentTrack?.CuePoints.Count ?? 0,
            StageLightConnected = _stageLightConnected,
            StageLightTransitionSeconds = Math.Round(_settings.StageLightTransitionSeconds, 1),
            StageLightSetStartScene = _settings.StageLightSetStartSceneId ?? string.Empty,
            StageLightPauseScene = _settings.StageLightPauseSceneId ?? string.Empty,
            Cues = _currentTrack?.CuePoints.Select(c => new RemoteCueDto
            {
                Id = c.Id,
                Name = c.Name,
                TimeDisplay = c.TimeDisplay,
                PositionSeconds = Math.Round(c.PositionSeconds, 3),
                IsActive = string.Equals(c.Id, _activeCueId, StringComparison.Ordinal)
            }).ToList() ?? [],
            Playlist = _playlist.Select((t, idx) => new RemoteTrackDto
            {
                Index = idx,
                Number = t.TrackNumber,
                Title = t.Title,
                Artist = t.Artist,
                DurationDisplay = t.DurationDisplay,
                CueDisplay = t.CueDisplay,
                IsPlaying = t.IsPlaying
            }).ToList()
        };
    }

    private void RestartRemoteApiServer(bool allowLan)
    {
        _remoteApi?.Dispose();
        _remoteApi = new RemoteApiServer(App.InstanceNumber, () => _latestRemoteSnapshot, HandleRemoteApiCommandAsync);
        bool started = _remoteApi.Start(allowLan);

        if (!started)
        {
            RemoteUrlButton.Content = "⚠ Remote offline";
            RemoteUrlButton.Tag = null;
            RemoteUrlButton.ToolTip = $"Remote-Port {_remoteApi.Port} konnte nicht geöffnet werden.";
            return;
        }

        if (_remoteApi.IsLanBound)
        {
            var ips = RemoteApiServer.GetLocalLanIps();
            string primaryIp = ips.FirstOrDefault() ?? "127.0.0.1";
            string primaryUrl = $"http://{primaryIp}:{_remoteApi.Port}";
            RemoteUrlButton.Content = $"📱 QR · {primaryUrl}";
            RemoteUrlButton.Tag = primaryUrl;

            string allUrls = string.Join("\n", ips.Select(ip => $"  • http://{ip}:{_remoteApi.Port}"));
            RemoteUrlButton.ToolTip =
                $"Klicken für QR-Code zum Scannen mit dem Tablet!\n" +
                $"Steuert automatisch Deck 1 + Deck 2 über eine URL.\n\n" +
                $"Adressen im WLAN:\n{allUrls}\n\n" +
                $"Hinweis: Falls Windows-Firewall fragt, Zugriff in „Privaten Netzwerken“ zulassen.";
        }
        else
        {
            string localUrl = $"http://127.0.0.1:{_remoteApi.Port}";
            RemoteUrlButton.Content = $"🔒 QR · {localUrl}";
            RemoteUrlButton.Tag = localUrl;
            RemoteUrlButton.ToolTip =
                $"Nur lokal erreichbar ({localUrl}) — Touch Portal auf diesem PC funktioniert weiter.\n" +
                $"Aktiviere „📶 Tablet-Remote“, um die Oberfläche im WLAN per QR-Code für Tablets freizugeben.";
        }
    }

    private void RemoteLanToggle_Changed(object sender, RoutedEventArgs e)
    {
        if (_isInitializing) return;
        bool allowLan = RemoteLanToggle.IsChecked == true;
        _settings.RemoteLanEnabled = allowLan;
        RestartRemoteApiServer(allowLan);
        StatusBarText.Text = allowLan && _remoteApi?.IsLanBound == true
            ? $"Tablet-Web-Remote im WLAN aktiv: {RemoteUrlButton.Tag} (Klick für QR-Code)"
            : "Tablet-Remote auf lokalen PC (127.0.0.1) beschränkt.";
    }

    private void RemoteUrlButton_Click(object sender, RoutedEventArgs e)
    {
        if (_remoteApi == null || !_remoteApi.IsRunning)
            return;

        List<string> urls = _remoteApi.IsLanBound
            ? RemoteApiServer.GetLocalLanIps().Select(ip => $"http://{ip}:{_remoteApi.Port}").Distinct().ToList()
            : [$"http://127.0.0.1:{_remoteApi.Port}"];

        if (urls.Count == 0)
            urls.Add($"http://127.0.0.1:{_remoteApi.Port}");

        var dlg = new RemoteQrDialog(urls, _remoteApi.IsLanBound) { Owner = this };
        dlg.ShowDialog();
    }

    private Task<bool> HandleRemoteApiCommandAsync(string command, Dictionary<string, string> query)
    {
        return Dispatcher.InvokeAsync(() =>
        {
            switch (command)
            {
                case "playpause":
                    PlayPause_Click(this, new RoutedEventArgs());
                    break;
                case "play":
                    if (_currentTrack == null)
                    {
                        var first = PlaylistView.SelectedItem as TrackItem ?? _playlist.FirstOrDefault();
                        if (first != null) LoadAndPlayTrack(first, autoPlay: true);
                    }
                    else _audio.Play();
                    break;
                case "pause":
                    _audio.Pause();
                    break;
                case "stop":
                    Stop_Click(this, new RoutedEventArgs());
                    break;
                case "next":
                    NextTrack_Click(this, new RoutedEventArgs());
                    break;
                case "prev":
                    PrevTrack_Click(this, new RoutedEventArgs());
                    break;
                case "crossfade":
                    if (query.TryGetValue("seconds", out var cfStr) &&
                        double.TryParse(cfStr, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out var cfSec))
                    {
                        _transportBar.CrossfadeSeconds = cfSec;
                        _audio.CrossfadeSeconds = cfSec;
                    }
                    CrossfadeNext_Click(this, new RoutedEventArgs());
                    break;
                case "fadeout":
                    if (query.TryGetValue("seconds", out var foStr) &&
                        double.TryParse(foStr, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out var foSec))
                    {
                        _transportBar.FadeOutSeconds = foSec;
                    }
                    FadeOut_Click(this, new RoutedEventArgs());
                    break;
                case "moderation/toggle":
                    SetModerationMode(!(LevelReducedToggle.IsChecked == true));
                    break;
                case "moderation/on":
                    SetModerationMode(true);
                    break;
                case "moderation/off":
                    SetModerationMode(false);
                    break;
                case "mute/toggle":
                    MuteToggle.IsChecked = !(MuteToggle.IsChecked == true);
                    break;
                case "mute/on":
                    MuteToggle.IsChecked = true;
                    break;
                case "mute/off":
                    MuteToggle.IsChecked = false;
                    break;
                case "cue/next":
                    NextCue_Click(this, new RoutedEventArgs());
                    break;
                case "cue/prev":
                    PrevCue_Click(this, new RoutedEventArgs());
                    break;
                case "cue/start":
                    JumpToStartCue_Click(this, new RoutedEventArgs());
                    break;
                case "cue/add":
                    AddCueHere_Click(this, new RoutedEventArgs());
                    break;
                case "cue/jump":
                    if (_currentTrack != null && query.TryGetValue("id", out var cueId))
                    {
                        var cue = _currentTrack.CuePoints.FirstOrDefault(c => string.Equals(c.Id, cueId, StringComparison.Ordinal));
                        if (cue != null) JumpToCue(cue);
                    }
                    break;
                case "track/play":
                    if (query.TryGetValue("index", out var playIdxStr) &&
                        int.TryParse(playIdxStr, out var playIdx) &&
                        playIdx >= 0 && playIdx < _playlist.Count)
                    {
                        LoadAndPlayTrack(_playlist[playIdx], autoPlay: true, useCrossfade: false);
                    }
                    break;
                case "track/crossfade":
                    if (query.TryGetValue("index", out var xfIdxStr) &&
                        int.TryParse(xfIdxStr, out var xfIdx) &&
                        xfIdx >= 0 && xfIdx < _playlist.Count)
                    {
                        LoadAndPlayTrack(_playlist[xfIdx], autoPlay: true, useCrossfade: true);
                    }
                    break;
                case "volume":
                    if (query.TryGetValue("value", out var vStr) &&
                        double.TryParse(vStr, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out var vol))
                    {
                        VolumeSlider.Value = Math.Clamp(vol, 0, 100);
                    }
                    break;
                case "gain":
                    if (query.TryGetValue("db", out var gStr) &&
                        double.TryParse(gStr, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out var db))
                    {
                        GainSlider.Value = Math.Clamp(db, -18, 12);
                    }
                    break;
                case "stagelight/pause-end":
                    _ = ExecutePauseEndAsync();
                    break;
                case "stagelight/set-end":
                    _ = ExecuteSetEndAsync();
                    break;
                case "stagelight/transition":
                    if (query.TryGetValue("seconds", out var sltStr) &&
                        double.TryParse(sltStr, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out var slt))
                    {
                        _transportBar.StageLightTransitionSeconds = Math.Clamp(slt, 0.5, 20.0);
                        SyncStageLightSettingsFromBar();
                        _settings.Save(App.InstanceNumber);
                    }
                    break;
                case "crossfade-time":
                    if (query.TryGetValue("seconds", out var cftStr) &&
                        double.TryParse(cftStr, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out var cft))
                    {
                        _transportBar.CrossfadeSeconds = Math.Clamp(cft, 0.5, 15.0);
                        _audio.CrossfadeSeconds = _transportBar.CrossfadeSeconds;
                    }
                    break;
                case "fadeout-time":
                    if (query.TryGetValue("seconds", out var fotStr) &&
                        double.TryParse(fotStr, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out var fot))
                    {
                        _transportBar.FadeOutSeconds = Math.Clamp(fot, 0.5, 20.0);
                    }
                    break;
                case "trackend":
                    if (query.TryGetValue("mode", out var mStr) &&
                        int.TryParse(mStr, out var mInt) &&
                        Enum.IsDefined(typeof(TrackEndAction), mInt))
                    {
                        _transportBar.TrackEndAction = (TrackEndAction)mInt;
                        SyncCrossfadeAutoMode();
                    }
                    break;
                default:
                    return false;
            }

            UpdateRemoteSnapshot();
            return true;
        }).Task;
    }

    private void UpdateFloatingTransportInfo(string currentTitle, string remainingDisplay, double remainingSeconds, bool hasActiveTrack)
    {
        if (_floatingTransportWindow == null) return;

        var (nextTitle, nextMeta) = PeekNextTrackDisplay();
        _floatingTransportWindow.UpdateTrackInfo(currentTitle, remainingDisplay, remainingSeconds, hasActiveTrack, nextTitle, nextMeta);
    }

    private (string Title, string Meta) PeekNextTrackDisplay()
    {
        if (_playlist.Count == 0)
            return ("— (Playlist leer)", "");

        if (_repeatMode == RepeatMode.Single && _currentTrack != null)
            return ($"🔂 {_currentTrack.Artist} – {_currentTrack.Title}", _currentTrack.DurationDisplay);

        if (_transportBar.IsShuffleEnabled && _playlist.Count > 1)
            return ("🔀 Zufallswiedergabe (Shuffle aktiv)", $"{_playlist.Count} Tracks");

        int idx = _currentTrack != null ? _playlist.IndexOf(_currentTrack) : -1;
        TrackItem? next = null;
        if (idx + 1 < _playlist.Count)
            next = _playlist[idx + 1];
        else if (_repeatMode == RepeatMode.All)
            next = _playlist[0];

        if (next == null)
            return ("— (Ende der Playlist)", "");

        string meta = next.HasCuePoint
            ? $"{next.DurationDisplay} · Cue {TrackItem.FormatTime(TimeSpan.FromSeconds(next.CuePointSeconds))}"
            : next.DurationDisplay;
        return ($"{next.Artist} – {next.Title}", meta);
    }

    private void UpdatePlaylistSummary(double? currentTrackRemainingSeconds = null)
    {
        TimeSpan total = TimeSpan.Zero;
        for (int i = 0; i < _playlist.Count; i++)
            total += _playlist[i].Duration;

        if (_currentTrack != null && _playlist.Count > 0)
        {
            double curDur = Math.Max(_audio.DurationSeconds, _currentTrack.Duration.TotalSeconds);
            double curRem = currentTrackRemainingSeconds ?? Math.Max(0, curDur - _audio.PositionSeconds);

            double remainingFromCurrent = curRem;
            int curIdx = _playlist.IndexOf(_currentTrack);
            int startIdx = curIdx >= 0 ? curIdx + 1 : 0;

            for (int i = startIdx; i < _playlist.Count; i++)
            {
                double playable = Math.Max(0, _playlist[i].Duration.TotalSeconds - _playlist[i].CuePointSeconds);
                remainingFromCurrent += playable;
            }

            var remSpan = TimeSpan.FromSeconds(remainingFromCurrent);
            PlaylistSummaryText.Text =
                $"  ·  {_playlist.Count} Tracks  ·  Gesamt: {TrackItem.FormatTime(total)}  ·  Ab akt. Titel: {TrackItem.FormatTime(remSpan)}";
        }
        else
        {
            PlaylistSummaryText.Text = $"  ·  {_playlist.Count} Tracks  ·  Gesamt: {TrackItem.FormatTime(total)}";
        }
    }

    private void UpdatePlaybackButtons()
    {
        _transportBar.SetPlayingState(_audio.IsPlaying);
    }

    // ==================== MULTI-CUE TIMELINE & WAVEFORM INTERACTIONS ====================

    private void RefreshCueUi()
    {
        if (_currentTrack == null)
        {
            CuePopupList.ItemsSource = null;
            NoCuesHintText.Visibility = Visibility.Visible;
            CueDropdownToggle.Content = "⚑ Cues (0) ▾";
            CueNameHeaderText.Text = "START / CUE";
            CueTimeText.Text = "00:00.0";
            WaveformView.UpdateCues([], null);
            return;
        }

        var cues = _currentTrack.CuePoints;
        CuePopupList.ItemsSource = cues;
        NoCuesHintText.Visibility = cues.Count == 0 ? Visibility.Visible : Visibility.Collapsed;

        var activeCue = cues.FirstOrDefault(c => c.Id == _activeCueId) ?? cues.FirstOrDefault();
        _activeCueId = activeCue?.Id;

        if (activeCue != null)
        {
            CueNameHeaderText.Text = $"CUE: {activeCue.Name.ToUpperInvariant()}";
            CueTimeText.Text = activeCue.TimeDisplay;
            CueDropdownToggle.Content = $"⚑ Cues ({cues.Count}) · {activeCue.Name} ▾";
        }
        else
        {
            CueNameHeaderText.Text = "START / CUE";
            CueTimeText.Text = "00:00.0";
            CueDropdownToggle.Content = "⚑ Cues (0) ▾";
        }

        WaveformView.UpdateCues(cues, _activeCueId);
    }

    private void WaveformView_SeekRequested(double seconds)
    {
        if (_currentTrack == null) return;
        _audio.Seek(seconds);
    }

    private void WaveformView_CueAddedRequested(double seconds)
    {
        if (_currentTrack == null) return;
        var cue = _currentTrack.AddCue(seconds);
        _activeCueId = cue.Id;
        RefreshCueUi();
        StatusBarText.Text = $"Cue „{cue.Name}“ bei {cue.TimeDisplay} hinzugefügt (Doppelklick zum Umbenennen).";
    }

    private void WaveformView_CueSelectedRequested(CuePoint cue) => JumpToCue(cue);

    private void WaveformView_CueRenameRequested(CuePoint cue) => RenameCueWithDialog(cue);

    private void WaveformView_CueDeleteRequested(CuePoint cue)
    {
        if (_currentTrack == null) return;
        _currentTrack.RemoveCue(cue);
        RefreshCueUi();
        StatusBarText.Text = $"Cue „{cue.Name}“ gelöscht.";
    }

    private void WaveformView_ZoomChanged(double zoom)
    {
        _suppressZoomSlider = true;
        ZoomSlider.Value = Math.Clamp(zoom, ZoomSlider.Minimum, ZoomSlider.Maximum);
        ZoomValueText.Text = $"{zoom:F1}x";
        _suppressZoomSlider = false;
    }

    private void AddCueHere_Click(object sender, RoutedEventArgs e)
    {
        if (_currentTrack == null) return;
        double pos = _audio.PositionSeconds;
        var cue = _currentTrack.AddCue(pos);
        _activeCueId = cue.Id;
        RefreshCueUi();
        StatusBarText.Text = $"Cue „{cue.Name}“ bei {cue.TimeDisplay} hinzugefügt.";
    }

    private void AddNamedCueHere_Click(object sender, RoutedEventArgs e)
    {
        if (_currentTrack == null) return;
        CueDropdownToggle.IsChecked = false;
        double pos = _audio.PositionSeconds;
        string suggested = _currentTrack.CuePoints.Count == 0 ? "Start" : $"Cue {_currentTrack.CuePoints.Count + 1}";
        var dlg = new CueNameDialog(suggested, TrackItem.FormatTimePrecise(TimeSpan.FromSeconds(pos)), "Neuen Cue benennen")
        {
            Owner = this
        };
        if (dlg.ShowDialog() == true)
        {
            var cue = _currentTrack.AddCue(pos, dlg.CueName);
            _activeCueId = cue.Id;
            RefreshCueUi();
            StatusBarText.Text = $"Cue „{cue.Name}“ bei {cue.TimeDisplay} hinzugefügt.";
        }
    }

    private void PrevCue_Click(object sender, RoutedEventArgs e)
    {
        if (_currentTrack == null || _currentTrack.CuePoints.Count == 0) return;
        double pos = _audio.PositionSeconds;
        // Find latest cue strictly earlier than (pos - 0.8s) so repeated clicks walk backward smoothly
        var prev = _currentTrack.CuePoints.LastOrDefault(c => c.PositionSeconds < pos - 0.8);
        if (prev == null)
            prev = _currentTrack.CuePoints.First();
        JumpToCue(prev);
    }

    private void NextCue_Click(object sender, RoutedEventArgs e)
    {
        if (_currentTrack == null || _currentTrack.CuePoints.Count == 0) return;
        double pos = _audio.PositionSeconds;
        var next = _currentTrack.CuePoints.FirstOrDefault(c => c.PositionSeconds > pos + 0.25);
        if (next == null)
        {
            StatusBarText.Text = "Kein weiterer Cue nach der aktuellen Position.";
            return;
        }
        JumpToCue(next);
    }

    private void JumpToCue(CuePoint cue)
    {
        if (_currentTrack == null) return;
        _activeCueId = cue.Id;
        _audio.Seek(cue.PositionSeconds);
        WaveformView.UpdatePosition(cue.PositionSeconds, _audio.DurationSeconds);
        RefreshCueUi();
        StatusBarText.Text = $"Gesprungen zu Cue „{cue.Name}“ ({cue.TimeDisplay}).";
    }

    private void JumpToStartCue_Click(object sender, RoutedEventArgs e)
    {
        if (_currentTrack == null) return;
        var first = _currentTrack.CuePoints.FirstOrDefault();
        if (first != null)
        {
            JumpToCue(first);
        }
        else
        {
            _audio.Seek(0);
            WaveformView.UpdatePosition(0, _audio.DurationSeconds);
        }
    }

    private void RenameCueWithDialog(CuePoint cue)
    {
        if (_currentTrack == null) return;
        var dlg = new CueNameDialog(cue.Name, cue.TimeDisplay, "Cue umbenennen") { Owner = this };
        if (dlg.ShowDialog() == true)
        {
            cue.Name = dlg.CueName;
            _activeCueId = cue.Id;
            _currentTrack.NotifyCueSummaryChanged();
            RefreshCueUi();
            StatusBarText.Text = $"Cue umbenannt in „{cue.Name}“.";
        }
    }

    private void CuePopupJump_Click(object sender, RoutedEventArgs e)
    {
        if (sender is Button b && b.Tag is CuePoint cue)
        {
            CueDropdownToggle.IsChecked = false;
            JumpToCue(cue);
        }
    }

    private void CuePopupRename_Click(object sender, RoutedEventArgs e)
    {
        if (sender is Button b && b.Tag is CuePoint cue)
        {
            CueDropdownToggle.IsChecked = false;
            RenameCueWithDialog(cue);
        }
    }

    private void CuePopupDelete_Click(object sender, RoutedEventArgs e)
    {
        if (sender is Button b && b.Tag is CuePoint cue && _currentTrack != null)
        {
            _currentTrack.RemoveCue(cue);
            RefreshCueUi();
            StatusBarText.Text = $"Cue „{cue.Name}“ gelöscht.";
        }
    }

    private void ClearAllCues_Click(object sender, RoutedEventArgs e)
    {
        if (_currentTrack == null) return;
        CueDropdownToggle.IsChecked = false;
        _currentTrack.ClearCues();
        _activeCueId = null;
        RefreshCueUi();
        StatusBarText.Text = "Alle Cues dieses Tracks wurden gelöscht.";
    }

    private void ZoomSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (_isInitializing || _suppressZoomSlider) return;
        WaveformView.ZoomLevel = ZoomSlider.Value;
        ZoomValueText.Text = $"{ZoomSlider.Value:F1}x";
    }

    private void ZoomIn_Click(object sender, RoutedEventArgs e) => WaveformView.ZoomByFactor(1.5);
    private void ZoomOut_Click(object sender, RoutedEventArgs e) => WaveformView.ZoomByFactor(1.0 / 1.5);
    private void ZoomReset_Click(object sender, RoutedEventArgs e) => WaveformView.ResetZoom();

    // ==================== TRANSPORT, FADEOUT & CROSSFADE ====================

    private void PlayPause_Click(object sender, RoutedEventArgs e)
    {
        if (_currentTrack == null)
        {
            var first = PlaylistView.SelectedItem as TrackItem ?? _playlist.FirstOrDefault();
            if (first != null)
                LoadAndPlayTrack(first, autoPlay: true);
            return;
        }

        _audio.TogglePlayPause();
    }

    private void Stop_Click(object sender, RoutedEventArgs e) => _audio.Stop();

    private void PrevTrack_Click(object sender, RoutedEventArgs e)
    {
        if (_playlist.Count == 0) return;

        if (_currentTrack != null && _audio.PositionSeconds > _currentTrack.CuePointSeconds + 3.0)
        {
            _audio.Seek(_currentTrack.CuePointSeconds);
            return;
        }

        int idx = _currentTrack != null ? _playlist.IndexOf(_currentTrack) : 0;
        int prevIdx = idx > 0 ? idx - 1 : _playlist.Count - 1;
        LoadAndPlayTrack(_playlist[prevIdx], autoPlay: true);
    }

    private void NextTrack_Click(object sender, RoutedEventArgs e)
    {
        var next = GetNextTrack(allowWrap: true);
        if (next != null)
            LoadAndPlayTrack(next, autoPlay: true, useCrossfade: false);
    }

    private void CrossfadeNext_Click(object sender, RoutedEventArgs e)
    {
        var next = GetNextTrack(allowWrap: true);
        if (next != null)
            LoadAndPlayTrack(next, autoPlay: true, useCrossfade: true);
    }

    private TrackItem? GetNextTrack(bool allowWrap)
    {
        if (_playlist.Count == 0) return null;

        if (_repeatMode == RepeatMode.Single && _currentTrack != null)
            return _currentTrack;

        if (_transportBar.IsShuffleEnabled && _playlist.Count > 1)
        {
            int curIdx = _currentTrack != null ? _playlist.IndexOf(_currentTrack) : -1;
            int pick;
            do { pick = _rng.Next(_playlist.Count); } while (pick == curIdx);
            return _playlist[pick];
        }

        int idx = _currentTrack != null ? _playlist.IndexOf(_currentTrack) : -1;
        if (idx + 1 < _playlist.Count)
            return _playlist[idx + 1];

        if (allowWrap || _repeatMode == RepeatMode.All)
            return _playlist[0];

        return null;
    }

    private void OnAudioTrackEnded()
    {
        switch (_transportBar.TrackEndAction)
        {
            case TrackEndAction.StopAtEnd:
                _audio.Stop();
                UpdatePlaybackButtons();
                StatusBarText.Text = "Titel beendet — Wiedergabe gestoppt.";
                return;

            case TrackEndAction.LoadNextPaused:
                var nextPaused = GetNextTrack(allowWrap: false);
                if (nextPaused != null)
                {
                    LoadAndPlayTrack(nextPaused, autoPlay: false, useCrossfade: false);
                    StatusBarText.Text = $"Nächster Titel bereit (Pause): {nextPaused.Artist} – {nextPaused.Title}";
                }
                else
                {
                    _audio.Stop();
                    UpdatePlaybackButtons();
                    StatusBarText.Text = "Playlist-Ende erreicht — Wiedergabe gestoppt.";
                }
                return;

            default: // TrackEndAction.AutoPlayNext
                var next = GetNextTrack(allowWrap: false);
                if (next != null)
                    LoadAndPlayTrack(next, autoPlay: true, useCrossfade: false);
                else
                {
                    UpdatePlaybackButtons();
                    StatusBarText.Text = "Wiedergabe beendet.";
                }
                return;
        }
    }

    private void OnAutoCrossfadeRequested()
    {
        if (!_transportBar.IsCrossfadeEnabled || _transportBar.TrackEndAction != TrackEndAction.AutoPlayNext)
            return;

        var next = GetNextTrack(allowWrap: false);
        if (next != null)
            LoadAndPlayTrack(next, autoPlay: true, useCrossfade: true);
    }

    private void FadeOut_Click(object sender, RoutedEventArgs e)
    {
        if (_audio.IsFadingOut)
        {
            _audio.CancelFadeOut();
            StatusBarText.Text = "Fade-Out abgebrochen.";
            return;
        }

        if (!_audio.IsPlaying) return;
        double dur = _transportBar.FadeOutSeconds;
        _audio.StartFadeOut(dur);
        StatusBarText.Text = $"Fade-Out gestartet ({dur:F1} s) …";
    }

    private void OnFadeOutFinished()
    {
        _transportBar.SetFadeOutProgress(false, 0);
        StatusBarText.Text = "Fade-Out abgeschlossen (pausiert).";
    }

    private void RepeatMode_Click(object sender, RoutedEventArgs e)
    {
        _repeatMode = _repeatMode switch
        {
            RepeatMode.Off => RepeatMode.All,
            RepeatMode.All => RepeatMode.Single,
            _ => RepeatMode.Off
        };

        _transportBar.SetRepeatLabel(_repeatMode switch
        {
            RepeatMode.All => "🔁 Liste",
            RepeatMode.Single => "🔂 Track",
            _ => "🔁 Aus"
        });
    }

    // ==================== PLAYLIST MANAGEMENT & DRAG AND DROP ====================

    private async Task AddPathsToPlaylistAsync(IEnumerable<string> paths, int insertIndex = -1)
    {
        var pathList = paths.ToList();
        var entries = await Task.Run(() =>
        {
            var result = new List<PlaylistTrackEntry>();
            foreach (var p in pathList)
            {
                if (File.Exists(p) && PlaylistService.IsSupportedPlaylistFile(p))
                {
                    result.AddRange(PlaylistService.LoadM3U(p));
                }
                else
                {
                    foreach (var audioFile in MetadataService.ExpandPathsToAudioFiles([p]))
                        result.Add(new PlaylistTrackEntry { FilePath = audioFile });
                }
            }
            return result;
        });

        if (entries.Count == 0) return;

        StatusBarText.Text = $"Lade Metadaten für {entries.Count} Datei(en) …";
        var items = await Task.Run(() =>
            entries.Select(en => MetadataService.LoadTrackMetadata(en.FilePath, en.Cues)).ToList());

        int pos = insertIndex >= 0 && insertIndex <= _playlist.Count ? insertIndex : _playlist.Count;
        foreach (var item in items)
            _playlist.Insert(pos++, item);

        RenumberPlaylist();
        StatusBarText.Text = $"{items.Count} Track(s) zur Playlist hinzugefügt.";

        if (_currentTrack == null && !_audio.IsPlaying && _playlist.Count > 0)
            LoadAndPlayTrack(_playlist[0], autoPlay: false);
    }

    private async Task OpenStartupFilesAsync(string[] files)
    {
        var playlistFiles = files
            .Where(f => string.Equals(Path.GetExtension(f), ".m3u", StringComparison.OrdinalIgnoreCase)
                     || string.Equals(Path.GetExtension(f), ".m3u8", StringComparison.OrdinalIgnoreCase))
            .ToList();

        foreach (var m3u in playlistFiles)
            await LoadPlaylistFileAsync(m3u, replaceExisting: false);

        var audioFiles = MetadataService.ExpandPathsToAudioFiles(files).ToList();
        if (audioFiles.Count == 0)
            return;

        await AddAndPlayFileAsync(audioFiles[0]);
        if (audioFiles.Count > 1)
            await AddPathsToPlaylistAsync(audioFiles.Skip(1));
    }

    private async Task AddAndPlayFileAsync(string filePath)
    {
        var existing = _playlist.FirstOrDefault(t => string.Equals(t.FilePath, filePath, StringComparison.OrdinalIgnoreCase));
        if (existing != null)
        {
            LoadAndPlayTrack(existing, autoPlay: true);
            return;
        }

        var track = await Task.Run(() => MetadataService.LoadTrackMetadata(filePath));
        _playlist.Add(track);
        RenumberPlaylist();
        LoadAndPlayTrack(track, autoPlay: true);
    }

    private async Task LoadPlaylistFileAsync(string m3uPath, bool replaceExisting)
    {
        try
        {
            var entries = await Task.Run(() => PlaylistService.LoadM3U(m3uPath));
            if (entries.Count == 0)
            {
                StatusBarText.Text = $"Playlist „{Path.GetFileName(m3uPath)}“ enthielt keine gültigen Audiodateien.";
                return;
            }

            StatusBarText.Text = $"Lade {entries.Count} Tracks aus {Path.GetFileName(m3uPath)} …";
            var loaded = await Task.Run(() =>
                entries.Select(en => MetadataService.LoadTrackMetadata(en.FilePath, en.Cues)).ToList());

            if (replaceExisting)
                _playlist.Clear();

            foreach (var t in loaded)
                _playlist.Add(t);

            // Preserve active playback seamlessly!
            if (_currentTrack != null)
            {
                var matchInNewList = _playlist.FirstOrDefault(t =>
                    string.Equals(t.FilePath, _currentTrack.FilePath, StringComparison.OrdinalIgnoreCase));

                if (matchInNewList != null)
                {
                    matchInNewList.IsPlaying = true;
                    // Keep any live edits to CuePoints if new list had none
                    if (matchInNewList.CuePoints.Count == 0 && _currentTrack.CuePoints.Count > 0)
                    {
                        foreach (var c in _currentTrack.CuePoints)
                            matchInNewList.AddCue(c.PositionSeconds, c.Name);
                    }
                    _currentTrack = matchInNewList;
                    RefreshCueUi();
                }
            }

            RenumberPlaylist();

            if (_audio.IsPlaying)
            {
                StatusBarText.Text = replaceExisting
                    ? $"Playlist gewechselt: {Path.GetFileName(m3uPath)} ({loaded.Count} Tracks) — aktuelle Wiedergabe läuft weiter."
                    : $"{loaded.Count} Tracks aus {Path.GetFileName(m3uPath)} angehängt.";
            }
            else
            {
                StatusBarText.Text = replaceExisting
                    ? $"Playlist geladen: {Path.GetFileName(m3uPath)} ({loaded.Count} Tracks)"
                    : $"{loaded.Count} Tracks aus {Path.GetFileName(m3uPath)} angehängt.";

                // Only auto-load first track (paused) if nothing is currently loaded at all
                if (_currentTrack == null && _playlist.Count > 0)
                    LoadAndPlayTrack(_playlist[0], autoPlay: false);
            }
        }
        catch (Exception ex)
        {
            MessageBox.Show($"Playlist konnte nicht geladen werden:\n{ex.Message}", "Playlist laden", MessageBoxButton.OK, MessageBoxImage.Warning);
        }
    }

    private void SavePlaylistIntoFolder(string folderPath)
    {
        if (_playlist.Count == 0)
        {
            StatusBarText.Text = "Die aktuelle Playlist ist leer.";
            return;
        }

        var dlg = new SaveFileDialog
        {
            Title = "Playlist (M3U8) speichern",
            InitialDirectory = Directory.Exists(folderPath) ? folderPath : Environment.GetFolderPath(Environment.SpecialFolder.MyMusic),
            Filter = "M3U8 Playlist (UTF-8)|*.m3u8|M3U Playlist|*.m3u",
            DefaultExt = ".m3u8",
            FileName = $"Playlist_{DateTime.Now:yyyy-MM-dd}.m3u8"
        };

        if (dlg.ShowDialog() != true) return;

        try
        {
            PlaylistService.SaveM3U(dlg.FileName, _playlist);
            PlaylistBrowser.NavigateTo(PlaylistBrowser.CurrentPath); // refresh list
            StatusBarText.Text = $"Playlist gespeichert: {Path.GetFileName(dlg.FileName)}";
        }
        catch (Exception ex)
        {
            MessageBox.Show($"Playlist konnte nicht gespeichert werden:\n{ex.Message}", "M3U Speichern", MessageBoxButton.OK, MessageBoxImage.Warning);
        }
    }

    private void RenumberPlaylist()
    {
        for (int i = 0; i < _playlist.Count; i++)
            _playlist[i].TrackNumber = i + 1;

        UpdatePlaylistSummary();
        EmptyPlaylistHint.Visibility = _playlist.Count == 0 ? Visibility.Visible : Visibility.Collapsed;
    }

    private void AddFiles_Click(object sender, RoutedEventArgs e)
    {
        var dlg = new OpenFileDialog
        {
            Title = "Musikdateien zur Playlist hinzufügen",
            Multiselect = true,
            Filter = "Audiodateien|*.mp3;*.wav;*.flac;*.ogg;*.m4a;*.aac;*.wma;*.aiff;*.aif|Alle Dateien|*.*"
        };

        if (dlg.ShowDialog() == true)
            _ = AddPathsToPlaylistAsync(dlg.FileNames);
    }

    private void LoadPlaylist_Click(object sender, RoutedEventArgs e)
    {
        var dlg = new OpenFileDialog
        {
            Title = "Playlist (M3U/PLS) laden",
            Filter = "Playlists|*.m3u;*.m3u8;*.pls|Alle Dateien|*.*"
        };

        if (dlg.ShowDialog() == true)
            _ = LoadPlaylistFileAsync(dlg.FileName, replaceExisting: true);
    }

    private void SavePlaylist_Click(object sender, RoutedEventArgs e)
        => SavePlaylistIntoFolder(PlaylistBrowser.CurrentPath);

    private void RemoveSelectedTracks_Click(object sender, RoutedEventArgs e)
    {
        var selected = PlaylistView.SelectedItems.OfType<TrackItem>().ToList();
        if (selected.Count == 0) return;

        foreach (var t in selected)
            _playlist.Remove(t);

        RenumberPlaylist();
        StatusBarText.Text = $"{selected.Count} Track(s) entfernt.";
    }

    private void ClearPlaylist_Click(object sender, RoutedEventArgs e)
    {
        _playlist.Clear();
        RenumberPlaylist();
        StatusBarText.Text = "Playlist geleert.";
    }

    private void PlaylistView_MouseDoubleClick(object sender, MouseButtonEventArgs e)
    {
        if (IsInsideDragHandle(e.OriginalSource as DependencyObject))
            return;

        if (PlaylistView.SelectedItem is TrackItem track)
            LoadAndPlayTrack(track, autoPlay: true);
    }

    private void PlaylistContextPlay_Click(object sender, RoutedEventArgs e)
    {
        if (PlaylistView.SelectedItem is TrackItem track)
            LoadAndPlayTrack(track, autoPlay: true);
    }

    private void PlaylistContextCrossfade_Click(object sender, RoutedEventArgs e)
    {
        if (PlaylistView.SelectedItem is TrackItem track)
            LoadAndPlayTrack(track, autoPlay: true, useCrossfade: true);
    }

    private void PlaylistContextQueueNext_Click(object sender, RoutedEventArgs e)
    {
        var selected = GetSelectedTracksInOrder();
        if (selected.Count == 0) return;

        var res = PlaylistReorderHelper.MoveItemsAfterReference(_playlist, selected, _currentTrack);
        if (!res.Changed) return;

        RenumberPlaylist();
        RestorePlaylistSelection(selected, scrollIntoView: true);
        StatusBarText.Text = _currentTrack != null
            ? (res.MovedCount == 1
                ? $"„{selected[0].Title}“ als Nächstes nach dem aktuellen Titel eingereiht (Pos. #{res.NewStartIndex + 1})."
                : $"{res.MovedCount} Tracks als Nächstes eingereiht (ab Pos. #{res.NewStartIndex + 1}).")
            : (res.MovedCount == 1
                ? $"„{selected[0].Title}“ an Pos. #1 gesetzt."
                : $"{res.MovedCount} Tracks an den Anfang gesetzt.");
    }

    private void MoveSelectedTracksUp_Click(object sender, RoutedEventArgs e)
        => MoveSelectedTracksByOffset(-1);

    private void MoveSelectedTracksDown_Click(object sender, RoutedEventArgs e)
        => MoveSelectedTracksByOffset(+1);

    private void MoveSelectedTracksByOffset(int delta)
    {
        var selected = GetSelectedTracksInOrder();
        if (selected.Count == 0) return;

        var res = PlaylistReorderHelper.MoveItemsByOffset(_playlist, selected, delta);
        if (!res.Changed) return;

        RenumberPlaylist();
        RestorePlaylistSelection(selected, scrollIntoView: true);
        string dir = delta < 0 ? "nach oben" : "nach unten";
        StatusBarText.Text = res.MovedCount == 1
            ? $"„{selected[0].Title}“ {dir} verschoben (Pos. #{res.NewStartIndex + 1})."
            : $"{res.MovedCount} Tracks {dir} verschoben.";
    }

    private void MoveSelectedTracksTop_Click(object sender, RoutedEventArgs e)
    {
        var selected = GetSelectedTracksInOrder();
        if (selected.Count == 0) return;

        var res = PlaylistReorderHelper.MoveItemsToTop(_playlist, selected);
        if (!res.Changed) return;

        RenumberPlaylist();
        RestorePlaylistSelection(selected, scrollIntoView: true);
        StatusBarText.Text = res.MovedCount == 1
            ? $"„{selected[0].Title}“ an den Anfang der Playlist verschoben."
            : $"{res.MovedCount} Tracks an den Anfang der Playlist verschoben.";
    }

    private void MoveSelectedTracksBottom_Click(object sender, RoutedEventArgs e)
    {
        var selected = GetSelectedTracksInOrder();
        if (selected.Count == 0) return;

        var res = PlaylistReorderHelper.MoveItemsToBottom(_playlist, selected);
        if (!res.Changed) return;

        RenumberPlaylist();
        RestorePlaylistSelection(selected, scrollIntoView: true);
        StatusBarText.Text = res.MovedCount == 1
            ? $"„{selected[0].Title}“ ans Ende der Playlist verschoben."
            : $"{res.MovedCount} Tracks ans Ende der Playlist verschoben.";
    }

    private void PlaylistContextResetCue_Click(object sender, RoutedEventArgs e)
    {
        foreach (var t in PlaylistView.SelectedItems.OfType<TrackItem>())
        {
            t.ClearCues();
            if (ReferenceEquals(t, _currentTrack))
                RefreshCueUi();
        }
    }

    private List<TrackItem> GetSelectedTracksInOrder()
    {
        if (PlaylistView.SelectedItems.Count == 0)
            return [];

        var selectedSet = new HashSet<TrackItem>(PlaylistView.SelectedItems.OfType<TrackItem>(), ReferenceEqualityComparer.Instance);
        var ordered = new List<TrackItem>(selectedSet.Count);
        foreach (var item in _playlist)
        {
            if (selectedSet.Contains(item))
                ordered.Add(item);
        }
        return ordered;
    }

    private void RestorePlaylistSelection(IReadOnlyList<TrackItem> tracks, bool scrollIntoView = true)
    {
        PlaylistView.SelectedItems.Clear();
        foreach (var track in tracks)
        {
            if (_playlist.Contains(track))
                PlaylistView.SelectedItems.Add(track);
        }

        if (scrollIntoView && tracks.Count > 0 && _playlist.Contains(tracks[0]))
            PlaylistView.ScrollIntoView(tracks[0]);
    }

    private static bool IsInsideDragHandle(DependencyObject? source)
    {
        DependencyObject? current = source;
        while (current != null)
        {
            if (current is FrameworkElement { Tag: "DragHandle" })
                return true;
            current = VisualTreeHelper.GetParent(current);
        }
        return false;
    }

    private void PlaylistView_PreviewMouseLeftButtonDown(object sender, MouseButtonEventArgs e)
    {
        _playlistDragItem = null;
        _playlistDragFromHandle = false;
        _deferredSingleSelectItem = null;

        var src = e.OriginalSource as DependencyObject;
        if (FindAncestor<ScrollBar>(src) != null)
            return;

        var container = FindAncestor<ListViewItem>(src);
        if (container?.DataContext is not TrackItem track)
            return;

        _playlistDragStart = e.GetPosition(null);
        _playlistDragItem = track;
        _playlistDragFromHandle = IsInsideDragHandle(src);

        bool modifiersHeld = (Keyboard.Modifiers & (ModifierKeys.Control | ModifierKeys.Shift)) != ModifierKeys.None;
        if (!modifiersHeld)
        {
            if (_playlistDragFromHandle)
            {
                if (!PlaylistView.SelectedItems.Contains(track))
                {
                    PlaylistView.SelectedItems.Clear();
                    PlaylistView.SelectedItems.Add(track);
                    PlaylistView.Focus();
                    e.Handled = true;
                }
                else if (PlaylistView.SelectedItems.Count > 1)
                {
                    _deferredSingleSelectItem = track;
                    PlaylistView.Focus();
                    e.Handled = true;
                }
            }
            else if (PlaylistView.SelectedItems.Contains(track) && PlaylistView.SelectedItems.Count > 1)
            {
                _deferredSingleSelectItem = track;
                PlaylistView.Focus();
                e.Handled = true;
            }
        }
    }

    private void PlaylistView_PreviewMouseLeftButtonUp(object sender, MouseButtonEventArgs e)
    {
        if (_deferredSingleSelectItem != null)
        {
            var single = _deferredSingleSelectItem;
            PlaylistView.SelectedItems.Clear();
            if (_playlist.Contains(single))
                PlaylistView.SelectedItems.Add(single);
        }

        _playlistDragItem = null;
        _playlistDragFromHandle = false;
        _deferredSingleSelectItem = null;
    }

    private void PlaylistView_PreviewMouseMove(object sender, MouseEventArgs e)
    {
        if (e.LeftButton != MouseButtonState.Pressed || _playlistDragItem == null)
            return;

        var pos = e.GetPosition(null);
        double minX = _playlistDragFromHandle ? 2.0 : SystemParameters.MinimumHorizontalDragDistance;
        double minY = _playlistDragFromHandle ? 2.0 : SystemParameters.MinimumVerticalDragDistance;
        if (Math.Abs(pos.X - _playlistDragStart.X) < minX &&
            Math.Abs(pos.Y - _playlistDragStart.Y) < minY)
        {
            return;
        }

        var anchorItem = _playlistDragItem;
        List<TrackItem> dragItems = PlaylistView.SelectedItems.Contains(anchorItem)
            ? GetSelectedTracksInOrder()
            : [anchorItem];

        if (dragItems.Count == 0)
            dragItems = [anchorItem];

        _playlistDragItem = null;
        _playlistDragFromHandle = false;
        _deferredSingleSelectItem = null;

        foreach (var t in dragItems)
            t.IsDragging = true;

        try
        {
            var data = new DataObject(InternalPlaylistDragFormat, dragItems);
            DragDrop.DoDragDrop(PlaylistView, data, DragDropEffects.Move);
        }
        finally
        {
            foreach (var t in dragItems)
                t.IsDragging = false;
            HidePlaylistDropIndicator();
        }
    }

    private void PlaylistView_DragOver(object sender, DragEventArgs e)
    {
        if (e.Data.GetDataPresent(InternalPlaylistDragFormat) &&
            e.Data.GetData(InternalPlaylistDragFormat) is List<TrackItem> draggedItems)
        {
            e.Effects = DragDropEffects.Move;
            TryAutoScrollPlaylistDuringDrag(e);
            UpdatePlaylistDropIndicator(e, isInternal: true, draggedItems.Count, draggedItems);
            e.Handled = true;
        }
        else if (e.Data.GetDataPresent(DataFormats.FileDrop))
        {
            e.Effects = DragDropEffects.Copy;
            TryAutoScrollPlaylistDuringDrag(e);
            UpdatePlaylistDropIndicator(e, isInternal: false, 0, null);
            e.Handled = true;
        }
        else
        {
            e.Effects = DragDropEffects.None;
            HidePlaylistDropIndicator();
            e.Handled = true;
        }
    }

    private void PlaylistView_DragLeave(object sender, DragEventArgs e)
    {
        var p = e.GetPosition(PlaylistView);
        if (p.X <= 1 || p.Y <= 1 || p.X >= PlaylistView.ActualWidth - 1 || p.Y >= PlaylistView.ActualHeight - 1)
            HidePlaylistDropIndicator();
    }

    private void PlaylistView_Drop(object sender, DragEventArgs e)
    {
        int insertIndex = _currentDropInsertIndex >= 0
            ? _currentDropInsertIndex
            : ComputePlaylistDropTarget(e).InsertIndex;

        HidePlaylistDropIndicator();

        if (e.Data.GetDataPresent(InternalPlaylistDragFormat) &&
            e.Data.GetData(InternalPlaylistDragFormat) is List<TrackItem> draggedItems)
        {
            var res = PlaylistReorderHelper.MoveItemsToIndex(_playlist, draggedItems, insertIndex);
            if (res.Changed)
            {
                RenumberPlaylist();
                RestorePlaylistSelection(draggedItems, scrollIntoView: true);
                StatusBarText.Text = res.MovedCount == 1
                    ? $"„{draggedItems[0].Title}“ an Pos. #{res.NewStartIndex + 1} verschoben."
                    : $"{res.MovedCount} Tracks ab Pos. #{res.NewStartIndex + 1} verschoben.";
            }
            e.Handled = true;
            return;
        }

        if (e.Data.GetDataPresent(DataFormats.FileDrop) &&
            e.Data.GetData(DataFormats.FileDrop) is string[] files &&
            files.Length > 0)
        {
            _ = AddPathsToPlaylistAsync(files, insertIndex);
            e.Handled = true;
        }
    }

    private (int InsertIndex, double IndicatorY) ComputePlaylistDropTarget(DragEventArgs e)
    {
        if (_playlist.Count == 0)
            return (0, 14.0);

        var hitContainer = FindAncestor<ListViewItem>(e.OriginalSource as DependencyObject);
        if (hitContainer?.DataContext is TrackItem hitTrack)
        {
            int idx = _playlist.IndexOf(hitTrack);
            if (idx >= 0)
            {
                bool after = e.GetPosition(hitContainer).Y >= hitContainer.ActualHeight * 0.5;
                Point topLeft = hitContainer.TranslatePoint(new Point(0, 0), PlaylistDropOverlay);
                double y = after ? topLeft.Y + hitContainer.ActualHeight : topLeft.Y;
                return (after ? idx + 1 : idx, y);
            }
        }

        // Fallback when hovering over gap between rows or empty area below last item
        double mouseY = e.GetPosition(PlaylistDropOverlay).Y;
        int firstIdx = -1;
        double firstTop = 0;
        int lastIdx = -1;
        double lastBottom = 0;

        for (int i = 0; i < _playlist.Count; i++)
        {
            if (PlaylistView.ItemContainerGenerator.ContainerFromIndex(i) is not ListViewItem row ||
                !row.IsVisible || row.ActualHeight <= 0)
            {
                continue;
            }

            Point rowTopLeft = row.TranslatePoint(new Point(0, 0), PlaylistDropOverlay);
            double top = rowTopLeft.Y;
            double bottom = top + row.ActualHeight;
            double mid = top + row.ActualHeight * 0.5;

            if (firstIdx < 0)
            {
                firstIdx = i;
                firstTop = top;
            }
            lastIdx = i;
            lastBottom = bottom;

            if (mouseY < mid)
                return (i, top);
        }

        if (firstIdx < 0)
            return (_playlist.Count, 14.0);

        if (mouseY <= firstTop)
            return (firstIdx, firstTop);

        return (lastIdx + 1, lastBottom);
    }

    private void UpdatePlaylistDropIndicator(DragEventArgs e, bool isInternal, int draggedCount, List<TrackItem>? draggedItems)
    {
        var (insertIndex, indicatorY) = ComputePlaylistDropTarget(e);
        _currentDropInsertIndex = insertIndex;

        var sv = FindDescendant<ScrollViewer>(PlaylistView);
        double width = sv != null && sv.ViewportWidth > 40 ? sv.ViewportWidth : PlaylistView.ActualWidth;
        DropInsertionIndicator.Width = Math.Max(60, width);

        double maxTop = Math.Max(0, PlaylistDropOverlay.ActualHeight - DropInsertionIndicator.Height);
        double top = Math.Clamp(indicatorY - DropInsertionIndicator.Height * 0.5, 0, maxTop);
        Canvas.SetTop(DropInsertionIndicator, top);

        if (isInternal && draggedItems != null && draggedItems.Count > 0)
        {
            var orderedIndices = new List<int>(draggedItems.Count);
            var set = new HashSet<TrackItem>(draggedItems, ReferenceEqualityComparer.Instance);
            for (int i = 0; i < _playlist.Count; i++)
            {
                if (set.Contains(_playlist[i]))
                    orderedIndices.Add(i);
            }

            int clampedInsert = Math.Clamp(insertIndex, 0, _playlist.Count);
            int removedBefore = orderedIndices.Count(idx => idx < clampedInsert);
            int destIndex = clampedInsert - removedBefore;
            bool isNoOp = orderedIndices.Count > 0 &&
                          orderedIndices.Select((val, pos) => val == destIndex + pos).All(ok => ok);

            DropPositionBadgeText.Text = isNoOp
                ? "Aktuelle Position"
                : (draggedCount == 1
                    ? $"→ Pos. #{destIndex + 1}"
                    : $"{draggedCount} Tracks → Pos. #{destIndex + 1}");
        }
        else
        {
            DropPositionBadgeText.Text = $"+ Einfügen bei Pos. #{insertIndex + 1}";
        }

        DropInsertionIndicator.Visibility = Visibility.Visible;
    }

    private void HidePlaylistDropIndicator()
    {
        DropInsertionIndicator.Visibility = Visibility.Collapsed;
        _currentDropInsertIndex = -1;
    }

    private void TryAutoScrollPlaylistDuringDrag(DragEventArgs e)
    {
        var sv = FindDescendant<ScrollViewer>(PlaylistView);
        if (sv == null || sv.ScrollableHeight <= 0)
            return;

        double y = e.GetPosition(PlaylistView).Y;
        double height = PlaylistView.ActualHeight;
        const double zone = 38.0;

        int direction = 0;
        double distFromEdge = zone;
        if (y >= 0 && y < zone)
        {
            direction = -1;
            distFromEdge = y;
        }
        else if (y <= height && y > height - zone)
        {
            direction = 1;
            distFromEdge = height - y;
        }

        if (direction == 0)
            return;

        long now = Environment.TickCount64;
        long intervalMs = distFromEdge < 14.0 ? 55 : 120;
        if (now - _lastDragAutoScrollTick < intervalMs)
            return;

        _lastDragAutoScrollTick = now;
        if (sv.CanContentScroll)
        {
            if (direction < 0) sv.LineUp();
            else sv.LineDown();
        }
        else
        {
            sv.ScrollToVerticalOffset(Math.Clamp(sv.VerticalOffset + direction * 24.0, 0, sv.ScrollableHeight));
        }
    }

    private static T? FindAncestor<T>(DependencyObject? current) where T : DependencyObject
    {
        while (current != null)
        {
            if (current is T match) return match;
            current = VisualTreeHelper.GetParent(current);
        }
        return null;
    }

    private static T? FindDescendant<T>(DependencyObject? root) where T : DependencyObject
    {
        if (root == null) return null;
        int count = VisualTreeHelper.GetChildrenCount(root);
        for (int i = 0; i < count; i++)
        {
            var child = VisualTreeHelper.GetChild(root, i);
            if (child is T match) return match;
            var nested = FindDescendant<T>(child);
            if (nested != null) return nested;
        }
        return null;
    }

    // ==================== MIXER & DSP CONTROLS ====================

    private void VolumeSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (_isInitializing) return;
        _audio.SetVolume(VolumeSlider.Value / 100.0);
        VolumeValueText.Text = $"{(int)Math.Round(VolumeSlider.Value)}%";
    }

    private void MuteToggle_Changed(object sender, RoutedEventArgs e)
    {
        if (_isInitializing) return;
        bool muted = MuteToggle.IsChecked == true;
        _audio.SetMuted(muted);
        MuteToggle.Content = muted ? "🔇" : "🔊";
    }

    private void GainEnabled_Changed(object sender, RoutedEventArgs e)
    {
        if (_isInitializing) return;
        _audio.SetGainEnabled(GainEnabledCheck.IsChecked == true);
        UpdateDspLabelsAndVisualState();
    }

    private void GainSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (_isInitializing) return;
        _audio.SetGainDb(GainSlider.Value);
        UpdateDspLabelsAndVisualState();
    }

    private void GainSlider_MouseDoubleClick(object sender, MouseButtonEventArgs e) => GainSlider.Value = 0;

    private void SetModerationMode(bool reducedActive)
    {
        LevelNormalToggle.IsChecked = !reducedActive;
        LevelReducedToggle.IsChecked = reducedActive;
        _transportBar.SetModerationState(reducedActive, ModerationDuckSlider.Value);
        _audio.SetModerationActive(reducedActive);
        UpdateDspLabelsAndVisualState();
        StatusBarText.Text = reducedActive
            ? $"Lautstärke reduziert (Moderation: {ModerationDuckSlider.Value:F1} dB)."
            : "Lautstärke wieder auf Normal.";
    }

    private void LevelNormal_Click(object sender, RoutedEventArgs e) => SetModerationMode(false);

    private void LevelReduced_Click(object sender, RoutedEventArgs e) => SetModerationMode(true);

    private void ModerationDuckSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (_isInitializing) return;
        _audio.SetModerationDuckDb(ModerationDuckSlider.Value);
        _transportBar.SetModerationState(LevelReducedToggle.IsChecked == true, ModerationDuckSlider.Value);
        UpdateDspLabelsAndVisualState();
    }

    private void ModerationDuckSlider_MouseDoubleClick(object sender, MouseButtonEventArgs e) => ModerationDuckSlider.Value = -14;

    private void PanEnabled_Changed(object sender, RoutedEventArgs e)
    {
        if (_isInitializing) return;
        _audio.SetPanEnabled(PanEnabledCheck.IsChecked == true);
        UpdateDspLabelsAndVisualState();
    }

    private void PanSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (_isInitializing) return;
        _audio.SetPan(PanSlider.Value / 100.0);
        UpdateDspLabelsAndVisualState();
    }

    private void PanSlider_MouseDoubleClick(object sender, MouseButtonEventArgs e) => PanSlider.Value = 0;

    private void TempoEnabled_Changed(object sender, RoutedEventArgs e)
    {
        if (_isInitializing) return;
        bool enabled = TempoEnabledCheck.IsChecked == true;
        _audio.SetTempoEnabled(enabled);
        _audio.SetTempo(TempoSlider.Value, PitchLockCheck.IsChecked == true);
        UpdateDspLabelsAndVisualState();
        StatusBarText.Text = enabled
            ? $"Tempo/Geschwindigkeit aktiviert ({TempoSlider.Value:F2}x, Pitch-Lock: {(PitchLockCheck.IsChecked == true ? "Ein" : "Aus")})."
            : "Tempo/Geschwindigkeit deaktiviert (Originaltempo 1.00x).";
    }

    private void TempoSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (_isInitializing) return;
        _audio.SetTempo(TempoSlider.Value, PitchLockCheck.IsChecked == true);
        UpdateDspLabelsAndVisualState();
    }

    private void TempoSlider_MouseDoubleClick(object sender, MouseButtonEventArgs e) => TempoSlider.Value = 1.0;

    private void PitchLock_Changed(object sender, RoutedEventArgs e)
    {
        if (_isInitializing) return;
        _audio.SetTempo(TempoSlider.Value, PitchLockCheck.IsChecked == true);
    }

    private void EqEnabled_Changed(object sender, RoutedEventArgs e)
    {
        if (_isInitializing) return;
        _audio.SetEqEnabled(EqEnabledCheck.IsChecked == true);
        UpdateDspLabelsAndVisualState();
    }

    private void EqSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (_isInitializing) return;
        if (sender is Slider s && int.TryParse(s.Tag?.ToString(), out int band))
        {
            _audio.SetEqBand(band, s.Value);
            GetEqValueLabels()[band].Text = $"{s.Value:+0.#;-0.#;0}";
        }
    }

    private void EqSlider_MouseDoubleClick(object sender, MouseButtonEventArgs e)
    {
        if (sender is Slider s) s.Value = 0;
    }

    private void EqPresetCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_isInitializing || _suppressEqPreset) return;
        if (EqPresetCombo.SelectedItem is not ComboBoxItem item) return;

        double[] gains = item.Content?.ToString() switch
        {
            "Bass Boost" => [6.0, 3.5, 0.0, 0.5, 1.0],
            "Vocal" => [-2.0, 1.5, 4.0, 3.0, 0.5],
            "Warm" => [3.5, 2.5, 0.5, -1.5, -2.5],
            "Club" => [5.0, 2.0, -1.0, 2.5, 4.0],
            "Bright" => [-1.0, 0.0, 1.0, 3.5, 5.5],
            _ => [0.0, 0.0, 0.0, 0.0, 0.0]
        };

        var sliders = GetEqSliders();
        for (int i = 0; i < 5; i++)
            sliders[i].Value = gains[i];
    }

    private void ResetEq_Click(object sender, RoutedEventArgs e)
    {
        _suppressEqPreset = true;
        EqPresetCombo.SelectedIndex = 0;
        _suppressEqPreset = false;
        foreach (var s in GetEqSliders())
            s.Value = 0;
    }

    private void ResetAllDsp_Click(object sender, RoutedEventArgs e)
    {
        GainSlider.Value = 0;
        SetModerationMode(false);
        PanSlider.Value = 0;
        TempoSlider.Value = 1.0;
        ResetEq_Click(sender, e);
        StatusBarText.Text = "DSP-Einstellungen (Gain, Moderation, Pan, Tempo, EQ) zurückgesetzt.";
    }

    // ==================== RESPONSIVE SCALING, MIDDLE ROW (MIXER / PLAYLIST BROWSER) & BOTTOM BROWSERS ====================

    private void MainWindow_SizeChanged(object sender, SizeChangedEventArgs e)
    {
        if (_isInitializing) return;

        double w = ActualWidth / Math.Max(0.75, UiScaleTransform.ScaleX);
        double h = ActualHeight / Math.Max(0.75, UiScaleTransform.ScaleY);

        WaveformHintText.Visibility = w < 1180 ? Visibility.Collapsed : Visibility.Visible;
        WaveformRow.Height = new GridLength(h < 700 ? 96 : 124);
    }

    private void ApplyUiScale(double scale)
    {
        double clamped = Math.Clamp(scale, 0.75, 1.25);
        UiScaleTransform.ScaleX = clamped;
        UiScaleTransform.ScaleY = clamped;
        TextOptions.SetTextFormattingMode(
            this,
            Math.Abs(clamped - 1.0) < 0.001 ? TextFormattingMode.Display : TextFormattingMode.Ideal);

        _suppressUiScaleEvents = true;
        ComboBoxItem? best = null;
        double bestDiff = double.MaxValue;
        foreach (ComboBoxItem item in UiScaleCombo.Items)
        {
            if (double.TryParse(item.Tag?.ToString(), System.Globalization.NumberStyles.Float,
                System.Globalization.CultureInfo.InvariantCulture, out double val))
            {
                double diff = Math.Abs(val - clamped);
                if (diff < bestDiff)
                {
                    bestDiff = diff;
                    best = item;
                }
            }
        }
        if (best != null)
            UiScaleCombo.SelectedItem = best;
        _suppressUiScaleEvents = false;
    }

    private void UiScaleCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_isInitializing || _suppressUiScaleEvents) return;
        if (UiScaleCombo.SelectedItem is ComboBoxItem item &&
            double.TryParse(item.Tag?.ToString(), System.Globalization.NumberStyles.Float,
                System.Globalization.CultureInfo.InvariantCulture, out double scale))
        {
            ApplyUiScale(scale);
            _settings.UiScale = scale;
            StatusBarText.Text = $"Oberflächen-Skalierung: {(int)Math.Round(scale * 100)}%";
        }
    }

    private void StepUiScale(int direction)
    {
        double[] steps = [0.75, 0.85, 0.90, 1.00, 1.10, 1.25];
        double cur = UiScaleTransform.ScaleX;
        int nearest = 0;
        for (int i = 1; i < steps.Length; i++)
        {
            if (Math.Abs(steps[i] - cur) < Math.Abs(steps[nearest] - cur))
                nearest = i;
        }
        int next = Math.Clamp(nearest + direction, 0, steps.Length - 1);
        ApplyUiScale(steps[next]);
        _settings.UiScale = steps[next];
        StatusBarText.Text = $"Oberflächen-Skalierung: {(int)Math.Round(steps[next] * 100)}%";
    }

    private void MixerVisibility_Changed(object sender, RoutedEventArgs e)
    {
        if (_isInitializing) return;
        bool show = ToggleMixerBtn.IsChecked == true;
        QuickMixerToggleBtn.IsChecked = show;
        ApplyMiddleRowPaneVisibility();
    }

    private void QuickMixerToggle_Changed(object sender, RoutedEventArgs e)
    {
        if (_isInitializing) return;
        bool show = QuickMixerToggleBtn.IsChecked == true;
        ToggleMixerBtn.IsChecked = show;
        ApplyMiddleRowPaneVisibility();
    }

    private void CloseMixer_Click(object sender, RoutedEventArgs e)
    {
        ToggleMixerBtn.IsChecked = false;
        QuickMixerToggleBtn.IsChecked = false;
        ApplyMiddleRowPaneVisibility();
    }

    private void MiddleRowVisibility_Changed(object sender, RoutedEventArgs e)
    {
        if (_isInitializing) return;
        ApplyMiddleRowPaneVisibility();
    }

    private void ApplyMiddleRowPaneVisibility()
    {
        bool showPlBrowser = TogglePlaylistBrowserBtn.IsChecked == true;
        bool showMixer = ToggleMixerBtn.IsChecked == true;

        if (!showPlBrowser && ColPlaylistBrowser.Width.Value > 0)
            _savedPlaylistBrowserWidth = ColPlaylistBrowser.Width;
        if (!showMixer && ColMixer.Width.Value > 0)
            _savedMixerWidth = ColMixer.Width;

        PlaylistBrowser.Visibility = showPlBrowser ? Visibility.Visible : Visibility.Collapsed;
        ColPlaylistBrowser.MinWidth = showPlBrowser ? 180 : 0;
        ColPlaylistBrowser.Width = showPlBrowser ? _savedPlaylistBrowserWidth : new GridLength(0);

        MidSplit1.Visibility = showPlBrowser ? Visibility.Visible : Visibility.Collapsed;
        ColMidSplit1.Width = showPlBrowser ? new GridLength(6) : new GridLength(0);

        MixerPanelBorder.Visibility = showMixer ? Visibility.Visible : Visibility.Collapsed;
        ColMixer.MinWidth = showMixer ? 260 : 0;
        ColMixer.MaxWidth = showMixer ? 440 : 0;
        ColMixer.Width = showMixer ? _savedMixerWidth : new GridLength(0);

        MidSplit2.Visibility = showMixer ? Visibility.Visible : Visibility.Collapsed;
        ColMidSplit2.Width = showMixer ? new GridLength(6) : new GridLength(0);
    }

    private void BrowserVisibility_Changed(object sender, RoutedEventArgs e)
    {
        if (_isInitializing) return;
        ApplyBrowserPaneVisibility();
    }

    private void ApplyBrowserPaneVisibility()
    {
        bool showLeft = ToggleLeftBrowserBtn.IsChecked == true;
        bool showRight = ToggleRightBrowserBtn.IsChecked == true;

        bool anyVisible = showLeft || showRight;
        if (!anyVisible)
        {
            if (BrowserRow.Height.Value > 0) _savedBrowserHeight = BrowserRow.Height;
            BrowserAreaGrid.Visibility = Visibility.Collapsed;
            MidBrowserSplitter.Visibility = Visibility.Collapsed;
            MidBrowserSplitterRow.Height = new GridLength(0);
            BrowserRow.MinHeight = 0;
            BrowserRow.Height = new GridLength(0);
            return;
        }

        if (BrowserAreaGrid.Visibility != Visibility.Visible)
        {
            BrowserAreaGrid.Visibility = Visibility.Visible;
            MidBrowserSplitter.Visibility = Visibility.Visible;
            MidBrowserSplitterRow.Height = new GridLength(6);
            BrowserRow.MinHeight = 120;
            BrowserRow.Height = _savedBrowserHeight;
        }

        LeftBrowser.Visibility = showLeft ? Visibility.Visible : Visibility.Collapsed;
        ColLeftBrowser.MinWidth = showLeft ? 180 : 0;
        ColLeftBrowser.Width = showLeft ? new GridLength(1, GridUnitType.Star) : new GridLength(0);

        RightBrowser.Visibility = showRight ? Visibility.Visible : Visibility.Collapsed;
        ColRightBrowser.MinWidth = showRight ? 180 : 0;
        ColRightBrowser.Width = showRight ? new GridLength(1, GridUnitType.Star) : new GridLength(0);

        bool split1On = showLeft && showRight;
        BrowserSplit1.Visibility = split1On ? Visibility.Visible : Visibility.Collapsed;
        ColSplit1.Width = split1On ? new GridLength(6) : new GridLength(0);
    }

    // ==================== KEYBOARD SHORTCUTS ====================

    private void Window_PreviewKeyDown(object sender, KeyEventArgs e)
    {
        if (Keyboard.FocusedElement is TextBox)
            return;

        bool shift = (Keyboard.Modifiers & ModifierKeys.Shift) == ModifierKeys.Shift;
        bool ctrl = (Keyboard.Modifiers & ModifierKeys.Control) == ModifierKeys.Control;
        bool alt = (Keyboard.Modifiers & ModifierKeys.Alt) == ModifierKeys.Alt;
        Key key = e.Key == Key.System ? e.SystemKey : e.Key;

        switch (key)
        {
            case Key.Up when alt:
                if (PlaylistView.SelectedItems.Count > 0)
                {
                    MoveSelectedTracksUp_Click(this, new RoutedEventArgs());
                    e.Handled = true;
                }
                break;

            case Key.Down when alt:
                if (PlaylistView.SelectedItems.Count > 0)
                {
                    MoveSelectedTracksDown_Click(this, new RoutedEventArgs());
                    e.Handled = true;
                }
                break;

            case Key.Home when alt:
                if (PlaylistView.SelectedItems.Count > 0)
                {
                    MoveSelectedTracksTop_Click(this, new RoutedEventArgs());
                    e.Handled = true;
                }
                break;

            case Key.End when alt:
                if (PlaylistView.SelectedItems.Count > 0)
                {
                    MoveSelectedTracksBottom_Click(this, new RoutedEventArgs());
                    e.Handled = true;
                }
                break;

            case Key.Space:
                PlayPause_Click(this, new RoutedEventArgs());
                e.Handled = true;
                break;

            case Key.Left:
                if (_currentTrack != null)
                    _audio.Seek(Math.Max(0, _audio.PositionSeconds - (shift ? 1.0 : 5.0)));
                e.Handled = true;
                break;

            case Key.Right:
                if (_currentTrack != null)
                    _audio.Seek(Math.Min(_audio.DurationSeconds, _audio.PositionSeconds + (shift ? 1.0 : 5.0)));
                e.Handled = true;
                break;

            case Key.C when !ctrl:
                AddCueHere_Click(this, new RoutedEventArgs());
                e.Handled = true;
                break;

            case Key.G:
            case Key.Home when !alt:
                JumpToStartCue_Click(this, new RoutedEventArgs());
                e.Handled = true;
                break;

            case Key.PageUp:
            case Key.OemOpenBrackets:
                PrevCue_Click(this, new RoutedEventArgs());
                e.Handled = true;
                break;

            case Key.PageDown:
            case Key.OemCloseBrackets:
                NextCue_Click(this, new RoutedEventArgs());
                e.Handled = true;
                break;

            case Key.F when !ctrl:
                FadeOut_Click(this, new RoutedEventArgs());
                e.Handled = true;
                break;

            case Key.X when !ctrl:
                CrossfadeNext_Click(this, new RoutedEventArgs());
                e.Handled = true;
                break;

            case Key.M:
                MuteToggle.IsChecked = !(MuteToggle.IsChecked == true);
                e.Handled = true;
                break;

            case Key.D when !ctrl:
                SetModerationMode(!(LevelReducedToggle.IsChecked == true));
                e.Handled = true;
                break;

            case Key.Add:
            case Key.OemPlus:
                if (ctrl)
                    StepUiScale(+1);
                else
                    VolumeSlider.Value = Math.Min(100, VolumeSlider.Value + 5);
                e.Handled = true;
                break;

            case Key.Subtract:
            case Key.OemMinus:
                if (ctrl)
                    StepUiScale(-1);
                else
                    VolumeSlider.Value = Math.Max(0, VolumeSlider.Value - 5);
                e.Handled = true;
                break;

            case Key.D0 when ctrl:
            case Key.NumPad0 when ctrl:
                ApplyUiScale(1.0);
                _settings.UiScale = 1.0;
                StatusBarText.Text = "Oberflächen-Skalierung: 100%";
                e.Handled = true;
                break;

            case Key.Delete:
                if (PlaylistView.IsKeyboardFocusWithin)
                {
                    RemoveSelectedTracks_Click(this, new RoutedEventArgs());
                    e.Handled = true;
                }
                break;
        }
    }

    // ==================== SHUTDOWN & SETTINGS SAVE ====================

    private void Window_Closing(object? sender, System.ComponentModel.CancelEventArgs e)
    {
        _uiTimer.Stop();
        _stageLightTimer.Stop();
        _usbTimer.Stop();
        _waveformCts?.Cancel();

        _settings.TransportUndocked = _floatingTransportWindow != null;
        if (_floatingTransportWindow != null)
        {
            _settings.TransportFloatLeft = _floatingTransportWindow.Left;
            _settings.TransportFloatTop = _floatingTransportWindow.Top;
            _settings.TransportFloatWidth = _floatingTransportWindow.ActualWidth;
            _settings.TransportFloatHeight = _floatingTransportWindow.ActualHeight;
            _settings.TransportTopmost = _floatingTransportWindow.IsTopmostEnabled;
            _floatingTransportWindow.SaveDockConfigTo(_settings);
            _floatingTransportWindow.CloseWithParent();
            _floatingTransportWindow = null;
        }

        _settings.SelectedDeviceId = (DeviceCombo.SelectedItem as AudioDeviceInfo)?.Id;
        _settings.SelectedChannelRoutingKey = (ChannelCombo.SelectedItem as ChannelRoutingOption)?.Key ?? "ST_0_1";
        _settings.Volume = VolumeSlider.Value / 100.0;
        _settings.GainEnabled = GainEnabledCheck.IsChecked == true;
        _settings.GainDb = GainSlider.Value;
        _settings.ModerationDuckDb = ModerationDuckSlider.Value;
        _settings.PanEnabled = PanEnabledCheck.IsChecked == true;
        _settings.Pan = PanSlider.Value / 100.0;
        _settings.TempoEnabled = TempoEnabledCheck.IsChecked == true;
        _settings.Tempo = TempoSlider.Value;
        _settings.PitchLock = PitchLockCheck.IsChecked == true;
        _settings.EqEnabled = EqEnabledCheck.IsChecked == true;
        _settings.EqGainsDb = GetEqSliders().Select(s => s.Value).ToArray();
        _settings.FadeOutSeconds = _transportBar.FadeOutSeconds;
        _settings.CrossfadeEnabled = _transportBar.IsCrossfadeEnabled;
        _settings.CrossfadeSeconds = _transportBar.CrossfadeSeconds;
        _settings.TrackEndAction = _transportBar.TrackEndAction;
        _settings.TransportScale = _transportBar.TransportScale;
        SyncStageLightSettingsFromBar();

        _settings.LeftBrowserPath = LeftBrowser.CurrentPath;
        _settings.RightBrowserPath = RightBrowser.CurrentPath;
        _settings.PlaylistBrowserPath = PlaylistBrowser.CurrentPath;
        _settings.LeftBrowserQuickSlots = LeftBrowser.ExportQuickSlots();
        _settings.RightBrowserQuickSlots = RightBrowser.ExportQuickSlots();
        _settings.PlaylistBrowserQuickSlots = PlaylistBrowser.ExportQuickSlots();
        _settings.LeftBrowserColumns = LeftBrowser.ExportVisibleColumns();
        _settings.RightBrowserColumns = RightBrowser.ExportVisibleColumns();
        _settings.PlaylistBrowserColumns = PlaylistBrowser.ExportVisibleColumns();
        _settings.RemoteLanEnabled = RemoteLanToggle.IsChecked == true;
        _settings.UiScale = UiScaleTransform.ScaleX;
        _settings.ShowMixerPanel = ToggleMixerBtn.IsChecked == true;
        _settings.ShowLeftBrowser = ToggleLeftBrowserBtn.IsChecked == true;
        _settings.ShowRightBrowser = ToggleRightBrowserBtn.IsChecked == true;
        _settings.ShowPlaylistBrowser = TogglePlaylistBrowserBtn.IsChecked == true;

        _settings.ThemeKey = (ThemeCombo.SelectedItem as ThemeDefinition)?.Key ?? _settings.ThemeKey;
        _settings.WindowLeft = Left;
        _settings.WindowTop = Top;
        _settings.WindowWidth = ActualWidth;
        _settings.WindowHeight = ActualHeight;
        _settings.Save(App.InstanceNumber);

        _remoteApi?.Dispose();
        _stageLight.Dispose();
        _audio.Dispose();
    }

    // ==================== USB-STICK VERWALTUNG (TANZGRUPPEN / FASCHINGSGARDEN) ====================

    protected override void OnSourceInitialized(EventArgs e)
    {
        base.OnSourceInitialized(e);
        if (PresentationSource.FromVisual(this) is HwndSource source)
            source.AddHook(WndProcDeviceChange);
    }

    private IntPtr WndProcDeviceChange(IntPtr hwnd, int msg, IntPtr wParam, IntPtr lParam, ref bool handled)
    {
        const int WM_DEVICECHANGE = 0x0219;
        const int DBT_DEVICEARRIVAL = 0x8000;
        const int DBT_DEVICEREMOVECOMPLETE = 0x8004;
        if (msg == WM_DEVICECHANGE && (wParam.ToInt32() == DBT_DEVICEARRIVAL || wParam.ToInt32() == DBT_DEVICEREMOVECOMPLETE))
        {
            _ = Dispatcher.BeginInvoke(async () => await RefreshUsbDrivesAsync());
        }
        return IntPtr.Zero;
    }

    private void WireUsbStickBarEvents()
    {
        UsbStickBar.RefreshRequested += () => _ = RefreshUsbDrivesAsync();
        UsbStickBar.OpenInLeftBrowserRequested += d => OpenUsbDriveInBrowser(d, targetRight: false);
        UsbStickBar.OpenInRightBrowserRequested += d => OpenUsbDriveInBrowser(d, targetRight: true);
        UsbStickBar.AddAllToPlaylistRequested += d => _ = AddAllUsbTracksToPlaylistAsync(d);
        UsbStickBar.SafeCopyToPlaylistRequested += d => _ = SafeCopyUsbStickToPlaylistAsync(d, ejectAfterCopy: false);
        UsbStickBar.RenameAliasRequested += RenameUsbAlias;
        UsbStickBar.ResetAliasRequested += ResetUsbAlias;
        UsbStickBar.SafeEjectRequested += d => _ = SafeEjectUsbDriveAsync(d);
    }

    private void RefreshUsbBarVisualState()
    {
        var refCounts = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
        string? playingRoot = null;
        foreach (var d in _connectedUsbDrives)
        {
            var affected = UsbDriveService.FindAffectedTrackIndices(_playlist, d.RootPath);
            if (affected.Count > 0)
                refCounts[d.RootPath] = affected.Count;
            if (_currentTrack != null && UsbDriveService.IsPathOnDrive(_currentTrack.FilePath, d.RootPath))
                playingRoot = d.RootPath;
        }
        UsbStickBar.UpdateDrives(_connectedUsbDrives, _cachedUsbStickIds, refCounts, playingRoot, LeftBrowser.CurrentPath);
    }

    private async Task RefreshUsbDrivesAsync()
    {
        if (_usbScanBusy)
            return;
        _usbScanBusy = true;
        try
        {
            var aliasesSnapshot = _settings.UsbAliases != null
                ? new Dictionary<string, string>(_settings.UsbAliases, StringComparer.OrdinalIgnoreCase)
                : new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);

            var scanned = await Task.Run(() => UsbDriveService.ScanConnectedDrives(aliasesSnapshot));
            var prev = _connectedUsbDrives;

            // Abgezogene Sticks prüfen
            foreach (var oldDrive in prev)
            {
                bool stillPresent = scanned.Any(d => string.Equals(d.RootPath, oldDrive.RootPath, StringComparison.OrdinalIgnoreCase));
                if (!stillPresent)
                {
                    var affected = UsbDriveService.FindAffectedTrackIndices(_playlist, oldDrive.RootPath);
                    bool playingRemoved = _currentTrack != null && UsbDriveService.IsPathOnDrive(_currentTrack.FilePath, oldDrive.RootPath);
                    if (affected.Count > 0 || playingRemoved)
                    {
                        var warn = $"ACHTUNG: USB-Stick \"{oldDrive.DisplayName}\" wurde abgezogen! ";
                        if (playingRemoved)
                            warn += "Der aktuell geladene Track lag auf diesem Stick! ";
                        warn += $"{affected.Count} Playlist-Track(s) betroffen.";
                        UsbStickBar.ShowUnplugWarning(warn);
                        StatusBarText.Text = warn;
                    }

                    var musicDir = Environment.GetFolderPath(Environment.SpecialFolder.MyMusic);
                    if (UsbDriveService.IsPathOnDrive(LeftBrowser.CurrentPath, oldDrive.RootPath))
                        LeftBrowser.NavigateTo(musicDir);
                    if (UsbDriveService.IsPathOnDrive(RightBrowser.CurrentPath, oldDrive.RootPath))
                        RightBrowser.NavigateTo(musicDir);
                }
            }

            // Neu eingesteckte Sticks melden
            if (prev.Count > 0 || scanned.Count == 1)
            {
                foreach (var nd in scanned)
                {
                    bool wasThere = prev.Any(d => string.Equals(d.RootPath, nd.RootPath, StringComparison.OrdinalIgnoreCase));
                    if (!wasThere)
                        StatusBarText.Text = $"USB-Stick erkannt: \"{nd.DisplayName}\" ({nd.AudioFileCount} Audio-Datei(en))";
                }
            }

            _connectedUsbDrives = scanned;
            RefreshUsbBarVisualState();
        }
        finally
        {
            _usbScanBusy = false;
        }
    }

    private void OpenUsbDriveInBrowser(UsbDriveInfo drive, bool targetRight)
    {
        if (!Directory.Exists(drive.RootPath))
        {
            StatusBarText.Text = $"USB-Stick nicht mehr erreichbar: {drive.DisplayName}";
            _ = RefreshUsbDrivesAsync();
            return;
        }

        if (targetRight)
        {
            if (ToggleRightBrowserBtn.IsChecked != true)
            {
                ToggleRightBrowserBtn.IsChecked = true;
                ApplyBrowserPaneVisibility();
            }
            RightBrowser.NavigateTo(drive.RootPath);
            StatusBarText.Text = $"USB-Stick \"{drive.DisplayName}\" in Dateifenster 2 geöffnet.";
        }
        else
        {
            if (ToggleLeftBrowserBtn.IsChecked != true)
            {
                ToggleLeftBrowserBtn.IsChecked = true;
                ApplyBrowserPaneVisibility();
            }
            LeftBrowser.NavigateTo(drive.RootPath);
            StatusBarText.Text = $"USB-Stick \"{drive.DisplayName}\" in Dateifenster 1 geöffnet.";
        }
        RefreshUsbBarVisualState();
    }

    private async Task AddAllUsbTracksToPlaylistAsync(UsbDriveInfo drive)
    {
        var files = new List<string>();
        await Task.Run(() => UsbDriveService.ScanDriveMediaCounts(drive.RootPath, out _, out _, files));
        if (files.Count == 0)
        {
            StatusBarText.Text = $"Keine Audio-Dateien auf \"{drive.DisplayName}\" gefunden.";
            return;
        }
        await AddPathsToPlaylistAsync(files);
        RefreshUsbBarVisualState();
    }

    private async Task SafeCopyUsbStickToPlaylistAsync(UsbDriveInfo drive, bool ejectAfterCopy)
    {
        StatusBarText.Text = $"Kopiere Tracks von \"{drive.DisplayName}\" sicher lokal …";
        var copyRes = await Task.Run(() => UsbDriveService.CopyStickAudioToCache(drive));
        if (!copyRes.Ok)
        {
            StatusBarText.Text = $"Lokale Sicherung fehlgeschlagen: {copyRes.ErrorMessage}";
            return;
        }

        int rewritten = 0;
        var presentPaths = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var item in _playlist)
        {
            if (copyRes.OriginalToCachedPath.TryGetValue(item.FilePath, out var cachedPath))
            {
                item.FilePath = cachedPath;
                rewritten++;
            }
            presentPaths.Add(item.FilePath);
        }

        var toAppend = copyRes.CopiedAudioFiles.Where(p => !presentPaths.Contains(p)).ToList();
        if (toAppend.Count > 0)
            await AddPathsToPlaylistAsync(toAppend);

        _cachedUsbStickIds.Add(drive.Id);
        RefreshUsbBarVisualState();
        StatusBarText.Text = $"\"{drive.DisplayName}\" sicher lokal gesichert ({copyRes.CopiedAudioFiles.Count} Tracks, {rewritten} verknüpft) — Stick kann abgezogen werden.";

        if (ejectAfterCopy)
            await PerformUsbEjectAsync(drive);
    }

    private void RenameUsbAlias(UsbDriveInfo drive)
    {
        var newName = UsbStickBarControl.PromptAlias(this, drive);
        if (newName == null)
            return;

        _settings.UsbAliases ??= new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        if (string.IsNullOrWhiteSpace(newName))
            _settings.UsbAliases.Remove(drive.Id);
        else
            _settings.UsbAliases[drive.Id] = newName;

        _settings.Save(App.InstanceNumber);
        foreach (var d in _connectedUsbDrives)
        {
            if (string.Equals(d.Id, drive.Id, StringComparison.OrdinalIgnoreCase))
                d.Alias = newName;
        }
        RefreshUsbBarVisualState();
        StatusBarText.Text = $"USB-Stick umbenannt: \"{(string.IsNullOrWhiteSpace(newName) ? drive.VolumeLabel : newName)}\"";
    }

    private void ResetUsbAlias(UsbDriveInfo drive)
    {
        _settings.UsbAliases?.Remove(drive.Id);
        _settings.Save(App.InstanceNumber);
        foreach (var d in _connectedUsbDrives)
        {
            if (string.Equals(d.Id, drive.Id, StringComparison.OrdinalIgnoreCase))
                d.Alias = string.Empty;
        }
        RefreshUsbBarVisualState();
        StatusBarText.Text = $"Alias zurückgesetzt: \"{drive.VolumeLabel}\"";
    }

    private async Task SafeEjectUsbDriveAsync(UsbDriveInfo drive)
    {
        var affected = UsbDriveService.FindAffectedTrackIndices(_playlist, drive.RootPath);
        if (affected.Count > 0)
        {
            var res = MessageBox.Show(
                this,
                $"Es liegen noch {affected.Count} ungesicherte Track(s) vom Stick \"{drive.DisplayName}\" in der Playlist.\n\n"
                    + "Ja = Erst lokal kopieren & auswerfen\n"
                    + "Nein = Trotzdem auswerfen\n"
                    + "Abbrechen = Stick verbunden lassen",
                "USB-Stick wird noch verwendet",
                MessageBoxButton.YesNoCancel,
                MessageBoxImage.Warning);

            if (res == MessageBoxResult.Cancel)
                return;
            if (res == MessageBoxResult.Yes)
            {
                await SafeCopyUsbStickToPlaylistAsync(drive, ejectAfterCopy: true);
                return;
            }
        }

        await PerformUsbEjectAsync(drive);
    }

    private async Task PerformUsbEjectAsync(UsbDriveInfo drive)
    {
        var musicDir = Environment.GetFolderPath(Environment.SpecialFolder.MyMusic);
        if (UsbDriveService.IsPathOnDrive(LeftBrowser.CurrentPath, drive.RootPath))
            LeftBrowser.NavigateTo(musicDir);
        if (UsbDriveService.IsPathOnDrive(RightBrowser.CurrentPath, drive.RootPath))
            RightBrowser.NavigateTo(musicDir);

        StatusBarText.Text = $"Werfe \"{drive.DisplayName}\" sicher aus …";
        var (ok, msg) = await UsbDriveService.EjectDriveAsync(drive);
        StatusBarText.Text = msg;
        if (ok)
            await RefreshUsbDrivesAsync();
    }
}
