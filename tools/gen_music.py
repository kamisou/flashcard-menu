#!/usr/bin/env python3
"""Synthesizes the menu music into arm9/data (IMA ADPCM, one file per speaker).

An original bossa nova loop. Needs NumPy.
Usage: python3 tools/gen_music.py [--wav FILE]   (--wav also writes what the DS will play)
"""
import os, struct, sys, wave
import numpy as np

SYNTH_RATE = 32728     # rate the instruments are designed at
RATE = 32728           # rate stored in the ROM (MUSIC_RATE in main.c)
BPM, BARS = 112, 18
STEP = 60 / BPM / 4    # one 16th note, in seconds
N = int(round(BARS * 16 * STEP * SYNTH_RATE))
mix = np.zeros((N, 2))
rng = np.random.default_rng(7)

def freq(note):
    semitone = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}[note[0]]
    semitone += note.count('#') - note[1:].count('b')
    return 440 * 2 ** ((12 * (int(note[-1]) + 1) + semitone - 69) / 12)

def add(step, sound, volume, pan=0.0):
    """Mixes a sound at a position in 16ths. Tails wrap around, so the loop is seamless."""
    swing = 0.12 if int(step) % 4 in (1, 3) else 0
    i = (int(round((step + swing) * STEP * SYNTH_RATE)) + np.arange(len(sound))) % N
    np.add.at(mix[:, 0], i, sound * volume * (1 - pan))
    np.add.at(mix[:, 1], i, sound * volume * (1 + pan))

def time(seconds):
    return np.arange(int(seconds * SYNTH_RATE)) / SYNTH_RATE

def gate(t, hold, release):
    return np.minimum(t / .004, 1) * np.clip((hold + release - t) / release, 0, 1)

def epiano(note, steps):     # FM electric piano
    hold = steps * STEP
    t = time(hold + .12)
    p = 2 * np.pi * freq(note) * t
    s = np.sin(p + (1.1 * np.exp(-t / .25) + .25) * np.sin(p))
    return s * np.exp(-t / .7) * gate(t, hold, .12) * (1 + .08 * np.sin(2 * np.pi * 4.5 * t))

def vibes(note, steps):      # vibraphone
    hold = steps * STEP
    t = time(hold + .3)
    p = 2 * np.pi * freq(note) * t
    s = np.sin(p) + .22 * np.sin(4 * p) * np.exp(-t / .07) + .08 * np.sin(2 * p)
    return s * np.exp(-t / .6) * gate(t, hold, .3) * (1 + .15 * np.sin(2 * np.pi * 5.5 * t))

def bass(note, steps):
    hold = steps * STEP
    t = time(hold + .05)
    p = 2 * np.pi * freq(note) * t
    return (np.sin(p) + .3 * np.sin(2 * p) * np.exp(-t / .15)) * np.exp(-t / .5) * gate(t, hold, .05)

def shaker(step):
    t = time(.06)
    noise = np.diff(rng.uniform(-1, 1, len(t) + 1))
    add(step, noise * np.minimum(t / .012, 1) * np.exp(-t / .018), .022 if step % 4 == 2 else .011, .45)

def rim(step):
    t = time(.05)
    click = np.sin(2 * np.pi * 1750 * t) + .5 * rng.uniform(-1, 1, len(t))
    add(step, click * np.exp(-t / .007), .035, -.15)

def kick(step):
    t = time(.12)
    add(step, np.sin(2 * np.pi * np.cumsum(48 + 60 * np.exp(-t / .02)) / SYNTH_RATE) * np.exp(-t / .045), .13)

# Chords: (voicing, bass root, bass fifth)
Fmaj = (['A3', 'C4', 'E4', 'G4'], 'F2', 'C3')
Fm = (['Ab3', 'C4', 'D4', 'F4'], 'F2', 'C3')
Em = (['G3', 'B3', 'D4', 'E4'], 'E2', 'B2')
A7 = (['G3', 'C#4', 'E4', 'Bb4'], 'A2', 'E2')
Dm = (['F3', 'A3', 'C4', 'E4'], 'D2', 'A2')
G7 = (['F3', 'A3', 'B3', 'E4'], 'G2', 'D2')
C = (['E3', 'G3', 'B3', 'D4'], 'C2', 'G2')
C7 = (['E3', 'Bb3', 'D4', 'G4'], 'C2', 'G2')

# One or two chords per bar.
CHORDS = [[Fmaj], [Em, A7], [Dm], [G7], [C], [A7], [Dm], [G7, C7],
          [Fmaj], [Fm], [Em], [A7], [Dm], [G7], [C], [Dm, G7],
          [], []]    # the ending: resolution, then percussion alone

_ = None             # rest
# (note, length in 16ths)
MELODY = [
    [(_, 2), ('A4', 2), ('C5', 2), ('E5', 4), ('D5', 2), ('C5', 4)],
    [('B4', 4), ('G4', 2), (_, 2), ('C#5', 2), ('E5', 2), ('G5', 4)],
    [('F5', 6), ('E5', 2), ('D5', 2), ('A4', 4), (_, 2)],
    [(_, 8), ('B4', 2), ('D5', 2), ('F5', 2), ('A5', 2)],
    [('G5', 6), ('E5', 2), (_, 4), ('D5', 2), ('E5', 2)],
    [('G5', 3), ('E5', 3), ('C#5', 2), (_, 2), ('A4', 2), ('C#5', 4)],
    [('D5', 2), ('F5', 2), ('A5', 4), ('G5', 2), ('F5', 2), ('D5', 4)],
    [('E5', 6), (_, 2), (_, 4), ('G4', 2), ('Bb4', 2)],
    [('A4', 3), ('C5', 3), ('F5', 8), (_, 2)],
    [('Ab4', 3), ('C5', 3), ('F5', 4), ('D5', 4), (_, 2)],
    [('E5', 3), ('D5', 3), ('B4', 8), (_, 2)],
    [(_, 2), ('C#5', 2), ('E5', 2), ('G5', 2), ('Bb5', 4), ('A5', 4)],
    [('F5', 6), ('D5', 2), (_, 2), ('A4', 2), ('C5', 2), ('D5', 2)],
    [('E5', 4), ('D5', 2), ('B4', 4), ('G4', 2), (_, 4)],
    [('C5', 2), ('E5', 2), ('G5', 2), ('B5', 6), ('G5', 4)],
    [('F5', 2), ('E5', 2), ('D5', 4), ('B4', 4), ('G4', 4)],
    [],
    [],
]

def compose():
    for b, (chords, melody) in enumerate(zip(CHORDS, MELODY)):
        s = b * 16
        if b == 16:      # the melody comes to rest on C
            x = vibes('C5', 7)
            add(s, x, .14, .2)
            add(s + 3, x, .025, -.5)
            for j, note in enumerate(C[0]):
                add(s + j * .06, epiano(note, 7), .045, -.35)
            add(s, bass('C2', 6), .24)
        if b == 17:      # rim pickup into the top of the loop
            for step, volume in ((12, .02), (14, .028), (15, .035)):
                t = time(.05)
                add(s + step, np.sin(2 * np.pi * 1200 * t) * np.exp(-t / .012), volume, .1)

        pos, length = 0, 16 // max(len(chords), 1)
        for voicing, root, fifth in chords:
            for k in range(0, length, 8):
                for off, dur, note in ((0, 5, root), (6, 2, fifth), (8, 5, fifth), (14, 2, root)):
                    if off < 8:
                        add(s + pos + k + off, bass(note, dur), .24)
                    elif length == 16:
                        add(s + pos + k + off, bass(note, dur), .21)
            stabs = [(0, 3), (3, 2), (6, 3), (10, 2), (13, 2)] if length == 16 else [(0, 3), (3, 3), (6, 2)]
            for off, dur in stabs:
                for j, note in enumerate(voicing):
                    add(s + pos + off + j * .06, epiano(note, dur), .045, -.35)
            pos += length

        pos = 0
        for note, dur in melody:
            if note:
                x = vibes(note, dur)
                add(s + pos, x, .14, .2)
                add(s + pos + 3, x, .025, -.5)     # echo
            pos += dur

        for k in range(16):
            shaker(s + k)
        for k in ((0, 3, 6, 10, 13) if b % 2 == 0 else (2, 4, 8, 11, 14)):
            rim(s + k)
        for k in (0, 6, 8, 14):
            kick(s + k)

def resample(x, m):
    """Changes the length of a loop to m samples without breaking the seam."""
    return np.fft.irfft(np.fft.rfft(x)[:m // 2 + 1], m) * (m / len(x))

STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
         73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408,
         449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878,
         2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845,
         8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086,
         29794, 32767]
INDEX = [-1, -1, -1, -1, 2, 4, 6, 8]

def adpcm_step(code, value, index):
    """What the DS does with one 4 bit code."""
    step = STEPS[index]
    diff = step // 8 + (step // 4 if code & 1 else 0) + (step // 2 if code & 2 else 0) + (step if code & 4 else 0)
    value = max(value - diff, -32767) if code & 8 else min(value + diff, 32767)
    return value, max(0, min(88, index + INDEX[code & 7]))

def encode(pcm, value, index):
    codes = []
    for sample in pcm:
        diff = sample - value
        code = 8 if diff < 0 else 0
        code |= min(7, abs(diff) * 4 // STEPS[index])
        value, index = adpcm_step(code, value, index)
        codes.append(code)
    return codes, index

def adpcm(pcm):
    """IMA ADPCM block: 4 byte header, then two samples per byte, low nibble first."""
    first = pcm[0]
    _, index = encode(pcm[-2000:], pcm[-2000], 0)    # step size the loop arrives with
    codes, _ = encode(pcm, first, index)
    body = bytes(codes[i] | codes[i + 1] << 4 for i in range(0, len(codes), 2))
    return struct.pack("<hBB", first, index, 0) + body, codes, index

def decode(codes, value, index):
    out = []
    for code in codes:
        value, index = adpcm_step(code, value, index)
        out.append(value)
    return out

def main():
    compose()
    mix[:] *= 0.85 / np.abs(mix).max()
    m = int(round(N * RATE / SYNTH_RATE / 8)) * 8    # whole 32 bit words
    data_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "arm9", "data")
    os.makedirs(data_dir, exist_ok=True)
    played = []
    for channel, name in enumerate(("music_left", "music_right")):
        pcm = np.clip(np.round(resample(mix[:, channel], m) * 32767), -32767, 32767).astype(int).tolist()
        block, codes, index = adpcm(pcm)
        with open(os.path.join(data_dir, name + ".bin"), "wb") as f:
            f.write(block)
        out = np.array(decode(codes, pcm[0], index))
        error = out - np.array(pcm)
        print(f"{name}: {len(block)} bytes, {m / RATE:.2f} s, "
              f"SNR {10 * np.log10(np.mean(np.square(pcm)) / np.mean(np.square(error))):.1f} dB")
        played.append(out)
    if len(sys.argv) > 2 and sys.argv[1] == "--wav":
        with wave.open(sys.argv[2], "wb") as w:    # the loop twice, to hear the seam
            w.setparams((2, 2, RATE, 0, "NONE", ""))
            w.writeframes(np.tile(np.stack(played, 1), (2, 1)).astype("<i2").tobytes())

if __name__ == "__main__":
    main()
