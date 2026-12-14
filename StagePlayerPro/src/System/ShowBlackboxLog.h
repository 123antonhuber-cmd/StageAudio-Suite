#pragma once

#include <juce_core/juce_core.h>
#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

namespace stage
{

enum class BlackboxLevel
{
    Info = 0,
    Warning = 1,
    Error = 2
};

struct BlackboxEntry
{
    int64_t timestampMs { 0 };
    BlackboxLevel level { BlackboxLevel::Info };
    juce::String category;
    juce::String message;

    juce::String formatLine() const;
};

class ShowBlackboxLog : private juce::Thread
{
public:
    ShowBlackboxLog();
    ~ShowBlackboxLog() override;

    static ShowBlackboxLog& instance();
    static juce::File getDefaultLogDirectory();

    void start(const juce::File& logDirectory);
    void stop();

    void log(BlackboxLevel level, const juce::String& category, const juce::String& message);
    void flushSync(int timeoutMs = 1500);

    std::vector<BlackboxEntry> getRecentEntries() const;
    juce::File getLogDirectory() const;
    juce::File getCurrentLogFile() const;
    bool isRunning() const noexcept { return running.load(std::memory_order_acquire); }

private:
    void run() override;
    void writeBatchToDisk(const std::vector<BlackboxEntry>& batch);
    void rotateOldLogs(const juce::File& dir);

    static constexpr size_t kMaxPendingEntries = 2048;
    static constexpr size_t kMaxRecentEntries = 300;
    static constexpr int kMaxLogFilesToKeep = 14;

    mutable std::mutex queueMutex;
    std::deque<BlackboxEntry> pendingQueue;
    std::deque<BlackboxEntry> recentRing;
    juce::File logDir;
    juce::File currentLogFile;

    juce::WaitableEvent wakeEvent;
    juce::WaitableEvent flushedEvent;
    std::atomic<bool> running { false };
};

} // namespace stage
