namespace WaveDeck.Models;

public sealed class AudioDeviceInfo
{
    public string Id { get; init; } = string.Empty;
    public string FriendlyName { get; init; } = string.Empty;
    public int Channels { get; init; } = 2;
    public int SampleRate { get; init; } = 48000;
    public bool IsDefault { get; init; }

    public string DisplayName => IsDefault
        ? $"★ {FriendlyName} ({Channels} Ch)"
        : $"{FriendlyName} ({Channels} Ch)";

    public override string ToString() => DisplayName;
}

public sealed class ChannelRoutingOption
{
    public string Key { get; init; } = "ST_0_1";
    public string DisplayName { get; init; } = "Kanal 1 + 2 (Stereo)";
    public int LeftTargetChannel { get; init; } = 0;
    public int RightTargetChannel { get; init; } = 1;
    public bool IsMonoSum { get; init; }

    public override string ToString() => DisplayName;

    public static List<ChannelRoutingOption> BuildForChannelCount(int channelCount)
    {
        int ch = Math.Max(1, channelCount);
        var list = new List<ChannelRoutingOption>();

        if (ch >= 2)
        {
            // Stereo pairs: 1+2, 3+4, 5+6, 7+8...
            for (int i = 0; i + 1 < ch; i += 2)
            {
                list.Add(new ChannelRoutingOption
                {
                    Key = $"ST_{i}_{i + 1}",
                    DisplayName = $"Kanal {i + 1} + {i + 2} (Stereo)",
                    LeftTargetChannel = i,
                    RightTargetChannel = i + 1,
                    IsMonoSum = false
                });
            }

            // Swapped stereo pair for Ch 1/2
            list.Add(new ChannelRoutingOption
            {
                Key = "ST_1_0",
                DisplayName = "Kanal 2 + 1 (Stereo vertauscht)",
                LeftTargetChannel = 1,
                RightTargetChannel = 0,
                IsMonoSum = false
            });

            // Mono sum to every single channel
            for (int i = 0; i < ch; i++)
            {
                list.Add(new ChannelRoutingOption
                {
                    Key = $"MONO_{i}",
                    DisplayName = $"Kanal {i + 1} (Mono L+R)",
                    LeftTargetChannel = i,
                    RightTargetChannel = i,
                    IsMonoSum = true
                });
            }
        }
        else
        {
            list.Add(new ChannelRoutingOption
            {
                Key = "MONO_0",
                DisplayName = "Kanal 1 (Mono)",
                LeftTargetChannel = 0,
                RightTargetChannel = 0,
                IsMonoSum = true
            });
        }

        return list;
    }
}
