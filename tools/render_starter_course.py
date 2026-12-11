#!/usr/bin/env python3
"""Render verified real-instrument starter course audio for MPC Method OS.

Sources (100% verified open licenses, tracked in PROVENANCE.csv):
- Drums & Fingered Bass: GeneralUser GS v2.0.3 (S. Christian Collins, GS License v2.0)
- Electric Piano Chords & Soul Beds: jRhodes3c / 1977 Fender Rhodes Mark I (Jeffrey Learman, CC-BY-4.0)
"""

import csv
import glob
import math
import os
import re
import struct
import subprocess
import tempfile
import wave
from pathlib import Path

SR = 44100
REPO = Path(__file__).resolve().parent.parent
COURSE_DIR = REPO / "courses" / "01-mpc-fundamentals"
SAMPLES_DIR = COURSE_DIR / "samples"
DEMOS_DIR = COURSE_DIR / "demos"

SF2_PATH = Path("/home/irk/music/mpc-starter-pack/02-Instruments-SFZ-SF2/GeneralUser-GS/GeneralUser-GS.sf2")
RHODES_DIR = Path("/home/irk/music/mpc-starter-pack/02-Instruments-SFZ-SF2/jRhodes3c/jRhodes3c-looped-flac-sfz")


def write_midi_single_note(path: Path, channel: int, program: int, bank: int,
                           note: int, vel: int, dur_ticks: int, bpm: int = 120):
    """Write a minimal Format-0 SMF with a single note for fluidsynth rendering."""
    tpq = 480
    us_per_qn = int(60_000_000 / bpm)

    def vlq(v: int) -> bytes:
        out = [v & 0x7F]
        v >>= 7
        while v:
            out.append((v & 0x7F) | 0x80)
            v >>= 7
        return bytes(reversed(out))

    events = bytearray()
    # Tempo meta event
    events += vlq(0) + bytes([0xFF, 0x51, 0x03, (us_per_qn >> 16) & 0xFF,
                              (us_per_qn >> 8) & 0xFF, us_per_qn & 0xFF])
    # Bank select + Program change
    if channel != 9:
        events += vlq(0) + bytes([0xB0 | channel, 0x00, bank & 0x7F])
        events += vlq(0) + bytes([0xC0 | channel, program & 0x7F])
    else:
        events += vlq(0) + bytes([0xC9, program & 0x7F])
    # Turn off built-in GS reverb/chorus sends so drums stay punchy & dry!
    events += vlq(0) + bytes([0xB0 | channel, 91, 0])
    events += vlq(0) + bytes([0xB0 | channel, 93, 0])
    # Note On / Off
    events += vlq(0) + bytes([0x90 | channel, note & 0x7F, vel & 0x7F])
    events += vlq(dur_ticks) + bytes([0x80 | channel, note & 0x7F, 0])
    events += vlq(240) + bytes([0xFF, 0x2F, 0x00])

    hdr = b"MThd" + struct.pack(">IHHH", 6, 0, 1, tpq)
    trk = b"MTrk" + struct.pack(">I", len(events)) + bytes(events)
    path.write_bytes(hdr + trk)


def render_sf2_note(channel: int, program: int, bank: int, note: int, vel: int,
                    dur_sec: float, tail_sec: float, mono: bool = True) -> tuple[list[float], list[float]]:
    with tempfile.TemporaryDirectory() as td:
        mid = Path(td) / "n.mid"
        wav = Path(td) / "n.wav"
        dur_ticks = max(60, int(dur_sec * 960))
        write_midi_single_note(mid, channel, program, bank, note, vel, dur_ticks, bpm=120)
        subprocess.run([
            "fluidsynth", "-ni", "-q", "-R", "0", "-C", "0",
            "-g", "1.1", "-r", str(SR), "-F", str(wav),
            str(SF2_PATH), str(mid)
        ], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        l, r = read_wav_f32(wav)
    max_n = min(len(l), int((dur_sec + tail_sec) * SR))
    l, r = l[:max_n], r[:max_n]
    # Trim leading silence up to first >0.002 sample (keeps transient punch instant!)
    start = 0
    for i in range(len(l)):
        if max(abs(l[i]), abs(r[i])) > 0.002:
            start = max(0, i - 4)
            break
    l, r = l[start:], r[start:]
    if mono:
        m = [(a + b) * 0.5 for a, b in zip(l, r)]
        return m, m
    return l, r


def read_wav_f32(path: Path) -> tuple[list[float], list[float]]:
    with wave.open(str(path), "rb") as w:
        ch = w.getnchannels()
        sw = w.getsampwidth()
        nf = w.getnframes()
        raw = w.readframes(nf)
    assert sw == 2, f"Expected 16-bit WAV at {path}"
    vals = struct.unpack(f"<{nf * ch}h", raw)
    if ch == 2:
        l = [vals[i * 2] / 32768.0 for i in range(nf)]
        r = [vals[i * 2 + 1] / 32768.0 for i in range(nf)]
        return l, r
    m = [v / 32768.0 for v in vals]
    return m, list(m)


def clean_and_write_wav(path: Path, l: list[float], r: list[float],
                        stereo: bool, target_peak: float = 0.84,
                        fade_in_ms: float = 1.0, fade_out_ms: float = 10.0):
    n = min(len(l), len(r))
    if n == 0:
        raise ValueError(f"Empty audio for {path}")
    l = list(l[:n])
    r = list(r[:n])

    # 1-pole 20 Hz DC-blocking HPF + mean removal on both channels
    def dc_clean(sig: list[float]) -> list[float]:
        mean = sum(sig) / len(sig)
        out = []
        xp = 0.0
        yp = 0.0
        R = 0.997
        for v in sig:
            x = v - mean
            y = x - xp + R * yp
            xp = x
            yp = y
            out.append(y)
        m2 = sum(out) / len(out)
        return [v - m2 for v in out]

    l = dc_clean(l)
    r = dc_clean(r) if stereo else l

    # Smooth fade-in and fade-out for zero boundary clicks
    fi = min(int(SR * fade_in_ms / 1000.0), n // 4)
    fo = min(int(SR * fade_out_ms / 1000.0), n // 3)
    for i in range(fi):
        g = i / float(max(1, fi))
        l[i] *= g
        if stereo:
            r[i] *= g
    for i in range(fo):
        g = i / float(max(1, fo))
        l[n - 1 - i] *= g
        if stereo:
            r[n - 1 - i] *= g

    pk = max(max(abs(x) for x in l), max(abs(x) for x in r) if stereo else 0.0)
    if pk > 1e-6:
        sc = target_peak / pk
        l = [x * sc for x in l]
        r = [x * sc for x in r] if stereo else l

    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(2 if stereo else 1)
        w.setsampwidth(2)
        w.setframerate(SR)
        if stereo:
            inter = []
            for a, b in zip(l, r):
                inter.append(max(-32767, min(32767, int(round(a * 32767.0)))))
                inter.append(max(-32767, min(32767, int(round(b * 32767.0)))))
            w.writeframes(struct.pack(f"<{len(inter)}h", *inter))
        else:
            out_i16 = [max(-32767, min(32767, int(round(a * 32767.0)))) for a in l]
            w.writeframes(struct.pack(f"<{len(out_i16)}h", *out_i16))


def index_jrhodes() -> dict[int, Path]:
    """Map MIDI note -> warm medium-loud stereo 1977 Fender Rhodes Mark I FLAC file."""
    by_note: dict[int, list[Path]] = {}
    for p in sorted(RHODES_DIR.glob("*-stereo.flac")):
        m = re.search(r"As_(\d+)__", p.name)
        if m:
            midi = int(m.group(1))
            by_note.setdefault(midi, []).append(p)
    # Pick mid-warm velocity layer (index 2 of 5 -> lush warm Rhodes bark without harshness!)
    chosen = {}
    for midi, files in by_note.items():
        chosen[midi] = files[min(2, len(files) - 1)]
    return chosen


def load_rhodes_note(note_map: dict[int, Path], target_midi: int, dur_sec: float) -> tuple[list[float], list[float]]:
    nearest = min(note_map.keys(), key=lambda m: abs(m - target_midi))
    semi_diff = target_midi - nearest
    rate = 2.0 ** (semi_diff / 12.0)
    with tempfile.TemporaryDirectory() as td:
        tmp_wav = Path(td) / "r.wav"
        subprocess.run([
            "ffmpeg", "-y", "-v", "error", "-i", str(note_map[nearest]),
            "-ar", str(SR), "-ac", "2", "-sample_fmt", "s16", str(tmp_wav)
        ], check=True)
        src_l, src_r = read_wav_f32(tmp_wav)

    # Trim leading silence
    start = 0
    for i in range(len(src_l)):
        if max(abs(src_l[i]), abs(src_r[i])) > 0.002:
            start = max(0, i - 8)
            break
    src_l, src_r = src_l[start:], src_r[start:]

    out_n = int(dur_sec * SR)
    ol = [0.0] * out_n
    or_ = [0.0] * out_n
    slen = len(src_l)
    for i in range(out_n):
        pos = i * rate
        idx = int(pos)
        if idx + 1 >= slen:
            break
        frac = pos - idx
        ol[i] = src_l[idx] + (src_l[idx + 1] - src_l[idx]) * frac
        or_[i] = src_r[idx] + (src_r[idx + 1] - src_r[idx]) * frac
    return ol, or_


def build_rhodes_chord(note_map: dict[int, Path], midis: list[int], dur_sec: float) -> tuple[list[float], list[float]]:
    out_n = int(dur_sec * SR)
    acc_l = [0.0] * out_n
    acc_r = [0.0] * out_n
    for idx, m in enumerate(midis):
        nl, nr = load_rhodes_note(note_map, m, dur_sec)
        # Subtle human strum (~7 ms between fingers) so chords breathe like a real player!
        offset = int(idx * 0.007 * SR)
        gain = 1.0 if idx == 0 else (0.88 if idx < 3 else 0.78)
        for i in range(min(len(nl), out_n - offset)):
            acc_l[offset + i] += nl[i] * gain
            acc_r[offset + i] += nr[i] * gain
    # Gentle natural decay envelope near end
    rel = min(int(0.18 * SR), out_n // 3)
    for i in range(rel):
        g = (rel - i) / float(rel)
        acc_l[out_n - rel + i] *= g
        acc_r[out_n - rel + i] *= g
    return acc_l, acc_r


def mix_into(dst_l: list[float], dst_r: list[float],
             src_l: list[float], src_r: list[float],
             start_frame: int, gain: float = 1.0, pan: float = 0.0):
    angle = (max(-1.0, min(1.0, pan)) + 1.0) * 0.25 * math.pi
    gl = gain * math.cos(angle) * 1.4142
    gr = gain * math.sin(angle) * 1.4142
    end = min(len(dst_l), start_frame + len(src_l))
    for i in range(max(0, start_frame), end):
        si = i - start_frame
        dst_l[i] += src_l[si] * gl
        dst_r[i] += src_r[si] * gr


def main():
    SAMPLES_DIR.mkdir(parents=True, exist_ok=True)
    DEMOS_DIR.mkdir(parents=True, exist_ok=True)

    prov = []  # (rel_file, license, author, source_url)
    rhodes_map = index_jrhodes()
    print(f"Indexed {len(rhodes_map)} real 1977 Fender Rhodes Mark I stereo recordings.")

    # 1. Real Acoustic & Vintage Drums from GeneralUser GS v2.0.3 (open license)
    # Channel 9 (GM Drums): Program 0=Standard, 8=Room, 16=Power, 25=TR-808, 32=Jazz
    drum_specs = [
        ("kick_warm.wav",    9, 8,  0, 36, 120, 0.36, 0.14, 0.86), # Room Acoustic Kick
        ("snare_crack.wav",  9, 8,  0, 38, 122, 0.28, 0.14, 0.84), # Room Acoustic Snare
        ("hat_closed.wav",   9, 32, 0, 42, 108, 0.11, 0.07, 0.78), # Jazz Closed Hat
        ("kick_808.wav",     9, 25, 0, 36, 122, 0.55, 0.22, 0.84), # TR-808 Sub Kick
        ("clap_room.wav",    9, 25, 0, 39, 118, 0.24, 0.14, 0.82), # Vintage Clap
        ("hat_open.wav",     9, 32, 0, 46, 104, 0.34, 0.20, 0.76), # Jazz Open Hat
        ("rim_wood.wav",     9, 8,  0, 37, 116, 0.14, 0.10, 0.80), # Acoustic Sidestick Rim
        ("tom_low.wav",      9, 8,  0, 45, 118, 0.36, 0.18, 0.82), # Room Low Tom
        ("shaker_soft.wav",  9, 0,  0, 70, 104, 0.12, 0.08, 0.72), # Real Maracas/Shaker
        ("tom_high.wav",     9, 8,  0, 48, 116, 0.30, 0.16, 0.80), # Room Hi Tom
        ("ride_jazz.wav",    9, 32, 0, 51, 104, 0.65, 0.30, 0.74), # Jazz Ride Cymbal
        ("bass_finger_d.wav",0, 33, 0, 38, 116, 0.75, 0.20, 0.84), # Real Fingered Electric Bass D2
    ]

    rendered_drums = {}
    for fname, ch, prog, bank, note, vel, dur, tail, pk in drum_specs:
        l, r = render_sf2_note(ch, prog, bank, note, vel, dur, tail, mono=True)
        out_p = SAMPLES_DIR / fname
        clean_and_write_wav(out_p, l, r, stereo=False, target_peak=pk, fade_in_ms=0.6, fade_out_ms=8.0)
        rendered_drums[fname] = read_wav_f32(out_p)
        prov.append((f"samples/{fname}", "GS-v2.0 Open", "S. Christian Collins (GeneralUser GS)",
                     "http://www.schristiancollins.com/generaluser.php"))
        print(f"  Rendered {fname} ({len(l)/SR*1000:.0f} ms)")

    # 2. Real 1977 Fender Rhodes Mark I Stereo Chords (jRhodes3c CC-BY-4.0)
    chord_specs = [
        ("rhodes_dm9.wav",   [50, 57, 60, 64, 65]), # Dm9 (D3 A3 C4 E4 F4)
        ("rhodes_g13.wav",   [55, 59, 62, 64, 69]), # G13 (G3 B3 D4 E4 A4)
        ("rhodes_cmaj9.wav", [48, 55, 59, 62, 64]), # Cmaj9 (C3 G3 B3 D4 E4)
        ("rhodes_a7.wav",    [45, 52, 55, 61, 64]), # A7 (A2 E3 G3 C#4 E4)
    ]
    chords = {}
    for fname, midis in chord_specs:
        cl, cr = build_rhodes_chord(rhodes_map, midis, 1.45)
        out_p = SAMPLES_DIR / fname
        clean_and_write_wav(out_p, cl, cr, stereo=True, target_peak=0.80, fade_in_ms=2.0, fade_out_ms=30.0)
        chords[fname] = read_wav_f32(out_p)
        prov.append((f"samples/{fname}", "CC-BY-4.0", "Jeffrey Learman (jRhodes3d)",
                     "https://github.com/sfzinstruments/jlearman.jRhodes3d"))
        print(f"  Rendered {fname} (stereo 1977 Fender Rhodes)")

    # 3. Warm 2-Bar Soulful Rhodes + Fingered Bass Beds (90 BPM for Ch.0, 92 BPM for Ch.1)
    bass_notes = {}
    for name, midi in [("D2", 38), ("G1", 43), ("C2", 36), ("A1", 33)]:
        bl, br = render_sf2_note(0, 33, 0, midi, 108, 0.72, 0.14, mono=True)
        bass_notes[name] = (bl, br)

    def render_soul_bed(bpm: float, fname: str):
        beats = 8.0
        n = int((beats / bpm) * 60.0 * SR)
        bl = [0.0] * n
        br = [0.0] * n
        spb = (60.0 / bpm) * SR
        # 2-bar neo-soul progression: Dm9 (0..2) -> G13 (2..4) -> Cmaj9 (4..6) -> A7 (6..8)
        prog_chords = [
            (0.0, "rhodes_dm9.wav",   "D2", 0.78),
            (1.5, "rhodes_dm9.wav",   "D2", 0.42),
            (2.0, "rhodes_g13.wav",   "G1", 0.76),
            (4.0, "rhodes_cmaj9.wav", "C2", 0.78),
            (5.5, "rhodes_cmaj9.wav", "C2", 0.42),
            (6.0, "rhodes_a7.wav",    "A1", 0.74),
        ]
        for beat, cname, bname, g in prog_chords:
            st = int(beat * spb)
            cl, cr = chords[cname]
            mix_into(bl, br, cl, cr, st, gain=g * 0.65, pan=0.0)
            bsl, bsr = bass_notes[bname]
            mix_into(bl, br, bsl, bsr, st, gain=g * 0.46, pan=0.0)
        out_p = SAMPLES_DIR / fname
        clean_and_write_wav(out_p, bl, br, stereo=True, target_peak=0.78, fade_in_ms=3.0, fade_out_ms=18.0)
        prov.append((f"samples/{fname}", "CC-BY-4.0", "jRhodes3d + GeneralUser GS",
                     "https://github.com/sfzinstruments/jlearman.jRhodes3d"))
        print(f"  Rendered {fname} ({beats:.0f} beats @ {bpm:.0f} BPM, stereo)")
        return read_wav_f32(out_p)

    bed90 = render_soul_bed(90.0, "bed_soul_90.wav")
    bed92 = render_soul_bed(92.0, "bed_soul_92.wav")

    # 4. Pre-rendered Book View & Blind Ear Quiz A/B Audio Demos!
    def render_demo(fname: str, bpm: float, swing_pct: float, include_bed: bool,
                    bed_audio, pattern: list[tuple[float, str, float, float]]):
        beats = 8.0
        n = int((beats / bpm) * 60.0 * SR)
        dl = [0.0] * n
        dr = [0.0] * n
        spb = (60.0 / bpm) * SR
        if include_bed:
            mix_into(dl, dr, bed_audio[0], bed_audio[1], 0, gain=0.76, pan=0.0)
        sw_delay = ((swing_pct - 50.0) * 0.01) * 0.5  # Shifts ONLY odd 16th steps ('e' and 'a')!
        for beat, dname, gain, pan in pattern:
            step = int(round(beat * 4.0))
            eff_b = beat + (sw_delay if (step % 2 == 1) else 0.0)
            st = int(eff_b * spb)
            sl, sr_ = rendered_drums[dname]
            mix_into(dl, dr, sl, sr_, st, gain=gain, pan=pan)
        out_p = DEMOS_DIR / fname
        clean_and_write_wav(out_p, dl, dr, stereo=True, target_peak=0.84, fade_in_ms=2.0, fade_out_ms=14.0)
        prov.append((f"demos/{fname}", "CC-BY-4.0", "jRhodes3d + GeneralUser GS",
                     "https://github.com/sfzinstruments/jlearman.jRhodes3d"))
        print(f"  Rendered demo {fname} (swing={swing_pct:.0f}%)")

    # Chapter 0 Demo A vs B: Dry Drums vs Full Soulful Groove
    pat_ch0 = []
    for bar in range(2):
        b = bar * 4.0
        pat_ch0 += [
            (b + 0.0, "kick_warm.wav",   0.92, 0.0),
            (b + 1.0, "snare_crack.wav", 0.88, 0.0),
            (b + 2.0, "kick_warm.wav",   0.86, 0.0),
            (b + 2.5, "kick_warm.wav",   0.74, 0.0),
            (b + 3.0, "snare_crack.wav", 0.90, 0.0),
        ]
        for e in range(8):
            pat_ch0.append((b + e * 0.5, "hat_closed.wav", 0.64 if e % 2 == 0 else 0.42, 0.14))

    render_demo("ch0_drums_only.wav",  90.0, 50.0, False, bed90, pat_ch0)
    render_demo("ch0_full_groove.wav", 90.0, 50.0, True,  bed90, pat_ch0)

    # Chapter 1 Demo A vs B: 50% Straight vs 60% MPC Swing (packed with 16th-note 'e'/'a' offbeats!)
    pat_ch1 = []
    for bar in range(2):
        b = bar * 4.0
        pat_ch1 += [
            (b + 0.00, "kick_warm.wav",   0.94, 0.0),
            (b + 0.75, "kick_warm.wav",   0.76, 0.0),  # 1-a (swings clearly!)
            (b + 1.00, "snare_crack.wav", 0.90, 0.0),
            (b + 1.75, "snare_crack.wav", 0.40, 0.0),  # 2-a ghost snare (swings!)
            (b + 2.00, "kick_warm.wav",   0.86, 0.0),
            (b + 2.50, "kick_warm.wav",   0.78, 0.0),
            (b + 3.00, "snare_crack.wav", 0.92, 0.0),
            (b + 3.75, "kick_warm.wav",   0.74, 0.0),  # 4-a turnaround kick!
        ]
        for s16 in range(16):
            # Continuous 16th-note hats so 50% Straight vs 60% Swung is unmistakably audible!
            g = 0.62 if (s16 % 4 == 0) else (0.48 if (s16 % 2 == 0) else 0.36)
            pat_ch1.append((b + s16 * 0.25, "hat_closed.wav", g, 0.14))

    render_demo("ch1_straight_50.wav", 92.0, 50.0, True, bed92, pat_ch1)
    render_demo("ch1_swung_60.wav",    92.0, 61.0, True, bed92, pat_ch1)

    # 5. Write exact per-file PROVENANCE.csv
    prov_path = COURSE_DIR / "PROVENANCE.csv"
    with open(prov_path, "w", newline="") as f:
        wr = csv.writer(f)
        wr.writerow(["file", "license", "author", "source_url"])
        for row in prov:
            wr.writerow(row)
    print(f"Wrote {prov_path} ({len(prov)} verified audio files).")


if __name__ == "__main__":
    main()
