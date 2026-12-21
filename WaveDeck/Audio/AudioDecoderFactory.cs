using System.IO;
using NAudio.Vorbis;
using NAudio.Wave;
using NAudio.Wave.SampleProviders;

namespace WaveDeck.Audio;

public static class AudioDecoderFactory
{
    public static WaveStream OpenWaveStream(string filePath)
    {
        if (!File.Exists(filePath))
            throw new FileNotFoundException("Audiodatei nicht gefunden.", filePath);

        var ext = Path.GetExtension(filePath).ToLowerInvariant();

        if (ext == ".ogg")
        {
            return new VorbisWaveReader(filePath);
        }

        // For FLAC, M4A, AAC, WMA prefer Windows MediaFoundationReader first (native Win10/11 codecs),
        // with AudioFileReader fallback.
        if (ext is ".flac" or ".m4a" or ".aac" or ".wma")
        {
            try
            {
                return new MediaFoundationReader(filePath);
            }
            catch
            {
                return new AudioFileReader(filePath);
            }
        }

        // For MP3, WAV, AIFF use AudioFileReader first, with MediaFoundationReader fallback.
        try
        {
            return new AudioFileReader(filePath);
        }
        catch
        {
            return new MediaFoundationReader(filePath);
        }
    }

    public static ISampleProvider EnsureStereoAtSampleRate(WaveStream stream, int targetSampleRate)
    {
        ISampleProvider provider = stream.ToSampleProvider();

        // Ensure 2 channels (stereo)
        if (provider.WaveFormat.Channels == 1)
        {
            provider = new MonoToStereoSampleProvider(provider);
        }
        else if (provider.WaveFormat.Channels > 2)
        {
            provider = new DownmixToStereoProvider(provider);
        }

        // Resample to target output sample rate if needed
        if (provider.WaveFormat.SampleRate != targetSampleRate)
        {
            provider = new WdlResamplingSampleProvider(provider, targetSampleRate);
        }

        return provider;
    }

    private sealed class DownmixToStereoProvider : ISampleProvider
    {
        private readonly ISampleProvider _source;
        private readonly int _srcChannels;
        private float[] _buffer = [];

        public WaveFormat WaveFormat { get; }

        public DownmixToStereoProvider(ISampleProvider source)
        {
            _source = source;
            _srcChannels = source.WaveFormat.Channels;
            WaveFormat = WaveFormat.CreateIeeeFloatWaveFormat(source.WaveFormat.SampleRate, 2);
        }

        public int Read(float[] buffer, int offset, int count)
        {
            int frames = count / 2;
            int needed = frames * _srcChannels;
            if (_buffer.Length < needed)
                _buffer = new float[needed];

            int read = _source.Read(_buffer, 0, needed);
            int readFrames = read / _srcChannels;

            for (int f = 0; f < readFrames; f++)
            {
                int srcIdx = f * _srcChannels;
                buffer[offset + f * 2] = _buffer[srcIdx];
                buffer[offset + f * 2 + 1] = _buffer[srcIdx + 1];
            }

            return readFrames * 2;
        }
    }
}
