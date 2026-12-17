#include "Midi/MidiInputManager.h"

#include <algorithm>
#include <sstream>
#ifndef _WIN32
#include <poll.h>
#endif

namespace stagelight::midi
{

namespace
{

#ifdef _WIN32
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
#else
struct AlsaPortInfo
{
    int client { 0 };
    int port { 0 };
    std::string name;
};

std::vector<AlsaPortInfo> listAlsaMidiPorts()
{
    std::vector<AlsaPortInfo> result;
    snd_seq_t* seq = nullptr;
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_INPUT, SND_SEQ_NONBLOCK) < 0 || seq == nullptr)
        return result;

    const int selfClient = snd_seq_client_id(seq);
    snd_seq_client_info_t* cinfo = nullptr;
    snd_seq_port_info_t* pinfo = nullptr;
    snd_seq_client_info_alloca(&cinfo);
    snd_seq_port_info_alloca(&pinfo);

    snd_seq_client_info_set_client(cinfo, -1);
    while (snd_seq_query_next_client(seq, cinfo) >= 0)
    {
        const int client = snd_seq_client_info_get_client(cinfo);
        if (client == 0 || client == selfClient)
            continue;

        const char* cname = snd_seq_client_info_get_name(cinfo);
        const std::string clientName = cname ? cname : ("Client " + std::to_string(client));

        snd_seq_port_info_set_client(pinfo, client);
        snd_seq_port_info_set_port(pinfo, -1);
        while (snd_seq_query_next_port(seq, pinfo) >= 0)
        {
            const unsigned int caps = snd_seq_port_info_get_capability(pinfo);
            constexpr unsigned int kNeeded = SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ;
            if ((caps & kNeeded) != kNeeded)
                continue;

            const char* pname = snd_seq_port_info_get_name(pinfo);
            const std::string portName = pname ? pname : "";
            AlsaPortInfo info;
            info.client = client;
            info.port = snd_seq_port_info_get_port(pinfo);
            info.name = (!portName.empty() && portName != clientName)
                ? (clientName + ": " + portName)
                : clientName;
            result.push_back(std::move(info));
        }
    }

    snd_seq_close(seq);
    return result;
}
#endif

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
#ifdef _WIN32
    const UINT count = midiInGetNumDevs();
    for (UINT i = 0; i < count; ++i)
    {
        MIDIINCAPSW caps {};
        if (midiInGetDevCapsW(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR)
            names.push_back(wideToUtf8(caps.szPname));
    }
#else
    for (const auto& p : listAlsaMidiPorts())
        names.push_back(p.name);
#endif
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

#ifdef _WIN32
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
#else
    const auto ports = listAlsaMidiPorts();
    if (index < 0 || static_cast<size_t>(index) >= ports.size())
    {
        std::lock_guard<std::mutex> lock(mutex_);
        lastError_ = "Ungueltiger MIDI-Port-Index";
        if (errOut)
            *errOut = lastError_;
        return false;
    }

    const AlsaPortInfo target = ports[static_cast<size_t>(index)];
    snd_seq_t* seq = nullptr;
    const int openRc = snd_seq_open(&seq, "default", SND_SEQ_OPEN_INPUT, SND_SEQ_NONBLOCK);
    if (openRc < 0 || seq == nullptr)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        lastError_ = std::string("ALSA Sequencer Fehler: ") + snd_strerror(openRc);
        if (errOut)
            *errOut = lastError_;
        return false;
    }

    snd_seq_set_client_name(seq, "StageLight");
    const int localPort = snd_seq_create_simple_port(
        seq,
        "MIDI In",
        SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
        SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    if (localPort < 0)
    {
        snd_seq_close(seq);
        std::lock_guard<std::mutex> lock(mutex_);
        lastError_ = std::string("ALSA Port konnte nicht erstellt werden: ") + snd_strerror(localPort);
        if (errOut)
            *errOut = lastError_;
        return false;
    }

    const int connRc = snd_seq_connect_from(seq, localPort, target.client, target.port);
    if (connRc < 0)
    {
        snd_seq_delete_simple_port(seq, localPort);
        snd_seq_close(seq);
        std::lock_guard<std::mutex> lock(mutex_);
        lastError_ = std::string("ALSA MIDI-Verbindung fehlgeschlagen: ") + snd_strerror(connRc);
        if (errOut)
            *errOut = lastError_;
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        seq_ = seq;
        localPort_ = localPort;
        activeDeviceName_ = target.name;
        lastError_.clear();
    }

    stopThread_.store(false, std::memory_order_release);
    readerThread_ = std::thread(&MidiInputManager::readerLoop, this);
    return true;
#endif
}

void MidiInputManager::close()
{
#ifdef _WIN32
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
#else
    stopThread_.store(true, std::memory_order_release);
    if (readerThread_.joinable())
        readerThread_.join();

    snd_seq_t* seqToClose = nullptr;
    int portToDelete = -1;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        seqToClose = seq_;
        portToDelete = localPort_;
        seq_ = nullptr;
        localPort_ = -1;
        activeDeviceName_.clear();
    }
    if (seqToClose != nullptr)
    {
        if (portToDelete >= 0)
            snd_seq_delete_simple_port(seqToClose, portToDelete);
        snd_seq_close(seqToClose);
    }
#endif
}

#ifdef _WIN32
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
#else
void MidiInputManager::readerLoop()
{
    const int npfd = snd_seq_poll_descriptors_count(seq_, POLLIN);
    if (npfd <= 0)
        return;

    std::vector<pollfd> pfds(static_cast<size_t>(npfd));
    while (!stopThread_.load(std::memory_order_acquire))
    {
        snd_seq_poll_descriptors(seq_, pfds.data(), static_cast<unsigned int>(pfds.size()), POLLIN);
        const int rc = ::poll(pfds.data(), static_cast<nfds_t>(pfds.size()), 100);
        if (rc <= 0)
            continue;

        snd_seq_event_t* ev = nullptr;
        while (snd_seq_event_input(seq_, &ev) >= 0 && ev != nullptr)
        {
            uint32_t rawMsg = 0;
            switch (ev->type)
            {
                case SND_SEQ_EVENT_NOTEON:
                    rawMsg = static_cast<uint32_t>((0x90u | (ev->data.note.channel & 0x0Fu))
                                                   | ((ev->data.note.note & 0x7Fu) << 8)
                                                   | ((ev->data.note.velocity & 0x7Fu) << 16));
                    break;
                case SND_SEQ_EVENT_NOTEOFF:
                    rawMsg = static_cast<uint32_t>((0x80u | (ev->data.note.channel & 0x0Fu))
                                                   | ((ev->data.note.note & 0x7Fu) << 8)
                                                   | ((ev->data.note.velocity & 0x7Fu) << 16));
                    break;
                case SND_SEQ_EVENT_CONTROLLER:
                    rawMsg = static_cast<uint32_t>((0xB0u | (ev->data.control.channel & 0x0Fu))
                                                   | ((ev->data.control.param & 0x7Fu) << 8)
                                                   | ((ev->data.control.value & 0x7Fu) << 16));
                    break;
                case SND_SEQ_EVENT_PGMCHANGE:
                    rawMsg = static_cast<uint32_t>((0xC0u | (ev->data.control.channel & 0x0Fu))
                                                   | ((ev->data.control.value & 0x7Fu) << 8));
                    break;
                case SND_SEQ_EVENT_CLOCK:
                    rawMsg = 0xF8u;
                    break;
                case SND_SEQ_EVENT_START:
                    rawMsg = 0xFAu;
                    break;
                case SND_SEQ_EVENT_STOP:
                    rawMsg = 0xFCu;
                    break;
                default:
                    break;
            }
            if (rawMsg != 0)
                handleShortMessage(rawMsg);
        }
    }
}
#endif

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
#ifdef _WIN32
    return handle_ != nullptr;
#else
    return seq_ != nullptr;
#endif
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
