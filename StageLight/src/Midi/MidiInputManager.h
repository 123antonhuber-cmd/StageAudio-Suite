#pragma once

#include "Util/PlatformWin32.h"

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifndef _WIN32
#include <alsa/asoundlib.h>
#endif

namespace stagelight::midi
{

struct MidiConfig
{
    bool enabled { true };
    std::string deviceName {};
    int channel { 0 }; // 0 = Omni, 1..16 = specific MIDI channel
    bool programChangeEnabled { true };
    int tapCc { 64 };      // -1 = disabled
    int beatOneCc { 65 };  // -1 = disabled
    int tapNote { -1 };    // -1 = disabled
};

struct MidiMessage
{
    enum class Kind
    {
        Unknown,
        NoteOn,
        NoteOff,
        ControlChange,
        ProgramChange,
        ClockTick,
        ClockStart,
        ClockStop
    };

    Kind kind { Kind::Unknown };
    int channel { 0 }; // 1..16 for channel voice messages
    int data1 { 0 };
    int data2 { 0 };

    std::string describe() const;
};

class MidiInputManager
{
public:
    MidiInputManager() = default;
    ~MidiInputManager();

    MidiInputManager(const MidiInputManager&) = delete;
    MidiInputManager& operator=(const MidiInputManager&) = delete;

    static std::vector<std::string> listInputDevices();
    static MidiMessage parseShortMessage(uint32_t rawMsg) noexcept;
    static bool matchesChannel(int msgChannel, int filterChannel) noexcept;

    bool openByName(const std::string& name, std::string* errOut = nullptr);
    bool openByIndex(int index, std::string* errOut = nullptr);
    void close();

    std::vector<MidiMessage> drainMessages();

    bool isOpen() const;
    std::string activeDeviceName() const;
    std::string lastEvent() const;
    std::string lastError() const;
    uint64_t rxCount() const;

private:
#ifdef _WIN32
    static void CALLBACK midiInProc(
        HMIDIIN hMidiIn,
        UINT wMsg,
        DWORD_PTR dwInstance,
        DWORD_PTR dwParam1,
        DWORD_PTR dwParam2);
#else
    void readerLoop();
#endif

    void handleShortMessage(uint32_t rawMsg);

    mutable std::mutex mutex_;
#ifdef _WIN32
    HMIDIIN handle_ { nullptr };
#else
    snd_seq_t* seq_ { nullptr };
    int localPort_ { -1 };
    std::atomic<bool> stopThread_ { false };
    std::thread readerThread_;
#endif
    std::string activeDeviceName_;
    std::string lastEvent_;
    std::string lastError_;
    uint64_t rxCount_ { 0 };
    std::deque<MidiMessage> queue_;
};

} // namespace stagelight::midi
