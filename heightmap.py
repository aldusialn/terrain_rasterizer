"""Convert a square crop from a float GeoTIFF to a 16-bit PGM."""

import argparse

import numpy as np
import tifffile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source")
    parser.add_argument("output")
    parser.add_argument("x", type=int)
    parser.add_argument("y", type=int)
    parser.add_argument("size", type=int)
    parser.add_argument("--step", type=int, default=1)
    args = parser.parse_args()

    dem = tifffile.imread(args.source)
    x, y, size, step = args.x, args.y, args.size, args.step
    if (dem.ndim != 2 or min(x, y) < 0 or size < 2 or step < 1
            or x + size > dem.shape[1] or y + size > dem.shape[0]):
        parser.error("crop must fit inside a single elevation grid")

    crop = dem[y:y + size, x:x + size]
    low, high = float(crop.min()), float(crop.max())
    if not np.isfinite([low, high]).all() or low <= -100_000 or high == low:
        parser.error("crop contains missing data or has no elevation range")

    samples = crop[::step, ::step]
    height, width = samples.shape
    if min(width, height) < 2 or max(width, height) > 4096:
        parser.error("output dimensions must be between 2 and 4096")
    pixels = np.rint((samples - low) / (high - low) * 65535).astype(">u2")
    with open(args.output, "wb") as out:
        out.write(f"P5\n{width} {height}\n65535\n".encode("ascii"))
        out.write(pixels.tobytes())
    print(f"{width}x{height}, source elevation {low:.1f} to {high:.1f} m")


if __name__ == "__main__":
    main()
