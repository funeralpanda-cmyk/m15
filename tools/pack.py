#!/usr/bin/env python3
"""Run python3 tools/pack.py from web/ after running ../m15 in its own directory.

stars.bin is a headerless sequence of <I6H records:
id, normalized top-left image x and y (0..65535), K, density × 10000,
V × 1000, I × 1000. density.png is registered to the full 157″ × 117.75″ frame.
"""
import csv
import math
from pathlib import Path
import struct
import zlib

HERE = Path(__file__).resolve().parents[1]
OUT = HERE / "assets"
W, H = 5120, 3840
SCALE = 157 / W
RECORD = struct.Struct("<I6H")
STOPS = [(0, "04091c"), (.05, "102846"), (.2, "0d646e"), (.5, "46a497"),
         (1, "c7bd77"), (2, "ffce79"), (5.2, "fff7dc")]


def density_grid():
    """Reproduce m15.cpp Density including contributions from outside the crop."""
    origin = 600
    side = 2 * origin + 1
    sigma = 2.2 * 4
    radius = math.ceil(4 * sigma)
    kernel = [math.exp(-.5 * (k / sigma)**2) for k in range(-radius, radius + 1)]
    norm = sum(kernel)
    kernel = [v / norm for v in kernel]
    ca, sa = math.cos(math.radians(16)), math.sin(math.radians(16))
    cos_dec = math.cos(math.radians(12.16700))
    # Only I < 18 stars contribute. Deposit the separable Gaussian in double
    # precision, clipping beyond the padded 1201 × 1201 lattice as in C++.
    grid = [[0.] * side for _ in range(side)]
    rows = tracers = 0
    with (HERE.parent / "M15.zpt").open() as catalog:
        for line in catalog:
            r = line.split()
            if not r or not r[0].isdigit():
                continue
            rows += 1
            v, i = float(r[9]), float(r[10])
            if not (10 < i < 18 and v > 10 and float(r[6]) <= .40 and -.4 < v-i < 3.3):
                continue
            tracers += 1
            west = (322.49304 - float(r[21])) * 3600 * cos_dec
            north = (float(r[22]) - 12.16700) * 3600
            x = math.floor(origin + 4 * (west*ca - north*sa) + .5)
            y = math.floor(origin + 4 * (west*sa + north*ca) + .5)
            if not (0 <= x < side and 0 <= y < side):
                continue
            xx = [(x + k - radius, w) for k, w in enumerate(kernel)
                  if 0 <= x + k - radius < side]
            for k, weight in enumerate(kernel):
                j = y + k - radius
                if 0 <= j < side:
                    row = grid[j]
                    factor = 16 * weight
                    for a, b in xx:
                        row[a] += factor * b
    if rows != 270678:
        raise ValueError(f"Expected 270678 M15.zpt rows, got {rows}")
    print(f"{tracers} tracer stars (including beyond frame); center {grid[origin][origin]:.5f}/arcsec²")

    def sample(px, py):
        # Continuous coordinates from the upper-left edge, in full-size pixels.
        u = origin + 4 * (px - W/2) * SCALE
        v = origin + 4 * (H/2 - py) * SCALE
        a, b = int(u), int(v)
        f, g = u-a, v-b
        return ((grid[b][a]*(1-f) + grid[b][a+1]*f)*(1-g)
                + (grid[b+1][a]*(1-f) + grid[b+1][a+1]*f)*g)

    return sample


def pack_catalog(sample):
    data = bytearray()
    seen = set()
    error = 0
    with (HERE.parent / "stars.csv").open(newline="") as f:
        for row in csv.DictReader(f):
            sid = int(row["id"])
            px, py = float(row["x_px"]) + .5, float(row["y_px"]) + .5
            rho = float(row["rho_Ilt18_arcsec-2"])
            if sid in seen or not (0 <= px <= W and 0 <= py <= H):
                raise ValueError(f"Invalid position or repeated ID {sid}")
            seen.add(sid)
            error = max(error, abs(sample(px, py) - rho))
            data.extend(RECORD.pack(
                sid, round(px/W*65535), round(py/H*65535), int(row["Tcolor_K"]),
                (round(rho*100000)+5)//10,
                round(float(row["V_mag"])*1000), round(float(row["I_mag"])*1000)))
    # CSV positions are rounded to 0.001 pixel and densities to 0.00001/arcsec².
    if len(seen) != 144833 or error > .0001:
        raise ValueError(f"Unexpected star count {len(seen)} or density difference {error}")
    (OUT / "stars.bin").write_bytes(data)
    print(f"{len(seen)} stars, {len(data)} bytes; max density error vs CSV {error:.8f}")


def stretch(rho):
    return min(1., math.log1p(20 * rho) / math.log(105))


def palette():
    stops = [(stretch(d), bytes.fromhex(color)) for d, color in STOPS]
    lut = bytearray()
    n = 0
    for i in range(65536):
        t = i/65535
        while t > stops[n+1][0]:
            n += 1
        a, c0 = stops[n]
        b, c1 = stops[n+1]
        f = (t-a)/(b-a)
        lut.extend(round(x + (y-x)*f) for x, y in zip(c0, c1))
    return lut


def chunk(name, payload):
    body = name + payload
    return struct.pack(">I", len(payload)) + body + struct.pack(">I", zlib.crc32(body))


def write_map(sample):
    w, h = W//5, H//5
    lut = palette()
    scan = bytearray()
    for j in range(h):
        scan.append(1)  # PNG Sub filter
        prev = [0, 0, 0]
        for i in range(w):
            rho = sample((i+.5)*5, (j+.5)*5)
            index = round(65535 * stretch(rho)) * 3
            for c in range(3):
                value = lut[index+c]
                scan.append((value-prev[c]) & 255)
                prev[c] = value
    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", struct.pack(">2I5B", w, h, 8, 2, 0, 0, 0))
           + chunk(b"sRGB", bytes([0]))
           + chunk(b"IDAT", zlib.compress(scan, 9)) + chunk(b"IEND", b""))
    (OUT / "density.png").write_bytes(png)
    print(f"{w}×{h} density map, {len(png)} bytes")
    for rho, color in STOPS:
        print(f"{rho:>5} stars/arcsec²  #{color} {stretch(rho):.3%}")


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    field = density_grid()
    pack_catalog(field)
    write_map(field)
