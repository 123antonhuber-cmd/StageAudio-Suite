#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <memory>

namespace wavedeck
{

class WaveDeckAudioEngine : public juce::AudioIODeviceCallback
{
public:
    WaveDeckAudioEngine();
    ~WaveDeckAudioEngine() override;

    juce::String initialiseAudio(int numOutputs = 2);
    juce::AudioDeviceManager& getDeviceManager() noexcept { return deviceManager_; }

    bool loadTrack(const juce::File& file, bool autoPlay, double startSeconds = 0.0, double fadeInSeconds = 0.0);
    bool crossfadeToTrack(const juce::File& file, double startSeconds, double fadeSeconds);

    void play();
    void playWithFadeIn(double fadeInSeconds);
    void pause();
    void stop(double cueSeconds = 0.0);
    void seek(double seconds);

    void startFadeOut(double durationSeconds);
    void cancelFadeOut();

    void setVolume(double volume01) noexcept { volume_.store(juce::jlimit(0.0, 1.0, volume01)); }
    double getVolume() const noexcept { return volume_.load(); }
    void setMuted(bool muted) noexcept { muted_.store(muted); }
    bool isMuted() const noexcept { return muted_.load(); }
    void setModerationActive(bool active) noexcept { moderationActive_.store(active); }
    bool isModerationActive() const noexcept { return moderationActive_.load(); }
    void setModerationDuckDb(double db) noexcept { moderationDuckDb_.store(juce::jlimit(-36.0, 0.0, db)); }
    double getModerationDuckDb() const noexcept { return moderationDuckDb_.load(); }

    void setCrossfadeEnabled(bool enabled) noexcept { crossfadeEnabled_.store(enabled); }
    bool isCrossfadeEnabled() const noexcept { return crossfadeEnabled_.load(); }
    void setCrossfadeSeconds(double secs) noexcept { crossfadeSeconds_.store(juce::jlimit(0.5, 15.0, secs)); }
    double getCrossfadeSeconds() const noexcept { return crossfadeSeconds_.load(); }

    bool isPlaying() const noexcept { return isPlaying_.load(); }
    bool isFadingOut() const noexcept { return masterFadingOut_.load(); }
    bool isFadingIn() const noexcept;
    bool isCrossfading() const noexcept;

    double getPositionSeconds() const noexcept;
    double getDurationSeconds() const noexcept;
    double getFileDurationSeconds(const juce::File& file);
    juce::String getCurrentFilePath() const;

    std::pair<float, float> getPeakLevels() noexcept;
    bool consumeTrackEndedFlag() noexcept { return trackEndedFlag_.exchange(false); }
    bool consumeAutoCrossfadeFlag() noexcept { return autoCrossfadeFlag_.exchange(false); }
    bool consumeFadeOutFinishedFlag() noexcept { return fadeOutFinishedFlag_.exchange(false); }

    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                          int numInputChannels,
                                          float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

private:
    struct Deck
    {
        juce::String filePath;
        std::unique_ptr<juce::AudioFormatReaderSource> readerSource;
        std::unique_ptr<juce::ResamplingAudioSource> resampler;
        double fileSampleRate = 48000.0;
        double totalSeconds = 0.0;
        int64_t totalLengthSamples = 0;

        bool fadingIn = false;
        bool fadingOut = false;
        int64_t fadeElapsedFrames = 0;
        int64_t fadeTotalFrames = 1;
        float gain = 1.0f;
        bool ended = false;
    };

    std::unique_ptr<Deck> createDeck(const juce::File& file, double startSeconds);
    void readDeckStereo(Deck& deck, juce::AudioBuffer<float>& dest, int numSamples);

    juce::AudioFormatManager formatManager_;
    juce::AudioDeviceManager deviceManager_;

    juce::CriticalSection lock_;
    std::unique_ptr<Deck> activeDeck_;
    std::unique_ptr<Deck> outgoingDeck_;
    juce::AudioBuffer<float> mixA_;
    juce::AudioBuffer<float> mixB_;

    double sampleRate_ = 48000.0;
    std::atomic<bool> isPlaying_{ false };
    std::atomic<bool> autoCrossfadeFired_{ false };

    std::atomic<bool> masterFadingOut_{ false };
    int64_t masterFadeElapsed_ = 0;
    int64_t masterFadeTotal_ = 1;

    std::atomic<double> volume_{ 0.85 };
    std::atomic<bool> muted_{ false };
    std::atomic<bool> moderationActive_{ false };
    std::atomic<double> moderationDuckDb_{ -14.0 };
    std::atomic<bool> crossfadeEnabled_{ true };
    std::atomic<double> crossfadeSeconds_{ 4.0 };

    std::atomic<float> peakL_{ 0.0f };
    std::atomic<float> peakR_{ 0.0f };
    std::atomic<bool> trackEndedFlag_{ false };
    std::atomic<bool> autoCrossfadeFlag_{ false };
    std::atomic<bool> fadeOutFinishedFlag_{ false };
};

} // namespace wavedeck
