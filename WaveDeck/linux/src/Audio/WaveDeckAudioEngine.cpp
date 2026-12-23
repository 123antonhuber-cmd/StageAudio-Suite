#include "Audio/WaveDeckAudioEngine.h"

namespace wavedeck
{

WaveDeckAudioEngine::WaveDeckAudioEngine()
{
    formatManager_.registerBasicFormats();
    mixA_.setSize(2, 2048);
    mixB_.setSize(2, 2048);
}

WaveDeckAudioEngine::~WaveDeckAudioEngine()
{
    deviceManager_.removeAudioCallback(this);
    deviceManager_.closeAudioDevice();
}

juce::String WaveDeckAudioEngine::initialiseAudio(int numOutputs)
{
    const auto err = deviceManager_.initialiseWithDefaultDevices(0, numOutputs);
    deviceManager_.addAudioCallback(this);
    return err;
}

std::unique_ptr<WaveDeckAudioEngine::Deck> WaveDeckAudioEngine::createDeck(const juce::File& file, double startSeconds)
{
    auto* reader = formatManager_.createReaderFor(file);
    if (reader == nullptr)
        return nullptr;

    auto deck = std::make_unique<Deck>();
    deck->filePath = file.getFullPathName();
    deck->fileSampleRate = reader->sampleRate > 0 ? reader->sampleRate : 48000.0;
    deck->totalLengthSamples = reader->lengthInSamples;
    deck->totalSeconds = static_cast<double>(reader->lengthInSamples) / deck->fileSampleRate;

    deck->readerSource = std::make_unique<juce::AudioFormatReaderSource>(reader, true);
    if (startSeconds > 0.01 && deck->totalSeconds > 0.1)
    {
        const double clamped = juce::jlimit(0.0, juce::jmax(0.0, deck->totalSeconds - 0.05), startSeconds);
        deck->readerSource->setNextReadPosition(static_cast<juce::int64>(clamped * deck->fileSampleRate));
    }

    deck->resampler = std::make_unique<juce::ResamplingAudioSource>(deck->readerSource.get(), false, 2);
    deck->resampler->setResamplingRatio(deck->fileSampleRate / sampleRate_);
    deck->resampler->prepareToPlay(512, sampleRate_);
    return deck;
}

bool WaveDeckAudioEngine::loadTrack(const juce::File& file, bool autoPlay, double startSeconds, double fadeInSeconds)
{
    auto newDeck = createDeck(file, startSeconds);
    if (newDeck == nullptr)
        return false;

    if (fadeInSeconds > 0.05)
    {
        newDeck->fadingIn = true;
        newDeck->fadingOut = false;
        newDeck->fadeElapsedFrames = 0;
        newDeck->fadeTotalFrames = juce::jmax<int64_t>(1, static_cast<int64_t>(fadeInSeconds * sampleRate_));
        newDeck->gain = 0.0f;
    }

    {
        const juce::ScopedLock sl(lock_);
        outgoingDeck_.reset();
        activeDeck_ = std::move(newDeck);
        masterFadingOut_.store(false);
        autoCrossfadeFired_.store(false);
        isPlaying_.store(autoPlay);
    }
    return true;
}

bool WaveDeckAudioEngine::crossfadeToTrack(const juce::File& file, double startSeconds, double fadeSeconds)
{
    const double dur = juce::jlimit(0.3, 15.0, fadeSeconds);
    auto incoming = createDeck(file, startSeconds);
    if (incoming == nullptr)
        return false;

    const juce::ScopedLock sl(lock_);
    outgoingDeck_ = std::move(activeDeck_);
    if (outgoingDeck_ != nullptr)
    {
        outgoingDeck_->fadingOut = true;
        outgoingDeck_->fadingIn = false;
        outgoingDeck_->fadeElapsedFrames = 0;
        outgoingDeck_->fadeTotalFrames = juce::jmax<int64_t>(1, static_cast<int64_t>(dur * sampleRate_));

        incoming->fadingIn = true;
        incoming->fadingOut = false;
        incoming->fadeElapsedFrames = 0;
        incoming->fadeTotalFrames = juce::jmax<int64_t>(1, static_cast<int64_t>(dur * sampleRate_));
        incoming->gain = 0.0f;
    }

    activeDeck_ = std::move(incoming);
    masterFadingOut_.store(false);
    autoCrossfadeFired_.store(false);
    isPlaying_.store(true);
    return true;
}

void WaveDeckAudioEngine::play()
{
    const juce::ScopedLock sl(lock_);
    if (activeDeck_ == nullptr) return;
    masterFadingOut_.store(false);
    isPlaying_.store(true);
}

void WaveDeckAudioEngine::playWithFadeIn(double fadeInSeconds)
{
    const double dur = juce::jlimit(0.2, 20.0, fadeInSeconds);
    const juce::ScopedLock sl(lock_);
    if (activeDeck_ == nullptr) return;
    activeDeck_->fadingIn = true;
    activeDeck_->fadingOut = false;
    activeDeck_->fadeElapsedFrames = 0;
    activeDeck_->fadeTotalFrames = juce::jmax<int64_t>(1, static_cast<int64_t>(dur * sampleRate_));
    activeDeck_->gain = 0.0f;
    masterFadingOut_.store(false);
    isPlaying_.store(true);
}

void WaveDeckAudioEngine::pause()
{
    masterFadingOut_.store(false);
    isPlaying_.store(false);
}

void WaveDeckAudioEngine::stop(double cueSeconds)
{
    const juce::ScopedLock sl(lock_);
    masterFadingOut_.store(false);
    isPlaying_.store(false);
    outgoingDeck_.reset();
    if (activeDeck_ != nullptr)
    {
        const double clamped = juce::jlimit(0.0, juce::jmax(0.0, activeDeck_->totalSeconds - 0.05), cueSeconds);
        activeDeck_->readerSource->setNextReadPosition(static_cast<juce::int64>(clamped * activeDeck_->fileSampleRate));
        activeDeck_->resampler->flushBuffers();
        activeDeck_->ended = false;
        activeDeck_->fadingIn = false;
        activeDeck_->fadingOut = false;
        activeDeck_->gain = 1.0f;
    }
    autoCrossfadeFired_.store(false);
}

void WaveDeckAudioEngine::seek(double seconds)
{
    const juce::ScopedLock sl(lock_);
    if (activeDeck_ == nullptr) return;
    const double clamped = juce::jlimit(0.0, juce::jmax(0.0, activeDeck_->totalSeconds - 0.05), seconds);
    activeDeck_->readerSource->setNextReadPosition(static_cast<juce::int64>(clamped * activeDeck_->fileSampleRate));
    activeDeck_->resampler->flushBuffers();
    activeDeck_->ended = false;
    if (activeDeck_->totalSeconds - clamped > crossfadeSeconds_.load() + 0.5)
        autoCrossfadeFired_.store(false);
}

void WaveDeckAudioEngine::startFadeOut(double durationSeconds)
{
    if (!isPlaying_.load()) return;
    const juce::ScopedLock sl(lock_);
    masterFadeElapsed_ = 0;
    masterFadeTotal_ = juce::jmax<int64_t>(1, static_cast<int64_t>(juce::jlimit(0.2, 20.0, durationSeconds) * sampleRate_));
    masterFadingOut_.store(true);
}

void WaveDeckAudioEngine::cancelFadeOut()
{
    masterFadingOut_.store(false);
}

bool WaveDeckAudioEngine::isFadingIn() const noexcept
{
    const juce::ScopedLock sl(lock_);
    return activeDeck_ != nullptr && activeDeck_->fadingIn;
}

bool WaveDeckAudioEngine::isCrossfading() const noexcept
{
    const juce::ScopedLock sl(lock_);
    return outgoingDeck_ != nullptr;
}

double WaveDeckAudioEngine::getPositionSeconds() const noexcept
{
    const juce::ScopedLock sl(lock_);
    if (activeDeck_ == nullptr || activeDeck_->fileSampleRate <= 0.0)
        return 0.0;
    return static_cast<double>(activeDeck_->readerSource->getNextReadPosition()) / activeDeck_->fileSampleRate;
}

double WaveDeckAudioEngine::getDurationSeconds() const noexcept
{
    const juce::ScopedLock sl(lock_);
    return activeDeck_ != nullptr ? activeDeck_->totalSeconds : 0.0;
}

double WaveDeckAudioEngine::getFileDurationSeconds(const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader(formatManager_.createReaderFor(file));
    if (reader == nullptr || reader->sampleRate <= 0.0)
        return 0.0;
    return static_cast<double>(reader->lengthInSamples) / reader->sampleRate;
}

juce::String WaveDeckAudioEngine::getCurrentFilePath() const
{
    const juce::ScopedLock sl(lock_);
    return activeDeck_ != nullptr ? activeDeck_->filePath : juce::String();
}

std::pair<float, float> WaveDeckAudioEngine::getPeakLevels() noexcept
{
    return { peakL_.exchange(0.0f), peakR_.exchange(0.0f) };
}

void WaveDeckAudioEngine::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    const juce::ScopedLock sl(lock_);
    sampleRate_ = (device != nullptr && device->getCurrentSampleRate() > 0.0)
        ? device->getCurrentSampleRate()
        : 48000.0;
    const int bufSize = (device != nullptr) ? juce::jmax(512, device->getCurrentBufferSizeSamples()) : 1024;
    mixA_.setSize(2, bufSize, false, false, true);
    mixB_.setSize(2, bufSize, false, false, true);

    if (activeDeck_ != nullptr)
    {
        activeDeck_->resampler->setResamplingRatio(activeDeck_->fileSampleRate / sampleRate_);
        activeDeck_->resampler->prepareToPlay(bufSize, sampleRate_);
    }
    if (outgoingDeck_ != nullptr)
    {
        outgoingDeck_->resampler->setResamplingRatio(outgoingDeck_->fileSampleRate / sampleRate_);
        outgoingDeck_->resampler->prepareToPlay(bufSize, sampleRate_);
    }
}

void WaveDeckAudioEngine::audioDeviceStopped()
{
    peakL_.store(0.0f);
    peakR_.store(0.0f);
}

void WaveDeckAudioEngine::readDeckStereo(Deck& deck, juce::AudioBuffer<float>& dest, int numSamples)
{
    dest.clear(0, numSamples);
    if (deck.ended)
        return;

    juce::AudioSourceChannelInfo info(&dest, 0, numSamples);
    deck.resampler->getNextAudioBlock(info);

    const bool reachedEnd = deck.readerSource->getNextReadPosition() >= deck.totalLengthSamples;
    auto* l = dest.getWritePointer(0);
    auto* r = dest.getWritePointer(1);

    for (int i = 0; i < numSamples; ++i)
    {
        if (deck.fadingIn)
        {
            ++deck.fadeElapsedFrames;
            const double t = juce::jlimit(0.0, 1.0, static_cast<double>(deck.fadeElapsedFrames) / static_cast<double>(deck.fadeTotalFrames));
            deck.gain = static_cast<float>(std::sin(t * juce::MathConstants<double>::halfPi));
            if (deck.fadeElapsedFrames >= deck.fadeTotalFrames)
            {
                deck.fadingIn = false;
                deck.gain = 1.0f;
            }
        }
        else if (deck.fadingOut)
        {
            ++deck.fadeElapsedFrames;
            const double t = juce::jlimit(0.0, 1.0, static_cast<double>(deck.fadeElapsedFrames) / static_cast<double>(deck.fadeTotalFrames));
            deck.gain = static_cast<float>(std::cos(t * juce::MathConstants<double>::halfPi));
            if (deck.fadeElapsedFrames >= deck.fadeTotalFrames)
            {
                deck.fadingOut = false;
                deck.gain = 0.0f;
                deck.ended = true;
            }
        }
        l[i] *= deck.gain;
        r[i] *= deck.gain;
    }

    if (reachedEnd)
        deck.ended = true;
}

void WaveDeckAudioEngine::audioDeviceIOCallbackWithContext(
    const float* const* /*inputChannelData*/,
    int /*numInputChannels*/,
    float* const* outputChannelData,
    int numOutputChannels,
    int numSamples,
    const juce::AudioIODeviceCallbackContext& /*context*/)
{
    for (int ch = 0; ch < numOutputChannels; ++ch)
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear(outputChannelData[ch], numSamples);

    if (!isPlaying_.load() || numOutputChannels <= 0)
        return;

    const juce::ScopedTryLock stl(lock_);
    if (!stl.isLocked())
        return;

    if (mixA_.getNumSamples() < numSamples) mixA_.setSize(2, numSamples, false, false, true);
    if (mixB_.getNumSamples() < numSamples) mixB_.setSize(2, numSamples, false, false, true);
    mixA_.clear(0, numSamples);
    mixB_.clear(0, numSamples);

    if (outgoingDeck_ != nullptr)
    {
        readDeckStereo(*outgoingDeck_, mixB_, numSamples);
        if (outgoingDeck_->ended)
            outgoingDeck_.reset();
    }

    if (activeDeck_ != nullptr)
    {
        readDeckStereo(*activeDeck_, mixA_, numSamples);

        const double pos = static_cast<double>(activeDeck_->readerSource->getNextReadPosition()) / activeDeck_->fileSampleRate;
        const double rem = activeDeck_->totalSeconds - pos;
        if (crossfadeEnabled_.load() && !autoCrossfadeFired_.load() &&
            activeDeck_->totalSeconds > crossfadeSeconds_.load() + 1.0 &&
            rem <= crossfadeSeconds_.load())
        {
            autoCrossfadeFired_.store(true);
            autoCrossfadeFlag_.store(true);
        }

        if (activeDeck_->ended && !autoCrossfadeFired_.load())
        {
            isPlaying_.store(false);
            trackEndedFlag_.store(true);
        }
    }

    const float baseGain = muted_.load()
        ? 0.0f
        : static_cast<float>(volume_.load()) *
          (moderationActive_.load() ? juce::Decibels::decibelsToGain(static_cast<float>(moderationDuckDb_.load())) : 1.0f);

    float maxL = 0.0f;
    float maxR = 0.0f;
    for (int i = 0; i < numSamples; ++i)
    {
        float fadeGain = 1.0f;
        if (masterFadingOut_.load())
        {
            ++masterFadeElapsed_;
            const double t = juce::jlimit(0.0, 1.0, static_cast<double>(masterFadeElapsed_) / static_cast<double>(masterFadeTotal_));
            fadeGain = static_cast<float>(std::cos(t * juce::MathConstants<double>::halfPi));
            if (masterFadeElapsed_ >= masterFadeTotal_)
            {
                masterFadingOut_.store(false);
                isPlaying_.store(false);
                fadeOutFinishedFlag_.store(true);
                fadeGain = 0.0f;
            }
        }

        const float g = baseGain * fadeGain;
        const float outL = (mixA_.getSample(0, i) + mixB_.getSample(0, i)) * g;
        const float outR = (mixA_.getSample(1, i) + mixB_.getSample(1, i)) * g;

        if (numOutputChannels >= 1 && outputChannelData[0] != nullptr)
            outputChannelData[0][i] = outL;
        if (numOutputChannels >= 2 && outputChannelData[1] != nullptr)
            outputChannelData[1][i] = outR;

        maxL = juce::jmax(maxL, std::abs(outL));
        maxR = juce::jmax(maxR, std::abs(outR));
    }

    if (maxL > peakL_.load()) peakL_.store(maxL);
    if (maxR > peakR_.load()) peakR_.store(maxR);
}

} // namespace wavedeck
