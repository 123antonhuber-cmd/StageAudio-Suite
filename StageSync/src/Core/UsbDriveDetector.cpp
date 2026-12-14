#include "UsbDriveDetector.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace stagesync
{

namespace
{

juce::String computeRelativeFolderFromDriveRoot(const juce::File& folder)
{
    const juce::String full = folder.getFullPathName().replaceCharacter('/', '\\');
    if (full.length() >= 2 && full[1] == ':')
    {
        return full.substring(2).trimCharactersAtStart("\\");
    }
    return folder.getFileName();
}

juce::File getDriveRootForPath(const juce::File& folder)
{
    const juce::String full = folder.getFullPathName().replaceCharacter('/', '\\');
    if (full.length() >= 2 && full[1] == ':')
        return juce::File(full.substring(0, 2) + "\\");
    return {};
}

bool writeJsonFile(const juce::File& file, const juce::DynamicObject& obj)
{
    const juce::String text = juce::JSON::toString(juce::var(const_cast<juce::DynamicObject*>(&obj)), false);
    return file.replaceWithText(text);
}

} // namespace

juce::String UsbDriveDetector::readTargetGuidFromFolder(const juce::File& folder)
{
    if (!folder.isDirectory())
        return {};

    const auto marker = folder.getChildFile(kTargetMarkerFileName);
    if (!marker.existsAsFile())
        return {};

    const auto parsed = juce::JSON::parse(marker.loadFileAsString());
    if (const auto* obj = parsed.getDynamicObject())
        return obj->getProperty("targetId").toString().trim();

    return {};
}

bool UsbDriveDetector::initializeUsbTargetFolder(const juce::File& chosenFolder,
                                                 juce::String& ioTargetGuid,
                                                 juce::String& outRelativeFolder,
                                                 juce::String& outError)
{
    if (chosenFolder == juce::File())
    {
        outError = utf8("Kein Zielordner angegeben.");
        return false;
    }

    if (!chosenFolder.isDirectory() && !chosenFolder.createDirectory())
    {
        outError = utf8("USB-Backup-Ordner konnte nicht erstellt werden: ") + chosenFolder.getFullPathName();
        return false;
    }

    const juce::String existingGuid = readTargetGuidFromFolder(chosenFolder);
    if (existingGuid.isNotEmpty())
    {
        ioTargetGuid = existingGuid;
    }
    else
    {
        if (ioTargetGuid.trim().isEmpty())
            ioTargetGuid = juce::Uuid().toDashedString();

        juce::DynamicObject::Ptr markerObj = new juce::DynamicObject();
        markerObj->setProperty("targetId", ioTargetGuid);
        markerObj->setProperty("label", "StageSync USB-Backup");
        markerObj->setProperty("createdIso", juce::Time::getCurrentTime().toISO8601(true));

        if (!writeJsonFile(chosenFolder.getChildFile(kTargetMarkerFileName), *markerObj))
        {
            outError = utf8("Marker-Datei konnte nicht geschrieben werden in: ") + chosenFolder.getFullPathName();
            return false;
        }
    }

    outRelativeFolder = computeRelativeFolderFromDriveRoot(chosenFolder);

    // Best-effort locator file at drive root for O(1) resolution even on nested paths
    const juce::File driveRoot = getDriveRootForPath(chosenFolder);
    if (driveRoot.isDirectory() && outRelativeFolder.isNotEmpty())
    {
        juce::DynamicObject::Ptr locObj = new juce::DynamicObject();
        locObj->setProperty("targetId", ioTargetGuid);
        locObj->setProperty("relativeFolder", outRelativeFolder);
        writeJsonFile(driveRoot.getChildFile(kDriveLocatorFileName), *locObj);
    }

    return true;
}

juce::File UsbDriveDetector::resolveUsbTargetFolder(const TargetConfig& usbCfg)
{
    const juce::String wantGuid = usbCfg.usbVolumeGuid.trim();
    const juce::String relFolder = usbCfg.usbRelativeFolder.trim();

    if (usbCfg.primaryPath.trim().isNotEmpty())
    {
        const juce::File direct(usbCfg.primaryPath);
        if (direct.isDirectory())
        {
            if (wantGuid.isEmpty())
                return direct;
            if (readTargetGuidFromFolder(direct) == wantGuid)
                return direct;
        }
    }

    if (wantGuid.isEmpty())
        return {};

    const DWORD driveMask = ::GetLogicalDrives();
    for (int i = 2; i < 26; ++i) // C: .. Z:
    {
        if ((driveMask & (1u << i)) == 0)
            continue;

        const wchar_t rootW[4] = { static_cast<wchar_t>(L'A' + i), L':', L'\\', L'\0' };
        const UINT driveType = ::GetDriveTypeW(rootW);
        if (driveType == DRIVE_NO_ROOT_DIR || driveType == DRIVE_CDROM)
            continue;

        const juce::File driveRoot { juce::String(rootW) };

        if (relFolder.isNotEmpty())
        {
            const juce::File candidate = driveRoot.getChildFile(relFolder);
            if (readTargetGuidFromFolder(candidate) == wantGuid)
                return candidate;
        }

        const juce::File locator = driveRoot.getChildFile(kDriveLocatorFileName);
        if (locator.existsAsFile())
        {
            const auto parsed = juce::JSON::parse(locator.loadFileAsString());
            if (const auto* obj = parsed.getDynamicObject())
            {
                if (obj->getProperty("targetId").toString().trim() == wantGuid)
                {
                    const juce::String locRel = obj->getProperty("relativeFolder").toString().trim();
                    if (locRel.isNotEmpty())
                    {
                        const juce::File candidate = driveRoot.getChildFile(locRel);
                        if (readTargetGuidFromFolder(candidate) == wantGuid)
                            return candidate;
                    }
                }
            }
        }
    }

    return {};
}

} // namespace stagesync
