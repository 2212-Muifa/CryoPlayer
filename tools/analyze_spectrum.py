"""Inspect the player's 64-band stereo analysis from an f32le raw file."""

from __future__ import annotations

import argparse
import math
from pathlib import Path

import numpy as np


RATE = 48000
FFT_SIZE = 2048
BANDS = 64


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("raw")
    args = parser.parse_args()

    samples = np.fromfile(Path(args.raw), dtype="<f4").reshape(-1, 2)[: RATE * 8]
    window = np.hanning(FFT_SIZE).astype(np.float32)
    powers = np.zeros(BANDS, dtype=np.float64)
    frames = 0
    for start in range(0, len(samples) - FFT_SIZE + 1, FFT_SIZE // 2):
        block = samples[start : start + FFT_SIZE] * window[:, None]
        left = np.fft.rfft(block[:, 0])
        right = np.fft.rfft(block[:, 1])
        power = 0.5 * (np.abs(left) ** 2 + np.abs(right) ** 2)
        for band in range(BANDS):
            low = 32 * (18000 / 32) ** (band / BANDS)
            high = 32 * (18000 / 32) ** ((band + 1) / BANDS)
            first = max(1, int(math.floor(low / (RATE / FFT_SIZE))))
            last = min(FFT_SIZE // 2 - 1, int(math.ceil(high / (RATE / FFT_SIZE))))
            powers[band] += power[first : last + 1].sum()
        frames += 1

    powers /= max(1, frames)
    print("center_hz   amplitude_db   current_display   rms_db")
    for target in (32, 64, 125, 250, 500, 1000, 2000, 4000, 8000, 12000, 16000):
        band = min(
            BANDS - 1,
            round(math.log(target / 32) / math.log(18000 / 32) * BANDS),
        )
        center = math.sqrt(
            (32 * (18000 / 32) ** (band / BANDS))
            * (32 * (18000 / 32) ** ((band + 1) / BANDS))
        )
        amplitude = math.sqrt(powers[band]) / (FFT_SIZE * 0.25)
        db = 20 * math.log10(max(amplitude, 1e-6))
        display = max(0, min(1, (db + 80) / 80)) ** 0.45
        rms = 20 * math.log10(max(amplitude, 1e-9))
        print(f"{center:9.1f} {db:13.1f} {display:17.3f} {rms:10.1f}")


if __name__ == "__main__":
    main()
