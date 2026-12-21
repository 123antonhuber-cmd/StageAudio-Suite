using NAudio.CoreAudioApi;
using NAudio.Wave;
using WaveDeck.Models;

namespace WaveDeck.Audio;

/// <summary>
/// Full-featured dual-deck WASAPI audio engine supporting:
/// - Soundcard selection & arbitrary multi-channel output routing
/// - Seamless Equal-Power Crossfade between Track A and Track B
/// - Configurable Fade-Out
/// - Real-time Gain, Pan, 5-Band EQ, Tempo (with Pitch-Lock), Volume/Mute, VU Metering
/// </summary>
public sealed class AudioEngine : IDisposable
{
    private sealed class PlaybackDeck : IDisposable
    {
        private readonly object _lock = new();
        private readonly WaveStream _stream;
        private readonly ISampleProvider _stereoProvider;
        private readonly int _sampleRate;

        public TrackItem Track { get; }
        public double TotalSeconds { get; }
        public bool HasEnded { get; private set; }
        private bool _disposed;

        // Per-deck crossfade envelope
        public bool IsFadingIn { get; private set; }
        public bool IsFadingOut { get; private set; }
        private long _fadeElapsedFrames;
        private long _fadeTotalFrames;
        private float _deckGain = 1.0f;

        public PlaybackDeck(TrackItem track, int engineSampleRate, double startSeconds)
        {
            Track = track;
            _sampleRate = engineSampleRate;
            _stream = AudioDecoderFactory.OpenWaveStream(track.FilePath);
            TotalSeconds = _stream.TotalTime.TotalSeconds;
            _stereoProvider = AudioDecoderFactory.EnsureStereoAtSampleRate(_stream, engineSampleRate);

            if (startSeconds > 0.01 && TotalSeconds > 0.1)
            {
                Seek(Math.Min(startSeconds, Math.Max(0, TotalSeconds - 0.1)));
            }
        }

        public double PositionSeconds
        {
            get
            {
                lock (_lock)
                {
                    if (_disposed) return TotalSeconds;
                    return _stream.CurrentTime.TotalSeconds;
                }
            }
        }

        public void Seek(double seconds)
        {
            lock (_lock)
            {
                if (_disposed) return;
                double clamped = Math.Clamp(seconds, 0.0, Math.Max(0.0, TotalSeconds - 0.05));
                _stream.CurrentTime = TimeSpan.FromSeconds(clamped);
                HasEnded = false;
            }
        }

        public void StartFadeIn(double durationSeconds)
        {
            lock (_lock)
            {
                if (_disposed) return;
                IsFadingIn = true;
                IsFadingOut = false;
                _fadeElapsedFrames = 0;
                _fadeTotalFrames = Math.Max(1, (long)(durationSeconds * _sampleRate));
                _deckGain = 0f;
            }
        }

        public void StartFadeOut(double durationSeconds)
        {
            lock (_lock)
            {
                if (_disposed) return;
                IsFadingOut = true;
                IsFadingIn = false;
                _fadeElapsedFrames = 0;
                _fadeTotalFrames = Math.Max(1, (long)(durationSeconds * _sampleRate));
            }
        }

        public int ReadScaledStereo(float[] dest, int frames)
        {
            int samplesNeeded = frames * 2;
            int read;

            lock (_lock)
            {
                if (_disposed || HasEnded)
                    return 0;

                try
                {
                    read = _stereoProvider.Read(dest, 0, samplesNeeded);
                }
                catch
                {
                    HasEnded = true;
                    return 0;
                }

                if (read <= 0)
                {
                    HasEnded = true;
                    return 0;
                }

                int readFrames = read / 2;

                if (IsFadingIn)
                {
                    for (int f = 0; f < readFrames; f++)
                    {
                        _fadeElapsedFrames++;
                        double t = Math.Clamp((double)_fadeElapsedFrames / _fadeTotalFrames, 0.0, 1.0);

                        // Equal-power fade-in curve (0 -> 1)
                        float g = (float)Math.Sin(t * Math.PI * 0.5);
                        _deckGain = g;
                        dest[f * 2] *= g;
                        dest[f * 2 + 1] *= g;

                        if (_fadeElapsedFrames >= _fadeTotalFrames)
                        {
                            IsFadingIn = false;
                            _deckGain = 1.0f;
                            // Remaining frames in this buffer stay at full gain (1.0f)!
                            break;
                        }
                    }
                }
                else if (IsFadingOut)
                {
                    for (int f = 0; f < readFrames; f++)
                    {
                        _fadeElapsedFrames++;
                        double t = Math.Clamp((double)_fadeElapsedFrames / _fadeTotalFrames, 0.0, 1.0);

                        // Equal-power fade-out curve (1 -> 0)
                        float g = (float)Math.Cos(t * Math.PI * 0.5);
                        _deckGain = g;
                        dest[f * 2] *= g;
                        dest[f * 2 + 1] *= g;

                        if (_fadeElapsedFrames >= _fadeTotalFrames)
                        {
                            IsFadingOut = false;
                            _deckGain = 0f;
                            HasEnded = true;
                            Array.Clear(dest, (f + 1) * 2, (readFrames - f - 1) * 2);
                            break;
                        }
                    }
                }
                else if (Math.Abs(_deckGain - 1.0f) > 0.001f)
                {
                    for (int i = 0; i < read; i++)
                        dest[i] *= _deckGain;
                }

                return readFrames;
            }
        }

        public void Dispose()
        {
            lock (_lock)
            {
                if (_disposed) return;
                _disposed = true;
                HasEnded = true;
                _stream.Dispose();
            }
        }
    }

    private sealed class DualDeckMixerProvider : ISampleProvider
    {
        private readonly AudioEngine _engine;
        private float[] _primaryBuf = new float[4096];
        private float[] _secondaryBuf = new float[4096];

        public WaveFormat WaveFormat { get; }

        public DualDeckMixerProvider(AudioEngine engine, int sampleRate)
        {
            _engine = engine;
            WaveFormat = WaveFormat.CreateIeeeFloatWaveFormat(sampleRate, 2);
        }

        public int Read(float[] buffer, int offset, int count)
        {
            Array.Clear(buffer, offset, count);

            if (!_engine._isPlaying)
                return count;

            int frames = count / 2;
            if (_primaryBuf.Length < count) _primaryBuf = new float[count];
            if (_secondaryBuf.Length < count) _secondaryBuf = new float[count];

            PlaybackDeck? active;
            PlaybackDeck? outgoing;

            lock (_engine._deckLock)
            {
                active = _engine._activeDeck;
                outgoing = _engine._outgoingDeck;
            }

            // Mix outgoing (fading-out) deck during crossfade
            if (outgoing != null)
            {
                int outFrames = outgoing.ReadScaledStereo(_secondaryBuf, frames);
                int outSamples = outFrames * 2;
                for (int i = 0; i < outSamples; i++)
                    buffer[offset + i] += _secondaryBuf[i];

                if (outgoing.HasEnded)
                {
                    _engine.RetireOutgoingDeck(outgoing);
                }
            }

            // Mix active deck
            if (active != null)
            {
                int actFrames = active.ReadScaledStereo(_primaryBuf, frames);
                int actSamples = actFrames * 2;
                for (int i = 0; i < actSamples; i++)
                    buffer[offset + i] += _primaryBuf[i];

                // Check auto-crossfade trigger
                if (_engine.CrossfadeEnabled &&
                    !_engine._autoCrossfadeFired &&
                    !_engine.IsFadingOut &&
                    active.TotalSeconds > _engine.CrossfadeSeconds + 1.0)
                {
                    double remaining = active.TotalSeconds - active.PositionSeconds;
                    if (remaining <= _engine.CrossfadeSeconds && remaining > 0.05)
                    {
                        _engine._autoCrossfadeFired = true;
                        Task.Run(() => _engine.AutoCrossfadeRequested?.Invoke());
                    }
                }

                if (active.HasEnded)
                {
                    _engine.HandleActiveDeckEnded(active);
                }
            }

            return count;
        }
    }

    private readonly object _deckLock = new();
    private readonly object _outputLock = new();

    private WasapiOut? _wasapiOut;
    private DualDeckMixerProvider? _mixer;
    private DspChainProvider? _dsp;
    private ChannelRoutingProvider? _channelRouter;

    private PlaybackDeck? _activeDeck;
    private PlaybackDeck? _outgoingDeck;

    private AudioDeviceInfo? _currentDevice;
    private ChannelRoutingOption _currentRouting = new();
    private int _engineSampleRate = 48000;

    private volatile bool _isPlaying;
    private volatile bool _autoCrossfadeFired;

    // Cached DSP parameters so switching devices preserves every control
    private double _volume = 0.85;
    private bool _muted;
    private bool _gainEnabled = true;
    private double _gainDb;
    private bool _moderationActive;
    private double _moderationDuckDb = -14.0;
    private bool _panEnabled = true;
    private double _pan;
    private bool _tempoEnabled;
    private double _tempo = 1.0;
    private bool _pitchLock = true;
    private bool _eqEnabled = true;
    private readonly double[] _eqGains = [0, 0, 0, 0, 0];

    public bool CrossfadeEnabled { get; set; } = true;
    public double CrossfadeSeconds { get; set; } = 4.0;

    public bool IsPlaying => _isPlaying;
    public bool IsFadingIn { get { lock (_deckLock) return _activeDeck?.IsFadingIn == true; } }
    public bool IsFadingOut => _dsp?.IsFadingOut ?? false;
    public float FadeOutProgress => _dsp?.FadeOutProgress ?? 0f;
    public bool IsCrossfading { get { lock (_deckLock) return _outgoingDeck != null; } }

    public AudioDeviceInfo? CurrentDevice => _currentDevice;
    public ChannelRoutingOption CurrentRouting => _currentRouting;

    public TrackItem? CurrentTrack
    {
        get { lock (_deckLock) return _activeDeck?.Track; }
    }

    public double PositionSeconds
    {
        get { lock (_deckLock) return _activeDeck?.PositionSeconds ?? 0.0; }
    }

    public double DurationSeconds
    {
        get { lock (_deckLock) return _activeDeck?.TotalSeconds ?? 0.0; }
    }

    public event Action? TrackEnded;
    public event Action? AutoCrossfadeRequested;
    public event Action? FadeOutFinished;
    public event Action? PlaybackStateChanged;

    public static List<AudioDeviceInfo> GetPlaybackDevices()
    {
        var result = new List<AudioDeviceInfo>();
        using var enumerator = new MMDeviceEnumerator();

        string? defaultId = null;
        try
        {
            using var def = enumerator.GetDefaultAudioEndpoint(DataFlow.Render, Role.Multimedia);
            defaultId = def.ID;
        }
        catch { }

        foreach (var dev in enumerator.EnumerateAudioEndPoints(DataFlow.Render, DeviceState.Active))
        {
            try
            {
                var fmt = dev.AudioClient.MixFormat;
                result.Add(new AudioDeviceInfo
                {
                    Id = dev.ID,
                    FriendlyName = dev.FriendlyName,
                    Channels = Math.Max(1, fmt.Channels),
                    SampleRate = fmt.SampleRate,
                    IsDefault = dev.ID == defaultId
                });
            }
            catch
            {
                // Skip unavailable endpoints
            }
            finally
            {
                dev.Dispose();
            }
        }

        return result.OrderByDescending(d => d.IsDefault).ThenBy(d => d.FriendlyName).ToList();
    }

    public void InitializeDevice(AudioDeviceInfo device, ChannelRoutingOption? routing = null)
    {
        lock (_outputLock)
        {
            bool wasPlaying = _isPlaying;
            TrackItem? currentTrack = null;
            double currentPos = 0.0;

            lock (_deckLock)
            {
                if (_activeDeck != null)
                {
                    currentTrack = _activeDeck.Track;
                    currentPos = _activeDeck.PositionSeconds;
                }
            }

            TeardownOutput_Locked();

            using var enumerator = new MMDeviceEnumerator();
            MMDevice mmDevice;
            try
            {
                mmDevice = enumerator.GetDevice(device.Id);
            }
            catch
            {
                mmDevice = enumerator.GetDefaultAudioEndpoint(DataFlow.Render, Role.Multimedia);
            }

            var mixFmt = mmDevice.AudioClient.MixFormat;
            _engineSampleRate = mixFmt.SampleRate;
            int outChannels = Math.Max(1, mixFmt.Channels);

            _currentDevice = new AudioDeviceInfo
            {
                Id = mmDevice.ID,
                FriendlyName = mmDevice.FriendlyName,
                Channels = outChannels,
                SampleRate = _engineSampleRate,
                IsDefault = device.IsDefault
            };

            var availableRoutings = ChannelRoutingOption.BuildForChannelCount(outChannels);
            _currentRouting = routing != null && availableRoutings.Any(r => r.Key == routing.Key)
                ? availableRoutings.First(r => r.Key == routing.Key)
                : availableRoutings[0];

            _mixer = new DualDeckMixerProvider(this, _engineSampleRate);
            _dsp = new DspChainProvider(_mixer);
            _dsp.FadeOutCompleted += OnDspFadeOutCompleted;
            ApplyAllDspParameters_Locked();

            _channelRouter = new ChannelRoutingProvider(_dsp, outChannels, _currentRouting);

            _wasapiOut = new WasapiOut(mmDevice, AudioClientShareMode.Shared, useEventSync: true, latency: 45);
            _wasapiOut.Init(_channelRouter);
            _wasapiOut.Play(); // Engine outputs silence when _isPlaying == false for instant glitch-free start!

            // Re-open active track at the exact position if device sample rate changed
            if (currentTrack != null)
            {
                lock (_deckLock)
                {
                    _activeDeck?.Dispose();
                    _outgoingDeck?.Dispose();
                    _outgoingDeck = null;
                    _activeDeck = new PlaybackDeck(currentTrack, _engineSampleRate, currentPos);
                }
            }

            _isPlaying = wasPlaying;
        }
    }

    public void SetChannelRouting(ChannelRoutingOption routing)
    {
        _currentRouting = routing;
        if (_channelRouter != null)
            _channelRouter.Routing = routing;
    }

    public void LoadTrack(TrackItem track, bool autoPlay, double? overrideStartSeconds = null)
    {
        double startPos = overrideStartSeconds ?? track.CuePointSeconds;
        var newDeck = new PlaybackDeck(track, _engineSampleRate, startPos);

        lock (_deckLock)
        {
            _outgoingDeck?.Dispose();
            _outgoingDeck = null;
            _activeDeck?.Dispose();
            _activeDeck = newDeck;
            _autoCrossfadeFired = false;
        }

        _dsp?.CancelFadeOut();
        _dsp?.ResetSoundTouchBuffer();
        _isPlaying = autoPlay;
        PlaybackStateChanged?.Invoke();
    }

    public void LoadTrackWithFadeIn(TrackItem track, double fadeInSeconds, double? overrideStartSeconds = null)
    {
        double fadeDur = Math.Clamp(fadeInSeconds, 0.2, 20.0);
        double startPos = overrideStartSeconds ?? track.CuePointSeconds;
        var newDeck = new PlaybackDeck(track, _engineSampleRate, startPos);
        newDeck.StartFadeIn(fadeDur);

        lock (_deckLock)
        {
            _outgoingDeck?.Dispose();
            _outgoingDeck = null;
            _activeDeck?.Dispose();
            _activeDeck = newDeck;
            _autoCrossfadeFired = false;
        }

        _dsp?.CancelFadeOut();
        _dsp?.ResetSoundTouchBuffer();
        _isPlaying = true;
        PlaybackStateChanged?.Invoke();
    }

    public void CrossfadeToTrack(TrackItem nextTrack, double? overrideStartSeconds = null, double? durationSeconds = null)
    {
        double fadeDur = Math.Clamp(durationSeconds ?? CrossfadeSeconds, 0.3, 15.0);
        double startPos = overrideStartSeconds ?? nextTrack.CuePointSeconds;
        var incoming = new PlaybackDeck(nextTrack, _engineSampleRate, startPos);

        lock (_deckLock)
        {
            _outgoingDeck?.Dispose();
            _outgoingDeck = _activeDeck;

            if (_outgoingDeck != null)
            {
                _outgoingDeck.StartFadeOut(fadeDur);
                incoming.StartFadeIn(fadeDur);
            }

            _activeDeck = incoming;
            _autoCrossfadeFired = false;
        }

        _dsp?.CancelFadeOut();
        _isPlaying = true;
        PlaybackStateChanged?.Invoke();
    }

    public void Play()
    {
        if (_activeDeck == null) return;
        _dsp?.CancelFadeOut();
        _isPlaying = true;
        PlaybackStateChanged?.Invoke();
    }

    public void PlayWithFadeIn(double fadeInSeconds)
    {
        double fadeDur = Math.Clamp(fadeInSeconds, 0.2, 20.0);
        lock (_deckLock)
        {
            if (_activeDeck == null) return;
            _activeDeck.StartFadeIn(fadeDur);
        }

        _dsp?.CancelFadeOut();
        _isPlaying = true;
        PlaybackStateChanged?.Invoke();
    }

    public void Pause()
    {
        _dsp?.CancelFadeOut();
        _isPlaying = false;
        PlaybackStateChanged?.Invoke();
    }

    public void TogglePlayPause()
    {
        if (_isPlaying) Pause();
        else Play();
    }

    public void Stop()
    {
        _dsp?.CancelFadeOut();
        _isPlaying = false;

        lock (_deckLock)
        {
            _outgoingDeck?.Dispose();
            _outgoingDeck = null;
            if (_activeDeck != null)
            {
                _activeDeck.Seek(_activeDeck.Track.CuePointSeconds);
                _autoCrossfadeFired = false;
            }
        }

        _dsp?.ResetSoundTouchBuffer();
        PlaybackStateChanged?.Invoke();
    }

    public void Seek(double seconds)
    {
        lock (_deckLock)
        {
            if (_activeDeck == null) return;
            _activeDeck.Seek(seconds);
            if (_activeDeck.TotalSeconds - seconds > CrossfadeSeconds + 0.5)
                _autoCrossfadeFired = false;
        }

        _dsp?.ResetSoundTouchBuffer();
    }

    public void StartFadeOut(double durationSeconds)
    {
        if (!_isPlaying || _dsp == null) return;
        _dsp.StartFadeOut(durationSeconds);
    }

    public void CancelFadeOut() => _dsp?.CancelFadeOut();

    // DSP setters
    public void SetVolume(double volume01)
    {
        _volume = Math.Clamp(volume01, 0.0, 1.0);
        _dsp?.SetVolume(_volume);
    }

    public void SetMuted(bool muted)
    {
        _muted = muted;
        _dsp?.SetMuted(_muted);
    }

    public void SetGainEnabled(bool enabled)
    {
        _gainEnabled = enabled;
        _dsp?.SetGainEnabled(_gainEnabled);
    }

    public void SetGainDb(double db)
    {
        _gainDb = Math.Clamp(db, -18.0, 12.0);
        _dsp?.SetGainDb(_gainDb);
    }

    public void SetModerationActive(bool active)
    {
        _moderationActive = active;
        _dsp?.SetModerationActive(_moderationActive);
    }

    public void SetModerationDuckDb(double db)
    {
        _moderationDuckDb = Math.Clamp(db, -36.0, 0.0);
        _dsp?.SetModerationDuckDb(_moderationDuckDb);
    }

    public void SetPanEnabled(bool enabled)
    {
        _panEnabled = enabled;
        _dsp?.SetPanEnabled(_panEnabled);
    }

    public void SetPan(double pan)
    {
        _pan = Math.Clamp(pan, -1.0, 1.0);
        _dsp?.SetPan(_pan);
    }

    public void SetTempoEnabled(bool enabled)
    {
        _tempoEnabled = enabled;
        _dsp?.SetTempoEnabled(_tempoEnabled);
    }

    public void SetTempo(double tempo, bool pitchLock)
    {
        _tempo = Math.Clamp(tempo, 0.5, 2.0);
        _pitchLock = pitchLock;
        _dsp?.SetTempo(_tempo, _pitchLock);
    }

    public void SetEqEnabled(bool enabled)
    {
        _eqEnabled = enabled;
        _dsp?.SetEqEnabled(_eqEnabled);
    }

    public void SetEqBand(int band, double db)
    {
        if (band < 0 || band >= 5) return;
        _eqGains[band] = Math.Clamp(db, -12.0, 12.0);
        _dsp?.SetEqBand(band, _eqGains[band]);
    }

    public (float Left, float Right) GetPeakLevels()
        => _dsp?.ConsumePeakLevels() ?? (0f, 0f);

    private void ApplyAllDspParameters_Locked()
    {
        if (_dsp == null) return;
        _dsp.SetVolume(_volume);
        _dsp.SetMuted(_muted);
        _dsp.SetGainEnabled(_gainEnabled);
        _dsp.SetGainDb(_gainDb);
        _dsp.SetModerationActive(_moderationActive);
        _dsp.SetModerationDuckDb(_moderationDuckDb);
        _dsp.SetPanEnabled(_panEnabled);
        _dsp.SetPan(_pan);
        _dsp.SetTempoEnabled(_tempoEnabled);
        _dsp.SetTempo(_tempo, _pitchLock);
        _dsp.SetEqEnabled(_eqEnabled);
        for (int i = 0; i < 5; i++)
            _dsp.SetEqBand(i, _eqGains[i]);
    }

    private void OnDspFadeOutCompleted()
    {
        _isPlaying = false;
        _dsp?.CancelFadeOut();
        FadeOutFinished?.Invoke();
        PlaybackStateChanged?.Invoke();
    }

    private void RetireOutgoingDeck(PlaybackDeck deck)
    {
        bool shouldDispose = false;
        lock (_deckLock)
        {
            if (ReferenceEquals(_outgoingDeck, deck))
            {
                _outgoingDeck = null;
                shouldDispose = true;
            }
        }

        if (shouldDispose)
        {
            Task.Run(deck.Dispose);
        }
    }

    private void HandleActiveDeckEnded(PlaybackDeck deck)
    {
        bool stillActive;
        lock (_deckLock)
        {
            stillActive = ReferenceEquals(_activeDeck, deck);
        }

        if (!stillActive) return;

        // If auto-crossfade was not already triggered, notify UI to advance track
        _isPlaying = false;
        Task.Run(() =>
        {
            TrackEnded?.Invoke();
            PlaybackStateChanged?.Invoke();
        });
    }

    private void TeardownOutput_Locked()
    {
        if (_dsp != null)
            _dsp.FadeOutCompleted -= OnDspFadeOutCompleted;

        try
        {
            _wasapiOut?.Stop();
        }
        catch { }

        _wasapiOut?.Dispose();
        _wasapiOut = null;
        _dsp = null;
        _channelRouter = null;
        _mixer = null;
    }

    public void Dispose()
    {
        _isPlaying = false;
        lock (_outputLock)
        {
            TeardownOutput_Locked();
        }

        lock (_deckLock)
        {
            _activeDeck?.Dispose();
            _activeDeck = null;
            _outgoingDeck?.Dispose();
            _outgoingDeck = null;
        }
    }
}
