using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Runtime.CompilerServices;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Data;
using System.Windows.Input;
using System.Windows.Media;
using WaveDeck.Models;
using WaveDeck.Services;

namespace WaveDeck.Controls;

public partial class FileBrowserPane : UserControl
{
    public sealed class FileEntryItem : INotifyPropertyChanged
    {
        private string _durationDisplay = string.Empty;
        private string _artistDisplay = string.Empty;
        private string _trackCountDisplay = string.Empty;

        public string Name { get; init; } = string.Empty;
        public string FullPath { get; init; } = string.Empty;
        public bool IsDirectory { get; init; }
        public bool IsParentShortcut { get; init; }
        public bool IsPlaylistFile { get; init; }
        public long SizeBytes { get; init; }
        public DateTime CreatedTime { get; init; }
        public DateTime ModifiedTime { get; init; }
        public string TypeBadge { get; init; } = string.Empty;

        public string Icon => IsParentShortcut ? "↩" : (IsDirectory ? "📁" : (IsPlaylistFile ? "📋" : "🎵"));
        public string DisplayName => $"{Icon}  {Name}";

        public Brush NameBrush => IsDirectory
            ? DirBrush
            : (IsPlaylistFile ? PlaylistBrush : FileBrush);

        public string SizeDisplay => IsDirectory ? "" : FormatSize(SizeBytes);
        public string CreatedDisplay => IsParentShortcut ? "" : CreatedTime.ToString("dd.MM.yyyy HH:mm");
        public string ModifiedDisplay => IsParentShortcut ? "" : ModifiedTime.ToString("dd.MM.yyyy HH:mm");

        public string DurationDisplay
        {
            get => _durationDisplay;
            set { if (_durationDisplay != value) { _durationDisplay = value; OnPropertyChanged(); } }
        }

        public string ArtistDisplay
        {
            get => _artistDisplay;
            set { if (_artistDisplay != value) { _artistDisplay = value; OnPropertyChanged(); } }
        }

        public string TrackCountDisplay
        {
            get => _trackCountDisplay;
            set { if (_trackCountDisplay != value) { _trackCountDisplay = value; OnPropertyChanged(); } }
        }

        public int TrackCountSort { get; set; }
        public double DurationSecondsSort { get; set; }

        private static SolidColorBrush DirBrush = Freeze(new SolidColorBrush(Color.FromRgb(45, 212, 191)));
        private static SolidColorBrush PlaylistBrush = Freeze(new SolidColorBrush(Color.FromRgb(56, 189, 248)));
        private static readonly SolidColorBrush FileBrush = Freeze(new SolidColorBrush(Color.FromRgb(226, 232, 240)));

        public static void ApplyThemeBrushes(ThemeDefinition theme)
        {
            DirBrush = Freeze(new SolidColorBrush(ThemeService.Blend(Colors.White, theme.Accent2, 0.72)));
            PlaylistBrush = Freeze(new SolidColorBrush(ThemeService.Blend(Colors.White, theme.Accent, 0.72)));
        }

        public void NotifyThemeChanged() => OnPropertyChanged(nameof(NameBrush));

        private static SolidColorBrush Freeze(SolidColorBrush b) { b.Freeze(); return b; }

        private static string FormatSize(long bytes)
        {
            if (bytes < 1024) return $"{bytes} B";
            if (bytes < 1024 * 1024) return $"{bytes / 1024.0:F0} KB";
            return $"{bytes / (1024.0 * 1024.0):F1} MB";
        }

        public event PropertyChangedEventHandler? PropertyChanged;
        private void OnPropertyChanged([CallerMemberName] string? prop = null)
            => PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(prop));
    }

    private sealed class ColumnDef
    {
        public string Key { get; init; } = string.Empty;
        public string Header { get; init; } = string.Empty;
        public string BindingPath { get; init; } = string.Empty;
        public double Width { get; init; } = 90;
        public bool DefaultVisible { get; init; }
        public TextAlignment Alignment { get; init; } = TextAlignment.Left;
    }

    private static readonly ColumnDef[] AudioColumnDefs =
    [
        new() { Key = "Format",   Header = "Format",         BindingPath = nameof(FileEntryItem.TypeBadge),       Width = 54,  DefaultVisible = true,  Alignment = TextAlignment.Center },
        new() { Key = "Size",     Header = "Größe",          BindingPath = nameof(FileEntryItem.SizeDisplay),     Width = 68,  DefaultVisible = true,  Alignment = TextAlignment.Right },
        new() { Key = "Created",  Header = "Hinzugefügt am", BindingPath = nameof(FileEntryItem.CreatedDisplay),  Width = 116, DefaultVisible = true,  Alignment = TextAlignment.Left },
        new() { Key = "Modified", Header = "Geändert am",    BindingPath = nameof(FileEntryItem.ModifiedDisplay), Width = 116, DefaultVisible = false, Alignment = TextAlignment.Left },
        new() { Key = "Duration", Header = "Dauer",          BindingPath = nameof(FileEntryItem.DurationDisplay), Width = 60,  DefaultVisible = false, Alignment = TextAlignment.Right },
        new() { Key = "Artist",   Header = "Interpret",      BindingPath = nameof(FileEntryItem.ArtistDisplay),   Width = 120, DefaultVisible = false, Alignment = TextAlignment.Left }
    ];

    private static readonly ColumnDef[] PlaylistColumnDefs =
    [
        new() { Key = "Format",   Header = "Format",         BindingPath = nameof(FileEntryItem.TypeBadge),         Width = 54,  DefaultVisible = true,  Alignment = TextAlignment.Center },
        new() { Key = "Tracks",   Header = "Tracks",         BindingPath = nameof(FileEntryItem.TrackCountDisplay), Width = 56,  DefaultVisible = true,  Alignment = TextAlignment.Right },
        new() { Key = "Created",  Header = "Hinzugefügt am", BindingPath = nameof(FileEntryItem.CreatedDisplay),    Width = 116, DefaultVisible = true,  Alignment = TextAlignment.Left },
        new() { Key = "Modified", Header = "Geändert am",    BindingPath = nameof(FileEntryItem.ModifiedDisplay),   Width = 116, DefaultVisible = false, Alignment = TextAlignment.Left },
        new() { Key = "Size",     Header = "Größe",          BindingPath = nameof(FileEntryItem.SizeDisplay),       Width = 64,  DefaultVisible = false, Alignment = TextAlignment.Right }
    ];

    private readonly List<FileEntryItem> _allEntries = [];
    private readonly List<QuickFolderSlot> _quickSlots = [];
    private readonly HashSet<string> _visibleColumnKeys = new(StringComparer.OrdinalIgnoreCase);

    private string _currentPath = string.Empty;
    private string _sortKey = "Name";
    private bool _sortDescending;
    private Point _dragStartPoint;
    private bool _isDraggingPossible;
    private bool _suppressDriveSelection;
    private bool _isPlaylistMode;
    private CancellationTokenSource? _metaScanCts;

    // Events for Audio Mode
    public event Action<string[]>? AddToPlaylistRequested;
    public event Action<string>? PlayFileImmediatelyRequested;

    // Events for Playlist Mode
    public event Action<string>? LoadPlaylistRequested;
    public event Action<string>? AppendPlaylistRequested;
    public event Action<string>? SavePlaylistToFolderRequested;

    // Persistence change notifications
    public event Action? ConfigurationChanged;

    public string CurrentPath => _currentPath;

    public string PaneTitle
    {
        get => PaneTitleText.Text;
        set => PaneTitleText.Text = value;
    }

    public bool IsPlaylistMode
    {
        get => _isPlaylistMode;
        set
        {
            if (_isPlaylistMode != value)
            {
                _isPlaylistMode = value;
                ConfigureModeUi();
                InitializeDefaultColumns();
                RebuildColumns();
            }
        }
    }

    public FileBrowserPane()
    {
        InitializeComponent();
        LoadDrives();
        InitializeDefaultQuickSlots();
        InitializeDefaultColumns();
        ConfigureModeUi();
        RebuildColumns();
    }

    private ColumnDef[] ActiveColumnDefs => _isPlaylistMode ? PlaylistColumnDefs : AudioColumnDefs;

    private Button[] QuickButtons => [QuickBtn0, QuickBtn1, QuickBtn2];

    private void ConfigureModeUi()
    {
        if (_isPlaylistMode)
        {
            PaneTitleText.Foreground = new SolidColorBrush(Color.FromRgb(52, 211, 153)); // Emerald for Playlists
            PrimaryActionButton.Content = "📂 Laden";
            PrimaryActionButton.ToolTip = "Ausgewählte Playlist laden";
            SaveHereButton.Visibility = Visibility.Visible;
        }
        else
        {
            PaneTitleText.SetResourceReference(TextBlock.ForegroundProperty, "ThemeAccent");
            PrimaryActionButton.Content = "+ In Playlist";
            PrimaryActionButton.ToolTip = "Markierte Dateien oder Ordner zur Playlist hinzufügen";
            SaveHereButton.Visibility = Visibility.Collapsed;
        }

        RebuildListContextMenu();
    }

    public void ApplyTheme(ThemeDefinition theme)
    {
        FileEntryItem.ApplyThemeBrushes(theme);
        foreach (var item in _allEntries)
            item.NotifyThemeChanged();
    }

    private void RebuildListContextMenu()
    {
        var menu = new ContextMenu();
        if (_isPlaylistMode)
        {
            var loadItem = new MenuItem { Header = "📂 Playlist laden (ersetzen)" };
            loadItem.Click += (_, _) => TriggerLoadSelectedPlaylist(replace: true);
            var appendItem = new MenuItem { Header = "+ Tracks an aktuelle Playlist anhängen" };
            appendItem.Click += (_, _) => TriggerLoadSelectedPlaylist(replace: false);
            var saveItem = new MenuItem { Header = "💾 Aktuelle Playlist in diesem Ordner speichern…" };
            saveItem.Click += SavePlaylistHere_Click;
            var expItem = new MenuItem { Header = "Im Windows Explorer öffnen" };
            expItem.Click += OpenInExplorer_Click;

            menu.Items.Add(loadItem);
            menu.Items.Add(appendItem);
            menu.Items.Add(new Separator());
            menu.Items.Add(saveItem);
            menu.Items.Add(new Separator());
            menu.Items.Add(expItem);
        }
        else
        {
            var addItem = new MenuItem { Header = "+ Zur Playlist hinzufügen" };
            addItem.Click += PrimaryAction_Click;
            var playItem = new MenuItem { Header = "▶ Sofort abspielen" };
            playItem.Click += PlaySelected_Click;
            var expItem = new MenuItem { Header = "Im Windows Explorer öffnen" };
            expItem.Click += OpenInExplorer_Click;

            menu.Items.Add(addItem);
            menu.Items.Add(playItem);
            menu.Items.Add(new Separator());
            menu.Items.Add(expItem);
        }

        FileListView.ContextMenu = menu;
    }

    // ==================== QUICK SLOTS (FREI BELEGBAR) ====================

    private List<QuickFolderSlot> BuildDefaultQuickSlots()
    {
        var music = Environment.GetFolderPath(Environment.SpecialFolder.MyMusic);
        var desktop = Environment.GetFolderPath(Environment.SpecialFolder.Desktop);
        var docs = Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments);
        var downloads = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Downloads");
        if (!Directory.Exists(downloads)) downloads = docs;

        if (_isPlaylistMode)
        {
            return
            [
                new QuickFolderSlot { Label = "Musik", Path = music },
                new QuickFolderSlot { Label = "Dokumente", Path = docs },
                new QuickFolderSlot { Label = "Desktop", Path = desktop }
            ];
        }

        return
        [
            new QuickFolderSlot { Label = "Musik", Path = music },
            new QuickFolderSlot { Label = "Desktop", Path = desktop },
            new QuickFolderSlot { Label = "Downloads", Path = downloads }
        ];
    }

    private void InitializeDefaultQuickSlots()
    {
        _quickSlots.Clear();
        _quickSlots.AddRange(BuildDefaultQuickSlots());
        RefreshQuickButtonsUi();
    }

    public void LoadQuickSlots(List<QuickFolderSlot>? saved)
    {
        var defaults = BuildDefaultQuickSlots();
        _quickSlots.Clear();
        for (int i = 0; i < 3; i++)
        {
            if (saved != null && i < saved.Count && !string.IsNullOrWhiteSpace(saved[i].Path))
                _quickSlots.Add(new QuickFolderSlot { Label = saved[i].Label, Path = saved[i].Path });
            else
                _quickSlots.Add(defaults[i]);
        }
        RefreshQuickButtonsUi();
    }

    public List<QuickFolderSlot> ExportQuickSlots()
        => _quickSlots.Select(s => new QuickFolderSlot { Label = s.Label, Path = s.Path }).ToList();

    private void RefreshQuickButtonsUi()
    {
        var btns = QuickButtons;
        for (int i = 0; i < btns.Length && i < _quickSlots.Count; i++)
        {
            int idx = i;
            var slot = _quickSlots[i];
            btns[i].Content = string.IsNullOrWhiteSpace(slot.Label) ? $"Slot {i + 1}" : slot.Label;
            btns[i].ToolTip = $"{slot.Path}\nLinksklick: Öffnen · Rechtsklick: Neu belegen · Ordner draufziehen zum Zuweisen";

            var cm = new ContextMenu();
            var assignCurrent = new MenuItem { Header = "📌 Aktuellen Ordner hier speichern" };
            assignCurrent.Click += (_, _) => AssignCurrentFolderToSlot(idx);

            var editSlot = new MenuItem { Header = "✏ Ordner & Name wählen…" };
            editSlot.Click += (_, _) => EditQuickSlot(idx);

            var resetSlot = new MenuItem { Header = "↺ Auf Standard zurücksetzen" };
            resetSlot.Click += (_, _) => ResetQuickSlot(idx);

            cm.Items.Add(assignCurrent);
            cm.Items.Add(editSlot);
            cm.Items.Add(new Separator());
            cm.Items.Add(resetSlot);
            btns[i].ContextMenu = cm;
        }
    }

    private void AssignCurrentFolderToSlot(int idx)
    {
        if (idx < 0 || idx >= _quickSlots.Count || string.IsNullOrWhiteSpace(_currentPath)) return;
        var info = new DirectoryInfo(_currentPath);
        _quickSlots[idx].Path = info.FullName;
        _quickSlots[idx].Label = string.IsNullOrWhiteSpace(info.Name) ? info.FullName : info.Name;
        RefreshQuickButtonsUi();
        ConfigurationChanged?.Invoke();
        StatusText.Text = $"Schnellauswahl „{_quickSlots[idx].Label}“ auf {info.FullName} gesetzt.";
    }

    private void EditQuickSlot(int idx)
    {
        if (idx < 0 || idx >= _quickSlots.Count) return;
        var dlg = new QuickSlotDialog(_quickSlots[idx].Label, _quickSlots[idx].Path)
        {
            Owner = Window.GetWindow(this)
        };
        if (dlg.ShowDialog() == true)
        {
            _quickSlots[idx].Label = dlg.SlotLabel;
            _quickSlots[idx].Path = dlg.SlotPath;
            RefreshQuickButtonsUi();
            ConfigurationChanged?.Invoke();
            StatusText.Text = $"Schnellauswahl „{dlg.SlotLabel}“ aktualisiert.";
        }
    }

    private void ResetQuickSlot(int idx)
    {
        var defaults = BuildDefaultQuickSlots();
        if (idx >= 0 && idx < _quickSlots.Count && idx < defaults.Count)
        {
            _quickSlots[idx] = defaults[idx];
            RefreshQuickButtonsUi();
            ConfigurationChanged?.Invoke();
        }
    }

    private void QuickSlot_Click(object sender, RoutedEventArgs e)
    {
        if (sender is Button b && int.TryParse(b.Tag?.ToString(), out int idx) && idx >= 0 && idx < _quickSlots.Count)
        {
            NavigateTo(_quickSlots[idx].Path);
        }
    }

    private void QuickSlot_DragOver(object sender, DragEventArgs e)
    {
        if (e.Data.GetDataPresent(DataFormats.FileDrop) &&
            e.Data.GetData(DataFormats.FileDrop) is string[] paths &&
            paths.Any(Directory.Exists))
        {
            e.Effects = DragDropEffects.Link;
            e.Handled = true;
            return;
        }

        e.Effects = DragDropEffects.None;
        e.Handled = true;
    }

    private void QuickSlot_Drop(object sender, DragEventArgs e)
    {
        if (sender is not Button b || !int.TryParse(b.Tag?.ToString(), out int idx)) return;
        if (e.Data.GetDataPresent(DataFormats.FileDrop) &&
            e.Data.GetData(DataFormats.FileDrop) is string[] paths)
        {
            var dir = paths.FirstOrDefault(Directory.Exists);
            if (dir != null && idx >= 0 && idx < _quickSlots.Count)
            {
                var info = new DirectoryInfo(dir);
                _quickSlots[idx].Path = info.FullName;
                _quickSlots[idx].Label = string.IsNullOrWhiteSpace(info.Name) ? info.FullName : info.Name;
                RefreshQuickButtonsUi();
                ConfigurationChanged?.Invoke();
                StatusText.Text = $"Ordner „{_quickSlots[idx].Label}“ auf Schnellauswahl gelegt.";
            }
        }
        e.Handled = true;
    }

    // ==================== SELECTABLE & SORTABLE COLUMNS ====================

    private void InitializeDefaultColumns()
    {
        _visibleColumnKeys.Clear();
        foreach (var def in ActiveColumnDefs)
        {
            if (def.DefaultVisible)
                _visibleColumnKeys.Add(def.Key);
        }
    }

    public void LoadVisibleColumns(List<string>? savedKeys)
    {
        if (savedKeys == null)
        {
            InitializeDefaultColumns();
        }
        else
        {
            _visibleColumnKeys.Clear();
            var valid = new HashSet<string>(ActiveColumnDefs.Select(d => d.Key), StringComparer.OrdinalIgnoreCase);
            foreach (var k in savedKeys)
            {
                if (valid.Contains(k))
                    _visibleColumnKeys.Add(k);
            }
        }
        RebuildColumns();
    }

    public List<string> ExportVisibleColumns() => _visibleColumnKeys.ToList();

    private void RebuildColumns()
    {
        FileGridView.Columns.Clear();

        // Always-present Name column
        FileGridView.Columns.Add(CreateNameColumn());

        foreach (var def in ActiveColumnDefs)
        {
            if (!_visibleColumnKeys.Contains(def.Key))
                continue;

            FileGridView.Columns.Add(CreateTextColumn(def));
        }

        // Trigger async metadata scan if Duration or Artist columns were just enabled
        if (!_isPlaylistMode && (_visibleColumnKeys.Contains("Duration") || _visibleColumnKeys.Contains("Artist")))
        {
            _ = ScanAudioColumnMetadataAsync(_allEntries.ToList());
        }
    }

    private GridViewColumn CreateNameColumn()
    {
        var header = new GridViewColumnHeader
        {
            Content = FormatHeaderLabel("Name", "Name"),
            Tag = "Name",
            HorizontalContentAlignment = HorizontalAlignment.Left
        };

        var factory = new FrameworkElementFactory(typeof(TextBlock));
        factory.SetBinding(TextBlock.TextProperty, new Binding(nameof(FileEntryItem.DisplayName)));
        factory.SetBinding(TextBlock.ForegroundProperty, new Binding(nameof(FileEntryItem.NameBrush)));
        factory.SetValue(TextBlock.TextTrimmingProperty, TextTrimming.CharacterEllipsis);
        factory.SetValue(TextBlock.FontSizeProperty, 11.5);
        factory.SetValue(FrameworkElement.VerticalAlignmentProperty, VerticalAlignment.Center);

        return new GridViewColumn
        {
            Header = header,
            Width = 190,
            CellTemplate = new DataTemplate { VisualTree = factory }
        };
    }

    private GridViewColumn CreateTextColumn(ColumnDef def)
    {
        var header = new GridViewColumnHeader
        {
            Content = FormatHeaderLabel(def.Header, def.Key),
            Tag = def.Key,
            HorizontalContentAlignment = def.Alignment == TextAlignment.Right
                ? HorizontalAlignment.Right
                : (def.Alignment == TextAlignment.Center ? HorizontalAlignment.Center : HorizontalAlignment.Left)
        };

        var factory = new FrameworkElementFactory(typeof(TextBlock));
        factory.SetBinding(TextBlock.TextProperty, new Binding(def.BindingPath));
        factory.SetValue(TextBlock.ForegroundProperty, new SolidColorBrush(Color.FromRgb(148, 163, 184)));
        factory.SetValue(TextBlock.FontSizeProperty, 11.0);
        factory.SetValue(TextBlock.TextAlignmentProperty, def.Alignment);
        factory.SetValue(TextBlock.TextTrimmingProperty, TextTrimming.CharacterEllipsis);
        factory.SetValue(FrameworkElement.HorizontalAlignmentProperty, HorizontalAlignment.Stretch);
        factory.SetValue(FrameworkElement.VerticalAlignmentProperty, VerticalAlignment.Center);

        if (def.Key is "Created" or "Modified" or "Size" or "Duration" or "Tracks")
            factory.SetValue(TextBlock.FontFamilyProperty, new FontFamily("Consolas"));

        return new GridViewColumn
        {
            Header = header,
            Width = def.Width,
            CellTemplate = new DataTemplate { VisualTree = factory }
        };
    }

    private string FormatHeaderLabel(string title, string key)
    {
        if (!string.Equals(_sortKey, key, StringComparison.OrdinalIgnoreCase))
            return title;
        return _sortDescending ? $"{title} ▼" : $"{title} ▲";
    }

    private void ColumnsButton_Click(object sender, RoutedEventArgs e)
    {
        var menu = new ContextMenu();
        foreach (var def in ActiveColumnDefs)
        {
            var colDef = def;
            var item = new MenuItem
            {
                Header = colDef.Header,
                IsCheckable = true,
                IsChecked = _visibleColumnKeys.Contains(colDef.Key)
            };
            item.Click += (_, _) =>
            {
                if (item.IsChecked) _visibleColumnKeys.Add(colDef.Key);
                else _visibleColumnKeys.Remove(colDef.Key);
                RebuildColumns();
                ConfigurationChanged?.Invoke();
            };
            menu.Items.Add(item);
        }

        menu.PlacementTarget = ColumnsButton;
        menu.IsOpen = true;
    }

    private void GridViewColumnHeader_Click(object sender, RoutedEventArgs e)
    {
        if (e.OriginalSource is not GridViewColumnHeader header || header.Tag is not string key)
            return;

        if (string.Equals(_sortKey, key, StringComparison.OrdinalIgnoreCase))
            _sortDescending = !_sortDescending;
        else
        {
            _sortKey = key;
            _sortDescending = key is "Created" or "Modified" or "Size" or "Tracks";
        }

        RebuildColumns();
        ApplyFilterAndSort();
    }

    // ==================== NAVIGATION & DIRECTORY LOADING ====================

    public void NavigateTo(string? path)
    {
        string target = path ?? string.Empty;
        if (string.IsNullOrWhiteSpace(target) || !Directory.Exists(target))
        {
            target = Environment.GetFolderPath(Environment.SpecialFolder.MyMusic);
            if (!Directory.Exists(target))
                target = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
        }

        _metaScanCts?.Cancel();

        try
        {
            var dirInfo = new DirectoryInfo(target);
            _currentPath = dirInfo.FullName;
            PathTextBox.Text = _currentPath;
            SyncDriveCombo(_currentPath);

            _allEntries.Clear();

            if (dirInfo.Parent != null)
            {
                _allEntries.Add(new FileEntryItem
                {
                    Name = "..",
                    FullPath = dirInfo.Parent.FullName,
                    IsDirectory = true,
                    IsParentShortcut = true
                });
            }

            foreach (var sub in dirInfo.EnumerateDirectories())
            {
                if ((sub.Attributes & FileAttributes.Hidden) != 0 || (sub.Attributes & FileAttributes.System) != 0)
                    continue;

                _allEntries.Add(new FileEntryItem
                {
                    Name = sub.Name,
                    FullPath = sub.FullName,
                    IsDirectory = true,
                    CreatedTime = sub.CreationTime,
                    ModifiedTime = sub.LastWriteTime
                });
            }

            int matchCount = 0;
            foreach (var file in dirInfo.EnumerateFiles())
            {
                bool include = _isPlaylistMode
                    ? PlaylistService.IsSupportedPlaylistFile(file.FullName)
                    : MetadataService.IsSupportedAudioFile(file.FullName);

                if (!include) continue;

                matchCount++;
                var entry = new FileEntryItem
                {
                    Name = file.Name,
                    FullPath = file.FullName,
                    IsDirectory = false,
                    IsPlaylistFile = _isPlaylistMode,
                    SizeBytes = file.Length,
                    CreatedTime = file.CreationTime,
                    ModifiedTime = file.LastWriteTime,
                    TypeBadge = file.Extension.TrimStart('.').ToUpperInvariant()
                };

                if (_isPlaylistMode)
                {
                    int tracks = PlaylistService.CountTracksInPlaylist(file.FullName);
                    entry.TrackCountSort = tracks;
                    entry.TrackCountDisplay = tracks.ToString();
                }

                _allEntries.Add(entry);
            }

            ApplyFilterAndSort();

            StatusText.Text = _isPlaylistMode
                ? $"{matchCount} Playlist(s)  ·  Doppelklick zum Laden oder per Drag & Drop einfügen"
                : $"{matchCount} Audiodatei(en)  ·  Drag & Drop in Playlist möglich";

            if (!_isPlaylistMode && (_visibleColumnKeys.Contains("Duration") || _visibleColumnKeys.Contains("Artist")))
            {
                _ = ScanAudioColumnMetadataAsync(_allEntries.ToList());
            }
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Zugriff nicht möglich: {ex.Message}";
        }
    }

    private async Task ScanAudioColumnMetadataAsync(List<FileEntryItem> entries)
    {
        _metaScanCts?.Cancel();
        _metaScanCts = new CancellationTokenSource();
        var ct = _metaScanCts.Token;

        var audioItems = entries.Where(e => !e.IsDirectory && string.IsNullOrEmpty(e.DurationDisplay)).ToList();
        if (audioItems.Count == 0) return;

        await Task.Run(() =>
        {
            foreach (var item in audioItems)
            {
                if (ct.IsCancellationRequested) break;
                try
                {
                    using var tag = TagLib.File.Create(item.FullPath);
                    var dur = tag.Properties?.Duration ?? TimeSpan.Zero;
                    var artist = tag.Tag.FirstPerformer ?? tag.Tag.FirstAlbumArtist ?? string.Empty;

                    Dispatcher.BeginInvoke(() =>
                    {
                        item.DurationSecondsSort = dur.TotalSeconds;
                        item.DurationDisplay = dur > TimeSpan.Zero ? TrackItem.FormatTime(dur) : "";
                        item.ArtistDisplay = artist;
                    });
                }
                catch { }
            }
        }, ct);
    }

    private void ApplyFilterAndSort()
    {
        var q = FilterTextBox.Text.Trim();
        IEnumerable<FileEntryItem> filtered = string.IsNullOrEmpty(q)
            ? _allEntries
            : _allEntries.Where(e => e.IsParentShortcut || e.Name.Contains(q, StringComparison.OrdinalIgnoreCase));

        // Keep ".." pinned first, then folders above files, then apply chosen column sort
        IOrderedEnumerable<FileEntryItem> ordered = filtered
            .OrderByDescending(e => e.IsParentShortcut)
            .ThenByDescending(e => e.IsDirectory);

        ordered = (_sortKey, _sortDescending) switch
        {
            ("Format", false) => ordered.ThenBy(e => e.TypeBadge, StringComparer.OrdinalIgnoreCase).ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase),
            ("Format", true) => ordered.ThenByDescending(e => e.TypeBadge, StringComparer.OrdinalIgnoreCase).ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase),
            ("Size", false) => ordered.ThenBy(e => e.SizeBytes).ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase),
            ("Size", true) => ordered.ThenByDescending(e => e.SizeBytes).ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase),
            ("Created", false) => ordered.ThenBy(e => e.CreatedTime).ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase),
            ("Created", true) => ordered.ThenByDescending(e => e.CreatedTime).ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase),
            ("Modified", false) => ordered.ThenBy(e => e.ModifiedTime).ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase),
            ("Modified", true) => ordered.ThenByDescending(e => e.ModifiedTime).ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase),
            ("Duration", false) => ordered.ThenBy(e => e.DurationSecondsSort).ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase),
            ("Duration", true) => ordered.ThenByDescending(e => e.DurationSecondsSort).ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase),
            ("Artist", false) => ordered.ThenBy(e => e.ArtistDisplay, StringComparer.OrdinalIgnoreCase).ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase),
            ("Artist", true) => ordered.ThenByDescending(e => e.ArtistDisplay, StringComparer.OrdinalIgnoreCase).ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase),
            ("Tracks", false) => ordered.ThenBy(e => e.TrackCountSort).ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase),
            ("Tracks", true) => ordered.ThenByDescending(e => e.TrackCountSort).ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase),
            (_, true) => ordered.ThenByDescending(e => e.Name, StringComparer.OrdinalIgnoreCase),
            _ => ordered.ThenBy(e => e.Name, StringComparer.OrdinalIgnoreCase)
        };

        FileListView.ItemsSource = ordered.ToList();
    }

    private void LoadDrives()
    {
        _suppressDriveSelection = true;
        DriveCombo.Items.Clear();
        foreach (var d in DriveInfo.GetDrives().Where(d => d.IsReady))
            DriveCombo.Items.Add(d.Name);
        _suppressDriveSelection = false;
    }

    private void SyncDriveCombo(string path)
    {
        var root = Path.GetPathRoot(path);
        if (string.IsNullOrEmpty(root)) return;

        _suppressDriveSelection = true;
        foreach (var item in DriveCombo.Items)
        {
            if (string.Equals(item?.ToString(), root, StringComparison.OrdinalIgnoreCase))
            {
                DriveCombo.SelectedItem = item;
                break;
            }
        }
        _suppressDriveSelection = false;
    }

    private string[] GetSelectedPaths()
    {
        return FileListView.SelectedItems
            .OfType<FileEntryItem>()
            .Where(i => !i.IsParentShortcut)
            .Select(i => i.FullPath)
            .ToArray();
    }

    private void DriveCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_suppressDriveSelection) return;
        if (DriveCombo.SelectedItem is string drive) NavigateTo(drive);
    }

    private void UpButton_Click(object sender, RoutedEventArgs e)
    {
        if (string.IsNullOrEmpty(_currentPath)) return;
        var parent = Directory.GetParent(_currentPath);
        if (parent != null) NavigateTo(parent.FullName);
    }

    private void RefreshButton_Click(object sender, RoutedEventArgs e)
    {
        LoadDrives();
        NavigateTo(_currentPath);
    }

    private void PathTextBox_KeyDown(object sender, KeyEventArgs e)
    {
        if (e.Key == Key.Enter)
        {
            NavigateTo(PathTextBox.Text.Trim());
            e.Handled = true;
        }
    }

    private void FilterTextBox_TextChanged(object sender, TextChangedEventArgs e) => ApplyFilterAndSort();

    private void FileListView_PreviewMouseLeftButtonDown(object sender, MouseButtonEventArgs e)
    {
        // Ignore drags starting on column headers or scrollbars
        if (IsInsideHeaderOrScrollBar(e.OriginalSource as DependencyObject))
        {
            _isDraggingPossible = false;
            return;
        }

        _dragStartPoint = e.GetPosition(null);
        _isDraggingPossible = true;
    }

    private static bool IsInsideHeaderOrScrollBar(DependencyObject? d)
    {
        while (d != null)
        {
            if (d is GridViewColumnHeader or System.Windows.Controls.Primitives.ScrollBar)
                return true;
            d = VisualTreeHelper.GetParent(d);
        }
        return false;
    }

    private void FileListView_PreviewMouseMove(object sender, MouseEventArgs e)
    {
        if (e.LeftButton != MouseButtonState.Pressed || !_isDraggingPossible)
            return;

        var current = e.GetPosition(null);
        if (Math.Abs(current.X - _dragStartPoint.X) < SystemParameters.MinimumHorizontalDragDistance &&
            Math.Abs(current.Y - _dragStartPoint.Y) < SystemParameters.MinimumVerticalDragDistance)
        {
            return;
        }

        var paths = GetSelectedPaths();
        if (paths.Length == 0) return;

        _isDraggingPossible = false;
        var data = new DataObject(DataFormats.FileDrop, paths);
        DragDrop.DoDragDrop(FileListView, data, DragDropEffects.Copy | DragDropEffects.Link);
    }

    private void FileListView_MouseDoubleClick(object sender, MouseButtonEventArgs e)
    {
        if (IsInsideHeaderOrScrollBar(e.OriginalSource as DependencyObject)) return;
        if (FileListView.SelectedItem is not FileEntryItem item) return;

        if (item.IsDirectory)
        {
            FilterTextBox.Text = string.Empty;
            NavigateTo(item.FullPath);
        }
        else if (_isPlaylistMode)
        {
            LoadPlaylistRequested?.Invoke(item.FullPath);
        }
        else
        {
            PlayFileImmediatelyRequested?.Invoke(item.FullPath);
        }
    }

    private void FileListView_KeyDown(object sender, KeyEventArgs e)
    {
        if (e.Key == Key.Back)
        {
            UpButton_Click(sender, e);
            e.Handled = true;
        }
        else if (e.Key == Key.Enter && FileListView.SelectedItem is FileEntryItem item)
        {
            if (item.IsDirectory) NavigateTo(item.FullPath);
            else if (_isPlaylistMode) LoadPlaylistRequested?.Invoke(item.FullPath);
            else PlayFileImmediatelyRequested?.Invoke(item.FullPath);
            e.Handled = true;
        }
    }

    private void PrimaryAction_Click(object sender, RoutedEventArgs e)
    {
        if (_isPlaylistMode)
        {
            TriggerLoadSelectedPlaylist(replace: true);
        }
        else
        {
            var paths = GetSelectedPaths();
            if (paths.Length > 0)
                AddToPlaylistRequested?.Invoke(paths);
        }
    }

    private void TriggerLoadSelectedPlaylist(bool replace)
    {
        var pl = FileListView.SelectedItems
            .OfType<FileEntryItem>()
            .FirstOrDefault(i => !i.IsDirectory && i.IsPlaylistFile);

        if (pl == null) return;

        if (replace) LoadPlaylistRequested?.Invoke(pl.FullPath);
        else AppendPlaylistRequested?.Invoke(pl.FullPath);
    }

    private void SavePlaylistHere_Click(object sender, RoutedEventArgs e)
    {
        if (!string.IsNullOrWhiteSpace(_currentPath))
            SavePlaylistToFolderRequested?.Invoke(_currentPath);
    }

    private void PlaySelected_Click(object sender, RoutedEventArgs e)
    {
        var file = FileListView.SelectedItems
            .OfType<FileEntryItem>()
            .FirstOrDefault(i => !i.IsDirectory);
        if (file != null)
            PlayFileImmediatelyRequested?.Invoke(file.FullPath);
    }

    private void OpenInExplorer_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            if (Directory.Exists(_currentPath))
                Process.Start(new ProcessStartInfo { FileName = _currentPath, UseShellExecute = true });
        }
        catch { }
    }
}
