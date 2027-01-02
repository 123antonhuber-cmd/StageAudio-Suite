using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Shapes;
using WaveDeck.Services;

namespace WaveDeck.Controls;

public partial class UsbStickBarControl : UserControl
{
    private static readonly Color[] StickPalette =
    [
        Color.FromRgb(56, 189, 248),  // Cyan
        Color.FromRgb(52, 211, 153),  // Emerald
        Color.FromRgb(251, 191, 36),  // Amber
        Color.FromRgb(251, 113, 133), // Rose
        Color.FromRgb(192, 132, 252), // Violet
        Color.FromRgb(96, 165, 250)   // Sky
    ];

    private int _driveCount;

    public event Action? RefreshRequested;
    public event Action<UsbDriveInfo>? OpenInLeftBrowserRequested;
    public event Action<UsbDriveInfo>? OpenInRightBrowserRequested;
    public event Action<UsbDriveInfo>? AddAllToPlaylistRequested;
    public event Action<UsbDriveInfo>? SafeCopyToPlaylistRequested;
    public event Action<UsbDriveInfo>? RenameAliasRequested;
    public event Action<UsbDriveInfo>? ResetAliasRequested;
    public event Action<UsbDriveInfo>? SafeEjectRequested;

    public UsbStickBarControl()
    {
        InitializeComponent();
    }

    public void ApplyTheme(ThemeDefinition theme)
    {
        HeaderText.Foreground = _driveCount > 0
            ? new SolidColorBrush(theme.Accent)
            : new SolidColorBrush(Color.FromRgb(148, 163, 184));
    }

    public void UpdateDrives(IReadOnlyList<UsbDriveInfo> drives,
                             IReadOnlySet<string> cachedStickIds,
                             IReadOnlyDictionary<string, int> playlistRefCounts,
                             string? playingStickRoot,
                             string? activeLeftBrowserPath)
    {
        _driveCount = drives.Count;
        HeaderText.Text = $"USB-Sticks ({drives.Count})";
        HeaderText.Foreground = drives.Count > 0
            ? (TryFindResource("ThemeAccent") as Brush ?? new SolidColorBrush(Color.FromRgb(56, 189, 248)))
            : new SolidColorBrush(Color.FromRgb(148, 163, 184));

        ChipPanel.Children.Clear();
        bool hasDrives = drives.Count > 0;
        EmptyHintText.Visibility = hasDrives ? Visibility.Collapsed : Visibility.Visible;
        ChipScroll.Visibility = hasDrives ? Visibility.Visible : Visibility.Collapsed;

        for (int i = 0; i < drives.Count; i++)
        {
            var drive = drives[i];
            var dotColor = StickPalette[i % StickPalette.Length];
            bool isCached = cachedStickIds.Contains(drive.Id);
            int plRefs = playlistRefCounts.TryGetValue(drive.RootPath, out int cnt) ? cnt : 0;
            bool isPlaying = !string.IsNullOrEmpty(playingStickRoot)
                          && string.Equals(UsbDriveService.NormalizeDriveRoot(playingStickRoot),
                                           UsbDriveService.NormalizeDriveRoot(drive.RootPath),
                                           StringComparison.OrdinalIgnoreCase);
            bool isActiveLeft = UsbDriveService.IsPathOnDrive(activeLeftBrowserPath, drive.RootPath);

            ChipPanel.Children.Add(BuildStickChip(drive, dotColor, isCached, plRefs, isPlaying, isActiveLeft));
        }
    }

    public void ShowUnplugWarning(string message)
    {
        UnplugWarningText.Text = message;
        UnplugWarningBorder.Visibility = Visibility.Visible;
    }

    public void ClearUnplugWarning()
    {
        UnplugWarningBorder.Visibility = Visibility.Collapsed;
        UnplugWarningText.Text = string.Empty;
    }

    private FrameworkElement BuildStickChip(UsbDriveInfo drive,
                                            Color dotColor,
                                            bool isCached,
                                            int plRefs,
                                            bool isPlaying,
                                            bool isActiveLeft)
    {
        var accentBrush = new SolidColorBrush(dotColor);
        var borderColor = isPlaying
            ? Color.FromRgb(52, 211, 153)
            : (isActiveLeft ? dotColor : Color.FromArgb(140, dotColor.R, dotColor.G, dotColor.B));

        var content = new StackPanel { Orientation = Orientation.Horizontal, VerticalAlignment = VerticalAlignment.Center };
        content.Children.Add(new Ellipse
        {
            Width = 8,
            Height = 8,
            Fill = accentBrush,
            Margin = new Thickness(0, 0, 6, 0),
            VerticalAlignment = VerticalAlignment.Center
        });

        var label = drive.AudioFileCount >= 0
            ? $"{drive.DisplayName} ({drive.AudioFileCount})"
            : drive.DisplayName;
        content.Children.Add(new TextBlock
        {
            Text = label,
            FontWeight = FontWeights.SemiBold,
            FontSize = 11.2,
            Foreground = new SolidColorBrush(Color.FromRgb(241, 245, 249)),
            VerticalAlignment = VerticalAlignment.Center
        });

        if (isPlaying)
        {
            content.Children.Add(new TextBlock
            {
                Text = "▶",
                FontSize = 9.5,
                Foreground = new SolidColorBrush(Color.FromRgb(52, 211, 153)),
                Margin = new Thickness(6, 0, 0, 0),
                VerticalAlignment = VerticalAlignment.Center
            });
        }
        if (plRefs > 0)
        {
            var plBadge = new Border
            {
                Background = TryFindResource("ThemeAccentDark") as Brush ?? new SolidColorBrush(Color.FromRgb(2, 132, 199)),
                CornerRadius = new CornerRadius(3),
                Padding = new Thickness(4, 0, 4, 0),
                Margin = new Thickness(6, 0, 0, 0),
                VerticalAlignment = VerticalAlignment.Center,
                Child = new TextBlock
                {
                    Text = "PL",
                    FontSize = 9,
                    FontWeight = FontWeights.Bold,
                    Foreground = Brushes.White
                }
            };
            content.Children.Add(plBadge);
        }
        if (isCached)
        {
            content.Children.Add(new TextBlock
            {
                Text = "✓",
                FontSize = 11,
                FontWeight = FontWeights.Bold,
                Foreground = new SolidColorBrush(Color.FromRgb(52, 211, 153)),
                Margin = new Thickness(5, 0, 0, 0),
                VerticalAlignment = VerticalAlignment.Center
            });
        }

        var menu = new ContextMenu();
        var miLeft = new MenuItem { Header = "In Dateifenster 1 öffnen" };
        miLeft.Click += (_, _) => OpenInLeftBrowserRequested?.Invoke(drive);
        var miRight = new MenuItem { Header = "In Dateifenster 2 öffnen" };
        miRight.Click += (_, _) => OpenInRightBrowserRequested?.Invoke(drive);
        var miAddAll = new MenuItem { Header = "Alle Audio-Tracks in Playlist hinzufügen", IsEnabled = drive.AudioFileCount != 0 };
        miAddAll.Click += (_, _) => AddAllToPlaylistRequested?.Invoke(drive);
        var miCopy = new MenuItem { Header = "Sicher lokal kopieren & in Playlist übernehmen", IsEnabled = drive.AudioFileCount != 0 };
        miCopy.Click += (_, _) => SafeCopyToPlaylistRequested?.Invoke(drive);
        var miRename = new MenuItem { Header = "Tanzgruppen-Name / Alias vergeben..." };
        miRename.Click += (_, _) => RenameAliasRequested?.Invoke(drive);
        var resetHeader = string.IsNullOrWhiteSpace(drive.VolumeLabel)
            ? "Alias zurücksetzen"
            : $"Alias zurücksetzen ({drive.VolumeLabel})";
        var miReset = new MenuItem { Header = resetHeader, IsEnabled = !string.IsNullOrWhiteSpace(drive.Alias) };
        miReset.Click += (_, _) => ResetAliasRequested?.Invoke(drive);
        var miEject = new MenuItem { Header = "Sicher auswerfen" };
        miEject.Click += (_, _) => SafeEjectRequested?.Invoke(drive);

        menu.Items.Add(miLeft);
        menu.Items.Add(miRight);
        menu.Items.Add(new Separator());
        menu.Items.Add(miAddAll);
        menu.Items.Add(miCopy);
        menu.Items.Add(new Separator());
        menu.Items.Add(miRename);
        menu.Items.Add(miReset);
        menu.Items.Add(new Separator());
        menu.Items.Add(miEject);

        var tipLines = new List<string> { drive.DisplayName };
        if (!string.IsNullOrWhiteSpace(drive.Alias) && !string.IsNullOrWhiteSpace(drive.VolumeLabel)
            && !string.Equals(drive.Alias, drive.VolumeLabel, StringComparison.OrdinalIgnoreCase))
            tipLines.Add($"Label: {drive.VolumeLabel}");
        tipLines.Add($"Laufwerk: {drive.RootPath}");
        if (drive.AudioFileCount >= 0)
            tipLines.Add($"Audio-Dateien: {drive.AudioFileCount}  |  Playlists: {drive.PlaylistFileCount}");
        if (drive.TotalBytes > 0)
            tipLines.Add($"Speicher: {FormatBytes(drive.FreeBytes)} frei / {FormatBytes(drive.TotalBytes)}");
        if (isCached)
            tipLines.Add("Status: ✓ Lokal gesichert (Stick kann abgezogen werden)");
        if (plRefs > 0)
            tipLines.Add($"In Playlist: {plRefs} Track(s)");
        tipLines.Add(string.Empty);
        tipLines.Add("Linksklick: In Dateifenster 1 öffnen");
        tipLines.Add("Rechtsklick: Fenster 2 / Playlist / Kopieren / Alias / Auswerfen");

        var btn = new Button
        {
            Content = content,
            Padding = new Thickness(8, 3, 8, 3),
            Margin = new Thickness(0, 0, 6, 0),
            Cursor = Cursors.Hand,
            BorderBrush = new SolidColorBrush(borderColor),
            BorderThickness = new Thickness(isActiveLeft || isPlaying ? 1.6 : 1.0),
            Background = isActiveLeft
                ? (TryFindResource("ThemeAccentSoft") as Brush ?? new SolidColorBrush(Color.FromRgb(20, 56, 88)))
                : (TryFindResource("ThemeBgHeader") as Brush ?? new SolidColorBrush(Color.FromRgb(26, 33, 49))),
            ContextMenu = menu,
            ToolTip = string.Join(Environment.NewLine, tipLines)
        };
        btn.Click += (_, _) => OpenInLeftBrowserRequested?.Invoke(drive);
        return btn;
    }

    private static string FormatBytes(long bytes)
    {
        if (bytes <= 0) return string.Empty;
        double gb = bytes / (1024.0 * 1024.0 * 1024.0);
        if (gb >= 1.0) return $"{gb:F1} GB";
        return $"{bytes / (1024.0 * 1024.0):F0} MB";
    }

    public static string? PromptAlias(Window owner, UsbDriveInfo drive)
    {
        var dlg = new Window
        {
            Title = "Tanzgruppen-Name / Alias vergeben",
            Owner = owner,
            WindowStartupLocation = WindowStartupLocation.CenterOwner,
            ResizeMode = ResizeMode.NoResize,
            Width = 420,
            SizeToContent = SizeToContent.Height,
            Background = owner.TryFindResource("ThemeBgPanel") as Brush ?? new SolidColorBrush(Color.FromRgb(20, 25, 36)),
            Foreground = new SolidColorBrush(Color.FromRgb(241, 245, 249))
        };

        var root = new StackPanel { Margin = new Thickness(16) };
        root.Children.Add(new TextBlock
        {
            Text = $"Name für USB-Stick \"{drive.VolumeLabel}\" ({drive.RootPath}) eingeben (z. B. Prinzengarde):",
            TextWrapping = TextWrapping.Wrap,
            Margin = new Thickness(0, 0, 0, 10),
            FontSize = 12
        });

        var textBox = new TextBox
        {
            Text = string.IsNullOrWhiteSpace(drive.Alias) ? drive.VolumeLabel : drive.Alias,
            FontSize = 12.5,
            Padding = new Thickness(6, 4, 6, 4),
            Margin = new Thickness(0, 0, 0, 12)
        };
        root.Children.Add(textBox);

        var buttons = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right };
        var cancelBtn = new Button { Content = "Abbrechen", IsCancel = true, Padding = new Thickness(12, 5, 12, 5), Margin = new Thickness(0, 0, 8, 0) };
        var okBtn = new Button { Content = "Speichern", IsDefault = true, Padding = new Thickness(12, 5, 12, 5) };
        okBtn.Click += (_, _) => dlg.DialogResult = true;
        buttons.Children.Add(cancelBtn);
        buttons.Children.Add(okBtn);
        root.Children.Add(buttons);

        dlg.Content = root;
        dlg.Loaded += (_, _) => { textBox.Focus(); textBox.SelectAll(); };

        return dlg.ShowDialog() == true ? textBox.Text.Trim() : null;
    }

    private void RefreshBtn_Click(object sender, RoutedEventArgs e)
    {
        RefreshRequested?.Invoke();
    }

    private void DismissWarningBtn_Click(object sender, RoutedEventArgs e)
    {
        ClearUnplugWarning();
    }
}
