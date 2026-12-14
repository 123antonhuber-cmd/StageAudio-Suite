#!/usr/bin/env python3
"""
Erzeugt einen sample-genauen 8-Takt-Testsong (120 BPM, 16.000 Sekunden)
mit allen 5 Audiospuren (click, cues, bass, backing, havarie) und
allen 3 Standard-MIDI-Spuren (tempo.mid, fx.mid, light.mid) zum sofortigen
Praxistest von Meilenstein 1.
"""

import math
import os
import struct
import wave


def write_wav_16bit(path: str, sample_rate: int, channels_data: list[list[float]]) -> None:
    num_channels = len(channels_data)
    num_frames = len(channels_data[0])
    raw = bytearray(num_frames * num_channels * 2)
    idx = 0
    for i in range(num_frames):
        for ch in range(num_channels):
            val = max(-1.0, min(1.0, channels_data[ch][i]))
            s16 = int(round(val * 32767.0))
            struct.pack_into("<h", raw, idx, s16)
            idx += 2

    with wave.open(path, "wb") as wf:
        wf.setnchannels(num_channels)
        wf.setsampwidth(2)
        wf.setframerate(sample_rate)
        wf.writeframes(raw)


def encode_vlq(value: int) -> bytes:
    buf = [value & 0x7F]
    value >>= 7
    while value > 0:
        buf.append((value & 0x7F) | 0x80)
        value >>= 7
    buf.reverse()
    return bytes(buf)


def write_smf_type0(path: str, ppq: int, tempo_us: int, events: list[tuple[int, bytes]]) -> None:
    """events: Liste von (absolute_tick, midi_bytes), automatisch nach Tick sortiert."""
    events_sorted = sorted(events, key=lambda x: x[0])
    track = bytearray()

    # Tempo Meta-Event bei Tick 0 (FF 51 03 tt tt tt)
    track.extend(b"\x00\xFF\x51\x03" + tempo_us.to_bytes(3, "big"))

    last_tick = 0
    for tick, payload in events_sorted:
        delta = max(0, tick - last_tick)
        last_tick = tick
        track.extend(encode_vlq(delta))
        track.extend(payload)

    # End of Track Meta-Event
    track.extend(b"\x00\xFF\x2F\x00")

    header = b"MThd" + struct.pack(">IHHH", 6, 0, 1, ppq)
    trk_chunk = b"MTrk" + struct.pack(">I", len(track)) + bytes(track)

    with open(path, "wb") as f:
        f.write(header + trk_chunk)


def generate_demo_song(out_dir: str, bpm: float = 120.0, use_aliases: bool = False) -> None:
    os.makedirs(out_dir, exist_ok=True)

    beat_sec = 60.0 / bpm
    num_bars = 8
    beats_total = num_bars * 4
    total_sec = beats_total * beat_sec

    sr_main = 48000
    n_main = int(sr_main * total_sec)

    # 1. click.wav / klick.wav (Stereo, 48 kHz) – Links = Metronom-Click, Rechts = Cue-Signale
    cues_old = os.path.join(out_dir, "cues.wav")
    if os.path.exists(cues_old):
        os.remove(cues_old)

    click_l = [0.0] * n_main
    cue_r   = [0.0] * n_main
    for beat in range(beats_total):
        start = int(beat * beat_sec * sr_main)
        freq = 1650.0 if (beat % 4 == 0) else 1050.0
        amp = 0.80 if (beat % 4 == 0) else 0.52
        click_len = int(0.032 * sr_main)
        for i in range(click_len):
            if start + i < n_main:
                env = math.exp(-i / (0.006 * sr_main))
                click_l[start + i] += amp * env * math.sin(2.0 * math.pi * freq * (i / sr_main))

    cue_beats = [(0, 660.0), (1, 660.0), (2, 880.0), (3, 1320.0),
                 (14, 784.0), (15, 1046.5)]
    for beat_idx, freq in cue_beats:
        start = int(beat_idx * beat_sec * sr_main)
        dur = int(0.11 * sr_main)
        for i in range(dur):
            if start + i < n_main:
                env = math.sin(math.pi * i / dur) * 0.65
                cue_r[start + i] += env * math.sin(2.0 * math.pi * freq * (i / sr_main))

    click_name = "klick.wav" if use_aliases else "click.wav"
    write_wav_16bit(os.path.join(out_dir, click_name), sr_main, [click_l, cue_r])

    # Harmonik ab Takt 2 (Takt 1 ist Einzähler): Am -> F -> C -> G (je 1 Takt, zweimal durchlaufen)
    bar_roots_hz = [
        0.0,     # Takt 1: Count-In (Stille für Instrumente)
        110.00,  # Takt 2: A2
        87.31,   # Takt 3: F2
        130.81,  # Takt 4: C3
        98.00,   # Takt 5: G2
        110.00,  # Takt 6: A2
        87.31,   # Takt 7: F2
        130.81,  # Takt 8: C3
    ]

    # 3. bass.wav (Stereo, bewusst 44.1 kHz zum Testen der automatischen Samplerate-Anpassung!)
    sr_bass = 44100
    n_bass = int(sr_bass * total_sec)
    bass_l = [0.0] * n_bass
    bass_r = [0.0] * n_bass
    eighth_sec = beat_sec * 0.5
    for step in range(beats_total * 2):
        bar = step // 8
        root = bar_roots_hz[bar]
        if root <= 0.0:
            continue
        start = int(step * eighth_sec * sr_bass)
        dur = int(eighth_sec * 0.86 * sr_bass)
        for i in range(dur):
            if start + i < n_bass:
                t = i / sr_bass
                env = min(1.0, i / (0.005 * sr_bass)) * math.exp(-t * 6.5)
                sig = 0.52 * env * (0.75 * math.sin(2.0 * math.pi * root * t)
                                    + 0.25 * math.sin(2.0 * math.pi * (root * 2.0) * t))
                bass_l[start + i] += sig
                bass_r[start + i] += sig
    write_wav_16bit(os.path.join(out_dir, "bass.wav"), sr_bass, [bass_l, bass_r])

    # 4. backing.wav (Stereo, 48 kHz) – breite Stereo-Akkord-Pads ab Takt 2
    back_l = [0.0] * n_main
    back_r = [0.0] * n_main
    chord_ratios = [
        [],
        [2.0, 2.4, 3.0],       # Am
        [2.0, 2.5, 3.0],       # F
        [2.0, 2.5, 3.0],       # C
        [2.0, 2.5, 3.0],       # G
        [2.0, 2.4, 3.0],       # Am
        [2.0, 2.5, 3.0],       # F
        [2.0, 2.5, 3.0],       # C
    ]
    bar_samples = int(4 * beat_sec * sr_main)
    for bar in range(1, num_bars):
        root = bar_roots_hz[bar]
        ratios = chord_ratios[bar]
        start = bar * bar_samples
        for i in range(bar_samples):
            if start + i >= n_main:
                break
            t = i / sr_main
            fade_in = min(1.0, i / (0.025 * sr_main))
            fade_out = min(1.0, (bar_samples - i) / (0.04 * sr_main))
            env = 0.22 * fade_in * fade_out
            s_l = 0.0
            s_r = 0.0
            for r_idx, ratio in enumerate(ratios):
                f = root * ratio
                s_l += math.sin(2.0 * math.pi * (f * 0.999) * t + r_idx * 0.4)
                s_r += math.sin(2.0 * math.pi * (f * 1.001) * t + r_idx * 0.9)
            back_l[start + i] = env * s_l
            back_r[start + i] = env * s_r
    write_wav_16bit(os.path.join(out_dir, "backing.wav"), sr_main, [back_l, back_r])

    # 5. havarie.wav (Stereo, 48 kHz) – Notfall-Vollmix inkl. Lead-Melodie + Backing + Bass-Anteil
    hav_l = [0.0] * n_main
    hav_r = [0.0] * n_main
    lead_notes_hz = [440.0, 523.25, 659.25, 587.33]
    for i in range(n_main):
        bar = i // bar_samples
        t = i / sr_main
        lead = 0.0
        if bar >= 1:
            beat_in_song = int(i / (beat_sec * sr_main))
            lf = lead_notes_hz[beat_in_song % len(lead_notes_hz)]
            beat_pos = (i % int(beat_sec * sr_main)) / sr_main
            lead = 0.22 * math.exp(-beat_pos * 4.0) * math.sin(2.0 * math.pi * lf * t)
        hav_l[i] = max(-0.95, min(0.95, back_l[i] * 0.85 + lead))
        hav_r[i] = max(-0.95, min(0.95, back_r[i] * 0.85 + lead * 0.9))
    hav_name = "playback.wav" if use_aliases else "havarie.wav"
    write_wav_16bit(os.path.join(out_dir, hav_name), sr_main, [hav_l, hav_r])

    # MIDI-Spuren (PPQ = 480)
    ppq = 480
    tempo_us = int(round(60_000_000.0 / bpm))

    # 6. tempo.mid – Tap-Tempo Impulse (Note C3 = 60 auf Kanal 1) auf jeder Viertelnote
    tempo_events: list[tuple[int, bytes]] = []
    for beat in range(beats_total):
        tick = beat * ppq
        tempo_events.append((tick, bytes([0x90, 60, 110])))
        tempo_events.append((tick + 60, bytes([0x80, 60, 0])))
    write_smf_type0(os.path.join(out_dir, "tempo.mid"), ppq, tempo_us, tempo_events)

    # 7. fx.mid / x32.mid – Schaltet Effekte an Taktgrenzen
    fx_events: list[tuple[int, bytes]] = [
        (0,            bytes([0xB1, 20, 0])),
        (4 * ppq,      bytes([0xB1, 20, 127])),
        (16 * ppq,     bytes([0xB1, 21, 127])),
        (28 * ppq,     bytes([0xB1, 20, 0])),
    ]
    fx_name = "x32.mid" if use_aliases else "fx.mid"
    write_smf_type0(os.path.join(out_dir, fx_name), ppq, tempo_us, fx_events)

    # 8. light.mid / licht.mid – Schaltet Lichtszenen pro Takt um
    light_events: list[tuple[int, bytes]] = []
    for bar in range(num_bars):
        tick = bar * 4 * ppq
        light_events.append((tick, bytes([0xC2, bar])))
        light_events.append((tick, bytes([0x92, 36 + bar, 100])))
        light_events.append((tick + 3 * ppq, bytes([0x82, 36 + bar, 0])))
    light_name = "licht.mid" if use_aliases else "light.mid"
    write_smf_type0(os.path.join(out_dir, light_name), ppq, tempo_us, light_events)

    print(f"Demo-Song erfolgreich erstellt in: {out_dir}")


if __name__ == "__main__":
    project_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    generate_demo_song(os.path.join(project_root, "DemoSongs", "001_Demo_Rock_120BPM"), bpm=120.0, use_aliases=False)
    generate_demo_song(os.path.join(project_root, "DemoSongs", "002_Demo_Groove_100BPM"), bpm=100.0, use_aliases=True)
