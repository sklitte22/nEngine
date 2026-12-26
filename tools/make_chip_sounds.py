#!/usr/bin/env python3
"""
Makes the engine's own 8-bit style sounds: chip instruments, a drum kit,
sound effects and a short demo song, all computed here (nothing recorded or
copied), so they are free to use in any game.

    python3 tools/make_chip_sounds.py [assets folder]

Default: template/common/assets (every new project gets them). Writes

    audio/samples/chip/*.wav   instruments: square waves, triangle, saw, noise, drums
    audio/sounds/*.wav         sound effects (tables/wav_table.h lists them)
    audio/songs/chip_demo.nsong  a song for the Sound Editor (open it, Save makes the .nseq)

Only the standard library (wave, struct, math, random).
"""
import math
import os
import random
import struct
import sys
import wave

RATE = 32000
C4 = 261.6255653
TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def midi_hz(n):
    return 440.0 * 2 ** ((n - 69) / 12)


def write_wav(path, samples, rate=RATE, loop=None, unity=60):
    """samples: floats -1..1. loop: (start, end) in frames, end exclusive."""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    pcm = b"".join(struct.pack("<h", max(-32768, min(32767, int(round(s * 32767))))) for s in samples)
    smpl = struct.pack("<9I", 0, 0, int(1e9 / rate), unity, 0, 0, 0, 1 if loop else 0, 0)
    if loop:
        smpl += struct.pack("<6I", 0, 0, loop[0], loop[1] - 1, 0, 0)
    fmt = struct.pack("<HHIIHH", 1, 1, rate, rate * 2, 2, 16)
    body = b"WAVE" + b"fmt " + struct.pack("<I", len(fmt)) + fmt
    body += b"smpl" + struct.pack("<I", len(smpl)) + smpl
    body += b"data" + struct.pack("<I", len(pcm)) + pcm
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", len(body)) + body)


# ---- instruments: one cycle that loops, 64 steps, at C4 --------------------
# The wav's rate is 64 x 261.63 Hz, so the cycle is C4 exactly.

CYCLE = 64
CYCLE_RATE = round(CYCLE * C4)  # 16744 Hz


def pulse(duty):
    high = int(CYCLE * duty)
    return [0.5 if i < high else -0.5 for i in range(CYCLE)]


def triangle():
    # 16 levels up and down, as old sound chips step it
    out = []
    for i in range(CYCLE):
        x = i / CYCLE
        v = 1 - 4 * abs(x - 0.5)  # -1..1
        out.append(round(v * 7.5 + 7.5) / 7.5 - 1)
    return [v * 0.6 for v in out]


def saw():
    return [(round((i / CYCLE) * 15) / 15 * 2 - 1) * 0.45 for i in range(CYCLE)]


def lfsr_noise(n, short=False, clock=1):
    """noise of a 15-bit shift register; short: the 93-step loop (metallic)"""
    reg = 1
    tap = 6 if short else 1
    out = []
    v = 0.0
    for i in range(n):
        if i % clock == 0:
            bit = (reg ^ (reg >> tap)) & 1
            reg = (reg >> 1) | (bit << 14)
            v = 0.4 if reg & 1 else -0.4
        out.append(v)
    return out


def instruments(root):
    d = os.path.join(root, "audio", "samples", "chip")
    for name, cyc in (("square_50", pulse(0.5)), ("square_25", pulse(0.25)), ("square_12", pulse(0.125)),
                      ("triangle", triangle()), ("saw", saw())):
        write_wav(os.path.join(d, name + ".wav"), cyc * 4, CYCLE_RATE, (0, CYCLE * 4), 60)
    # noise: a second that loops (pitch it up or down for hiss / rumble)
    write_wav(os.path.join(d, "noise.wav"), lfsr_noise(RATE), RATE, (0, RATE), 60)
    write_wav(os.path.join(d, "noise_metal.wav"), lfsr_noise(93 * 64, True), RATE, (0, 93 * 64), 60)


# ---- drums: one-shots, keys as General MIDI drums -------------------------

def env(i, n, power=1.0):
    return max(0.0, 1 - i / n) ** power


def drums(root):
    d = os.path.join(root, "audio", "samples", "chip")
    rnd = random.Random(7)
    noise = [rnd.uniform(-1, 1) for _ in range(RATE * 2)]

    def hp(xs):  # a little brighter: the difference of neighbours
        return [xs[i] - xs[i - 1] if i else xs[0] for i in range(len(xs))]

    # kick: a sine falling from 150 to 45 Hz
    n = int(RATE * 0.28)
    ph, kick = 0.0, []
    for i in range(n):
        f = 45 + 105 * math.exp(-i / (RATE * 0.03))
        ph += 2 * math.pi * f / RATE
        kick.append(math.sin(ph) * env(i, n, 1.5) * 0.9)
    write_wav(os.path.join(d, "kick.wav"), kick, RATE, None, 36)

    # snare: noise and a short tone
    n = int(RATE * 0.2)
    snare = [(noise[i] * 0.55 + math.sin(2 * math.pi * 190 * i / RATE) * 0.35 * env(i, n // 3)) * env(i, n, 2)
             for i in range(n)]
    write_wav(os.path.join(d, "snare.wav"), snare, RATE, None, 38)

    # hats: bright noise, short and long
    bright = hp(noise)
    n = int(RATE * 0.05)
    write_wav(os.path.join(d, "hat_closed.wav"), [bright[i] * 0.35 * env(i, n, 2) for i in range(n)], RATE, None, 42)
    n = int(RATE * 0.3)
    write_wav(os.path.join(d, "hat_open.wav"), [bright[i] * 0.3 * env(i, n, 1.5) for i in range(n)], RATE, None, 46)

    # tom: a sine falling from 220 to 120 Hz
    n = int(RATE * 0.25)
    ph, tom = 0.0, []
    for i in range(n):
        f = 120 + 100 * math.exp(-i / (RATE * 0.05))
        ph += 2 * math.pi * f / RATE
        tom.append(math.sin(ph) * env(i, n, 1.5) * 0.8)
    write_wav(os.path.join(d, "tom.wav"), tom, RATE, None, 45)

    # crash: long bright noise, held a little coarser (8-bit grit)
    n = int(RATE * 1.2)
    crash = []
    for i in range(n):
        crash.append(bright[(i // 2) % len(bright)] * 0.3 * env(i, n, 2))
    write_wav(os.path.join(d, "crash.wav"), crash, RATE, None, 49)


# ---- sound effects -------------------------------------------------------------

def square_at(phase, duty=0.5):
    return 0.5 if (phase % 1.0) < duty else -0.5


def tone(seconds, freq, duty=0.5, vol=0.6, decay=1.0, vibrato=0.0):
    """freq: Hz or a function of t (0..1) -> Hz"""
    n = int(RATE * seconds)
    ph, out = 0.0, []
    for i in range(n):
        t = i / n
        f = freq(t) if callable(freq) else freq
        if vibrato:
            f *= 1 + vibrato * math.sin(2 * math.pi * 12 * i / RATE)
        ph += f / RATE
        out.append(square_at(ph, duty) * vol * (1 - t) ** decay)
    return out


def sfx(root):
    d = os.path.join(root, "audio", "sounds")
    write = lambda name, s: write_wav(os.path.join(d, name + ".wav"), s, RATE, None, 60)

    write("jump", tone(0.18, lambda t: 260 + 520 * t, 0.25, 0.5, 1.2))
    write("coin", tone(0.06, midi_hz(83), 0.5, 0.45, 0) + tone(0.3, midi_hz(88), 0.5, 0.45, 1.5))
    write("select", tone(0.045, 1050, 0.5, 0.35, 0.5))
    write("confirm", tone(0.06, midi_hz(76), 0.25, 0.45, 0.2) + tone(0.14, midi_hz(83), 0.25, 0.45, 1.2))
    write("cancel", tone(0.06, midi_hz(71), 0.25, 0.45, 0.2) + tone(0.14, midi_hz(64), 0.25, 0.45, 1.2))
    write("shoot", tone(0.16, lambda t: 1300 * (1 - t) + 180 * t, 0.5, 0.45, 1.5))
    write("powerup", tone(0.55, lambda t: 300 * 2 ** (t * 2.0) * (1 + 0.25 * ((t * 24) % 1 < 0.5)), 0.5, 0.45, 1.0))

    # hurt: a falling buzz with noise
    rnd = random.Random(3)
    hit = tone(0.25, lambda t: 420 * (1 - t) + 90 * t, 0.5, 0.45, 1.5)
    hit = [h + rnd.uniform(-0.25, 0.25) * (1 - i / len(hit)) ** 3 for i, h in enumerate(hit)]
    write("hurt", hit)

    # explosion: noise held longer and longer (it gets lower), dying away
    n = int(RATE * 0.9)
    reg, v, out, hold = 1, 0.0, [], 0
    for i in range(n):
        t = i / n
        clock = 2 + int(40 * t)
        if hold <= 0:
            bit = (reg ^ (reg >> 1)) & 1
            reg = (reg >> 1) | (bit << 14)
            v = 0.6 if reg & 1 else -0.6
            hold = clock
        hold -= 1
        out.append(v * (1 - t) ** 2)
    write("explosion", out)

    # door / thud: a short low noise burst
    n = int(RATE * 0.15)
    reg, v, out = 1, 0.0, []
    for i in range(n):
        if i % 12 == 0:
            bit = (reg ^ (reg >> 1)) & 1
            reg = (reg >> 1) | (bit << 14)
            v = 0.5 if reg & 1 else -0.5
        out.append(v * env(i, n, 2))
    write("thud", out)


# ---- the demo song (a text file the Sound Editor opens) -----------------------

NOTE = {"C": 0, "C#": 1, "D": 2, "D#": 3, "E": 4, "F": 5, "F#": 6, "G": 7, "G#": 8, "A": 9, "A#": 10, "B": 11}


def n(name):
    """'A5' -> 81"""
    key = name[:-1]
    return (int(name[-1]) + 1) * 12 + NOTE[key]


def note_line(pitches, length, vel, hold):
    p = list(pitches) + [-1] * (4 - len(pitches))
    return "  note %d %d %d %d len %d vel %d hold %d" % (p[0], p[1], p[2], p[3], length, vel, hold)


def song(root):
    chords = [("A", ["A4", "C5", "E5"], "A2"), ("F", ["F4", "A4", "C5"], "F2"), ("C", ["C4", "E4", "G4"], "C3"),
              ("G", ["G4", "B4", "D5"], "G2"), ("A", ["A4", "C5", "E5"], "A2"), ("F", ["F4", "A4", "C5"], "F2"),
              ("G", ["G4", "B4", "D5"], "G2"), ("E", ["E4", "G#4", "B4"], "E2")]
    melody = [
        [("E5", 24), ("A5", 24), ("C6", 48), ("B5", 24), ("A5", 24), ("E5", 48)],
        [("F5", 48), ("A5", 24), ("C6", 24), ("A5", 48), ("F5", 48)],
        [("G5", 24), ("E5", 24), ("C5", 48), ("E5", 24), ("G5", 24), ("C6", 48)],
        [("B5", 48), ("D6", 24), ("B5", 24), ("G5", 96)],
        [("A5", 24), ("C6", 24), ("E6", 48), ("D6", 24), ("C6", 24), ("A5", 48)],
        [("C6", 48), ("A5", 48), ("F5", 24), ("A5", 24), ("C6", 48)],
        [("D6", 24), ("B5", 24), ("G5", 48), ("A5", 24), ("B5", 24), ("D6", 48)],
        [("G#5", 48), ("B5", 48), ("E6", 96)],
    ]
    L = ['nsong 2', '# made by tools/make_chip_sounds.py: open it in the Sound Editor (Tools > Sound Editor)',
         'name "chip_demo"', "tempo 140", "volume 110", "loop 1"]
    inst = lambda name, sample, a, d, s, r, full=0: L.append(
        'instrument "%s" "chip/%s.wav" base 60 attack %d decay %d sustain %d release %d full %d' % (name, sample, a, d, s, r, full))
    inst("lead", "square_25", 5, 400, 55, 90)
    inst("arp", "square_12", 0, 120, 25, 40)
    inst("bass", "triangle", 0, 0, 100, 40)
    L.append('instrument "drums" "chip/kick.wav" base 36 attack 0 decay 0 sustain 100 release 30 full 1')
    for sample, key in (("kick", 36), ("snare", 38), ("hat_closed", 42), ("tom", 45), ("hat_open", 46), ("crash", 49)):
        L.append('  zone "chip/%s.wav" lo %d hi %d base %d fine 0' % (sample, key, key, key))

    L.append('track "lead" inst 0 vol 100 pan 64 mute 0 solo 0')
    for bar in melody:
        for name, length in bar:
            L.append(note_line([n(name)], length, 100, 85))
    L.append("end")

    L.append('track "arp" inst 1 vol 70 pan 40 mute 0 solo 0')
    for _, tones, _ in chords:
        for k in range(16):
            L.append(note_line([n(tones[k % 3])], 12, 70, 80))
    L.append("end")

    L.append('track "bass" inst 2 vol 120 pan 64 mute 0 solo 0')
    for _, _, root_ in chords:
        for k in range(8):
            L.append(note_line([n(root_) + (12 if k % 2 else 0)], 24, 110, 70))
    L.append("end")

    L.append('track "drums" inst 3 vol 100 pan 80 mute 0 solo 0')
    for b in range(len(chords)):
        for k in range(8):
            hits = [42]
            if k in (0, 4):
                hits.append(36)
            if k in (2, 6):
                hits.append(38)
            if b == 0 and k == 0:
                hits = [49, 36]
            if b == len(chords) - 1 and k >= 6:
                hits = [45] if k == 6 else [45, 38]
            L.append(note_line(hits, 24, 100, 100))
    L.append("end")

    path = os.path.join(root, "audio", "songs", "chip_demo.nsong")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write("\n".join(L) + "\n")


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(TOP, "template", "common", "assets")
    instruments(root)
    drums(root)
    sfx(root)
    song(root)
    print("chip sounds written to", root)


if __name__ == "__main__":
    main()
