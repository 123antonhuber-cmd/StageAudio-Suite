#include "RedundancySyncManager.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace stage
{

namespace
{

int64_t resolveNowMs(int64_t nowMs) noexcept
{
    return (nowMs > 0) ? nowMs : RedundancySyncManager::currentMonotonicMillis();
}

} // namespace

int64_t RedundancySyncManager::currentMonotonicMillis() noexcept
{
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    return std::max<int64_t>(1, static_cast<int64_t>(ms));
}

RedundancySyncManager::RedundancySyncManager()
    : juce::Thread("StagePlayer-RedundancySync")
{
    localSessionId = static_cast<uint64_t>(juce::Time::getHighResolutionTicks())
                   ^ (static_cast<uint64_t>(juce::Random::getSystemRandom().nextInt64()) << 1);
    if (localSessionId == 0)
        localSessionId = 0x51A9E101ULL;
}

RedundancySyncManager::~RedundancySyncManager()
{
    stop();
}

void RedundancySyncManager::stop()
{
    running.store(false, std::memory_order_release);
    if (isThreadRunning())
    {
        signalThreadShouldExit();
        stopThread(1200);
    }

    std::scoped_lock lock(txMutex, stateMutex);
    if (socket != nullptr)
    {
        socket->shutdown();
        socket.reset();
    }
}

void RedundancySyncManager::applyConfig(const RedundancyConfig& newConfig)
{
    stop();

    RedundancyConfig clean = newConfig;
    clean.syncPort = juce::jlimit(1024, 65535, clean.syncPort);
    clean.failoverTimeoutMs = juce::jlimit(150, 5000, clean.failoverTimeoutMs);
    clean.peerAddress = clean.peerAddress.trim();
    if (clean.peerAddress.isEmpty())
        clean.peerAddress = "255.255.255.255";

    bool notifyChanged = false;
    RedundancyStatusSnapshot snap;

    {
        std::lock_guard<std::mutex> lock(stateMutex);
        config = clean;
        peerEverSeen = false;
        lastPeerPacketMs = 0;
        lastBroadcastDiscoveryMs = 0;
        maxObservedPeerGapMs = 0.0;
        peerIpAddress.clear();
        peerLoadedFolder.clear();
        peerPlaying = false;
        peerMasterAudioHealthy = true;
        lastPeerMasterSid = 0;
        lastPeerMasterSeq = 0;
        lastPeerBackupSid = 0;
        lastPeerBackupSeq = 0;
        backupHasTakenOver = false;
        backupFailoverAlertPending = false;
        masterYieldedToBackup = false;
        reclaimPending = false;
        reclaimGraceUntilMs = 0;
        localReclaimId = 0;
        lastHandledReclaimId = 0;
        handbackPending = false;
        handbackGraceUntilMs = 0;
        manualTakeoverPending = false;
        manualTakeoverGraceUntilMs = 0;
        lastTakeoverReason.clear();
        hasCachedMasterPayload = false;
        latestMasterPayload = {};
        lastMasterTxMs = 0;
        latestLocalBackupPayload = {};
        latestPeerBackupState = {};
        updateSuppressionAtomicsLocked();

        if (config.role != RedundancyRole::Off)
        {
            auto sock = std::make_unique<juce::DatagramSocket>(true);
            sock->setEnablePortReuse(true);
            if (sock->bindToPort(config.syncPort))
            {
                socket = std::move(sock);
                running.store(true, std::memory_order_release);
            }
            else
            {
                socket.reset();
            }
        }

        snap = buildSnapshotLocked(currentMonotonicMillis());
        notifyChanged = true;
    }

    if (running.load(std::memory_order_acquire) && networkThreadEnabled)
        startThread(juce::Thread::Priority::high);

    if (notifyChanged && onFailoverStateChanged)
    {
        auto fn = onFailoverStateChanged;
        dispatchCallback([fn, snap]() { fn(snap); });
    }
}

RedundancyConfig RedundancySyncManager::getConfig() const
{
    std::lock_guard<std::mutex> lock(stateMutex);
    return config;
}

void RedundancySyncManager::updateSuppressionAtomicsLocked()
{
    bool supAudio = false;
    bool supMidi = false;

    if (config.role == RedundancyRole::Master)
    {
        supAudio = masterYieldedToBackup;
        supMidi = masterYieldedToBackup;
    }
    else if (config.role == RedundancyRole::Backup)
    {
        const bool inStandby = !backupHasTakenOver;
        supAudio = inStandby && (config.backupOutputMode != BackupOutputMode::HardwareSwitcherParallel);
        supMidi = inStandby && config.muteMidiInStandby;
    }

    suppressAudioAtom.store(supAudio, std::memory_order_release);
    suppressMidiAtom.store(supMidi, std::memory_order_release);
}

bool RedundancySyncManager::shouldSuppressAudioOutput() const noexcept
{
    return suppressAudioAtom.load(std::memory_order_acquire);
}

bool RedundancySyncManager::shouldSuppressMidiOutput() const noexcept
{
    return suppressMidiAtom.load(std::memory_order_acquire);
}

juce::String RedundancySyncManager::serializeMasterPayload(const MasterSyncPayload& payload,
                                                           uint64_t sessionId,
                                                           uint64_t seq)
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("proto", 1);
    obj->setProperty("kind", "master_state");
    obj->setProperty("sid", juce::String(static_cast<juce::int64>(sessionId)));
    obj->setProperty("seq", juce::String(static_cast<juce::int64>(seq)));
    obj->setProperty("ev", payload.eventKind);
    obj->setProperty("playing", payload.playing);
    obj->setProperty("folder", payload.folderName);
    obj->setProperty("prg", payload.programNumber);
    obj->setProperty("pos", payload.positionSeconds);
    obj->setProperty("speed", payload.playbackSpeed);
    obj->setProperty("hasIn", payload.hasStartCue);
    obj->setProperty("inSec", payload.startCueSeconds);
    obj->setProperty("hasOut", payload.hasEndCue);
    obj->setProperty("outSec", payload.endCueSeconds);
    obj->setProperty("audioOk", payload.masterAudioHealthy);
    obj->setProperty("takeover", payload.takeoverRequested);
    if (payload.reclaimMaster)
    {
        obj->setProperty("reclaim", true);
        if (payload.reclaimId != 0)
            obj->setProperty("reclaimId", juce::String(static_cast<juce::int64>(payload.reclaimId)));
    }

    if (!payload.trackGainTrimDb.empty())
    {
        juce::DynamicObject::Ptr trims = new juce::DynamicObject();
        for (const auto& [k, v] : payload.trackGainTrimDb)
            trims->setProperty(k, static_cast<double>(v));
        obj->setProperty("trims", juce::var(trims.get()));
    }

    return juce::JSON::toString(juce::var(obj.get()), true);
}

juce::String RedundancySyncManager::serializeBackupStatus(const BackupSyncPayload& payload,
                                                          uint64_t sessionId,
                                                          uint64_t seq)
{
    juce::DynamicObject::Ptr obj = new juce::DynamicObject();
    obj->setProperty("proto", 1);
    obj->setProperty("kind", "backup_status");
    obj->setProperty("sid", juce::String(static_cast<juce::int64>(sessionId)));
    obj->setProperty("seq", juce::String(static_cast<juce::int64>(seq)));
    obj->setProperty("takenOver", payload.takenOver);
    obj->setProperty("manual", payload.manualTakeover);
    obj->setProperty("handback", payload.handbackToMaster);
    obj->setProperty("folder", payload.folderName);
    obj->setProperty("prg", payload.programNumber);
    obj->setProperty("playing", payload.playing);
    obj->setProperty("pos", payload.positionSeconds);
    obj->setProperty("speed", payload.playbackSpeed);
    obj->setProperty("hasIn", payload.hasStartCue);
    obj->setProperty("inSec", payload.startCueSeconds);
    obj->setProperty("hasOut", payload.hasEndCue);
    obj->setProperty("outSec", payload.endCueSeconds);

    if (!payload.trackGainTrimDb.empty())
    {
        juce::DynamicObject::Ptr trims = new juce::DynamicObject();
        for (const auto& [k, v] : payload.trackGainTrimDb)
            trims->setProperty(k, static_cast<double>(v));
        obj->setProperty("trims", juce::var(trims.get()));
    }

    return juce::JSON::toString(juce::var(obj.get()), true);
}

juce::String RedundancySyncManager::serializeBackupStatus(uint64_t sessionId,
                                                          uint64_t seq,
                                                          bool takenOver,
                                                          const juce::String& folder,
                                                          bool playing)
{
    BackupSyncPayload payload;
    payload.valid = true;
    payload.takenOver = takenOver;
    payload.folderName = folder;
    payload.playing = playing;
    return serializeBackupStatus(payload, sessionId, seq);
}

void RedundancySyncManager::sendRawJson(const juce::String& jsonText, bool criticalRepeat)
{
    const char* utf8Ptr = jsonText.toRawUTF8();
    const int byteCount = static_cast<int>(std::strlen(utf8Ptr));
    if (byteCount <= 0)
        return;

    std::lock_guard<std::mutex> txLock(txMutex);

    juce::DatagramSocket* sockPtr = nullptr;
    juce::String primaryIp;
    juce::String discoveryBroadcastIp;
    int targetPort = 45454;
    const int64_t now = currentMonotonicMillis();

    {
        std::lock_guard<std::mutex> lock(stateMutex);
        sockPtr = socket.get();
        if (sockPtr == nullptr)
            return;

        const juce::String targetIp = config.peerAddress;
        const juce::String knownPeerIp = peerIpAddress;
        targetPort = config.syncPort;

        const bool targetIsBroadcast = (targetIp == "255.255.255.255" || targetIp.endsWith(".255"));
        const bool hasDirectPeer = targetIsBroadcast
                                && knownPeerIp.isNotEmpty()
                                && knownPeerIp != targetIp
                                && knownPeerIp != "0.0.0.0";

        if (hasDirectPeer)
        {
            primaryIp = knownPeerIp;
            if (criticalRepeat || lastBroadcastDiscoveryMs == 0 || (now - lastBroadcastDiscoveryMs) >= 500)
            {
                discoveryBroadcastIp = targetIp;
                lastBroadcastDiscoveryMs = now;
            }
        }
        else
        {
            primaryIp = targetIp;
        }

        uint64_t sentCount = criticalRepeat ? 2ULL : 1ULL;
        if (discoveryBroadcastIp.isNotEmpty())
            sentCount += 1ULL;
        packetsSent += sentCount;
    }

    sockPtr->write(primaryIp, targetPort, utf8Ptr, byteCount);
    if (criticalRepeat)
        sockPtr->write(primaryIp, targetPort, utf8Ptr, byteCount);
    if (discoveryBroadcastIp.isNotEmpty())
        sockPtr->write(discoveryBroadcastIp, targetPort, utf8Ptr, byteCount);
}

void RedundancySyncManager::sendMasterState(const MasterSyncPayload& payload, bool criticalRepeat)
{
    juce::String jsonText;
    const int64_t now = currentMonotonicMillis();
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (config.role != RedundancyRole::Master)
            return;

        MasterSyncPayload effective = payload;
        if (reclaimPending)
        {
            if (now < reclaimGraceUntilMs)
            {
                effective.reclaimMaster = true;
                effective.reclaimId = localReclaimId;
            }
            else
            {
                reclaimPending = false;
            }
        }

        latestMasterPayload = effective;
        hasCachedMasterPayload = true;

        if (masterYieldedToBackup && !effective.takeoverRequested && !effective.reclaimMaster)
            return;

        ++txSequence;
        lastMasterTxMs = now;
        jsonText = serializeMasterPayload(effective, localSessionId, txSequence);
    }

    sendRawJson(jsonText, criticalRepeat);
}

void RedundancySyncManager::sendBackupStatus(const BackupSyncPayload& payload)
{
    juce::String jsonText;
    const int64_t now = currentMonotonicMillis();
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (config.role != RedundancyRole::Backup)
            return;

        BackupSyncPayload effective = payload;
        effective.valid = true;
        effective.takenOver = backupHasTakenOver;
        if (handbackPending)
        {
            if (now < handbackGraceUntilMs)
                effective.handbackToMaster = true;
            else
                handbackPending = false;
        }
        if (manualTakeoverPending)
        {
            if (now < manualTakeoverGraceUntilMs)
                effective.manualTakeover = true;
            else
                manualTakeoverPending = false;
        }

        latestLocalBackupPayload = effective;
        ++txSequence;
        jsonText = serializeBackupStatus(effective, localSessionId, txSequence);
    }

    sendRawJson(jsonText, false);
}

void RedundancySyncManager::sendBackupStatus(const juce::String& currentFolderName, bool isPlaying)
{
    BackupSyncPayload payload;
    payload.valid = true;
    payload.folderName = currentFolderName;
    payload.playing = isPlaying;
    sendBackupStatus(payload);
}

void RedundancySyncManager::triggerManualTakeover()
{
    BackupSyncPayload fallback;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        fallback = latestLocalBackupPayload;
        if (!fallback.valid)
        {
            fallback.valid = true;
            fallback.folderName = peerLoadedFolder;
            fallback.playing = peerPlaying;
        }
    }
    triggerManualTakeover(fallback);
}

void RedundancySyncManager::triggerManualTakeover(const BackupSyncPayload& payload)
{
    bool changed = false;
    RedundancyStatusSnapshot snap;
    juce::String statusJson;
    const int64_t now = currentMonotonicMillis();

    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (config.role != RedundancyRole::Backup)
            return;

        if (!backupHasTakenOver || backupFailoverAlertPending)
        {
            backupHasTakenOver = true;
            backupFailoverAlertPending = false;
            lastTakeoverReason = "Manuell";
            updateSuppressionAtomicsLocked();
            changed = true;
        }
        handbackPending = false;
        handbackGraceUntilMs = 0;
        manualTakeoverPending = true;
        manualTakeoverGraceUntilMs = now + 1500;

        BackupSyncPayload effective = payload;
        effective.valid = true;
        effective.takenOver = true;
        effective.manualTakeover = true;
        effective.handbackToMaster = false;
        if (effective.folderName.isEmpty())
            effective.folderName = peerLoadedFolder;
        latestLocalBackupPayload = effective;

        ++txSequence;
        statusJson = serializeBackupStatus(effective, localSessionId, txSequence);
        snap = buildSnapshotLocked(now);
    }

    if (statusJson.isNotEmpty())
        sendRawJson(statusJson, true);

    if (changed && onFailoverStateChanged)
    {
        auto fn = onFailoverStateChanged;
        dispatchCallback([fn, snap]() { fn(snap); });
    }
}

void RedundancySyncManager::returnBackupToStandby()
{
    BackupSyncPayload fallback;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        fallback = latestLocalBackupPayload;
        if (!fallback.valid)
        {
            fallback.valid = true;
            fallback.folderName = peerLoadedFolder;
            fallback.playing = peerPlaying;
        }
    }
    returnBackupToStandby(fallback);
}

void RedundancySyncManager::returnBackupToStandby(const BackupSyncPayload& payload)
{
    bool changed = false;
    RedundancyStatusSnapshot snap;
    juce::String statusJson;
    const int64_t now = currentMonotonicMillis();

    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (config.role != RedundancyRole::Backup)
            return;

        if (backupHasTakenOver || backupFailoverAlertPending)
        {
            backupHasTakenOver = false;
            backupFailoverAlertPending = false;
            lastTakeoverReason.clear();
            updateSuppressionAtomicsLocked();
            changed = true;
        }
        manualTakeoverPending = false;
        manualTakeoverGraceUntilMs = 0;
        // Reset peer timeout clock and open handback grace window so watchdog does not immediately snap back.
        peerEverSeen = false;
        lastPeerPacketMs = 0;
        maxObservedPeerGapMs = 0.0;
        handbackPending = true;
        handbackGraceUntilMs = now + 2500;

        BackupSyncPayload effective = payload;
        effective.valid = true;
        effective.takenOver = false;
        effective.manualTakeover = false;
        effective.handbackToMaster = true;
        if (effective.folderName.isEmpty())
            effective.folderName = peerLoadedFolder;
        latestLocalBackupPayload = effective;

        ++txSequence;
        statusJson = serializeBackupStatus(effective, localSessionId, txSequence);
        snap = buildSnapshotLocked(now);
    }

    if (statusJson.isNotEmpty())
        sendRawJson(statusJson, true);

    if (changed && onFailoverStateChanged)
    {
        auto fn = onFailoverStateChanged;
        dispatchCallback([fn, snap]() { fn(snap); });
    }
}

void RedundancySyncManager::reclaimMasterControl()
{
    MasterSyncPayload cached;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        cached = hasCachedMasterPayload ? latestMasterPayload : MasterSyncPayload {};
    }
    reclaimMasterControl(cached);
}

void RedundancySyncManager::reclaimMasterControl(const MasterSyncPayload& freshMasterPayload)
{
    bool changed = false;
    RedundancyStatusSnapshot snap;
    juce::String reclaimJson;
    const int64_t now = currentMonotonicMillis();

    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if (config.role != RedundancyRole::Master)
            return;

        if (masterYieldedToBackup)
        {
            masterYieldedToBackup = false;
            updateSuppressionAtomicsLocked();
            changed = true;
        }

        ++localReclaimId;
        reclaimPending = true;
        reclaimGraceUntilMs = now + 2500;

        MasterSyncPayload reclaimPayload = freshMasterPayload;
        reclaimPayload.eventKind = "reclaim";
        reclaimPayload.takeoverRequested = false;
        reclaimPayload.reclaimMaster = true;
        reclaimPayload.reclaimId = localReclaimId;

        latestMasterPayload = reclaimPayload;
        hasCachedMasterPayload = true;
        ++txSequence;
        lastMasterTxMs = now;
        reclaimJson = serializeMasterPayload(reclaimPayload, localSessionId, txSequence);

        snap = buildSnapshotLocked(now);
    }

    if (reclaimJson.isNotEmpty())
        sendRawJson(reclaimJson, true);

    if (changed && onFailoverStateChanged)
    {
        auto fn = onFailoverStateChanged;
        dispatchCallback([fn, snap]() { fn(snap); });
    }
}

void RedundancySyncManager::tickWatchdog(int64_t nowMs)
{
    const int64_t now = resolveNowMs(nowMs);
    bool changed = false;
    RedundancyStatusSnapshot snap;
    juce::String statusJson;

    {
        std::lock_guard<std::mutex> lock(stateMutex);
        const bool inHandbackGrace = handbackPending && (now < handbackGraceUntilMs);
        if (handbackPending && !inHandbackGrace)
            handbackPending = false;

        if (config.role == RedundancyRole::Backup && peerEverSeen && !backupHasTakenOver && !inHandbackGrace)
        {
            const int64_t ageMs = now - lastPeerPacketMs;
            if (ageMs >= static_cast<int64_t>(config.failoverTimeoutMs))
            {
                if (config.backupOutputMode == BackupOutputMode::DirectStandbyAutoTakeover)
                {
                    backupHasTakenOver = true;
                    backupFailoverAlertPending = false;
                    lastTakeoverReason = "Master-Timeout (" + juce::String(ageMs) + " ms)";
                    updateSuppressionAtomicsLocked();
                    changed = true;
                    BackupSyncPayload reply = latestLocalBackupPayload;
                    reply.valid = true;
                    reply.takenOver = true;
                    reply.manualTakeover = false;
                    reply.handbackToMaster = false;
                    if (reply.folderName.isEmpty())
                    {
                        reply.folderName = peerLoadedFolder;
                        reply.playing = peerPlaying;
                    }
                    ++txSequence;
                    statusJson = serializeBackupStatus(reply, localSessionId, txSequence);
                }
                else if (config.backupOutputMode == BackupOutputMode::DirectStandbyManualTakeover
                         && !backupFailoverAlertPending)
                {
                    backupFailoverAlertPending = true;
                    changed = true;
                }
            }
        }
        snap = buildSnapshotLocked(now);
    }

    if (statusJson.isNotEmpty())
        sendRawJson(statusJson, true);

    if (changed && onFailoverStateChanged)
    {
        auto fn = onFailoverStateChanged;
        dispatchCallback([fn, snap]() { fn(snap); });
    }
}

void RedundancySyncManager::processIncomingPacketForTest(const juce::String& jsonText,
                                                         const juce::String& senderIp,
                                                         int64_t nowMs)
{
    handleIncomingPacket(jsonText, senderIp, resolveNowMs(nowMs));
}

void RedundancySyncManager::handleIncomingPacket(const juce::String& jsonText,
                                                 const juce::String& senderIp,
                                                 int64_t nowMs)
{
    const auto parsed = juce::JSON::parse(jsonText);
    const auto* obj = parsed.getDynamicObject();
    if (obj == nullptr)
        return;

    const uint64_t sid = static_cast<uint64_t>(obj->getProperty("sid").toString().getLargeIntValue());
    if (sid != 0 && sid == localSessionId)
        return;

    const uint64_t seq = static_cast<uint64_t>(obj->getProperty("seq").toString().getLargeIntValue());
    const juce::String kind = obj->getProperty("kind").toString();

    bool emitMasterPayload = false;
    MasterSyncPayload masterPayload;
    bool emitBackupState = false;
    bool emitBackupHandback = false;
    BackupSyncPayload backupPayload;
    bool emitFailover = false;
    RedundancyStatusSnapshot failoverSnap;
    juce::String replyBackupStatusJson;

    {
        std::lock_guard<std::mutex> lock(stateMutex);

        if (config.role == RedundancyRole::Backup && kind == "master_state")
        {
            if (sid != 0 && sid != lastPeerMasterSid)
            {
                lastPeerMasterSid = sid;
                lastPeerMasterSeq = 0;
            }
            if (seq != 0 && seq <= lastPeerMasterSeq && (nowMs - lastPeerPacketMs) < 3000)
                return;

            lastPeerMasterSeq = seq;
            if (peerEverSeen && lastPeerPacketMs > 0)
            {
                const double gap = static_cast<double>(std::max<int64_t>(0, nowMs - lastPeerPacketMs));
                if (gap < 60000.0)
                    maxObservedPeerGapMs = std::max(maxObservedPeerGapMs, gap);
            }
            peerEverSeen = true;
            lastPeerPacketMs = nowMs;
            peerIpAddress = senderIp;
            ++packetsReceived;

            masterPayload.eventKind          = obj->getProperty("ev").toString();
            masterPayload.playing            = static_cast<bool>(obj->getProperty("playing"));
            masterPayload.folderName         = obj->getProperty("folder").toString();
            masterPayload.programNumber      = std::max(1, static_cast<int>(obj->getProperty("prg")));
            masterPayload.positionSeconds    = std::max(0.0, static_cast<double>(obj->getProperty("pos")));
            masterPayload.playbackSpeed      = juce::jlimit(0.50, 1.50, static_cast<double>(obj->getProperty("speed")));
            masterPayload.hasStartCue        = static_cast<bool>(obj->getProperty("hasIn"));
            masterPayload.startCueSeconds    = std::max(0.0, static_cast<double>(obj->getProperty("inSec")));
            masterPayload.hasEndCue          = static_cast<bool>(obj->getProperty("hasOut"));
            masterPayload.endCueSeconds      = std::max(0.0, static_cast<double>(obj->getProperty("outSec")));
            masterPayload.masterAudioHealthy = obj->hasProperty("audioOk") ? static_cast<bool>(obj->getProperty("audioOk")) : true;
            masterPayload.takeoverRequested  = static_cast<bool>(obj->getProperty("takeover"));
            masterPayload.reclaimMaster      = static_cast<bool>(obj->getProperty("reclaim"));
            masterPayload.reclaimId          = obj->hasProperty("reclaimId")
                ? static_cast<uint64_t>(obj->getProperty("reclaimId").toString().getLargeIntValue())
                : 0ULL;

            if (const auto* trimsObj = obj->getProperty("trims").getDynamicObject())
            {
                for (const auto& prop : trimsObj->getProperties())
                    masterPayload.trackGainTrimDb[prop.name.toString()] = static_cast<float>(static_cast<double>(prop.value));
            }

            peerLoadedFolder = masterPayload.folderName;
            peerPlaying = masterPayload.playing;
            peerMasterAudioHealthy = masterPayload.masterAudioHealthy;

            if (masterPayload.reclaimMaster)
            {
                handbackPending = false;
                handbackGraceUntilMs = 0;

                const bool isNewReclaim = (masterPayload.reclaimId == 0 || masterPayload.reclaimId != lastHandledReclaimId);
                if (isNewReclaim)
                {
                    if (masterPayload.reclaimId != 0)
                        lastHandledReclaimId = masterPayload.reclaimId;

                    if (backupHasTakenOver || backupFailoverAlertPending)
                    {
                        backupHasTakenOver = false;
                        backupFailoverAlertPending = false;
                        manualTakeoverPending = false;
                        manualTakeoverGraceUntilMs = 0;
                        lastTakeoverReason.clear();
                        updateSuppressionAtomicsLocked();
                        emitFailover = true;
                    }

                    BackupSyncPayload reply = latestLocalBackupPayload;
                    reply.valid = true;
                    reply.takenOver = false;
                    reply.manualTakeover = false;
                    reply.handbackToMaster = false;
                    if (reply.folderName.isEmpty())
                        reply.folderName = peerLoadedFolder;
                    ++txSequence;
                    replyBackupStatusJson = serializeBackupStatus(reply, localSessionId, txSequence);
                }
            }
            else
            {
                const bool masterRequestsTakeover = masterPayload.takeoverRequested || !masterPayload.masterAudioHealthy;
                if (!masterRequestsTakeover)
                {
                    handbackPending = false;
                    handbackGraceUntilMs = 0;
                }

                if (masterRequestsTakeover && !backupHasTakenOver)
                {
                    if (config.backupOutputMode == BackupOutputMode::DirectStandbyAutoTakeover)
                    {
                        backupHasTakenOver = true;
                        backupFailoverAlertPending = false;
                        manualTakeoverPending = false;
                        manualTakeoverGraceUntilMs = 0;
                        lastTakeoverReason = masterPayload.takeoverRequested
                            ? "Master-Failover-Signal"
                            : "Master-Audio nicht aktiv";
                        updateSuppressionAtomicsLocked();
                        emitFailover = true;

                        BackupSyncPayload reply = latestLocalBackupPayload;
                        reply.valid = true;
                        reply.takenOver = true;
                        reply.manualTakeover = false;
                        reply.handbackToMaster = false;
                        if (reply.folderName.isEmpty())
                        {
                            reply.folderName = peerLoadedFolder;
                            reply.playing = peerPlaying;
                        }
                        ++txSequence;
                        replyBackupStatusJson = serializeBackupStatus(reply, localSessionId, txSequence);
                    }
                    else if (config.backupOutputMode == BackupOutputMode::DirectStandbyManualTakeover
                             && !backupFailoverAlertPending)
                    {
                        backupFailoverAlertPending = true;
                        emitFailover = true;
                    }
                }
                else if (backupFailoverAlertPending && !masterRequestsTakeover)
                {
                    backupFailoverAlertPending = false;
                    emitFailover = true;
                }
            }

            emitMasterPayload = !backupHasTakenOver;
            if (emitFailover)
                failoverSnap = buildSnapshotLocked(nowMs);
        }
        else if (config.role == RedundancyRole::Master && kind == "backup_status")
        {
            if (sid != 0 && sid != lastPeerBackupSid)
            {
                lastPeerBackupSid = sid;
                lastPeerBackupSeq = 0;
            }
            if (seq != 0 && seq <= lastPeerBackupSeq && (nowMs - lastPeerPacketMs) < 3000)
                return;

            lastPeerBackupSeq = seq;
            if (peerEverSeen && lastPeerPacketMs > 0)
            {
                const double gap = static_cast<double>(std::max<int64_t>(0, nowMs - lastPeerPacketMs));
                if (gap < 60000.0)
                    maxObservedPeerGapMs = std::max(maxObservedPeerGapMs, gap);
            }
            peerEverSeen = true;
            lastPeerPacketMs = nowMs;
            peerIpAddress = senderIp;
            ++packetsReceived;

            BackupSyncPayload parsedBackup;
            parsedBackup.valid            = true;
            parsedBackup.takenOver        = static_cast<bool>(obj->getProperty("takenOver"));
            parsedBackup.manualTakeover   = static_cast<bool>(obj->getProperty("manual"));
            parsedBackup.handbackToMaster = static_cast<bool>(obj->getProperty("handback"));
            parsedBackup.folderName       = obj->getProperty("folder").toString();
            parsedBackup.programNumber    = obj->hasProperty("prg") ? std::max(1, static_cast<int>(obj->getProperty("prg"))) : 1;
            parsedBackup.playing          = static_cast<bool>(obj->getProperty("playing"));
            parsedBackup.positionSeconds  = obj->hasProperty("pos") ? std::max(0.0, static_cast<double>(obj->getProperty("pos"))) : 0.0;
            parsedBackup.playbackSpeed    = obj->hasProperty("speed") ? juce::jlimit(0.50, 1.50, static_cast<double>(obj->getProperty("speed"))) : 1.0;
            parsedBackup.hasStartCue      = static_cast<bool>(obj->getProperty("hasIn"));
            parsedBackup.startCueSeconds  = obj->hasProperty("inSec") ? std::max(0.0, static_cast<double>(obj->getProperty("inSec"))) : 0.0;
            parsedBackup.hasEndCue        = static_cast<bool>(obj->getProperty("hasOut"));
            parsedBackup.endCueSeconds    = obj->hasProperty("outSec") ? std::max(0.0, static_cast<double>(obj->getProperty("outSec"))) : 0.0;
            parsedBackup.receivedAtMs     = nowMs;

            if (const auto* trimsObj = obj->getProperty("trims").getDynamicObject())
            {
                for (const auto& prop : trimsObj->getProperties())
                    parsedBackup.trackGainTrimDb[prop.name.toString()] = static_cast<float>(static_cast<double>(prop.value));
            }

            peerLoadedFolder = parsedBackup.folderName;
            peerPlaying = parsedBackup.playing;
            latestPeerBackupState = parsedBackup;

            if (!parsedBackup.takenOver)
            {
                reclaimPending = false;
                reclaimGraceUntilMs = 0;

                if (parsedBackup.handbackToMaster && masterYieldedToBackup)
                {
                    backupPayload = parsedBackup;
                    emitBackupHandback = true;
                }
            }
            else
            {
                if (!masterYieldedToBackup)
                {
                    // Während eines aktiven "Master wieder aktivieren"-Handshakes veraltete takenOver-Pakete ignorieren,
                    // außer der Backup wurde explizit manuell zur Übernahme gezwungen.
                    if (!parsedBackup.manualTakeover && reclaimPending && nowMs < reclaimGraceUntilMs)
                        return;

                    reclaimPending = false;
                    reclaimGraceUntilMs = 0;
                    // Split-Brain-Schutz: Wenn Backup bereits übernommen hat, geht Master bei LAN-Wiederkehr in Yield!
                    masterYieldedToBackup = true;
                    updateSuppressionAtomicsLocked();
                    emitFailover = true;
                    failoverSnap = buildSnapshotLocked(nowMs);
                }

                if (masterYieldedToBackup)
                {
                    backupPayload = parsedBackup;
                    emitBackupState = true;
                }
            }
        }
    }

    if (replyBackupStatusJson.isNotEmpty())
        sendRawJson(replyBackupStatusJson, true);

    if (emitMasterPayload && onMasterStateReceived)
    {
        auto fn = onMasterStateReceived;
        dispatchCallback([fn, masterPayload]() { fn(masterPayload); });
    }

    if (emitBackupState && onBackupStateReceived)
    {
        auto fn = onBackupStateReceived;
        dispatchCallback([fn, backupPayload]() { fn(backupPayload); });
    }

    if (emitBackupHandback && onBackupHandbackRequested)
    {
        auto fn = onBackupHandbackRequested;
        dispatchCallback([fn, backupPayload]() { fn(backupPayload); });
    }

    if (emitFailover && onFailoverStateChanged)
    {
        auto fn = onFailoverStateChanged;
        dispatchCallback([fn, failoverSnap]() { fn(failoverSnap); });
    }
}

RedundancyStatusSnapshot RedundancySyncManager::buildSnapshotLocked(int64_t nowMs) const
{
    RedundancyStatusSnapshot s;
    s.role = config.role;
    s.backupOutputMode = config.backupOutputMode;
    s.networkRunning = running.load(std::memory_order_acquire);
    s.peerIpAddress = peerIpAddress;
    s.peerLoadedFolder = peerLoadedFolder;
    s.peerPlaying = peerPlaying;
    s.backupHasTakenOver = backupHasTakenOver;
    s.backupFailoverAlertPending = backupFailoverAlertPending;
    s.masterYieldedToBackup = masterYieldedToBackup;
    s.masterAudioHealthy = peerMasterAudioHealthy;
    s.packetsSent = packetsSent;
    s.packetsReceived = packetsReceived;
    s.lastTakeoverReason = lastTakeoverReason;
    s.maxObservedPeerGapMs = maxObservedPeerGapMs;
    const bool targetIsBroadcast = (config.peerAddress == "255.255.255.255" || config.peerAddress.endsWith(".255"));
    s.usingDirectUnicast = targetIsBroadcast
                        && peerIpAddress.isNotEmpty()
                        && peerIpAddress != config.peerAddress
                        && peerIpAddress != "0.0.0.0";

    if (peerEverSeen && lastPeerPacketMs > 0)
    {
        const int64_t age = std::max<int64_t>(0, nowMs - lastPeerPacketMs);
        s.lastPeerPacketAgeMs = static_cast<double>(age);
        s.peerConnected = (age < static_cast<int64_t>(config.failoverTimeoutMs));
    }

    if (config.role == RedundancyRole::Off)
    {
        s.statusSummary = "Aus (Einzel-PC)";
    }
    else if (config.role == RedundancyRole::Master)
    {
        if (masterYieldedToBackup)
            s.statusSummary = juce::String::fromUTF8("MASTER STUMM (Backup hat übernommen)");
        else if (!s.networkRunning)
            s.statusSummary = "MASTER (Sync-Port blockiert)";
        else if (s.peerConnected)
            s.statusSummary = "MASTER aktiv -> Backup verbunden (" + peerIpAddress + ")";
        else
            s.statusSummary = "MASTER aktiv (warte auf Backup-PC...)";
    }
    else
    {
        if (backupHasTakenOver)
        {
            s.statusSummary = juce::String::fromUTF8("BACKUP AKTIV (ÜBERNOMMEN – Ausgänge offen)");
            if (lastTakeoverReason.isNotEmpty())
                s.statusSummary += " [" + lastTakeoverReason + "]";
        }
        else if (backupFailoverAlertPending)
            s.statusSummary = juce::String::fromUTF8("MASTER AUSGEFALLEN! (Manuelle Übernahme bereit)");
        else if (!s.networkRunning)
            s.statusSummary = "BACKUP (Sync-Port blockiert)";
        else if (s.peerConnected)
            s.statusSummary = (config.backupOutputMode == BackupOutputMode::HardwareSwitcherParallel)
                ? ("BACKUP parallel aktiv <- Master (" + peerIpAddress + ")")
                : ("BACKUP Standby (stumm) <- Master (" + peerIpAddress + ")");
        else
            s.statusSummary = "BACKUP wartet auf Master-PC...";
    }

    return s;
}

RedundancyStatusSnapshot RedundancySyncManager::getStatusSnapshot() const
{
    std::lock_guard<std::mutex> lock(stateMutex);
    return buildSnapshotLocked(currentMonotonicMillis());
}

BackupSyncPayload RedundancySyncManager::getLatestPeerBackupState() const
{
    std::lock_guard<std::mutex> lock(stateMutex);
    return latestPeerBackupState;
}

void RedundancySyncManager::dispatchCallback(std::function<void()> fn)
{
    if (!fn)
        return;

    if (dispatchOnMessageThread)
    {
        if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
        {
            juce::ignoreUnused(mm);
            juce::MessageManager::callAsync(std::move(fn));
            return;
        }
    }
    fn();
}

void RedundancySyncManager::run()
{
    char buffer[8192] {};

    while (!threadShouldExit() && running.load(std::memory_order_acquire))
    {
        juce::DatagramSocket* sockPtr = nullptr;
        juce::String keepaliveJson;
        bool isBackupRole = false;
        const int64_t nowMs = currentMonotonicMillis();
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            sockPtr = socket.get();
            isBackupRole = (config.role == RedundancyRole::Backup);

            // Hintergrund-Keepalive: Falls der UI-Thread (z. B. beim Fenster-Verschieben,
            // Menü-Öffnen oder Hardware-Scan unter Windows) kurz pausiert, sendet dieser
            // Netzwerk-Thread den Master-Heartbeat weiter, damit kein Fehl-Failover auslöst.
            if (sockPtr != nullptr
                && config.role == RedundancyRole::Master
                && hasCachedMasterPayload
                && !masterYieldedToBackup
                && (lastMasterTxMs == 0 || (nowMs - lastMasterTxMs) >= 45))
            {
                MasterSyncPayload ka = latestMasterPayload;
                ka.eventKind = "keepalive";
                ka.takeoverRequested = false;
                if (reclaimPending)
                {
                    if (nowMs < reclaimGraceUntilMs)
                    {
                        ka.reclaimMaster = true;
                        ka.reclaimId = localReclaimId;
                    }
                    else
                    {
                        reclaimPending = false;
                    }
                }
                ++txSequence;
                lastMasterTxMs = nowMs;
                keepaliveJson = serializeMasterPayload(ka, localSessionId, txSequence);
            }
        }
        if (sockPtr == nullptr)
            break;

        if (keepaliveJson.isNotEmpty())
            sendRawJson(keepaliveJson, false);

        const int ready = sockPtr->waitUntilReady(true, 20);
        if (ready > 0)
        {
            for (int drained = 0; drained < 64 && !threadShouldExit() && running.load(std::memory_order_acquire); ++drained)
            {
                if (drained > 0 && sockPtr->waitUntilReady(true, 0) <= 0)
                    break;

                juce::String senderIp;
                int senderPort = 0;
                const int bytesRead = sockPtr->read(buffer, static_cast<int>(sizeof(buffer)) - 1, false, senderIp, senderPort);
                if (bytesRead <= 0)
                    break;

                buffer[bytesRead] = '\0';
                handleIncomingPacket(juce::String::fromUTF8(buffer, bytesRead),
                                     senderIp,
                                     currentMonotonicMillis());
            }
        }

        if (isBackupRole && !threadShouldExit() && running.load(std::memory_order_acquire))
            tickWatchdog(currentMonotonicMillis());
    }
}

} // namespace stage
