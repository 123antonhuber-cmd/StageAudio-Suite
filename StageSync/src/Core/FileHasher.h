#pragma once

#include <juce_core/juce_core.h>
#include <atomic>

namespace stagesync
{

class FileHasher
{
public:
    static juce::String computeSha256Hex(const juce::File& file,
                                         std::atomic<bool>* cancelFlag = nullptr);

    static bool filesMatchQuick(const juce::File& a, const juce::File& b) noexcept;

    static bool copyFileAtomicPreservingTime(const juce::File& src,
                                             const juce::File& dst,
                                             juce::String& outError);

    static bool createHardLinkOrCopy(const juce::File& existingTargetFile,
                                     const juce::File& newLinkFile,
                                     bool& outWasHardlinked,
                                     juce::String& outError);

    static juce::StringArray detectRunningCloudClients();
};

} // namespace stagesync
