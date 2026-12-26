#!/usr/bin/env python3
"""Make the sounds that were computed instead of recorded:

  planet/Sound.ocg/Environment.ocg/WindLoop.ogg
  planet/Sound.ocg/Hits.ocg/Materials.ocg/Glass.ocg/GlassShatter.ogg

They replace recordings whose license forbids commercial use, unlike planet/COPYING. Needs numpy and
ffmpeg with libvorbis. Run it from anywhere; --out writes to another folder.
"""

import argparse
import subprocess
from pathlib import Path

import numpy as np

RATE = 44100
SOUNDS = Path(__file__).resolve().parents[2] / "planet" / "Sound.ocg"


def band_noise(rng, count, center, width):
    """Noise around a frequency (width in octaves). It is periodic, so it loops without a click."""
    freq = np.fft.rfftfreq(count, 1 / RATE)
    freq[0] = 1
    gain = np.exp(-0.5 * (np.log2(freq / center) / width) ** 2)
    gain[freq < 25] = 0
    phase = rng.uniform(0, 2 * np.pi, len(freq))
    noise = np.fft.irfft(gain * np.exp(1j * phase), count)
    return noise / np.std(noise)


def gusts(rng, count, slowest, fastest):
    """A slow, periodic curve from 0 to 1; slowest and fastest are waves per loop."""
    t = np.arange(count) / count
    curve = sum(rng.uniform(0.5, 1) * np.sin(2 * np.pi * (n * t + rng.uniform())) / n ** 0.5
                for n in range(slowest, fastest + 1))
    return (curve - curve.min()) / np.ptp(curve)


def wind(seconds=48):
    rng = np.random.default_rng(1)
    count = seconds * RATE
    strength = gusts(rng, count, 2, 11)
    channels = []
    for _ in range(2):
        flutter = 0.85 + 0.15 * gusts(rng, count, 60, 110)
        channels.append(flutter * (
            band_noise(rng, count, 210, 1.0) * (0.45 + 0.35 * strength)
            + band_noise(rng, count, 560, 0.5) * 0.8 * strength
            + band_noise(rng, count, 1050, 0.3) * 0.6 * strength ** 2
            + band_noise(rng, count, 2600, 0.8) * 0.06 * strength ** 2))
    sound = np.stack(channels, axis=1)
    return 0.0375 * sound / np.std(sound)


def glass(seconds=0.8):
    rng = np.random.default_rng(7)
    count = int(seconds * RATE)
    t = np.arange(count) / RATE
    sound = np.zeros((count, 2))

    def add(start, signal, pan):
        first = int(start * RATE)
        length = min(len(signal), count - first)
        sound[first:first + length] += signal[:length, None] * [np.sqrt(1 - pan), np.sqrt(pan)]

    # The crack
    crack = rng.normal(size=count) * np.exp(-t / 0.012)
    add(0, 1.6 * np.diff(crack, prepend=0), 0.5)
    # The blow under it
    add(0, 1.8 * np.sin(2 * np.pi * (75 * t + 1.5 * np.exp(-t / 0.02))) * np.exp(-t / 0.09), 0.5)
    # The pieces: each rings shortly with a few tones that do not fit together
    for number in range(90):
        start = 0 if number < 14 else min(rng.exponential(0.13), seconds - 0.05)
        base = rng.uniform(1500, 5200)
        ring = sum(rng.uniform(0.3, 1) * np.sin(2 * np.pi * base * ratio * t + rng.uniform(0, 6))
                   for ratio in (1, 1.52, 2.17, 2.83) if base * ratio < 17000)
        decay = rng.uniform(0.012, 0.07)
        add(start, rng.uniform(0.15, 0.6) * np.exp(-start * 3) * ring * np.exp(-t / decay), rng.uniform(0.25, 0.75))
    sound *= np.minimum(1, (seconds - t) / 0.1)[:, None]
    sound = np.tanh(2.5 * sound / np.abs(sound).max())
    return 0.95 * sound / np.abs(sound).max()


def write(path, sound):
    path.parent.mkdir(parents=True, exist_ok=True)
    data = (np.clip(sound, -1, 1) * 32767).astype("<i2").tobytes()
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", str(RATE), "-ac", "2", "-i", "-",
                    "-c:a", "libvorbis", "-q:a", "4", "-bitexact", str(path)], input=data, check=True)
    print(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", type=Path, default=SOUNDS)
    out = parser.parse_args().out
    write(out / "Environment.ocg" / "WindLoop.ogg", wind())
    write(out / "Hits.ocg" / "Materials.ocg" / "Glass.ocg" / "GlassShatter.ogg", glass())


if __name__ == "__main__":
    main()
