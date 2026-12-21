using System.Collections.Concurrent;
using NAudio.Wave;
using WaveDeck.Audio;

namespace WaveDeck.Services;

public sealed class WaveformData
{
    public float[] MinPeaks { get; init; } = [];
    public float[] MaxPeaks { get; init; } = [];
    public double DurationSeconds { get; init; }
}

public sealed class WaveformService
{
    private const int TargetBins = 4096;
    private readonly ConcurrentDictionary<string, WaveformData> _cache = new(StringComparer.OrdinalIgnoreCase);

    public Task<WaveformData> ExtractAsync(string filePath, CancellationToken ct = default)
    {
        if (_cache.TryGetValue(filePath, out var cached))
            return Task.FromResult(cached);

        return Task.Run(() =>
        {
            var data = ExtractSync(filePath, ct);
            if (!ct.IsCancellationRequested && data.MaxPeaks.Length > 0)
            {
                if (_cache.Count > 80)
                    _cache.Clear();
                _cache[filePath] = data;
            }
            return data;
        }, ct);
    }

    private static WaveformData ExtractSync(string filePath, CancellationToken ct)
    {
        using var stream = AudioDecoderFactory.OpenWaveStream(filePath);
        double totalSeconds = stream.TotalTime.TotalSeconds;
        var provider = stream.ToSampleProvider();
        int channels = Math.Max(1, provider.WaveFormat.Channels);
        int sampleRate = Math.Max(8000, provider.WaveFormat.SampleRate);

        long estimatedTotalFrames = totalSeconds > 0
            ? (long)(totalSeconds * sampleRate)
            : Math.Max(TargetBins, stream.Length / Math.Max(1, stream.WaveFormat.BlockAlign));

        int framesPerBin = (int)Math.Max(1, estimatedTotalFrames / TargetBins);

        var mins = new List<float>(TargetBins + 128);
        var maxs = new List<float>(TargetBins + 128);

        float[] readBuf = new float[channels * 4096];
        float curMin = 0f;
        float curMax = 0f;
        int framesInBin = 0;
        long totalFramesRead = 0;

        while (!ct.IsCancellationRequested)
        {
            int samplesRead = provider.Read(readBuf, 0, readBuf.Length);
            if (samplesRead <= 0) break;

            int framesRead = samplesRead / channels;
            totalFramesRead += framesRead;

            for (int f = 0; f < framesRead; f++)
            {
                float mono = 0f;
                int baseIdx = f * channels;
                for (int c = 0; c < channels; c++)
                    mono += readBuf[baseIdx + c];
                mono /= channels;

                if (mono < curMin) curMin = mono;
                if (mono > curMax) curMax = mono;

                framesInBin++;
                if (framesInBin >= framesPerBin)
                {
                    mins.Add(curMin);
                    maxs.Add(curMax);
                    curMin = 0f;
                    curMax = 0f;
                    framesInBin = 0;
                }
            }
        }

        if (framesInBin > 0)
        {
            mins.Add(curMin);
            maxs.Add(curMax);
        }

        // Normalize softly only if track is very quiet? No, keep true dynamic representation
        // so visual loudness matches Gain/audio!
        double finalDuration = totalSeconds > 0 ? totalSeconds : (double)totalFramesRead / sampleRate;

        return new WaveformData
        {
            MinPeaks = [.. mins],
            MaxPeaks = [.. maxs],
            DurationSeconds = finalDuration
        };
    }
}
