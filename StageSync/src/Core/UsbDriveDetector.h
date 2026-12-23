#pragma once

#include "SyncTypes.h"

namespace stagesync
{

class UsbDriveDetector
{
public:
    static constexpr const char* kTargetMarkerFileName  = ".stagesync_target.json";
    static constexpr const char* kDriveLocatorFileName  = ".stagesync_usb_locator.json";

    static bool initializeUsbTargetFolder(const juce::File& chosenFolder,
                                          juce::String& ioTargetGuid,
                                          juce::String& outRelativeFolder,
                                          juce::String& outError);

    static juce::File resolveUsbTargetFolder(const TargetConfig& usbCfg);

    static juce::File discoverOrResolveUsbTargetFolder(const TargetConfig& usbCfg);

    static juce::String readTargetGuidFromFolder(const juce::File& folder);
};

} // namespace stagesync
