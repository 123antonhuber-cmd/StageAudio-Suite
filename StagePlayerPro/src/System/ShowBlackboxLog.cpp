#include "ShowBlackboxLog.h"
#include <algorithm>

namespace stage
{

namespace
{

juce::String levelTag(BlackboxLevel lvl)
{
    switch (lvl)
    {
        case BlackboxLevel::Warning: return "WARN ";
        case BlackboxLevel::Error:   return "ERROR";
        case BlackboxLevel::Info:
        default:                     return "INFO ";
    }
}

} // namespace

juce::String BlackboxEntry::formatLine() const
{
    const juce::Time t(timestampMs);
    const int ms = static_cast<int>(timestampMs % 1000);
    const juce::String stamp = t.formatted("%Y-%m-%d %H:%M:%S")
                             + "." + juce::String::formatted("%03d", ms < 0 ? 0 : ms);
    return stamp + " [" + levelTag(level) + "] [" + category + "] " + message;
}

ShowBlackboxLog::ShowBlackboxLog()
    : juce::Thread("StagePlayer-BlackboxLog")
{
}

ShowBlackboxLog::~ShowBlackboxLog()
{
    stop();
}

ShowBlackboxLog& ShowBlackboxLog::instance()
{
    static ShowBlackboxLog singleton;
    return singleton;
}

juce::File ShowBlackboxLog::getDefaultLogDirectory()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("StagePlayerPro")
        .getChildFile("logs");
}

void ShowBlackboxLog::rotateOldLogs(const juce::File& dir)
{
    if (!dir.isDirectory())
        return;

    auto files = dir.findChildFiles(juce::File::findFiles, false, "stageplayer_*.log");
    if (files.size() <= kMaxLogFilesToKeep)
        return;

    std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b)
    {
        return a.getLastModificationTime() > b.getLastModificationTime();
    });

    for (int i = kMaxLogFilesToKeep; i < files.size(); ++i)
        files[i].deleteFile();
}

void ShowBlackboxLog::start(const juce::File& logDirectory)
{
    stop();

    if (!logDirectory.isDirectory())
        logDirectory.createDirectory();

    rotateOldLogs(logDirectory);

    const juce::String fileName = "stageplayer_"
        + juce::Time::getCurrentTime().formatted("%Y-%m-%d_%H%M%S")
        + ".log";

    {
        std::lock_guard<std::mutex> lock(queueMutex);
        logDir = logDirectory;
        currentLogFile = logDirectory.getChildFile(fileName);
    }

    running.store(true, std::memory_order_release);
    startThread(juce::Thread::Priority::low);
}

void ShowBlackboxLog::stop()
{
    if (running.exchange(false, std::memory_order_acq_rel) || isThreadRunning())
    {
        signalThreadShouldExit();
        wakeEvent.signal();
        stopThread(2500);
    }

    std::vector<BlackboxEntry> remaining;
    {
        std::lock_guard<std::mutex> lock(queueMutex);
        while (!pendingQueue.empty())
        {
            remaining.push_back(std::move(pendingQueue.front()));
            pendingQueue.pop_front();
        }
    }
    if (!remaining.empty())
        writeBatchToDisk(remaining);
    flushedEvent.signal();
}

void ShowBlackboxLog::log(BlackboxLevel level, const juce::String& category, const juce::String& message)
{
    BlackboxEntry entry;
    entry.timestampMs = juce::Time::currentTimeMillis();
    entry.level = level;
    entry.category = category.isNotEmpty() ? category : juce::String("SYSTEM");
    entry.message = message;

    {
        std::lock_guard<std::mutex> lock(queueMutex);
        if (pendingQueue.size() >= kMaxPendingEntries)
            pendingQueue.pop_front();
        pendingQueue.push_back(entry);

        if (recentRing.size() >= kMaxRecentEntries)
            recentRing.pop_front();
        recentRing.push_back(std::move(entry));
    }

    wakeEvent.signal();
}

void ShowBlackboxLog::flushSync(int timeoutMs)
{
    if (!isThreadRunning())
    {
        std::vector<BlackboxEntry> remaining;
        {
            std::lock_guard<std::mutex> lock(queueMutex);
            while (!pendingQueue.empty())
            {
                remaining.push_back(std::move(pendingQueue.front()));
                pendingQueue.pop_front();
            }
        }
        if (!remaining.empty())
            writeBatchToDisk(remaining);
        return;
    }

    const int64_t deadline = juce::Time::currentTimeMillis() + std::max(50, timeoutMs);
    while (juce::Time::currentTimeMillis() < deadline)
    {
        bool emptyNow = false;
        {
            std::lock_guard<std::mutex> lock(queueMutex);
            emptyNow = pendingQueue.empty();
        }
        if (emptyNow)
            break;

        flushedEvent.reset();
        wakeEvent.signal();
        flushedEvent.wait(50);
    }
}

std::vector<BlackboxEntry> ShowBlackboxLog::getRecentEntries() const
{
    std::lock_guard<std::mutex> lock(queueMutex);
    return { recentRing.begin(), recentRing.end() };
}

juce::File ShowBlackboxLog::getLogDirectory() const
{
    std::lock_guard<std::mutex> lock(queueMutex);
    return logDir;
}

juce::File ShowBlackboxLog::getCurrentLogFile() const
{
    std::lock_guard<std::mutex> lock(queueMutex);
    return currentLogFile;
}

void ShowBlackboxLog::writeBatchToDisk(const std::vector<BlackboxEntry>& batch)
{
    if (batch.empty())
        return;

    juce::File targetFile;
    {
        std::lock_guard<std::mutex> lock(queueMutex);
        targetFile = currentLogFile;
    }

    if (targetFile == juce::File())
        return;

    const auto parent = targetFile.getParentDirectory();
    if (!parent.isDirectory())
        parent.createDirectory();

    juce::String block;
    block.preallocateBytes(batch.size() * 96);
    for (const auto& e : batch)
    {
        block += e.formatLine();
        block += "\r\n";
    }

    targetFile.appendText(block, false, false, nullptr);
}

void ShowBlackboxLog::run()
{
    while (!threadShouldExit())
    {
        wakeEvent.wait(500);

        std::vector<BlackboxEntry> batch;
        {
            std::lock_guard<std::mutex> lock(queueMutex);
            while (!pendingQueue.empty())
            {
                batch.push_back(std::move(pendingQueue.front()));
                pendingQueue.pop_front();
            }
        }

        if (!batch.empty())
            writeBatchToDisk(batch);

        flushedEvent.signal();
    }
}

} // namespace stage
