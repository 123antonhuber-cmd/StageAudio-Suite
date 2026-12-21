using NAudio.Dsp;
using NAudio.Wave;
using SoundTouch;

namespace WaveDeck.Audio;

/// <summary>
/// Real-time studio DSP pipeline:
/// Tempo/Speed (SoundTouch with optional Pitch-Lock) -> Pre-Gain (dB) -> 5-Band EQ -> Constant-Power Pan -> Fade-Out Envelope -> Master Volume/Mute -> Stereo VU Meter.
/// </summary>
public sealed class DspChainProvider : ISampleProvider
{
    public static readonly float[] EqFrequencies = [60f, 230f, 910f, 3600f, 14000f];
    public static readonly string[] EqLabels = ["60 Hz", "230 Hz", "910 Hz", "3.6 kHz", "14 kHz"];

    private readonly ISampleProvider _source;
    private readonly int _sampleRate;
    private readonly SoundTouchProcessor _soundTouch;
    private readonly object _stLock = new();
    private readonly object _eqLock = new();

    private readonly BiQuadFilter[] _filtersL = new BiQuadFilter[5];
    private readonly BiQuadFilter[] _filtersR = new BiQuadFilter[5];
    private readonly float[] _eqGainsDb = new float[5];

    private float[] _stInBuffer = new float[4096];

    // Target parameters
    private volatile bool _gainEnabled = true;
    private volatile float _targetGainLinear = 1.0f;
    private volatile bool _moderationActive;
    private volatile float _moderationDuckLinear = 0.1995f; // -14 dB default
    private volatile float _targetVolume = 0.85f;
    private volatile bool _panEnabled = true;
    private volatile float _targetPan = 0.0f; // -1..+1
    private volatile bool _isMuted;
    private volatile bool _eqEnabled = true;
    private volatile bool _tempoEnabled = false;
    private volatile float _tempo = 1.0f;
    private volatile bool _pitchLock = true;
    private volatile bool _stParamsDirty = true;

    // Smoothed runtime state
    private float _currentGainLinear = 1.0f;
    private float _currentModerationLinear = 1.0f;
    private float _currentVolume = 0.85f;
    private float _currentPan = 0.0f;

    // Fade-out state
    private readonly object _fadeLock = new();
    private bool _isFadingOut;
    private long _fadeElapsedSamples;
    private long _fadeTotalSamples;
    private float _fadeCurrentMultiplier = 1.0f;

    // Metering (read by UI timer)
    private volatile float _peakLeft;
    private volatile float _peakRight;

    public WaveFormat WaveFormat { get; }

    public event Action? FadeOutCompleted;

    public bool IsFadingOut
    {
        get { lock (_fadeLock) return _isFadingOut; }
    }

    public float FadeOutProgress
    {
        get
        {
            lock (_fadeLock)
            {
                if (!_isFadingOut || _fadeTotalSamples <= 0) return 0f;
                return Math.Clamp((float)_fadeElapsedSamples / _fadeTotalSamples, 0f, 1f);
            }
        }
    }

    public DspChainProvider(ISampleProvider stereoSource)
    {
        if (stereoSource.WaveFormat.Channels != 2)
            throw new ArgumentException("DspChainProvider expects 2-channel stereo float input.", nameof(stereoSource));

        _source = stereoSource;
        _sampleRate = stereoSource.WaveFormat.SampleRate;
        WaveFormat = stereoSource.WaveFormat;

        _soundTouch = new SoundTouchProcessor
        {
            SampleRate = _sampleRate,
            Channels = 2
        };

        RebuildAllEqFilters();
    }

    public void SetGainEnabled(bool enabled) => _gainEnabled = enabled;

    public void SetGainDb(double db)
    {
        double clamped = Math.Clamp(db, -24.0, 18.0);
        _targetGainLinear = (float)Math.Pow(10.0, clamped / 20.0);
    }

    public void SetModerationActive(bool active) => _moderationActive = active;

    public void SetModerationDuckDb(double db)
    {
        double clamped = Math.Clamp(db, -36.0, 0.0);
        _moderationDuckLinear = (float)Math.Pow(10.0, clamped / 20.0);
    }

    public void SetVolume(double volume01)
    {
        _targetVolume = (float)Math.Clamp(volume01, 0.0, 1.0);
    }

    public void SetMuted(bool muted) => _isMuted = muted;

    public void SetPanEnabled(bool enabled) => _panEnabled = enabled;

    public void SetPan(double panMinus1To1)
    {
        _targetPan = (float)Math.Clamp(panMinus1To1, -1.0, 1.0);
    }

    public void SetTempoEnabled(bool enabled)
    {
        if (_tempoEnabled != enabled)
        {
            _tempoEnabled = enabled;
            _stParamsDirty = true;
            if (!enabled)
                ResetSoundTouchBuffer();
        }
    }

    public void SetTempo(double tempo, bool pitchLock)
    {
        float clamped = (float)Math.Clamp(tempo, 0.5, 2.0);
        _tempo = clamped;
        _pitchLock = pitchLock;
        _stParamsDirty = true;
    }

    public void SetEqEnabled(bool enabled) => _eqEnabled = enabled;

    public void SetEqBand(int bandIndex, double dbGain)
    {
        if (bandIndex < 0 || bandIndex >= 5) return;
        float clamped = (float)Math.Clamp(dbGain, -12.0, 12.0);
        lock (_eqLock)
        {
            _eqGainsDb[bandIndex] = clamped;
            BuildEqBand(bandIndex, clamped);
        }
    }

    public void ResetSoundTouchBuffer()
    {
        lock (_stLock)
        {
            _soundTouch.Clear();
        }
    }

    public void StartFadeOut(double durationSeconds)
    {
        double dur = Math.Clamp(durationSeconds, 0.2, 30.0);
        lock (_fadeLock)
        {
            _isFadingOut = true;
            _fadeTotalSamples = Math.Max(1, (long)(dur * _sampleRate));
            _fadeElapsedSamples = 0;
            _fadeCurrentMultiplier = 1.0f;
        }
    }

    public void CancelFadeOut()
    {
        lock (_fadeLock)
        {
            _isFadingOut = false;
            _fadeElapsedSamples = 0;
            _fadeTotalSamples = 0;
            _fadeCurrentMultiplier = 1.0f;
        }
    }

    public (float Left, float Right) ConsumePeakLevels()
    {
        float l = _peakLeft;
        float r = _peakRight;
        _peakLeft = 0f;
        _peakRight = 0f;
        return (l, r);
    }

    private void RebuildAllEqFilters()
    {
        lock (_eqLock)
        {
            for (int i = 0; i < 5; i++)
                BuildEqBand(i, _eqGainsDb[i]);
        }
    }

    private void BuildEqBand(int i, float dbGain)
    {
        float freq = EqFrequencies[i];
        if (i == 0)
        {
            _filtersL[i] = BiQuadFilter.LowShelf(_sampleRate, freq, 0.8f, dbGain);
            _filtersR[i] = BiQuadFilter.LowShelf(_sampleRate, freq, 0.8f, dbGain);
        }
        else if (i == 4)
        {
            _filtersL[i] = BiQuadFilter.HighShelf(_sampleRate, freq, 0.8f, dbGain);
            _filtersR[i] = BiQuadFilter.HighShelf(_sampleRate, freq, 0.8f, dbGain);
        }
        else
        {
            _filtersL[i] = BiQuadFilter.PeakingEQ(_sampleRate, freq, 1.0f, dbGain);
            _filtersR[i] = BiQuadFilter.PeakingEQ(_sampleRate, freq, 1.0f, dbGain);
        }
    }

    public int Read(float[] buffer, int offset, int count)
    {
        int framesRequested = count / 2;
        int samplesRead;

        // Stage 1: Tempo / Speed (SoundTouch) or direct passthrough when disabled or at 1.00x
        float tempo = _tempo;
        if (!_tempoEnabled || Math.Abs(tempo - 1.0f) < 0.005f)
        {
            samplesRead = _source.Read(buffer, offset, count);
        }
        else
        {
            samplesRead = ReadWithSoundTouch(buffer, offset, framesRequested, tempo, _pitchLock) * 2;
        }

        if (samplesRead <= 0)
            return 0;

        int framesRead = samplesRead / 2;

        // Snapshot targets
        float targetGain = _gainEnabled ? _targetGainLinear : 1.0f;
        float targetMod = _moderationActive ? _moderationDuckLinear : 1.0f;
        float targetVol = _isMuted ? 0f : _targetVolume;
        float targetPan = _panEnabled ? _targetPan : 0.0f;
        bool eqOn = _eqEnabled;

        // Smooth coefficients (~15ms for sliders, ~180ms broadcast glide for Moderation ducking)
        const float smoothCoeff = 0.0025f;
        const float modSmoothCoeff = 0.00035f;

        bool fadeFinishedNow = false;
        float localPeakL = 0f;
        float localPeakR = 0f;

        for (int f = 0; f < framesRead; f++)
        {
            int idx = offset + f * 2;
            float l = buffer[idx];
            float r = buffer[idx + 1];
            if (!float.IsFinite(l)) l = 0f;
            if (!float.IsFinite(r)) r = 0f;

            // Smooth parameters per sample
            _currentGainLinear += (targetGain - _currentGainLinear) * smoothCoeff;
            _currentModerationLinear += (targetMod - _currentModerationLinear) * modSmoothCoeff;
            _currentVolume += (targetVol - _currentVolume) * smoothCoeff;
            _currentPan += (targetPan - _currentPan) * smoothCoeff;

            // Stage 2: Pre-Gain + Moderation Ducking
            float gainTotal = _currentGainLinear * _currentModerationLinear;
            l *= gainTotal;
            r *= gainTotal;

            // Stage 3: 5-Band EQ
            if (eqOn)
            {
                lock (_eqLock)
                {
                    for (int b = 0; b < 5; b++)
                    {
                        if (Math.Abs(_eqGainsDb[b]) > 0.05f)
                        {
                            l = _filtersL[b].Transform(l);
                            r = _filtersR[b].Transform(r);
                            if (!float.IsFinite(l) || !float.IsFinite(r))
                            {
                                BuildEqBand(b, _eqGainsDb[b]);
                                l = 0f;
                                r = 0f;
                            }
                        }
                    }
                }
            }

            // Stage 4: Constant-Power Pan (-1 = full Left, 0 = Center, +1 = full Right)
            // Using balance law so center = 1.0 on both L and R, panning attenuates opposite channel cleanly
            float pan = _currentPan;
            float panGainL = pan > 0f ? MathF.Cos(pan * MathF.PI * 0.5f) : 1.0f;
            float panGainR = pan < 0f ? MathF.Cos(-pan * MathF.PI * 0.5f) : 1.0f;
            l *= panGainL;
            r *= panGainR;

            // Stage 5: Fade-Out Envelope
            float fadeMult = 1.0f;
            if (_isFadingOut)
            {
                lock (_fadeLock)
                {
                    if (_isFadingOut)
                    {
                        _fadeElapsedSamples++;
                        double progress = Math.Clamp((double)_fadeElapsedSamples / _fadeTotalSamples, 0.0, 1.0);
                        // Smooth cosine S-curve fade-out
                        _fadeCurrentMultiplier = (float)(0.5 * (1.0 + Math.Cos(progress * Math.PI)));
                        fadeMult = _fadeCurrentMultiplier;

                        if (_fadeElapsedSamples >= _fadeTotalSamples)
                        {
                            _isFadingOut = false;
                            _fadeCurrentMultiplier = 0f;
                            fadeMult = 0f;
                            fadeFinishedNow = true;
                        }
                    }
                }
            }

            // Stage 6: Master Volume & Soft Limiter
            float outScale = _currentVolume * fadeMult;
            l = SoftClip(l * outScale);
            r = SoftClip(r * outScale);

            buffer[idx] = l;
            buffer[idx + 1] = r;

            float absL = MathF.Abs(l);
            float absR = MathF.Abs(r);
            if (absL > localPeakL) localPeakL = absL;
            if (absR > localPeakR) localPeakR = absR;
        }

        if (localPeakL > _peakLeft) _peakLeft = localPeakL;
        if (localPeakR > _peakRight) _peakRight = localPeakR;

        if (fadeFinishedNow)
        {
            Task.Run(() => FadeOutCompleted?.Invoke());
        }

        return samplesRead;
    }

    private int ReadWithSoundTouch(float[] buffer, int offset, int framesRequested, float tempo, bool pitchLock)
    {
        lock (_stLock)
        {
            if (_stParamsDirty)
            {
                if (pitchLock)
                {
                    _soundTouch.Tempo = tempo;
                    _soundTouch.Rate = 1.0;
                }
                else
                {
                    _soundTouch.Tempo = 1.0;
                    _soundTouch.Rate = tempo;
                }
                _stParamsDirty = false;
            }

            int framesFilled = 0;
            int guard = 0;

            while (framesFilled < framesRequested && guard++ < 16)
            {
                int available = _soundTouch.ReceiveSamples(
                    buffer.AsSpan(offset + framesFilled * 2, (framesRequested - framesFilled) * 2),
                    framesRequested - framesFilled);

                framesFilled += available;
                if (framesFilled >= framesRequested)
                    break;

                int feedSamples = Math.Min(_stInBuffer.Length, Math.Max(1024, (framesRequested - framesFilled) * 4));
                feedSamples -= feedSamples % 2;

                int srcRead = _source.Read(_stInBuffer, 0, feedSamples);
                if (srcRead <= 0)
                    break;

                _soundTouch.PutSamples(_stInBuffer.AsSpan(0, srcRead), srcRead / 2);
            }

            // Pad remainder with silence so WASAPI stream stays continuous
            if (framesFilled < framesRequested)
            {
                Array.Clear(buffer, offset + framesFilled * 2, (framesRequested - framesFilled) * 2);
                framesFilled = framesRequested;
            }

            return framesFilled;
        }
    }

    private static float SoftClip(float sample)
    {
        if (!float.IsFinite(sample))
            return 0f;
        if (sample > 0.98f)
            return 0.98f + 0.02f * MathF.Tanh((sample - 0.98f) / 0.02f);
        if (sample < -0.98f)
            return -0.98f + 0.02f * MathF.Tanh((sample + 0.98f) / 0.02f);
        return sample;
    }
}
