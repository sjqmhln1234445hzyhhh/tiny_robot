"""生成一首 8-bit 小曲，放到 data/music/demo_8bit.wav。

用法（在项目根目录）：
    python tools/make_demo_wav.py
然后：
    pio run -t uploadfs
"""

import math
import os
import struct
import wave

SR = 22050
NOTE = 0.17  # 每个音的时长（秒）

# 音名 -> 频率
N = {
    "C5": 523.25, "D5": 587.33, "E5": 659.25, "F5": 698.46,
    "G5": 783.99, "A5": 880.00, "B5": 987.77,
    "C6": 1046.50, "D6": 1174.66, "E6": 1318.51, "G6": 1567.98,
    "C4": 261.63, "E4": 329.63, "G4": 392.00, "A4": 440.00,
    "R": 0.0,
}

# 主旋律：轻快、有点傻乎乎的 8-bit
melody = [
    "C5", "E5", "G5", "C6", "G5", "E5", "A5", "G5",
    "F5", "A5", "C6", "A5", "G5", "E5", "D5", "R",
    "C5", "E5", "G5", "C6", "D6", "C6", "A5", "G5",
    "E5", "G5", "A5", "G5", "E5", "D5", "C5", "R",
    "G5", "G5", "A5", "G5", "E5", "G5", "C6", "R",
    "A5", "G5", "E5", "D5", "E5", "G5", "A5", "R",
    "C6", "G5", "E5", "G5", "A5", "C6", "D6", "C6",
    "G5", "E5", "D5", "C5", "R", "R", "R", "R",
]

# 低音：每 4 个音换一次
bass = ["C4", "C4", "C4", "C4", "F5", "F5", "G5", "G5"] * 8


def square(phase):
    return 1.0 if (phase % 1.0) < 0.5 else -1.0


def env(t, dur):
    attack = 0.008
    release = 0.04
    if t < attack:
        return t / attack
    if t > dur - release:
        return max(0.0, (dur - t) / release)
    return 1.0


def main():
    samples = []
    total = len(melody)
    bass_step = 4

    for i, name in enumerate(melody):
        f = N[name]
        dur = NOTE
        n = int(SR * dur)
        bname = bass[min(i // bass_step, len(bass) - 1)]
        bf = N[bname]

        for k in range(n):
            t = k / SR
            v = 0.0
            if f > 0:
                # 主音 + 一点点高八度，听起来更亮
                vibe = 1.0 + 0.002 * math.sin(2 * math.pi * 5.5 * t)
                v += 0.16 * square(f * vibe * t)
                v += 0.035 * square(f * 2 * t)
            if bf > 0:
                v += 0.05 * square(bf * t)
            v *= env(t, dur)
            samples.append(v)

        # 音之间留一点点空隙
        gap = int(SR * 0.012)
        samples.extend([0.0] * gap)

    path = os.path.join(os.path.dirname(__file__), "..", "data", "music", "demo_8bit.wav")
    path = os.path.abspath(path)
    os.makedirs(os.path.dirname(path), exist_ok=True)

    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        for v in samples:
            v = max(-0.95, min(0.95, v))
            w.writeframesraw(struct.pack("<h", int(v * 32767)))

    print(f"wrote {path}  ({len(samples) / SR:.1f}s, {os.path.getsize(path)} bytes)")


if __name__ == "__main__":
    main()
