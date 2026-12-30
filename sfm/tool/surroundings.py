"""Surroundings for things to reflect, for maps without cubemaps:   python surroundings.py <materials folder> [names...]
Every one is a room or a sky worked out from its lamps and surfaces, then blurred the way a rough surface sees it (GGX), one level for each mip."""
import struct
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

SIZE = 256


def directions(size):
    """Where every pixel of the six sides looks, in the order and turn of Direct3D."""
    a = (np.arange(size) + 0.5) / size * 2 - 1
    u, v = np.meshgrid(a, a)
    one = np.ones_like(u)
    d = np.stack([np.stack(f, -1) for f in ((one, -v, -u), (-one, -v, u), (u, one, v), (u, -one, -v), (u, -v, one), (-u, -v, -one))])
    return (d / np.linalg.norm(d, axis=-1, keepdims=True)).astype(np.float32)


def step(low, high, x):
    t = np.clip((x - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def grey(*c):
    return np.array(c if len(c) == 3 else c * 3, np.float32)


class Room:
    """The inside of a box, seen from its middle, with lamps and panels on its walls."""
    def __init__(self, d, size, walls, floor, ceiling):
        self.d, half = d, np.array(size, np.float32)
        t = np.min(half / np.maximum(np.abs(d), 1e-6), -1)
        self.p = d * t[..., None]
        which = np.argmin(half / np.maximum(np.abs(d), 1e-6), -1)
        up, down = (which == 2) & (d[..., 2] > 0), (which == 2) & (d[..., 2] < 0)
        self.c = np.where(up[..., None], ceiling, np.where(down[..., None], floor, walls)) * np.ones_like(d)
        # corners get less light
        near = np.sort(half - np.abs(self.p), -1)[..., 1]
        self.c = self.c * (0.45 + 0.55 * step(0, 1.6, near))[..., None]

    def panel(self, at, along, up, size, colour, soft=0.04, bars=None):
        """A flat shape anywhere in the room. bars: how many panes it has across and up."""
        at, along, up = (np.array(v, np.float32) for v in (at, along, up))
        n = np.cross(along, up)
        facing = self.d @ n
        t = (at @ n) / np.where(np.abs(facing) < 1e-6, 1e-6, facing)
        q = self.d * t[..., None] - at
        x, y = q @ along / size[0] * 2, q @ up / size[1] * 2
        k = (t > 0) * (1 - step(1 - soft, 1 + soft, np.abs(x))) * (1 - step(1 - soft, 1 + soft, np.abs(y)))
        if bars:
            for v, count in ((x, bars[0]), (y, bars[1])):
                edge = np.abs(((v + 1) / 2 * count + 0.5) % 1 - 0.5) / count
                k = k * step(0.012, 0.02, edge)
        shade = colour(x, y) if callable(colour) else np.array(colour, np.float32) * (1 - 0.25 * np.clip(x * x + y * y, 0, 1))[..., None]
        self.c = self.c * (1 - k[..., None]) + shade * k[..., None]


def studio(d):
    r = Room(d, (6, 6, 3.5), grey(0.10), grey(0.16), grey(0.05))
    r.panel((-3.5, 3, 2.2), (0.65, 0.76, 0), (0.3, -0.26, 0.92), (3.4, 2.4), grey(9, 8.8, 8.5))
    r.panel((4.6, 1.5, 0.6), (-0.31, 0.95, 0), (0, 0, 1), (0.7, 4.2), grey(5.2, 5.5, 6))
    r.panel((1.0, -5.0, 1.2), (1, 0, 0), (0, 0, 1), (4, 1.0), grey(2.2))
    r.panel((0, 0, 3.3), (1, 0, 0), (0, 1, 0), (2.4, 2.4), grey(3.2))
    return r.c


def tubes(d):
    r = Room(d, (8, 8, 3), grey(0.012, 0.013, 0.016), grey(0.02), grey(0.01))
    for x in (-3.6, -1.2, 1.2, 3.6):
        r.panel((x, 0, 2.9), (1, 0, 0), (0, 1, 0), (0.22, 11), grey(14, 14.5, 15), 0.12)
    for y in (-7.5, 7.5):
        r.panel((0, y, 0.2), (1, 0, 0), (0, 0, 1), (11, 0.12), grey(9, 9.5, 10), 0.2)
    return r.c


def loft(d):
    r = Room(d, (5, 7, 2.6), grey(0.30, 0.25, 0.20), grey(0.16, 0.10, 0.06), grey(0.34, 0.31, 0.27))
    sky = lambda x, y: np.stack([4.2 + 1.2 * y, 5.0 + 1.0 * y, 6.2 + 0.6 * y], -1).astype(np.float32) * step(-1.05, -0.35, y)[..., None] + grey(0.5, 0.55, 0.4)
    for y in (-4.2, 0, 4.2):
        r.panel((4.95, y, 0.35), (0, 1, 0), (0, 0, 1), (2.6, 3.2), sky, 0.01, (3, 4))
        r.panel((1.6, y, -2.55), (1, 0, 0), (0, 1, 0), (2.6, 1.9), grey(1.7, 1.45, 1.1), 0.12)
    r.panel((-4.9, 2.5, 0.2), (0, 1, 0), (0, 0, 1), (2.4, 1.6), grey(0.05, 0.06, 0.08), 0.01)
    r.panel((-3.8, -4.5, 0.6), (0.7, -0.7, 0), (0, 0, 1), (0.5, 0.45), grey(9, 5.4, 2.4), 0.3)
    return r.c


def noise(p, seed):
    """Smooth value noise in space, a few octaves."""
    rng, total, size = np.random.default_rng(seed), 0, 1.0
    table = rng.random((32, 32, 32)).astype(np.float32)
    for _ in range(6):
        q = p * (2.2 / size) + 100
        i = np.floor(q).astype(int)
        f = q - i
        f = f * f * (3 - 2 * f)
        v = 0
        for c in range(8):
            o = np.array([c & 1, c >> 1 & 1, c >> 2])
            v = v + table[tuple(((i + o) % 32)[..., k] for k in range(3))] * np.prod(np.where(o, f, 1 - f), -1)
        total, size = total + v * size, size / 2
    return total / 1.97


def outdoors(d, zenith, horizon, ground, sun, sun_colour, glow, cloud, cloud_colour):
    up = d[..., 2]
    sun = np.array(sun, np.float32) / np.linalg.norm(sun)
    near = np.clip(d @ sun, -1, 1)
    c = horizon + (zenith - horizon) * (np.clip(up, 0, 1) ** 0.45)[..., None]
    c = c + sun_colour * (glow * (np.exp((near - 1) * 9) * 0.02 + np.exp((near - 1) * 160) * 0.12))[..., None]
    flat = np.concatenate([d[..., :2] / (np.maximum(up, 0) + 0.18)[..., None], np.zeros_like(up)[..., None]], -1)
    much = step(1 - cloud, 1.25 - cloud, noise(flat * 0.55, 5)) * step(0.0, 0.16, up)
    c = c * (1 - much[..., None] * 0.9) + cloud_colour * (much * (0.75 + 0.5 * step(0.2, 1, near)))[..., None]
    c = c + sun_colour * (np.minimum(np.exp((near - 1) * 5200) * 60, 40) * (1 - 0.85 * much))[..., None]
    land = ground * (0.75 + 0.5 * noise(np.concatenate([d[..., :2] / np.maximum(-up, 0.03)[..., None], 0 * up[..., None]], -1) * 0.7, 9))[..., None]
    ridge = 0.035 + 0.05 * noise(np.stack([d[..., 0], d[..., 1], 0 * up], -1) * 2.2 / np.maximum(np.linalg.norm(d[..., :2], axis=-1), 0.05)[..., None], 3)
    land = np.where((up > -0.02)[..., None], ground * 0.35 + horizon * 0.06, land)
    return np.where((up > ridge)[..., None], c, land)


def day(d):
    return outdoors(d, grey(0.16, 0.36, 0.95), grey(0.75, 0.95, 1.2), grey(0.20, 0.19, 0.13), (0.5, -0.6, 0.75), grey(1.0, 0.93, 0.8), 6, 0.48, grey(1.7, 1.75, 1.85))


def overcast(d):
    return outdoors(d, grey(1.0, 1.05, 1.12), grey(0.62, 0.66, 0.70), grey(0.13, 0.13, 0.115), (0.3, 0.5, 0.8), grey(0.02), 20, 0.62, grey(1.35, 1.4, 1.46))


def sunset(d):
    return outdoors(d, grey(0.06, 0.10, 0.28), grey(1.05, 0.42, 0.17), grey(0.055, 0.04, 0.035), (0.9, 0.35, 0.11), grey(1.0, 0.45, 0.14), 26, 0.55, grey(1.1, 0.42, 0.30))


def street(d):
    rng = np.random.default_rng(12)
    r = Room(d, (9, 30, 9), grey(0.012, 0.014, 0.022), grey(0.02, 0.02, 0.024), grey(0.006, 0.009, 0.02))
    for side in (-1, 1):  # lit windows
        for y in np.arange(-24, 25, 3.0):
            for z in (-0.5, 2.2, 4.9, 7.6):
                if rng.random() < 0.42:
                    r.panel((side * 8.9, y, z), (0, 1, 0), (0, 0, 1), (1.4, 1.7), grey(*(np.array([1.5, 0.95, 0.45]) * rng.uniform(0.4, 1.7)).astype(np.float32).tolist()), 0.02, (2, 2))
        for y in (-18, -6, 6, 18):  # street lamps
            r.panel((side * 5.5, y, 4.6), (1, 0, 0), (0, 1, 0), (1.3, 0.5), grey(42, 25, 10), 0.3)
    r.panel((8.7, -4, 1.2), (0, 1, 0), (0, 0, 1), (4.2, 0.9), grey(9, 0.7, 2.6), 0.03)
    r.panel((-8.7, 5, 1.0), (0, 1, 0), (0, 0, 1), (3.2, 1.1), grey(0.5, 4.5, 8.5), 0.03)
    return r.c


def neon(d):
    r = Room(d, (6, 6, 3), grey(0.018, 0.01, 0.028), grey(0.03, 0.02, 0.04), grey(0.01, 0.008, 0.016))
    for at, along, size, c in (((-5.9, 0, 0.6), (0, 1, 0), (9, 0.16), (16, 1.2, 7)), ((5.9, 0, 0.6), (0, 1, 0), (9, 0.16), (1, 9, 16)), ((0, 5.9, 1.6), (1, 0, 0), (7, 0.14), (7, 1.5, 16)), ((0, -5.9, -0.4), (1, 0, 0), (7, 0.14), (16, 4, 1))):
        r.panel(at, along, (0, 0, 1), size, grey(*c), 0.15)
        r.panel(at, along, (0, 0, 1), (size[0] * 1.1, 2.4), lambda x, y, c=c: r.c + grey(*c) * (0.05 * np.exp(-6 * y * y) * np.clip(1 - x * x, 0, 1))[..., None], 0.4)
    r.panel((0, 0, 2.9), (1, 0, 0), (0, 1, 0), (1.6, 1.6), grey(1.2, 1.1, 1.6), 0.3)
    return r.c


ALL = dict(studio=studio, tubes=tubes, loft=loft, day=day, overcast=overcast, sunset=sunset, street=street, neon=neon)


def half(c):
    n = c.shape[1] // 2
    return c.reshape(6, n, 2, n, 2, 3).mean((2, 4))


def look_up(chain, d, level):
    """Nearest pixel of the level that covers as much as one sample stands for."""
    c = chain[level]
    n = c.shape[1]
    x, y, z = d[..., 0], d[..., 1], d[..., 2]
    a = np.abs(d)
    side = np.where((a[..., 0] >= a[..., 1]) & (a[..., 0] >= a[..., 2]), np.where(x > 0, 0, 1), np.where(a[..., 1] >= a[..., 2], np.where(y > 0, 2, 3), np.where(z > 0, 4, 5)))
    m = np.maximum(a.max(-1), 1e-6)
    u = np.choose(side, [-z, z, x, x, x, -x]) / m
    v = np.choose(side, [-y, -y, z, -z, -y, -y]) / m
    i, j = (np.clip(((k + 1) / 2 * n).astype(int), 0, n - 1) for k in (u, v))
    return c[side, j, i]


def blurred(chain, size, rough):
    """What a surface of this roughness sees in every direction."""
    n, count = directions(size), min(512, 8192 // size)
    helper = np.where(np.abs(n[..., 2:]) < 0.9, grey(0, 0, 1), grey(1, 0, 0))
    t = np.cross(helper, n)
    t /= np.linalg.norm(t, axis=-1, keepdims=True)
    b = np.cross(n, t)
    a2, total, weight = rough ** 4, 0, 0
    for i in range(count):
        e = (i + 0.5) / count
        turn = 2 * np.pi * (i * 0.6180339887 % 1)
        cos2 = (1 - e) / (1 + (a2 - 1) * e)
        ct, st = np.sqrt(cos2), np.sqrt(1 - cos2)
        lz = 2 * cos2 - 1
        if lz <= 0:
            continue
        chance = a2 / (np.pi * (cos2 * (a2 - 1) + 1) ** 2) / 4
        level = 0.5 * np.log2(max(1 / (count * chance) / (4 * np.pi / (6 * SIZE * SIZE)), 1)) + 1
        l = t * (2 * ct * st * np.cos(turn)) + b * (2 * ct * st * np.sin(turn)) + n * lz
        total, weight = total + look_up(chain, l, min(int(level + 0.5), len(chain) - 1)) * lz, weight + lz
    return total / weight


def write(path, mips):
    """A cubemap of half floats, VTF 7.2, smallest mip first."""
    size = mips[0].shape[1]
    header = struct.pack("<4s3I2HI2H4x3f4xfIBI2BH", b"VTF\0", 7, 2, 80, size, size, 0x4000 | 0x200 | 0xC | 2, 1, 0xffff, *mips[-1].mean((0, 1, 2)), 1, 24, len(mips), 0xffffffff, 0, 0, 1)
    with open(path, "wb") as f:
        f.write(header.ljust(80, b"\0"))
        for c in reversed(mips):
            f.write(np.concatenate([c, np.ones_like(c[..., :1])], -1).astype("<f2").tobytes())


def make(name, out):
    # drawn twice as fine, so that edges are smooth
    sharp = half(np.clip(ALL[name](directions(SIZE * 2)), 0, 200))
    chain = [sharp]
    while chain[-1].shape[1] > 1:
        chain.append(half(chain[-1]))
    levels = len(chain)
    # the shader takes level sqrt(rough) * (levels - 1.5) * 1.1 - 0.2
    mips = [sharp] + [blurred(chain, SIZE >> k, min(((k + 0.2) / (1.1 * (levels - 1.5))) ** 2, 1)) for k in range(1, levels)]
    out.mkdir(parents=True, exist_ok=True)
    write(out / f"{name}.hdr.vtf", mips)
    write(out / f"{name}.vtf", mips)
    show = lambda c: Image.fromarray((np.clip(c / (1 + c * 0.35), 0, 1) ** (1 / 2.2) * 255).astype(np.uint8))
    d = np.stack(np.meshgrid(np.linspace(-np.pi, np.pi, 512, endpoint=False), np.linspace(np.pi / 2, -np.pi / 2, 256)), -1)
    ball = np.stack([np.cos(d[..., 0]) * np.cos(d[..., 1]), np.sin(d[..., 0]) * np.cos(d[..., 1]), np.sin(d[..., 1])], -1)
    return name, np.vstack([np.array(show(look_up([sharp], ball, 0))), np.array(show(look_up([mips[4]], ball, 0)))])


if __name__ == "__main__":
    names = sys.argv[2:] or list(ALL)
    with ProcessPoolExecutor(6) as pool:
        made = list(pool.map(make, names, [Path(sys.argv[1]) / "luster_surroundings"] * len(names)))
    rows = [np.hstack([p for _, p in made[i:i + 4]] + [np.zeros_like(made[0][1])] * (max(0, 4 - len(made[i:i + 4])) if len(made) > 4 else 0)) for i in range(0, len(made), 4)]
    Image.fromarray(np.vstack(rows)).save(Path(__file__).parent.parent / "out/surroundings.png")
