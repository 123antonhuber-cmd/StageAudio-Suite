#include "MidiRemoteController.h"

namespace stage
{

MidiRemoteController::MidiRemoteController(StageEngine& engineRef, SongLibraryManager& libraryRef)
    : engine(engineRef), library(libraryRef)
{
    for (size_t i = 0; i < 16; ++i)
    {
        channelBankValue[i].store(0, std::memory_order_relaxed);
        channelPcBankMsb[i].store(0, std::memory_order_relaxed);
        channelPcBankLsb[i].store(0, std::memory_order_relaxed);
    }
}

MidiRemoteController::~MidiRemoteController()
{
    cancelPendingUpdate();
    const juce::ScopedLock sl(configLock);
    for (auto& entry : openInputs)
        if (entry.device != nullptr)
            entry.device->stop();
    openInputs.clear();
}

std::vector<MidiRemoteController::InputPortOption> MidiRemoteController::getAvailableInputPorts() const
{
    std::vector<InputPortOption> ports;
    ports.push_back({ "",      utf8("Kein MIDI-Input (Aus)") });
    ports.push_back({ "*ALL*", utf8("Alle MIDI-Inputs (Empfohlen)") });

    const auto devices = juce::MidiInput::getAvailableDevices();
    {
        const juce::ScopedLock sl(configLock);
        for (const auto& dev : devices)
        {
            if (dev.identifier.isNotEmpty() && dev.name.isNotEmpty())
                const_cast<std::map<juce::String, juce::String>&>(knownInputPortNames)[dev.identifier] = dev.name;
        }
    }

    for (const auto& dev : devices)
    {
        if (dev.name.startsWith("StagePlayer "))
            continue;
        ports.push_back({ dev.identifier, dev.name });
    }

#if JUCE_MAC
    ports.push_back({ "virtual:remote_in", utf8("Virtuell: StagePlayer Remote In (CoreMIDI)") });
    ports.push_back({ "virtual:song_in",   utf8("Virtuell: StagePlayer Song-Select In (CoreMIDI)") });
#endif

    return ports;
}

void MidiRemoteController::reopenInputDevicesLocked()
{
    for (auto& entry : openInputs)
        if (entry.device != nullptr)
            entry.device->stop();
    openInputs.clear();

    const juce::String transportPortId = config.midiInputPortId;
    const juce::String songPortId = (config.songSelectInputPortId == "*SAME*")
        ? transportPortId
        : config.songSelectInputPortId;

    auto registerPortWithFlags = [this](const juce::String& id, bool isVirtual, const juce::String& virtName,
                                        bool wantTransport, bool wantSongSelect)
    {
        for (auto& existing : openInputs)
        {
            if (existing.identifier == id)
            {
                existing.allowTransport  = existing.allowTransport  || wantTransport;
                existing.allowSongSelect = existing.allowSongSelect || wantSongSelect;
                return;
            }
        }

        std::unique_ptr<juce::MidiInput> dev;
        if (isVirtual)
        {
#if JUCE_MAC
            dev = juce::MidiInput::createNewDevice(virtName, this);
#else
            juce::ignoreUnused(virtName);
#endif
        }
        else
        {
            dev = juce::MidiInput::openDevice(id, this);
        }

        if (dev != nullptr)
        {
            const juce::String devName = dev->getName().isNotEmpty()
                ? dev->getName()
                : (isVirtual ? virtName : id);
            if (!isVirtual && id.isNotEmpty() && devName.isNotEmpty())
                knownInputPortNames[id] = devName;
            dev->start();
            OpenedMidiInput entry;
            entry.identifier = id;
            entry.displayName = devName;
            entry.device = std::move(dev);
            entry.allowTransport = wantTransport;
            entry.allowSongSelect = wantSongSelect;
            openInputs.push_back(std::move(entry));
        }
    };

    auto openSelector = [&](const juce::String& selector, bool wantTransport, bool wantSongSelect)
    {
        if (selector.isEmpty())
            return;

        if (selector == "*ALL*")
        {
            for (const auto& dev : juce::MidiInput::getAvailableDevices())
            {
                if (dev.name.startsWith("StagePlayer "))
                    continue;
                registerPortWithFlags(dev.identifier, false, {}, wantTransport, wantSongSelect);
            }
#if JUCE_MAC
            registerPortWithFlags("virtual:remote_in", true, "StagePlayer Remote In", wantTransport, wantSongSelect);
#endif
        }
#if JUCE_MAC
        else if (selector == "virtual:remote_in")
        {
            registerPortWithFlags("virtual:remote_in", true, "StagePlayer Remote In", wantTransport, wantSongSelect);
        }
        else if (selector == "virtual:song_in")
        {
            registerPortWithFlags("virtual:song_in", true, "StagePlayer Song-Select In", wantTransport, wantSongSelect);
        }
#endif
        else
        {
            registerPortWithFlags(selector, false, {}, wantTransport, wantSongSelect);
        }
    };

    openSelector(transportPortId, true, false);
    openSelector(songPortId, false, true);
}

void MidiRemoteController::applyConfig(const MidiRemoteConfig& newConfig)
{
    const juce::ScopedLock sl(configLock);
    const bool portChanged = (config.midiInputPortId != newConfig.midiInputPortId)
                          || (config.songSelectInputPortId != newConfig.songSelectInputPortId)
                          || openInputs.empty();
    config = newConfig;

    if (portChanged)
        reopenInputDevicesLocked();
}

MidiRemoteConfig MidiRemoteController::getConfig() const
{
    const juce::ScopedLock sl(configLock);
    return config;
}

double MidiRemoteController::getNowMs() const noexcept
{
    const double overrideMs = testClockOverrideMs.load(std::memory_order_acquire);
    return (overrideMs >= 0.0) ? overrideMs : juce::Time::getMillisecondCounterHiRes();
}

double MidiRemoteController::getStopArmedRemainingSeconds() const noexcept
{
    if (!engine.isPlaying())
        return 0.0;

    const double armedUntilMs = stopArmedUntilMsAtom.load(std::memory_order_acquire);
    if (armedUntilMs <= 0.0)
        return 0.0;

    if (engine.getPlaybackStartGeneration() != stopArmedStartGenAtom.load(std::memory_order_acquire))
        return 0.0;

    const double remainingMs = armedUntilMs - getNowMs();
    return (remainingMs > 0.0) ? (remainingMs / 1000.0) : 0.0;
}

double MidiRemoteController::getStartArmedRemainingSeconds() const noexcept
{
    if (engine.isPlaying())
        return 0.0;

    const double armedUntilMs = startArmedUntilMsAtom.load(std::memory_order_acquire);
    if (armedUntilMs <= 0.0)
        return 0.0;

    const double remainingMs = armedUntilMs - getNowMs();
    return (remainingMs > 0.0) ? (remainingMs / 1000.0) : 0.0;
}

void MidiRemoteController::resetStartArmState() noexcept
{
    startArmedUntilMsAtom.store(0.0, std::memory_order_release);
    startDebounceUntilMsAtom.store(0.0, std::memory_order_release);
}

void MidiRemoteController::triggerDoubleStartOnly(const juce::String& sourceLabel)
{
    if (engine.isPlaying() || engine.getCurrentSong() == nullptr)
    {
        startArmedUntilMsAtom.store(0.0, std::memory_order_release);
        return;
    }

    const double nowMs = getNowMs();
    const double debounceUntilMs = startDebounceUntilMsAtom.load(std::memory_order_acquire);
    if (nowMs < debounceUntilMs)
        return;

    const double armedUntilMs = startArmedUntilMsAtom.load(std::memory_order_acquire);
    if (armedUntilMs > 0.0 && nowMs <= armedUntilMs)
    {
        startArmedUntilMsAtom.store(0.0, std::memory_order_release);
        stopArmedUntilMsAtom.store(0.0, std::memory_order_release);
        stopArmedStartGenAtom.store(0, std::memory_order_release);
        startDebounceUntilMsAtom.store(nowMs + kTriggerDebounceMs, std::memory_order_release);
        triggerDebounceUntilMsAtom.store(nowMs + kTriggerDebounceMs, std::memory_order_release);
        engine.startPlayback(sourceLabel + utf8(" [2× bestätigt]"));
        appendInputLogEntry(sourceLabel, "Start", utf8("Wiedergabe gestartet (bestätigt)"), true, false);
    }
    else
    {
        startArmedUntilMsAtom.store(nowMs + kStartDoubleTriggerWindowMs, std::memory_order_release);
        startDebounceUntilMsAtom.store(nowMs + kTriggerDebounceMs, std::memory_order_release);
        appendInputLogEntry(sourceLabel, "Start", utf8("Start-Bestätigung (5s) angefordert"), true, false);
    }
}

void MidiRemoteController::resetStopArmState() noexcept
{
    resetStartArmState();
    stopArmedUntilMsAtom.store(0.0, std::memory_order_release);
    stopArmedStartGenAtom.store(0, std::memory_order_release);
    stopArmSourceAtom.store(StopArmSource::Midi, std::memory_order_release);
    triggerDebounceUntilMsAtom.store(0.0, std::memory_order_release);
    havarieDebounceUntilMsAtom.store(0.0, std::memory_order_release);
}

void MidiRemoteController::triggerDoubleStopToggle(StopArmSource source, const juce::String& sourceLabel)
{
    const double nowMs = getNowMs();
    const double debounceUntilMs = triggerDebounceUntilMsAtom.load(std::memory_order_acquire);
    if (nowMs < debounceUntilMs)
        return;

    if (!engine.isPlaying())
    {
        startArmedUntilMsAtom.store(0.0, std::memory_order_release);
        stopArmedUntilMsAtom.store(0.0, std::memory_order_release);
        stopArmedStartGenAtom.store(0, std::memory_order_release);
        stopArmSourceAtom.store(source, std::memory_order_release);
        engine.startPlayback(sourceLabel);
        if (engine.isPlaying())
            triggerDebounceUntilMsAtom.store(nowMs + kTriggerDebounceMs, std::memory_order_release);
        appendInputLogEntry(sourceLabel, "Start/Stopp", utf8("Wiedergabe gestartet (Toggle)"), true, false);
        return;
    }

    const uint64_t curStartGen = engine.getPlaybackStartGeneration();
    const double armedUntilMs  = stopArmedUntilMsAtom.load(std::memory_order_acquire);
    const uint64_t armedGen    = stopArmedStartGenAtom.load(std::memory_order_acquire);

    if (armedUntilMs > 0.0 && armedGen == curStartGen && nowMs <= armedUntilMs)
    {
        stopArmedUntilMsAtom.store(0.0, std::memory_order_release);
        stopArmedStartGenAtom.store(0, std::memory_order_release);
        stopArmSourceAtom.store(source, std::memory_order_release);
        triggerDebounceUntilMsAtom.store(nowMs + kTriggerDebounceMs, std::memory_order_release);
        engine.stopPlayback(sourceLabel + utf8(" [2× bestätigt]"));
        appendInputLogEntry(sourceLabel, "Start/Stopp", utf8("Wiedergabe gestoppt (2. Trigger)"), true, false);
    }
    else
    {
        stopArmSourceAtom.store(source, std::memory_order_release);
        stopArmedStartGenAtom.store(curStartGen, std::memory_order_release);
        stopArmedUntilMsAtom.store(nowMs + kStopDoubleTriggerWindowMs, std::memory_order_release);
        triggerDebounceUntilMsAtom.store(nowMs + kTriggerDebounceMs, std::memory_order_release);
        appendInputLogEntry(sourceLabel, "Start/Stopp", utf8("Stopp-Fenster (5s) scharfgeschaltet"), true, false);
    }
}

void MidiRemoteController::triggerDoubleStopOnly(StopArmSource source, const juce::String& sourceLabel)
{
    if (!engine.isPlaying())
    {
        stopArmedUntilMsAtom.store(0.0, std::memory_order_release);
        stopArmedStartGenAtom.store(0, std::memory_order_release);
        engine.stopPlayback(sourceLabel);
        return;
    }

    const double nowMs = getNowMs();
    const double debounceUntilMs = triggerDebounceUntilMsAtom.load(std::memory_order_acquire);
    if (nowMs < debounceUntilMs)
        return;

    const uint64_t curStartGen = engine.getPlaybackStartGeneration();
    const double armedUntilMs  = stopArmedUntilMsAtom.load(std::memory_order_acquire);
    const uint64_t armedGen    = stopArmedStartGenAtom.load(std::memory_order_acquire);

    if (armedUntilMs > 0.0 && armedGen == curStartGen && nowMs <= armedUntilMs)
    {
        stopArmedUntilMsAtom.store(0.0, std::memory_order_release);
        stopArmedStartGenAtom.store(0, std::memory_order_release);
        stopArmSourceAtom.store(source, std::memory_order_release);
        triggerDebounceUntilMsAtom.store(nowMs + kTriggerDebounceMs, std::memory_order_release);
        engine.stopPlayback(sourceLabel + utf8(" [2× bestätigt]"));
        appendInputLogEntry(sourceLabel, "Stopp", utf8("Wiedergabe gestoppt (bestätigt)"), true, false);
    }
    else
    {
        stopArmSourceAtom.store(source, std::memory_order_release);
        stopArmedStartGenAtom.store(curStartGen, std::memory_order_release);
        stopArmedUntilMsAtom.store(nowMs + kStopDoubleTriggerWindowMs, std::memory_order_release);
        triggerDebounceUntilMsAtom.store(nowMs + kTriggerDebounceMs, std::memory_order_release);
        appendInputLogEntry(sourceLabel, "Stopp", utf8("Stopp-Bestätigung (5s) angefordert"), true, false);
    }
}

void MidiRemoteController::armMidiLearn(MidiLearnTarget target)
{
    armedTargetAtom.store(target, std::memory_order_release);
}

void MidiRemoteController::cancelMidiLearn() noexcept
{
    armedTargetAtom.store(MidiLearnTarget::None, std::memory_order_release);
}

juce::String MidiRemoteController::getLastReceivedDescription() const
{
    const uint32_t packed = lastReceivedPackedAtom.load(std::memory_order_relaxed);
    if (packed == 0)
        return utf8("Kein Signal");
    return MidiOutputDispatcher::formatPackedMessage(packed);
}

void MidiRemoteController::setDryRunMonitorMode(bool enabled) noexcept
{
    dryRunMonitorAtom.store(enabled, std::memory_order_release);
}

std::vector<MidiRemoteController::MidiInLogEntry> MidiRemoteController::getRecentInputLog() const
{
    const juce::ScopedLock sl(inputLogLock);
    return inputLogEntries;
}

void MidiRemoteController::clearInputLog()
{
    const juce::ScopedLock sl(inputLogLock);
    inputLogEntries.clear();
}

int MidiRemoteController::getOpenInputCount() const
{
    const juce::ScopedLock sl(configLock);
    return static_cast<int>(openInputs.size());
}

juce::StringArray MidiRemoteController::getOpenInputNames() const
{
    const juce::ScopedLock sl(configLock);
    juce::StringArray names;
    for (const auto& entry : openInputs)
    {
        juce::String label = entry.displayName.isNotEmpty() ? entry.displayName : entry.identifier;
        juce::String roles;
        if (entry.allowTransport && entry.allowSongSelect)
            roles = "Transport + Song";
        else if (entry.allowTransport)
            roles = "Transport";
        else if (entry.allowSongSelect)
            roles = "Song";

        if (roles.isNotEmpty())
            label += " [" + roles + "]";
        names.add(label);
    }
    return names;
}

void MidiRemoteController::rescanAndReopenInputs()
{
    const juce::ScopedLock sl(configLock);
    reopenInputDevicesLocked();
}

MidiRemoteController::InputWatchdogReport MidiRemoteController::checkAndReconnectInputs()
{
    return checkAndReconnectInputsWithAvailable(juce::MidiInput::getAvailableDevices(), true);
}

MidiRemoteController::InputWatchdogReport MidiRemoteController::checkAndReconnectInputsWithAvailable(
    const juce::Array<juce::MidiDeviceInfo>& availableDevices,
    bool allowHardwareOpen)
{
    InputWatchdogReport report;

    std::map<juce::String, juce::String> availNamesById;
    for (const auto& dev : availableDevices)
    {
        if (dev.identifier.isNotEmpty() && !dev.name.startsWith("StagePlayer "))
            availNamesById[dev.identifier] = dev.name;
    }

    const juce::ScopedLock sl(configLock);

    for (const auto& [id, name] : availNamesById)
    {
        if (name.isNotEmpty())
            knownInputPortNames[id] = name;
    }

    for (auto it = openInputs.begin(); it != openInputs.end();)
    {
        const bool isVirtual = it->identifier.startsWith("virtual:");
        if (!isVirtual && availNamesById.find(it->identifier) == availNamesById.end())
        {
            if (it->device != nullptr)
                it->device->stop();

            juce::String label = it->displayName.isNotEmpty() ? it->displayName : it->identifier;
            if (const auto kn = knownInputPortNames.find(it->identifier); kn != knownInputPortNames.end() && kn->second.isNotEmpty())
                label = kn->second;
            report.disconnectedPortNames.addIfNotAlreadyThere(label);
            it = openInputs.erase(it);
        }
        else
        {
            ++it;
        }
    }

    const juce::String transportPortId = config.midiInputPortId;
    const juce::String songPortId = (config.songSelectInputPortId == "*SAME*")
        ? transportPortId
        : config.songSelectInputPortId;

    auto ensureSelector = [&](const juce::String& selector, bool wantTransport, bool wantSongSelect)
    {
        if (selector.isEmpty() || selector.startsWith("virtual:"))
            return;

        if (selector == "*ALL*")
        {
            for (const auto& [devId, devName] : availNamesById)
            {
                bool found = false;
                for (auto& existing : openInputs)
                {
                    if (existing.identifier == devId)
                    {
                        existing.allowTransport  = existing.allowTransport  || wantTransport;
                        existing.allowSongSelect = existing.allowSongSelect || wantSongSelect;
                        found = true;
                        break;
                    }
                }
                if (!found && allowHardwareOpen)
                {
                    if (auto dev = juce::MidiInput::openDevice(devId, this))
                    {
                        const juce::String actualName = dev->getName().isNotEmpty() ? dev->getName() : devName;
                        if (actualName.isNotEmpty())
                            knownInputPortNames[devId] = actualName;
                        dev->start();
                        OpenedMidiInput entry;
                        entry.identifier = devId;
                        entry.displayName = actualName;
                        entry.device = std::move(dev);
                        entry.allowTransport = wantTransport;
                        entry.allowSongSelect = wantSongSelect;
                        openInputs.push_back(std::move(entry));
                        report.reconnectedPortNames.addIfNotAlreadyThere(actualName.isNotEmpty() ? actualName : devId);
                    }
                }
            }
            return;
        }

        for (auto& existing : openInputs)
        {
            if (existing.identifier == selector)
            {
                existing.allowTransport  = existing.allowTransport  || wantTransport;
                existing.allowSongSelect = existing.allowSongSelect || wantSongSelect;
                return;
            }
        }

        const auto availIt = availNamesById.find(selector);
        if (availIt != availNamesById.end() && allowHardwareOpen)
        {
            if (auto dev = juce::MidiInput::openDevice(selector, this))
            {
                const juce::String actualName = dev->getName().isNotEmpty() ? dev->getName() : availIt->second;
                if (actualName.isNotEmpty())
                    knownInputPortNames[selector] = actualName;
                dev->start();
                OpenedMidiInput entry;
                entry.identifier = selector;
                entry.displayName = actualName;
                entry.device = std::move(dev);
                entry.allowTransport = wantTransport;
                entry.allowSongSelect = wantSongSelect;
                openInputs.push_back(std::move(entry));
                report.reconnectedPortNames.addIfNotAlreadyThere(actualName.isNotEmpty() ? actualName : selector);
                return;
            }
        }

        report.anyConfiguredPortMissing = true;
        juce::String label = selector;
        if (const auto kn = knownInputPortNames.find(selector); kn != knownInputPortNames.end() && kn->second.isNotEmpty())
            label = kn->second;
        report.missingPortLabels.addIfNotAlreadyThere(label);
    };

    ensureSelector(transportPortId, true, false);
    ensureSelector(songPortId, false, true);

    return report;
}

void MidiRemoteController::appendInputLogEntry(const juce::String& portName,
                                               const juce::String& rawMessageText,
                                               const juce::String& resolvedActionText,
                                               bool matchedAction,
                                               bool dryRunBlocked)
{
    {
        const juce::ScopedLock sl(inputLogLock);
        MidiInLogEntry entry;
        entry.timestampMs = juce::Time::currentTimeMillis();
        entry.portName = portName;
        entry.rawMessageText = rawMessageText;
        entry.resolvedActionText = resolvedActionText;
        entry.matchedAction = matchedAction;
        entry.dryRunBlocked = dryRunBlocked;

        inputLogEntries.push_back(std::move(entry));
        if (inputLogEntries.size() > kMaxInputLogEntries)
            inputLogEntries.erase(inputLogEntries.begin(),
                                  inputLogEntries.begin() + static_cast<std::ptrdiff_t>(inputLogEntries.size() - kMaxInputLogEntries));
    }

    if (matchedAction && onMatchedMidiAction)
        onMatchedMidiAction(portName, rawMessageText, resolvedActionText, dryRunBlocked);
}

void MidiRemoteController::handleIncomingMidiMessage(juce::MidiInput* source,
                                                     const juce::MidiMessage& message)
{
    bool allowTransport = true;
    bool allowSongSelect = true;
    juce::String portName = source != nullptr ? source->getName() : utf8("MIDI-In");
    {
        const juce::ScopedLock sl(configLock);
        for (const auto& entry : openInputs)
        {
            if (entry.device.get() == source)
            {
                allowTransport = entry.allowTransport;
                allowSongSelect = entry.allowSongSelect;
                if (entry.displayName.isNotEmpty())
                    portName = entry.displayName;
                break;
            }
        }
    }
    processIncomingMidiInternal(message, allowTransport, allowSongSelect, portName);
}

void MidiRemoteController::processIncomingMidi(const juce::MidiMessage& msg,
                                               bool allowTransport,
                                               bool allowSongSelect)
{
    processIncomingMidiInternal(msg, allowTransport, allowSongSelect, utf8("Manuell / Test"));
}

void MidiRemoteController::processIncomingMidiInternal(const juce::MidiMessage& msg,
                                                       bool allowTransport,
                                                       bool allowSongSelect,
                                                       const juce::String& sourcePortName)
{
    if (!allowTransport && !allowSongSelect)
        return;

    const int rawSize = msg.getRawDataSize();
    if (rawSize < 1 || rawSize > 3 || msg.isMetaEvent() || msg.isSysEx())
        return;

    const uint8_t* raw = msg.getRawData();
    // Echtzeit-Systemnachrichten (Clock 0xF8, Active Sensing 0xFE) ignorieren
    if (raw[0] >= 0xF8)
        return;

    const uint32_t packed = (static_cast<uint32_t>(rawSize) << 24)
                          | (static_cast<uint32_t>(raw[0]) << 16)
                          | (static_cast<uint32_t>(rawSize > 1 ? raw[1] : 0) << 8)
                          | static_cast<uint32_t>(rawSize > 2 ? raw[2] : 0);
    lastReceivedPackedAtom.store(packed, std::memory_order_relaxed);
    activityPulseAtom.store(1.0f, std::memory_order_relaxed);

    const bool dryRun = dryRunMonitorAtom.load(std::memory_order_acquire);
    const juce::String rawMsgText = MidiOutputDispatcher::formatPackedMessage(packed);

    MidiRemoteConfig cfgSnapshot;
    {
        const juce::ScopedLock sl(configLock);
        cfgSnapshot = config;
    }

    const int chIdx = juce::jlimit(0, 15, msg.getChannel() - 1);

    // Bank-Select CCs aktualisieren (nur wenn Song-Auswahl auf diesem Port erlaubt ist)
    if (allowSongSelect && msg.isController())
    {
        const int ccNum = msg.getControllerNumber();
        const int ccVal = msg.getControllerValue();

        if (ccNum == 0)
            channelPcBankMsb[static_cast<size_t>(chIdx)].store(ccVal, std::memory_order_relaxed);
        if (ccNum == 32)
            channelPcBankLsb[static_cast<size_t>(chIdx)].store(ccVal, std::memory_order_relaxed);

        const bool isStandardBankCc = (ccNum == 0 || ccNum == 32);
        const bool isConfiguredBankCc = (ccNum == cfgSnapshot.bankSelectCcNumber && cfgSnapshot.songSelectMode != GlobalSongSelectMode::Off);
        const bool isBankForPcMode = (isStandardBankCc && (cfgSnapshot.songSelectMode == GlobalSongSelectMode::ProgramChangeWithBank
                                                           || armedTargetAtom.load(std::memory_order_acquire) == MidiLearnTarget::CurrentSongTrigger));

        if (isConfiguredBankCc)
            channelBankValue[static_cast<size_t>(chIdx)].store(ccVal, std::memory_order_relaxed);

        const MidiLearnTarget curLearn = armedTargetAtom.load(std::memory_order_acquire);
        const bool learningTransportTarget =
            !dryRun
            && curLearn != MidiLearnTarget::None
            && curLearn != MidiLearnTarget::CurrentSongTrigger
            && (curLearn == MidiLearnTarget::StartStopToggle2 ? (allowTransport || allowSongSelect) : allowTransport);

        const bool matchesConfiguredTrigger =
            (allowTransport && (cfgSnapshot.toggleTrigger.matchesMessage(msg, ccVal)
                             || cfgSnapshot.havarieMuteTrigger.matchesMessage(msg, ccVal)
                             || cfgSnapshot.nextSongTrigger.matchesMessage(msg, ccVal)
                             || cfgSnapshot.prevSongTrigger.matchesMessage(msg, ccVal)))
            || ((allowTransport || allowSongSelect) && cfgSnapshot.toggleTrigger2.matchesMessage(msg, ccVal));

        if (isConfiguredBankCc || isBankForPcMode)
        {
            if (!matchesConfiguredTrigger && !learningTransportTarget)
            {
                appendInputLogEntry(sourcePortName, rawMsgText, utf8("Bank-Select aktualisiert"), false, false);
                return;
            }
        }
    }

    const int activeBank = channelBankValue[static_cast<size_t>(chIdx)].load(std::memory_order_relaxed);

    // 1. Prüfen, ob MIDI-Learn scharfgeschaltet ist (im Dry-Run-Bühnentest deaktiviert)
    const MidiLearnTarget learnTarget = armedTargetAtom.load(std::memory_order_acquire);
    if (!dryRun && learnTarget != MidiLearnTarget::None)
    {
        bool learnMatchesPort = false;
        if (learnTarget == MidiLearnTarget::CurrentSongTrigger)
            learnMatchesPort = allowSongSelect;
        else if (learnTarget == MidiLearnTarget::StartStopToggle2)
            learnMatchesPort = (allowTransport || allowSongSelect);
        else
            learnMatchesPort = allowTransport;

        if (!learnMatchesPort)
            return;

        if (msg.isNoteOff())
            return;

        const bool isStartStopLearn = (learnTarget == MidiLearnTarget::StartStopToggle
                                    || learnTarget == MidiLearnTarget::StartStopToggle2);
        if (cfgSnapshot.startStopCcOnly && isStartStopLearn && !msg.isController())
        {
            appendInputLogEntry(sourcePortName, rawMsgText,
                                utf8("MIDI-Learn ignoriert (Start/Stopp: nur CC erlaubt)"), false, false);
            return;
        }

        MidiTriggerBinding captured;
        captured.channel = msg.getChannel();

        if (msg.isNoteOn())
        {
            captured.type = MidiTriggerType::NoteOn;
            captured.number = msg.getNoteNumber();
            captured.exactValue = -1;
            captured.bankValue = (learnTarget == MidiLearnTarget::CurrentSongTrigger && activeBank > 0) ? activeBank : -1;
        }
        else if (msg.isController())
        {
            captured.type = MidiTriggerType::ControlChange;
            captured.number = msg.getControllerNumber();
            captured.exactValue = msg.getControllerValue();
            captured.bankValue = (learnTarget == MidiLearnTarget::CurrentSongTrigger && activeBank > 0) ? activeBank : -1;
        }
        else if (msg.isProgramChange())
        {
            captured.type = MidiTriggerType::ProgramChange;
            captured.number = msg.getProgramChangeNumber();
            captured.exactValue = -1;
            const int pcBank = (channelPcBankMsb[static_cast<size_t>(chIdx)].load(std::memory_order_relaxed) << 7)
                             | channelPcBankLsb[static_cast<size_t>(chIdx)].load(std::memory_order_relaxed);
            captured.bankValue = (learnTarget == MidiLearnTarget::CurrentSongTrigger && pcBank > 0) ? pcBank : -1;
        }

        if (captured.isValid())
        {
            armedTargetAtom.store(MidiLearnTarget::None, std::memory_order_release);

            {
                const juce::ScopedLock sl(configLock);
                switch (learnTarget)
                {
                    case MidiLearnTarget::StartStopToggle:   config.toggleTrigger = captured; break;
                    case MidiLearnTarget::StartStopToggle2:  config.toggleTrigger2 = captured; break;
                    case MidiLearnTarget::HavarieMuteToggle: config.havarieMuteTrigger = captured; break;
                    case MidiLearnTarget::NextSong:          config.nextSongTrigger = captured; break;
                    case MidiLearnTarget::PrevSong:          config.prevSongTrigger = captured; break;
                    default: break;
                }
            }

            {
                const juce::ScopedLock pl(pendingActionLock);
                hasLearnedResult = true;
                learnedTarget = learnTarget;
                learnedBinding = captured;
            }
            appendInputLogEntry(sourcePortName, rawMsgText, utf8("MIDI-Learn gespeichert: ") + captured.toDisplayString(), true, false);
            triggerAsyncUpdate();
        }
        return;
    }

    // 2. Kombinierter Start/Stopp-Trigger (Slot 1: Transport-Port, Slot 2: Transport- & Song-Select-Port)
    // - Im Stopp: 1x Trigger startet sofort.
    // - Im Lauf:  1. Trigger schaltet 5-Sekunden-Stopp-Fenster scharf;
    //             erst ein 2. Trigger innerhalb von 5 Sekunden stoppt den Song.
    // - Prellschutz (250 ms) filtert Drum-Pad-Bounces nach Start, 1. Stopp-Trigger und Stopp.
    const bool toggle1CcAllowed = !cfgSnapshot.startStopCcOnly
        || (cfgSnapshot.toggleTrigger.type == MidiTriggerType::ControlChange && msg.isController());
    const bool toggle2CcAllowed = !cfgSnapshot.startStopCcOnly
        || (cfgSnapshot.toggleTrigger2.type == MidiTriggerType::ControlChange && msg.isController());

    const bool matchedToggle1 = allowTransport
        && toggle1CcAllowed
        && cfgSnapshot.toggleTrigger.isValid()
        && cfgSnapshot.toggleTrigger.matchesMessage(msg, activeBank);
    const bool matchedToggle2 = (allowTransport || allowSongSelect)
        && toggle2CcAllowed
        && cfgSnapshot.toggleTrigger2.isValid()
        && cfgSnapshot.toggleTrigger2.matchesMessage(msg, activeBank);

    if (matchedToggle1 || matchedToggle2)
    {
        const juce::String slotLabel = matchedToggle1
            ? utf8("Start/Stopp-Trigger 1")
            : utf8("Start/Stopp-Trigger 2");

        if (dryRun)
        {
            const juce::String actText = engine.isPlaying()
                ? (slotLabel + utf8(" -> Stopp-Fenster / Stopp"))
                : (slotLabel + utf8(" -> Wiedergabe STARTEN"));
            appendInputLogEntry(sourcePortName, rawMsgText, actText, true, true);
            return;
        }

        const double nowMs = getNowMs();
        const double debounceUntilMs = triggerDebounceUntilMsAtom.load(std::memory_order_acquire);

        if (nowMs >= debounceUntilMs)
        {
            const juce::String midiSource = "MIDI (" + sourcePortName + utf8(" • ") + rawMsgText + ")";
            if (!engine.isPlaying())
            {
                startArmedUntilMsAtom.store(0.0, std::memory_order_release);
                stopArmedUntilMsAtom.store(0.0, std::memory_order_release);
                stopArmedStartGenAtom.store(0, std::memory_order_release);
                engine.startPlayback(midiSource);
                if (engine.isPlaying())
                    triggerDebounceUntilMsAtom.store(nowMs + kTriggerDebounceMs, std::memory_order_release);
                appendInputLogEntry(sourcePortName, rawMsgText, utf8("Wiedergabe gestartet (Toggle)"), true, false);
            }
            else
            {
                const uint64_t curStartGen = engine.getPlaybackStartGeneration();
                const double armedUntilMs  = stopArmedUntilMsAtom.load(std::memory_order_acquire);
                const uint64_t armedGen    = stopArmedStartGenAtom.load(std::memory_order_acquire);

                if (armedUntilMs > 0.0 && armedGen == curStartGen && nowMs <= armedUntilMs)
                {
                    // 2. Trigger innerhalb von 5 Sekunden -> Song vorzeitig stoppen
                    stopArmedUntilMsAtom.store(0.0, std::memory_order_release);
                    stopArmedStartGenAtom.store(0, std::memory_order_release);
                    triggerDebounceUntilMsAtom.store(nowMs + kTriggerDebounceMs, std::memory_order_release);
                    engine.stopPlayback(midiSource + utf8(" [2× bestätigt]"));
                    appendInputLogEntry(sourcePortName, rawMsgText, utf8("Wiedergabe gestoppt (2. Trigger)"), true, false);
                }
                else
                {
                    // 1. Trigger im Lauf -> 5-Sekunden-Stopp-Fenster scharfschalten
                    stopArmSourceAtom.store(StopArmSource::Midi, std::memory_order_release);
                    stopArmedStartGenAtom.store(curStartGen, std::memory_order_release);
                    stopArmedUntilMsAtom.store(nowMs + kStopDoubleTriggerWindowMs, std::memory_order_release);
                    triggerDebounceUntilMsAtom.store(nowMs + kTriggerDebounceMs, std::memory_order_release);
                    appendInputLogEntry(sourcePortName, rawMsgText, utf8("Stopp-Fenster (5s) scharfgeschaltet"), true, false);
                }
            }
        }
        else
        {
            appendInputLogEntry(sourcePortName, rawMsgText, utf8("Start/Stopp im Prellschutz ignoriert"), false, false);
        }
        return;
    }

    // 2b. Weitere Transport-Steuerung (nur wenn Transport auf diesem MIDI-Port aktiv ist)
    if (allowTransport)
    {
        // Optional: Havarie / Playback Mute/Unmute Toggle
        if (cfgSnapshot.havarieMuteTrigger.isValid()
            && cfgSnapshot.havarieMuteTrigger.matchesMessage(msg, activeBank))
        {
            if (dryRun)
            {
                appendInputLogEntry(sourcePortName, rawMsgText, utf8("Havarie-Trigger -> Mute/Unmute Toggle"), true, true);
                return;
            }

            const double nowMs = getNowMs();
            const double debounceUntilMs = havarieDebounceUntilMsAtom.load(std::memory_order_acquire);
            if (nowMs < debounceUntilMs)
            {
                appendInputLogEntry(sourcePortName, rawMsgText, utf8("Havarie-Toggle im Prellschutz ignoriert"), false, false);
                return;
            }

            havarieDebounceUntilMsAtom.store(nowMs + kTriggerDebounceMs, std::memory_order_release);

            const int havIdx = havarieTrackIndexAtom.load(std::memory_order_relaxed);
            if (havIdx >= 0 && static_cast<size_t>(havIdx) < kMaxAudioTrackSlots)
            {
                const bool nowMuted = !engine.isAudioTrackMuted(static_cast<size_t>(havIdx));
                engine.setAudioTrackMuted(static_cast<size_t>(havIdx), nowMuted);
                appendInputLogEntry(sourcePortName, rawMsgText,
                                    nowMuted ? utf8("Havarie stummgeschaltet") : utf8("Havarie aktiviert"),
                                    true, false);
                triggerAsyncUpdate();
            }
            return;
        }

        if (cfgSnapshot.nextSongTrigger.matchesMessage(msg, activeBank))
        {
            if (dryRun)
            {
                appendInputLogEntry(sourcePortName, rawMsgText, utf8("Trigger -> Nächster Song"), true, true);
                return;
            }
            const juce::ScopedLock pl(pendingActionLock);
            pendingStepDelta += 1;
            appendInputLogEntry(sourcePortName, rawMsgText, utf8("Nächster Song"), true, false);
            triggerAsyncUpdate();
            return;
        }

        if (cfgSnapshot.prevSongTrigger.matchesMessage(msg, activeBank))
        {
            if (dryRun)
            {
                appendInputLogEntry(sourcePortName, rawMsgText, utf8("Trigger -> Vorheriger Song"), true, true);
                return;
            }
            const juce::ScopedLock pl(pendingActionLock);
            pendingStepDelta -= 1;
            appendInputLogEntry(sourcePortName, rawMsgText, utf8("Vorheriger Song"), true, false);
            triggerAsyncUpdate();
            return;
        }
    }

    if (!allowSongSelect)
    {
        appendInputLogEntry(sourcePortName, rawMsgText, utf8("Keine Transport-Aktion (Song-Select auf Port aus)"), false, false);
        return;
    }

    // 3. Individueller pro-Song MIDI-Trigger
    {
        const juce::String matchedFolder = library.findSongFolderMatchingCustomTrigger(msg, activeBank);
        if (matchedFolder.isNotEmpty())
        {
            if (dryRun)
            {
                appendInputLogEntry(sourcePortName, rawMsgText, utf8("Custom-Trigger -> Song: ") + matchedFolder, true, true);
                return;
            }
            const juce::ScopedLock pl(pendingActionLock);
            pendingSongFolder = matchedFolder;
            appendInputLogEntry(sourcePortName, rawMsgText, utf8("Song gewählt: ") + matchedFolder, true, false);
            triggerAsyncUpdate();
            return;
        }
    }

    // 4. Globales >128-Song-Auswahl-Schema auf einem einzigen MIDI-Kanal
    if (cfgSnapshot.songSelectMode == GlobalSongSelectMode::Off)
    {
        appendInputLogEntry(sourcePortName, rawMsgText, utf8("Keine zugewiesene Aktion"), false, false);
        return;
    }

    if (cfgSnapshot.songSelectChannel >= 1 && cfgSnapshot.songSelectChannel <= 16
        && msg.getChannel() != cfgSnapshot.songSelectChannel)
    {
        appendInputLogEntry(sourcePortName, rawMsgText,
                            utf8("Kanal ") + juce::String(msg.getChannel()) + utf8(" (Song-Select erwartet Ch ") + juce::String(cfgSnapshot.songSelectChannel) + ")",
                            false, false);
        return;
    }

    int computedOneBasedSong = -1;

    switch (cfgSnapshot.songSelectMode)
    {
        case GlobalSongSelectMode::CcWithBank:
            if (msg.isController() && msg.getControllerNumber() == cfgSnapshot.songSelectCcNumber)
                computedOneBasedSong = activeBank * 128 + msg.getControllerValue() + 1;
            break;

        case GlobalSongSelectMode::NoteWithBank:
            if (msg.isNoteOn())
                computedOneBasedSong = activeBank * 128 + msg.getNoteNumber() + 1;
            break;

        case GlobalSongSelectMode::ProgramChangeWithBank:
            if (msg.isProgramChange())
            {
                const int pcBank = (channelPcBankMsb[static_cast<size_t>(chIdx)].load(std::memory_order_relaxed) << 7)
                                 | channelPcBankLsb[static_cast<size_t>(chIdx)].load(std::memory_order_relaxed);
                computedOneBasedSong = pcBank * 128 + msg.getProgramChangeNumber() + 1;
            }
            break;

        case GlobalSongSelectMode::Off:
            break;
    }

    if (computedOneBasedSong >= 1)
    {
        const auto* songItem = library.getByLibraryNumber(computedOneBasedSong);
        juce::String desc = utf8("Song-ID ") + juce::String(computedOneBasedSong);
        if (songItem != nullptr)
            desc += " (" + songItem->title + ")";
        desc += cfgSnapshot.songSelectTargetsActivePlaylist ? utf8(" [Playlist]") : utf8(" [Bibliothek]");

        if (dryRun)
        {
            appendInputLogEntry(sourcePortName, rawMsgText, desc, true, true);
            return;
        }

        const juce::ScopedLock pl(pendingActionLock);
        pendingSongNumber = computedOneBasedSong;
        pendingSongTargetPlaylist = cfgSnapshot.songSelectTargetsActivePlaylist;
        appendInputLogEntry(sourcePortName, rawMsgText, desc, true, false);
        triggerAsyncUpdate();
    }
    else
    {
        appendInputLogEntry(sourcePortName, rawMsgText, utf8("Keine zugewiesene Aktion"), false, false);
    }
}

void MidiRemoteController::flushPendingAsyncRequests()
{
    cancelPendingUpdate();
    handleAsyncUpdate();
}

void MidiRemoteController::handleAsyncUpdate()
{
    int reqSongNum = -1;
    bool reqPlaylist = false;
    juce::String reqFolder;
    int reqDelta = 0;
    bool notifyLearned = false;
    MidiLearnTarget lTarget = MidiLearnTarget::None;
    MidiTriggerBinding lBind;

    {
        const juce::ScopedLock pl(pendingActionLock);
        reqSongNum = pendingSongNumber;
        reqPlaylist = pendingSongTargetPlaylist;
        pendingSongNumber = -1;

        reqFolder = pendingSongFolder;
        pendingSongFolder.clear();

        reqDelta = pendingStepDelta;
        pendingStepDelta = 0;

        notifyLearned = hasLearnedResult;
        lTarget = learnedTarget;
        lBind = learnedBinding;
        hasLearnedResult = false;
    }

    if (notifyLearned && onMidiLearned)
        onMidiLearned(lTarget, lBind);

    if (onHavarieMuteToggled)
        onHavarieMuteToggled();

    if (reqFolder.isNotEmpty() && onRequestSelectSongByFolder)
        onRequestSelectSongByFolder(reqFolder);
    else if (reqSongNum >= 1 && onRequestSelectSongByNumber)
        onRequestSelectSongByNumber(reqSongNum, reqPlaylist);
    else if (reqDelta != 0 && onRequestStepSong)
        onRequestStepSong(reqDelta);
}

} // namespace stage
