#include "Midi/MidiInputManager.h"

#include <algorithm>
#include <sstream>

namespace stagelight::midi
{

namespace
{

std::string wideToUtf8(const std::wstring& wide)
{
    if (wide.empty())
        return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0)
        return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::string formatMmResult(MMRESULT rc)
{
    wchar_t buf[256] {};
    if (midiInGetErrorTextW(rc, buf, 256) == MMSYSERR_NOERROR)
        return wideToUtf8(buf);
    return "WinMM Fehler " + std::to_string(rc);
}

} // namespace

std::string MidiMessage::describe() const
{
    std::ostringstream oss;
    switch (kind)
    {
        case Kind::NoteOn:
            oss << "Ch " << channel << " NoteOn " << data1 << " vel=" << data2;
            break;
        case Kind::NoteOff:
            oss << "Ch " << channel << " NoteOff " << data1;
            break;
        case Kind::ControlChange:
            oss << "Ch " << channel << " CC " << data1 << "=" << data2;
            break;
        case Kind::ProgramChange:
            oss << "Ch " << channel << " PC #" << data1;
            break;
        case Kind::ClockTick:
            oss << "MIDI Clock";
            break;
        case Kind::ClockStart:
            oss << "MIDI Start";
            break;
        case Kind::ClockStop:
            oss << "MIDI Stop";
            break;
        default:
            oss << "Unknown";
            break;
    }
    return oss.str();
}

MidiInputManager::~MidiInputManager()
{
    close();
}

std::vector<std::string> MidiInputManager::listInputDevices()
{
    std::vector<std::string> names;
    const UINT count = midiInGetNumDevs();
    for (UINT i = 0; i < count; ++i)
    {
        MIDIINCAPSW caps {};
        if (midiInGetDevCapsW(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR)
            names.push_back(wideToUtf8(caps.szPname));
    }
    return names;
}

MidiMessage MidiInputManager::parseShortMessage(uint32_t rawMsg) noexcept
{
    MidiMessage msg;
    const uint8_t status = static_cast<uint8_t>(rawMsg & 0xFFU);
    const uint8_t d1 = static_cast<uint8_t>((rawMsg >> 8) & 0x7FU);
    const uint8_t d2 = static_cast<uint8_t>((rawMsg >> 16) & 0x7FU);

    if (status == 0xF8U)
    {
        msg.kind = MidiMessage::Kind::ClockTick;
        return msg;
    }
    if (status == 0xFAU)
    {
        msg.kind = MidiMessage::Kind::ClockStart;
        return msg;
    }
    if (status == 0xFCU)
    {
        msg.kind = MidiMessage::Kind::ClockStop;
        return msg;
    }

    const uint8_t type = static_cast<uint8_t>(status & 0xF0U);
    msg.channel = static_cast<int>(status & 0x0FU) + 1;
    msg.data1 = static_cast<int>(d1);
    msg.data2 = static_cast<int>(d2);

    switch (type)
    {
        case 0x80U:
            msg.kind = MidiMessage::Kind::NoteOff;
            break;
        case 0x90U:
            msg.kind = (d2 == 0) ? MidiMessage::Kind::NoteOff : MidiMessage::Kind::NoteOn;
            break;
        case 0xB0U:
            msg.kind = MidiMessage::Kind::ControlChange;
            break;
        case 0xC0U:
            msg.kind = MidiMessage::Kind::ProgramChange;
            break;
        default:
            msg.kind = MidiMessage::Kind::Unknown;
            break;
    }
    return msg;
}

bool MidiInputManager::matchesChannel(int msgChannel, int filterChannel) noexcept
{
    if (filterChannel <= 0 || filterChannel > 16)
        return true; // Omni
    return msgChannel == filterChannel;
}

bool MidiInputManager::openByName(const std::string& name, std::string* errOut)
{
    if (name.empty())
    {
        if (errOut)
            *errOut = "Kein MIDI-Geraetename angegeben";
        return false;
    }

    const auto devices = listInputDevices();
    for (size_t i = 0; i < devices.size(); ++i)
    {
        if (devices[i] == name)
            return openByIndex(static_cast<int>(i), errOut);
    }

    std::lock_guard<std::mutex> lock(mutex_);
    lastError_ = "MIDI-Geraet nicht gefunden: " + name;
    if (errOut)
        *errOut = lastError_;
    return false;
}

bool MidiInputManager::openByIndex(int index, std::string* errOut)
{
    close();

    const UINT count = midiInGetNumDevs();
    if (index < 0 || static_cast<UINT>(index) >= count)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        lastError_ = "Ungueltiger MIDI-Port-Index";
        if (errOut)
            *errOut = lastError_;
        return false;
    }

    MIDIINCAPSW caps {};
    std::string devName = "MIDI In #" + std::to_string(index);
    if (midiInGetDevCapsW(static_cast<UINT>(index), &caps, sizeof(caps)) == MMSYSERR_NOERROR)
        devName = wideToUtf8(caps.szPname);

    HMIDIIN h = nullptr;
    const MMRESULT openRc = midiInOpen(
        &h,
        static_cast<UINT>(index),
        reinterpret_cast<DWORD_PTR>(&MidiInputManager::midiInProc),
        reinterpret_cast<DWORD_PTR>(this),
        CALLBACK_FUNCTION);

    if (openRc != MMSYSERR_NOERROR || h == nullptr)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        lastError_ = formatMmResult(openRc);
        if (errOut)
            *errOut = lastError_;
        return false;
    }

    const MMRESULT startRc = midiInStart(h);
    if (startRc != MMSYSERR_NOERROR)
    {
        midiInClose(h);
        std::lock_guard<std::mutex> lock(mutex_);
        lastError_ = formatMmResult(startRc);
        if (errOut)
            *errOut = lastError_;
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    handle_ = h;
    activeDeviceName_ = devName;
    lastError_.clear();
    return true;
}

void MidiInputManager::close()
{
    HMIDIIN hToClose = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        hToClose = handle_;
        handle_ = nullptr;
        activeDeviceName_.clear();
    }
    if (hToClose != nullptr)
    {
        midiInStop(hToClose);
        midiInReset(hToClose);
        midiInClose(hToClose);
    }
}

void CALLBACK MidiInputManager::midiInProc(
    HMIDIIN,
    UINT wMsg,
    DWORD_PTR dwInstance,
    DWORD_PTR dwParam1,
    DWORD_PTR)
{
    if (wMsg != MIM_DATA || dwInstance == 0)
        return;
    auto* self = reinterpret_cast<MidiInputManager*>(dwInstance);
    self->handleShortMessage(static_cast<uint32_t>(dwParam1));
}

void MidiInputManager::handleShortMessage(uint32_t rawMsg)
{
    const MidiMessage msg = parseShortMessage(rawMsg);
    if (msg.kind == MidiMessage::Kind::Unknown || msg.kind == MidiMessage::Kind::ClockTick)
        return;

    std::lock_guard<std::mutex> lock(mutex_);
    if (queue_.size() >= 128)
        queue_.pop_front();
    queue_.push_back(msg);
    lastEvent_ = msg.describe();
    ++rxCount_;
}

std::vector<MidiMessage> MidiInputManager::drainMessages()
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<MidiMessage> out(queue_.begin(), queue_.end());
    queue_.clear();
    return out;
}

bool MidiInputManager::isOpen() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return handle_ != nullptr;
}

std::string MidiInputManager::activeDeviceName() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return activeDeviceName_;
}

std::string MidiInputManager::lastEvent() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lastEvent_;
}

std::string MidiInputManager::lastError() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lastError_;
}

uint64_t MidiInputManager::rxCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return rxCount_;
}

} // namespace stagelight::midi
