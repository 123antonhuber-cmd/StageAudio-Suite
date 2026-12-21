using NAudio.Wave;
using WaveDeck.Models;

namespace WaveDeck.Audio;

/// <summary>
/// Maps a 2-channel stereo float stream onto arbitrary output channels of an N-channel audio device.
/// </summary>
public sealed class ChannelRoutingProvider : ISampleProvider
{
    private readonly ISampleProvider _stereoSource;
    private readonly int _outputChannels;
    private volatile ChannelRoutingOption _routing;
    private float[] _stereoBuffer = [];

    public WaveFormat WaveFormat { get; }

    public ChannelRoutingOption Routing
    {
        get => _routing;
        set => _routing = value;
    }

    public ChannelRoutingProvider(ISampleProvider stereoSource, int outputChannels, ChannelRoutingOption initialRouting)
    {
        if (stereoSource.WaveFormat.Channels != 2)
            throw new ArgumentException("Source must be 2-channel stereo.", nameof(stereoSource));

        _stereoSource = stereoSource;
        _outputChannels = Math.Max(1, outputChannels);
        _routing = initialRouting;
        WaveFormat = WaveFormat.CreateIeeeFloatWaveFormat(stereoSource.WaveFormat.SampleRate, _outputChannels);
    }

    public int Read(float[] buffer, int offset, int count)
    {
        int frames = count / _outputChannels;
        int stereoSamplesNeeded = frames * 2;

        if (_stereoBuffer.Length < stereoSamplesNeeded)
            _stereoBuffer = new float[stereoSamplesNeeded];

        int readStereo = _stereoSource.Read(_stereoBuffer, 0, stereoSamplesNeeded);
        int readFrames = readStereo / 2;
        int totalOutSamples = readFrames * _outputChannels;

        Array.Clear(buffer, offset, totalOutSamples);

        var routing = _routing;
        int leftCh = Math.Clamp(routing.LeftTargetChannel, 0, _outputChannels - 1);
        int rightCh = Math.Clamp(routing.RightTargetChannel, 0, _outputChannels - 1);
        bool mono = routing.IsMonoSum || _outputChannels == 1;

        if (mono)
        {
            for (int f = 0; f < readFrames; f++)
            {
                float l = _stereoBuffer[f * 2];
                float r = _stereoBuffer[f * 2 + 1];
                buffer[offset + f * _outputChannels + leftCh] = 0.5f * (l + r);
            }
        }
        else
        {
            for (int f = 0; f < readFrames; f++)
            {
                float l = _stereoBuffer[f * 2];
                float r = _stereoBuffer[f * 2 + 1];
                int baseIdx = offset + f * _outputChannels;
                buffer[baseIdx + leftCh] = l;
                buffer[baseIdx + rightCh] = r;
            }
        }

        return totalOutSamples;
    }
}
