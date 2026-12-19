#include "MidiOutputDispatcher.h"
#include <algorithm>
#include <cstring>
#include <thread>

namespace stage
{

MidiOutputDispatcher::MidiOutputDispatcher()
    : juce::Thread("StagePlayer-MidiOut"),
      trackDefinitions(createDefaultMidiTrackDefinitions())
{
    pendingEvents.reserve(2048);
    for (size_t i = 0; i < kMaxMidiTrackSlots; ++i)
    {
        channelOverrides[i].store(0, std::memory_order_relaxed);
        activityPulses[i].store(0.0f, std::memory_order_relaxed);
        sentEventCounts[i].store(0, std::memory_order_relaxed);
        lastPackedMessages[i].store(0, std::memory_order_relaxed);
    }
}

MidiOutputDispatcher::~MidiOutputDispatcher()
{
    stopDispatcher();
}

void MidiOutputDispatcher::startDispatcher()
{
    if (!isThreadRunning())
        startThread(juce::Thread::Priority::highest);
}

void MidiOutputDispatcher::stopDispatcher()
{
    if (isThreadRunning())
    {
        triggerManualPanic();
        juce::Thread::sleep(5);
        stopThread(500);
    }

    const juce::ScopedLock sl(deviceLock);
    openDevicesById.clear();
}

void MidiOutputDispatcher::setMidiTrackDefinitions(const std::vector<MidiTrackDefinition>& defs)
{
    const juce::ScopedLock sl(deviceLock);
    trackDefinitions = defs;
    rebuildSharedDevicePoolLocked();
}

std::vector<MidiOutputDispatcher::PortOption> MidiOutputDispatcher::getAvailableOutputPorts() const
{
    std::vector<PortOption> result;

    const auto devices = juce::MidiOutput::getAvailableDevices();
    result.reserve(static_cast<size_t>(devices.size()) + kMaxMidiTrackSlots);

    {
        const juce::ScopedLock sl(deviceLock);
        for (const auto& dev : devices)
        {
            if (dev.identifier.isNotEmpty() && dev.name.isNotEmpty())
                const_cast<std::map<juce::String, juce::String>&>(knownPortNames)[dev.identifier] = dev.name;
        }
    }

    for (const auto& dev : devices)
    {
        if (dev.name.startsWith("StagePlayer "))
            continue;

        PortOption opt;
        opt.identifier = dev.identifier;
        opt.displayName = dev.name;
        opt.isVirtual = false;
        result.push_back(std::move(opt));
    }

#if JUCE_MAC
    const juce::ScopedLock sl(deviceLock);
    for (const auto& def : trackDefinitions)
    {
        const juce::String vId = juce::String(kVirtualPortPrefix) + def.id;
        const juce::String vLabel = "Virtuell: StagePlayer " + def.displayName + " (CoreMIDI)";
        result.push_back({ vId, vLabel, true });
    }
#endif

    return result;
}

void MidiOutputDispatcher::rebuildSharedDevicePoolLocked()
{
    std::map<juce::String, std::shared_ptr<juce::MidiOutput>> updatedPool;

    for (size_t t = 0; t < kMaxMidiTrackSlots; ++t)
    {
        const auto& id = assignedPortIds[t];
        if (id.isEmpty() || updatedPool.find(id) != updatedPool.end())
            continue;

        auto existingIt = openDevicesById.find(id);
        if (existingIt != openDevicesById.end() && existingIt->second != nullptr)
        {
            updatedPool[id] = existingIt->second;
            continue;
        }

        std::unique_ptr<juce::MidiOutput> opened;
#if JUCE_MAC
        if (id.startsWith(kVirtualPortPrefix))
        {
            const juce::String subId = id.substring(static_cast<int>(std::strlen(kVirtualPortPrefix)));
            juce::String virtualName = "StagePlayer " + subId;
            for (const auto& def : trackDefinitions)
            {
                if (def.id == subId)
                {
                    virtualName = "StagePlayer " + def.displayName;
                    break;
                }
            }
            opened = juce::MidiOutput::createNewDevice(virtualName);
        }
        else
#endif
        {
            opened = juce::MidiOutput::openDevice(id);
        }

        if (opened != nullptr)
        {
            if (opened->getName().isNotEmpty())
                knownPortNames[id] = opened->getName();
            updatedPool[id] = std::shared_ptr<juce::MidiOutput>(opened.release());
        }
    }

    openDevicesById.swap(updatedPool);
}

MidiOutputDispatcher::OutputWatchdogReport MidiOutputDispatcher::checkAndReconnectOutputs()
{
    return checkAndReconnectOutputsWithAvailable(juce::MidiOutput::getAvailableDevices(), true);
}

MidiOutputDispatcher::OutputWatchdogReport MidiOutputDispatcher::checkAndReconnectOutputsWithAvailable(
    const juce::Array<juce::MidiDeviceInfo>& availableDevices,
    bool allowHardwareOpen)
{
    OutputWatchdogReport report;

    std::map<juce::String, juce::String> availNamesById;
    for (const auto& dev : availableDevices)
    {
        if (dev.identifier.isNotEmpty() && !dev.name.startsWith("StagePlayer "))
            availNamesById[dev.identifier] = dev.name;
    }

    const juce::ScopedLock sl(deviceLock);

    for (const auto& [id, name] : availNamesById)
    {
        if (name.isNotEmpty())
            knownPortNames[id] = name;
    }

    for (auto it = openDevicesById.begin(); it != openDevicesById.end();)
    {
        const bool isVirtual = it->first.startsWith(kVirtualPortPrefix);
        if (!isVirtual && availNamesById.find(it->first) == availNamesById.end())
        {
            juce::String label = it->first;
            if (const auto kn = knownPortNames.find(it->first); kn != knownPortNames.end() && kn->second.isNotEmpty())
                label = kn->second;
            report.disconnectedPortNames.addIfNotAlreadyThere(label);
            it = openDevicesById.erase(it);
        }
        else
        {
            ++it;
        }
    }

    for (size_t t = 0; t < kMaxMidiTrackSlots; ++t)
    {
        const auto& id = assignedPortIds[t];
        if (id.isEmpty() || id.startsWith(kVirtualPortPrefix))
            continue;

        if (openDevicesById.find(id) != openDevicesById.end())
            continue;

        const auto availIt = availNamesById.find(id);
        if (availIt != availNamesById.end() && allowHardwareOpen)
        {
            if (auto opened = juce::MidiOutput::openDevice(id))
            {
                const juce::String pName = opened->getName().isNotEmpty() ? opened->getName() : availIt->second;
                if (pName.isNotEmpty())
                    knownPortNames[id] = pName;
                openDevicesById[id] = std::shared_ptr<juce::MidiOutput>(opened.release());
                report.reconnectedPortNames.addIfNotAlreadyThere(pName.isNotEmpty() ? pName : id);
                continue;
            }
        }

        report.anyConfiguredPortMissing = true;
        juce::String trackLabel = (t < trackDefinitions.size())
            ? trackDefinitions[t].displayName
            : ("MIDI " + juce::String(t + 1));
        juce::String portLabel = id;
        if (const auto kn = knownPortNames.find(id); kn != knownPortNames.end() && kn->second.isNotEmpty())
            portLabel = kn->second;
        report.missingPortLabels.addIfNotAlreadyThere(trackLabel + " (" + portLabel + ")");
    }

    return report;
}

bool MidiOutputDispatcher::setTrackOutputPort(size_t trackIndex, const juce::String& portIdentifier)
{
    if (trackIndex >= kMaxMidiTrackSlots)
        return false;

    const juce::ScopedLock sl(deviceLock);

    if (assignedPortIds[trackIndex].isNotEmpty() && assignedPortIds[trackIndex] != portIdentifier)
    {
        const double nowMs = juce::Time::getMillisecondCounterHiRes();
        for (int ch = 0; ch < 16; ++ch)
        {
            bool anyNote = false;
            for (int note = 0; note < 128; ++note)
            {
                if (activeNotes[trackIndex][static_cast<size_t>(ch)][static_cast<size_t>(note)])
                {
                    sendRawToTrackPort(trackIndex, juce::MidiMessage::noteOff(ch + 1, note), nowMs);
                    activeNotes[trackIndex][static_cast<size_t>(ch)][static_cast<size_t>(note)] = false;
                    anyNote = true;
                }
            }
            if (anyNote || touchedChannels[trackIndex][static_cast<size_t>(ch)])
            {
                sendRawToTrackPort(trackIndex, juce::MidiMessage::allNotesOff(ch + 1), nowMs);
                touchedChannels[trackIndex][static_cast<size_t>(ch)] = false;
            }
        }
    }

    assignedPortIds[trackIndex] = portIdentifier;
    rebuildSharedDevicePoolLocked();

    if (portIdentifier.isEmpty())
        return true;

    return openDevicesById.find(portIdentifier) != openDevicesById.end();
}

juce::String MidiOutputDispatcher::getTrackOutputPort(size_t trackIndex) const
{
    if (trackIndex >= kMaxMidiTrackSlots)
        return {};

    const juce::ScopedLock sl(deviceLock);
    return assignedPortIds[trackIndex];
}

void MidiOutputDispatcher::setTrackChannelOverride(size_t trackIndex, int channelZeroOr1To16) noexcept
{
    if (trackIndex < kMaxMidiTrackSlots)
        channelOverrides[trackIndex].store(juce::jlimit(0, 16, channelZeroOr1To16), std::memory_order_relaxed);
}

int MidiOutputDispatcher::getTrackChannelOverride(size_t trackIndex) const noexcept
{
    if (trackIndex >= kMaxMidiTrackSlots)
        return 0;
    return channelOverrides[trackIndex].load(std::memory_order_relaxed);
}

void MidiOutputDispatcher::triggerManualPanic() noexcept
{
    activeGeneration.fetch_add(1, std::memory_order_acq_rel);
    panicRequested.store(true, std::memory_order_release);
}

void MidiOutputDispatcher::setOutputSuppressed(bool suppressed) noexcept
{
    const bool prev = outputSuppressedAtom.exchange(suppressed, std::memory_order_acq_rel);
    if (suppressed && !prev)
        triggerManualPanic();
}

void MidiOutputDispatcher::enqueueFromAudioThread(uint8_t trackIndex,
                                                  const uint8_t* bytes,
                                                  uint8_t size,
                                                  double targetHiResMs,
                                                  uint64_t generation) noexcept
{
    if (size == 0 || size > 3 || trackIndex >= kMaxMidiTrackSlots)
        return;

    const auto scope = abstractFifo.write(1);
    if (scope.blockSize1 > 0)
    {
        auto& dst = fifoStorage[static_cast<size_t>(scope.startIndex1)];
        dst.targetHiResMs = targetHiResMs;
        dst.generation = generation;
        dst.trackIndex = trackIndex;
        dst.size = size;
        dst.bytes[0] = bytes[0];
        dst.bytes[1] = (size > 1) ? bytes[1] : 0;
        dst.bytes[2] = (size > 2) ? bytes[2] : 0;
    }
    else if (scope.blockSize2 > 0)
    {
        auto& dst = fifoStorage[static_cast<size_t>(scope.startIndex2)];
        dst.targetHiResMs = targetHiResMs;
        dst.generation = generation;
        dst.trackIndex = trackIndex;
        dst.size = size;
        dst.bytes[0] = bytes[0];
        dst.bytes[1] = (size > 1) ? bytes[1] : 0;
        dst.bytes[2] = (size > 2) ? bytes[2] : 0;
    }
}

void MidiOutputDispatcher::enqueueScheduledAllNotesOffFromAudioThread(double targetHiResMs,
                                                                      uint64_t generation) noexcept
{
    const auto scope = abstractFifo.write(1);
    if (scope.blockSize1 > 0)
    {
        auto& dst = fifoStorage[static_cast<size_t>(scope.startIndex1)];
        dst.targetHiResMs = targetHiResMs;
        dst.generation = generation;
        dst.trackIndex = 0xFF;
        dst.size = 0;
    }
    else if (scope.blockSize2 > 0)
    {
        auto& dst = fifoStorage[static_cast<size_t>(scope.startIndex2)];
        dst.targetHiResMs = targetHiResMs;
        dst.generation = generation;
        dst.trackIndex = 0xFF;
        dst.size = 0;
    }
}

void MidiOutputDispatcher::requestStopAndAllNotesOffFromAudioThread(uint64_t newGeneration) noexcept
{
    activeGeneration.store(newGeneration, std::memory_order_release);
    panicRequested.store(true, std::memory_order_release);
}

void MidiOutputDispatcher::resetCountersForNewStart(uint64_t newGeneration) noexcept
{
    activeGeneration.store(newGeneration, std::memory_order_release);
    for (size_t i = 0; i < kMaxMidiTrackSlots; ++i)
        sentEventCounts[i].store(0, std::memory_order_relaxed);
}

float MidiOutputDispatcher::consumeActivityPulse(size_t trackIndex) noexcept
{
    if (trackIndex >= kMaxMidiTrackSlots)
        return 0.0f;
    return activityPulses[trackIndex].exchange(0.0f, std::memory_order_relaxed);
}

uint32_t MidiOutputDispatcher::getSentEventCount(size_t trackIndex) const noexcept
{
    if (trackIndex >= kMaxMidiTrackSlots)
        return 0;
    return sentEventCounts[trackIndex].load(std::memory_order_relaxed);
}

uint32_t MidiOutputDispatcher::getLastPackedMessage(size_t trackIndex) const noexcept
{
    if (trackIndex >= kMaxMidiTrackSlots)
        return 0;
    return lastPackedMessages[trackIndex].load(std::memory_order_relaxed);
}

uint32_t MidiOutputDispatcher::packMidiBytes(const uint8_t* bytes, uint8_t size) noexcept
{
    return (static_cast<uint32_t>(size) << 24)
         | (static_cast<uint32_t>(bytes[0]) << 16)
         | (static_cast<uint32_t>(size > 1 ? bytes[1] : 0) << 8)
         | static_cast<uint32_t>(size > 2 ? bytes[2] : 0);
}

juce::String MidiOutputDispatcher::formatPackedMessage(uint32_t packed)
{
    const uint8_t size = static_cast<uint8_t>((packed >> 24) & 0xFF);
    if (size == 0 || size > 3)
        return "Bereit";

    const uint8_t b0 = static_cast<uint8_t>((packed >> 16) & 0xFF);
    const uint8_t b1 = static_cast<uint8_t>((packed >> 8) & 0xFF);
    const uint8_t b2 = static_cast<uint8_t>(packed & 0xFF);

    const juce::MidiMessage msg(b0, b1, b2);
    const int ch = msg.getChannel();

    if (msg.isNoteOn())
        return "Note On " + juce::MidiMessage::getMidiNoteName(msg.getNoteNumber(), true, true, 3)
             + " (" + juce::String(msg.getNoteNumber()) + ") Vel " + juce::String(msg.getVelocity())
             + utf8(" • Ch ") + juce::String(ch);

    if (msg.isNoteOff())
        return "Note Off " + juce::MidiMessage::getMidiNoteName(msg.getNoteNumber(), true, true, 3)
             + utf8(" • Ch ") + juce::String(ch);

    if (msg.isController())
        return "CC #" + juce::String(msg.getControllerNumber())
             + " = " + juce::String(msg.getControllerValue())
             + utf8(" • Ch ") + juce::String(ch);

    if (msg.isProgramChange())
        return "PC #" + juce::String(msg.getProgramChangeNumber() + 1)
             + utf8(" • Ch ") + juce::String(ch);

    if (msg.isPitchWheel())
        return "PitchBend " + juce::String(msg.getPitchWheelValue()) + utf8(" • Ch ") + juce::String(ch);

    return juce::String::toHexString(&b0, 1) + " " + juce::String::toHexString(&b1, 1);
}

void MidiOutputDispatcher::setTestSink(TestSinkCallback callback)
{
    const juce::ScopedLock sl(deviceLock);
    testSink = std::move(callback);
}

void MidiOutputDispatcher::drainFifoIntoPending()
{
    const int numReady = abstractFifo.getNumReady();
    if (numReady <= 0)
        return;

    const auto scope = abstractFifo.read(numReady);
    bool added = false;

    for (int i = 0; i < scope.blockSize1; ++i)
    {
        pendingEvents.push_back(fifoStorage[static_cast<size_t>(scope.startIndex1 + i)]);
        added = true;
    }
    for (int i = 0; i < scope.blockSize2; ++i)
    {
        pendingEvents.push_back(fifoStorage[static_cast<size_t>(scope.startIndex2 + i)]);
        added = true;
    }

    if (added && pendingEvents.size() > 1)
    {
        std::stable_sort(pendingEvents.begin(), pendingEvents.end(),
                         [](const QueuedItem& a, const QueuedItem& b)
                         {
                             return a.targetHiResMs < b.targetHiResMs;
                         });
    }
}

void MidiOutputDispatcher::sendRawToTrackPort(size_t trackIndex, const juce::MidiMessage& msg, double nowMs)
{
    if (outputSuppressedAtom.load(std::memory_order_acquire))
        return;

    const juce::ScopedLock sl(deviceLock);

    const auto& id = assignedPortIds[trackIndex];
    if (id.isNotEmpty())
    {
        auto it = openDevicesById.find(id);
        if (it != openDevicesById.end() && it->second != nullptr)
            it->second->sendMessageNow(msg);
    }

    if (testSink)
        testSink(trackIndex, msg, nowMs);
}

void MidiOutputDispatcher::sendSingleEvent(const QueuedItem& item, double nowMs)
{
    const size_t t = item.trackIndex;
    if (t >= kMaxMidiTrackSlots || item.size == 0)
        return;

    uint8_t outBytes[3] = { item.bytes[0], item.bytes[1], item.bytes[2] };

    const int overrideCh = channelOverrides[t].load(std::memory_order_relaxed);
    if (overrideCh >= 1 && overrideCh <= 16 && outBytes[0] >= 0x80 && outBytes[0] < 0xF0)
        outBytes[0] = static_cast<uint8_t>((outBytes[0] & 0xF0) | ((overrideCh - 1) & 0x0F));

    const juce::MidiMessage msg(outBytes, static_cast<int>(item.size));

    if (msg.getChannel() >= 1 && msg.getChannel() <= 16)
    {
        const size_t chIdx = static_cast<size_t>(msg.getChannel() - 1);
        touchedChannels[t][chIdx] = true;

        if (msg.isNoteOn())
        {
            const size_t note = static_cast<size_t>(juce::jlimit(0, 127, msg.getNoteNumber()));
            activeNotes[t][chIdx][note] = true;
        }
        else if (msg.isNoteOff())
        {
            const size_t note = static_cast<size_t>(juce::jlimit(0, 127, msg.getNoteNumber()));
            activeNotes[t][chIdx][note] = false;
        }
    }

    sendRawToTrackPort(t, msg, nowMs);

    activityPulses[t].store(1.0f, std::memory_order_relaxed);
    sentEventCounts[t].fetch_add(1, std::memory_order_relaxed);
    lastPackedMessages[t].store(packMidiBytes(outBytes, item.size), std::memory_order_relaxed);
}

void MidiOutputDispatcher::performAllNotesOffAndCleanup(double nowMs)
{
    for (size_t t = 0; t < kMaxMidiTrackSlots; ++t)
    {
        const int overrideCh = channelOverrides[t].load(std::memory_order_relaxed);
        if (overrideCh >= 1 && overrideCh <= 16)
            touchedChannels[t][static_cast<size_t>(overrideCh - 1)] = true;

        for (int ch = 0; ch < 16; ++ch)
        {
            const size_t chIdx = static_cast<size_t>(ch);
            bool sentForChannel = touchedChannels[t][chIdx];

            for (int note = 0; note < 128; ++note)
            {
                if (activeNotes[t][chIdx][static_cast<size_t>(note)])
                {
                    sendRawToTrackPort(t, juce::MidiMessage::noteOff(ch + 1, note), nowMs);
                    activeNotes[t][chIdx][static_cast<size_t>(note)] = false;
                    sentForChannel = true;
                }
            }

            if (sentForChannel)
            {
                sendRawToTrackPort(t, juce::MidiMessage::controllerEvent(ch + 1, 64, 0), nowMs);
                sendRawToTrackPort(t, juce::MidiMessage::allNotesOff(ch + 1), nowMs);
                touchedChannels[t][chIdx] = false;
            }
        }
    }
}

void MidiOutputDispatcher::dispatchDueEvents(double nowMs, uint64_t currentGen)
{
    size_t idx = 0;
    while (idx < pendingEvents.size())
    {
        const auto& ev = pendingEvents[idx];
        if (ev.generation != currentGen)
        {
            ++idx;
            continue;
        }

        if (ev.targetHiResMs <= nowMs + 0.05)
        {
            if (ev.trackIndex == 0xFF)
                performAllNotesOffAndCleanup(nowMs);
            else
                sendSingleEvent(ev, nowMs);
            ++idx;
        }
        else
        {
            break;
        }
    }

    if (idx > 0)
        pendingEvents.erase(pendingEvents.begin(), pendingEvents.begin() + static_cast<std::ptrdiff_t>(idx));

    pendingEvents.erase(
        std::remove_if(pendingEvents.begin(), pendingEvents.end(),
                       [currentGen](const QueuedItem& item) { return item.generation != currentGen; }),
        pendingEvents.end());
}

void MidiOutputDispatcher::run()
{
    while (!threadShouldExit())
    {
        drainFifoIntoPending();

        const uint64_t currentGen = activeGeneration.load(std::memory_order_acquire);
        const double nowMs = juce::Time::getMillisecondCounterHiRes();

        if (panicRequested.exchange(false, std::memory_order_acq_rel))
        {
            pendingEvents.erase(
                std::remove_if(pendingEvents.begin(), pendingEvents.end(),
                               [currentGen](const QueuedItem& item) { return item.generation < currentGen; }),
                pendingEvents.end());

            performAllNotesOffAndCleanup(nowMs);
        }

        if (!pendingEvents.empty())
            dispatchDueEvents(juce::Time::getMillisecondCounterHiRes(), currentGen);

        if (pendingEvents.empty())
        {
            juce::Thread::sleep(1);
        }
        else
        {
            const double nextTarget = pendingEvents.front().targetHiResMs;
            const double remainingMs = nextTarget - juce::Time::getMillisecondCounterHiRes();

            if (remainingMs > 2.0)
                juce::Thread::sleep(1);
            else if (remainingMs > 0.25)
                std::this_thread::yield();
        }
    }
}

} // namespace stage
