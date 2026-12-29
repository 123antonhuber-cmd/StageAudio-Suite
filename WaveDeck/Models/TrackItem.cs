using System.Collections.ObjectModel;
using System.ComponentModel;
using System.IO;
using System.Runtime.CompilerServices;
using System.Windows.Media.Imaging;

namespace WaveDeck.Models;

public enum TrackEndAction
{
    AutoPlayNext = 0,
    StopAtEnd = 1,
    LoadNextPaused = 2
}

public sealed class CuePoint : INotifyPropertyChanged
{
    private double _positionSeconds;
    private string _name = "Cue";

    public string Id { get; init; } = Guid.NewGuid().ToString("N")[..8];

    public double PositionSeconds
    {
        get => _positionSeconds;
        set
        {
            var clamped = Math.Max(0, value);
            if (Math.Abs(_positionSeconds - clamped) > 0.0005)
            {
                _positionSeconds = clamped;
                OnPropertyChanged();
                OnPropertyChanged(nameof(TimeDisplay));
                OnPropertyChanged(nameof(DisplayLabel));
            }
        }
    }

    public string Name
    {
        get => _name;
        set
        {
            var clean = string.IsNullOrWhiteSpace(value) ? "Cue" : value.Trim();
            if (_name != clean)
            {
                _name = clean;
                OnPropertyChanged();
                OnPropertyChanged(nameof(DisplayLabel));
            }
        }
    }

    public string TimeDisplay => TrackItem.FormatTimePrecise(TimeSpan.FromSeconds(PositionSeconds));
    public string DisplayLabel => $"{TimeDisplay}  ·  {Name}";

    public event PropertyChangedEventHandler? PropertyChanged;
    private void OnPropertyChanged([CallerMemberName] string? prop = null)
        => PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(prop));
}

public sealed class TrackItem : INotifyPropertyChanged
{
    private int _trackNumber;
    private string _title = string.Empty;
    private string _artist = string.Empty;
    private string _album = string.Empty;
    private TimeSpan _duration;
    private bool _isPlaying;
    private bool _isDragging;
    private string _format = string.Empty;
    private int _bitrateKbps;
    private BitmapImage? _albumArt;

    public string FilePath { get; set; } = string.Empty;

    public string FileName => Path.GetFileName(FilePath);

    public ObservableCollection<CuePoint> CuePoints { get; } = [];

    public int TrackNumber
    {
        get => _trackNumber;
        set { if (_trackNumber != value) { _trackNumber = value; OnPropertyChanged(); } }
    }

    public string Title
    {
        get => _title;
        set { if (_title != value) { _title = value; OnPropertyChanged(); } }
    }

    public string Artist
    {
        get => _artist;
        set { if (_artist != value) { _artist = value; OnPropertyChanged(); } }
    }

    public string Album
    {
        get => _album;
        set { if (_album != value) { _album = value; OnPropertyChanged(); } }
    }

    public TimeSpan Duration
    {
        get => _duration;
        set
        {
            if (_duration != value)
            {
                _duration = value;
                OnPropertyChanged();
                OnPropertyChanged(nameof(DurationDisplay));
            }
        }
    }

    /// <summary>
    /// Primary start/cue point (earliest cue in CuePoints, or 0.0 if none).
    /// </summary>
    public double CuePointSeconds
    {
        get => CuePoints.Count > 0 ? CuePoints[0].PositionSeconds : 0.0;
        set
        {
            double clamped = Math.Max(0, value);
            if (clamped <= 0.01)
            {
                ClearCues();
            }
            else if (CuePoints.Count == 0)
            {
                AddCue(clamped, "Start");
            }
            else
            {
                CuePoints[0].PositionSeconds = clamped;
                SortCues();
                NotifyCueSummaryChanged();
            }
        }
    }

    public bool HasCuePoint => CuePoints.Count > 0;

    public CuePoint AddCue(double seconds, string? name = null)
    {
        double clamped = Math.Max(0, seconds);
        string finalName = string.IsNullOrWhiteSpace(name)
            ? (CuePoints.Count == 0 ? "Start" : $"Cue {CuePoints.Count + 1}")
            : name.Trim();

        var cue = new CuePoint { PositionSeconds = clamped, Name = finalName };
        CuePoints.Add(cue);
        SortCues();
        NotifyCueSummaryChanged();
        return cue;
    }

    public void RemoveCue(CuePoint cue)
    {
        if (CuePoints.Remove(cue))
            NotifyCueSummaryChanged();
    }

    public void ClearCues()
    {
        if (CuePoints.Count > 0)
        {
            CuePoints.Clear();
            NotifyCueSummaryChanged();
        }
    }

    public void SortCues()
    {
        var sorted = CuePoints.OrderBy(c => c.PositionSeconds).ToList();
        for (int i = 0; i < sorted.Count; i++)
        {
            int curIdx = CuePoints.IndexOf(sorted[i]);
            if (curIdx != i && curIdx >= 0)
                CuePoints.Move(curIdx, i);
        }
    }

    public void NotifyCueSummaryChanged()
    {
        OnPropertyChanged(nameof(CuePointSeconds));
        OnPropertyChanged(nameof(CueDisplay));
        OnPropertyChanged(nameof(HasCuePoint));
    }

    public bool IsPlaying
    {
        get => _isPlaying;
        set { if (_isPlaying != value) { _isPlaying = value; OnPropertyChanged(); } }
    }

    public bool IsDragging
    {
        get => _isDragging;
        set { if (_isDragging != value) { _isDragging = value; OnPropertyChanged(); } }
    }

    public string Format
    {
        get => _format;
        set { if (_format != value) { _format = value; OnPropertyChanged(); } }
    }

    public int BitrateKbps
    {
        get => _bitrateKbps;
        set { if (_bitrateKbps != value) { _bitrateKbps = value; OnPropertyChanged(); OnPropertyChanged(nameof(FormatDetails)); } }
    }

    public BitmapImage? AlbumArt
    {
        get => _albumArt;
        set { if (_albumArt != value) { _albumArt = value; OnPropertyChanged(); } }
    }

    public string DurationDisplay => FormatTime(Duration);

    public string CueDisplay
    {
        get
        {
            if (CuePoints.Count == 0) return "00:00.0";
            string first = FormatTimePrecise(TimeSpan.FromSeconds(CuePoints[0].PositionSeconds));
            return CuePoints.Count == 1 ? first : $"{first} (+{CuePoints.Count - 1})";
        }
    }

    public string FormatDetails => BitrateKbps > 0 ? $"{Format} · {BitrateKbps} kbps" : Format;

    public static string FormatTime(TimeSpan ts)
    {
        if (ts < TimeSpan.Zero) ts = TimeSpan.Zero;
        return ts.TotalHours >= 1
            ? $"{(int)ts.TotalHours}:{ts.Minutes:D2}:{ts.Seconds:D2}"
            : $"{ts.Minutes:D2}:{ts.Seconds:D2}";
    }

    public static string FormatTimePrecise(TimeSpan ts)
    {
        if (ts < TimeSpan.Zero) ts = TimeSpan.Zero;
        int tenths = ts.Milliseconds / 100;
        return ts.TotalHours >= 1
            ? $"{(int)ts.TotalHours}:{ts.Minutes:D2}:{ts.Seconds:D2}.{tenths}"
            : $"{ts.Minutes:D2}:{ts.Seconds:D2}.{tenths}";
    }

    public event PropertyChangedEventHandler? PropertyChanged;

    private void OnPropertyChanged([CallerMemberName] string? propertyName = null)
        => PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(propertyName));
}
