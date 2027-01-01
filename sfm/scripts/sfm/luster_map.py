"""Luster on the map: its floors, walls and ground.

A map has its own copies of many materials in its file, one for every cubemap. They only point at the material they were made from,
so one .vmt with that name in usermod changes all of them, now and after a restart."""
import cStringIO
import collections
import ctypes
import os
import re
import struct
import time
import zipfile

import sfmApp

import luster
from luster_parts import plugin

COPY_OF = re.compile(r"^maps/[^/]+/(.+?)(?:_-?\d+_-?\d+_-?\d+|_wvt_patch)$")
SHADERS = ("lightmappedgeneric", "worldvertextransition", "worldtwotextureblend", "unlitgeneric", "luster", "pbr")

maps = {}  # what was read of a map, by its path


class Map(object):
    """The materials in a .bsp file."""
    def __init__(self, path):
        with open(path, "rb") as f:
            head = f.read(8 + 64 * 16)
            lump = lambda i: struct.unpack_from("<2i", head, 8 + 16 * i)
            at, size = lump(43)
            f.seek(at)
            names = f.read(size).lower().replace("\\", "/").split("\0")
            at, size = lump(40)
            f.seek(at)
            self.pack = zipfile.ZipFile(cStringIO.StringIO(f.read(size)))
        self.packed = dict((name.lower(), name) for name in self.pack.namelist() if name.lower().endswith(".vmt"))
        self.names = collections.OrderedDict()  # the material: all names the map has for it
        for name in names:
            if not name or name.startswith("tools/"):
                continue
            made = COPY_OF.match(name)
            shader = self.load(name)[0]
            if shader and luster.stock(shader) in SHADERS:
                self.names.setdefault(made.group(1) if made else name, []).append(name)

    def text(self, name):
        path = self.packed.get("materials/%s.vmt" % name)
        if path:
            return self.pack.read(path)
        path = luster.original(name)
        if path:
            with open(path) as f:
                return f.read()

    def load(self, name):
        """(shader, keys) of a material before Luster, or (None, {})."""
        try:
            shader, keys = luster.parse(self.text(name) or "")
        except ValueError:
            return None, {}
        if shader.lower() == "patch":
            shader, whole = self.load(re.sub(r"^materials/|\.vmt$", "", keys.get("include", "").replace("\\", "/").lower()))
            for part in "insert", "replace":
                whole.update(keys.get(part, {}))
            return shader, whole
        return shader, keys

    def own(self, name):
        """A material of the map with its own textures, as a Luster material."""
        shader, old = self.load(self.names[name][0])
        if shader.lower() == "luster":
            return old
        if shader.lower() == "pbr":
            return luster.from_pbr(old)
        new = collections.OrderedDict((key, old[key]) for key in luster.KEPT if key in old)
        new["$lusterplain"] = "1"
        bump = new.pop("$bumpmap", None)
        if bump and old.get("$ssbump") != "1":
            new["$luster"] = bump
        new["$lusterroughness"] = "0.35" if "$envmap" in old else "0.75"
        return new

    def change(self, name, choice, keys, wanted=None, surroundings=None):
        """As luster.change."""
        keys = luster.merged(keys, wanted, surroundings)
        keys.pop("$model", None)
        old = self.load(self.names[name][0])[1]
        # a map stretches textures by the size of the $basetexture it finds when it is loaded, so that has to stay the old one
        if "$basetexture" in old and keys.get("$basetexture", "") != old["$basetexture"]:
            keys["$lusterbase"], keys["$basetexture"] = keys.get("$basetexture", "vgui/white"), old["$basetexture"]
        # the light of the map is there for every direction only where the map maker had a normal map
        keys["$lusterflatlight"] = "0" if "$bumpmap" in old else "1"
        self.put(name, luster.write(choice, keys))

    def put(self, name, text):
        luster.write_file(name, text, False)
        shader, keys = luster.parse(text)
        for one in self.names[name]:
            there = self.load(one)[1].get("$envmap", "env_cubemap")
            cube = there if keys.get("$envmap", "env_cubemap") == "env_cubemap" else keys["$envmap"]
            luster.set_live(one, luster.plain(shader, dict(keys, **{"$envmap": cube})))

    def restore(self, name):
        luster.take_away(name)
        for one in self.names[name]:
            luster.set_live(one, luster.plain(*self.load(one)))

    # Which surface was clicked. For a moment every material of the map is a flat colour that spells its number in black and white,
    # three digits a picture. That is right for every camera, and for ground and walls of any shape.

    def picked(self, x, y, across, down):
        """The material at a place of the viewport, which is so wide and high, or None."""
        dll, names = plugin("luster"), list(self.names)
        found = in_picture(x, y, across, down)
        if not found:
            return None
        x, y, wide, high = found
        picture = ctypes.create_string_buffer(wide.value * high.value * 4)
        at = (min(int(y * high.value), high.value - 1) * wide.value + min(int(x * wide.value), wide.value - 1)) * 4
        digits = 1
        while 1 << digits < len(names):
            digits += 1

        def show(bits):
            for i, name in enumerate(names):
                colour = " ".join(str(bits(i, k)) for k in range(3))
                for one in self.names[name]:
                    luster.set_live(one, '"UnlitGeneric"\n{\n"$basetexture" "vgui/white"\n"$color" "[%s]"\n"$nofog" "1"\n}' % colour)
            with luster.Quiet():
                pass  # SFM draws again after this, not after a change of materials
            luster.settle(dll, picture, wide, high)
            return [ord(picture.raw[at + 2 - k]) for k in range(3)]

        try:
            number, sure = 0, True
            light, dark = show(lambda i, k: 1), show(lambda i, k: 0)
            sure = all(a > b + 40 for a, b in zip(light, dark))
            for first in range(0, digits if sure else 0, 3):
                seen = show(lambda i, k: i >> (first + k) & 1)
                for k in range(3):
                    number |= (seen[k] * 2 > light[k] + dark[k]) << (first + k)
        finally:
            self.back_all()
            sfmApp.ProcessEvents()
        return names[number] if sure and number < len(names) else None

    def simple(self):
        """The materials that become Luster without losing anything: no blends of two textures, no glass and nothing that glows."""
        found = []
        for name in self.names:
            shader, old = self.load(self.names[name][0])
            if luster.stock(shader) == "lightmappedgeneric" and not any(old.get(key) == "1" for key in ("$translucent", "$additive", "$selfillum")):
                found.append(name)
        return found

    def back_all(self):
        """Every material of the map as it should be."""
        for name in self.names:
            now = luster.current(name)
            if now:
                self.put(name, luster.write(*now))
            else:
                for one in self.names[name]:
                    luster.set_live(one, luster.plain(*self.load(one)))

    def plain_all(self):
        """Every material that isn't Luster as one for a moment, only for its shape."""
        for name in self.names:
            if not luster.current(name):
                for one in self.names[name]:
                    old = self.load(one)[1]
                    keys = dict((key, old[key]) for key in luster.KEPT if key in old and key != "$bumpmap")
                    luster.set_live(one, luster.plain("Luster", dict(keys, **{"$lusterflatlight": "0" if "$bumpmap" in old else "1", "$lusterplain": "1"})))


def in_picture(x, y, across, down):
    """Where a place of the viewport is in the picture, from 0 to 1, and how large that is."""
    wide, high = ctypes.c_int(), ctypes.c_int()
    if not plugin("luster").Frame(None, ctypes.byref(wide), ctypes.byref(high)):
        raise ValueError("SFM shows no picture yet. Open the viewport and try again.")
    # it is as large as fits, in the middle
    size = min(float(across) / wide.value, float(down) / high.value)
    x, y = (x - across / 2.0) / size / wide.value + 0.5, (y - down / 2.0) / size / high.value + 0.5
    return (x, y, wide, high) if 0 <= x < 1 and 0 <= y < 1 else None


def title():
    """The name of the map that is loaded."""
    dll, name = plugin("luster"), ctypes.create_string_buffer(260)
    dll.MapName(name, 260)
    return os.path.splitext(name.value.replace("\\", "/").split("maps/")[-1])[0]


def loaded():
    name = title()
    for mod in luster.folders():
        path = os.path.join(mod, "maps", name + ".bsp")
        if name and os.path.exists(path):
            if path not in maps:
                maps.clear()
                maps[path] = Map(path)
            return maps[path]


def wake():
    """SFM draws materials as white wires when it loaded them before their shader was there. This gives them their shader."""
    ours = lambda shader: (shader or "").lower() in ("luster", "pbr", "lusterlight", "lusterbloom")
    names = set()
    for shot in sfmApp.GetShots():
        for animset in shot.animationSets:
            model = getattr(animset, "gameModel", None)
            if model and model.GetStudioHdr():
                names.update(luster.materials(model))
    for name in names:
        path = luster.worn_now(name)
        if path:
            with open(path) as f:
                text = f.read()
            try:
                if ours(luster.parse(text)[0]):
                    luster.set_live(name, text)
            except (ValueError, RuntimeError):  # not a material, or none that SFM has loaded
                pass
    where = loaded()
    for name in where.names if where else ():
        if luster.ours(luster.path_of(name)):
            with open(luster.path_of(name)) as f:
                where.put(name, f.read())
        else:
            for one in where.names[name]:
                shader, keys = where.load(one)
                if ours(shader):
                    luster.set_live(one, luster.plain(shader, keys))


def wearer(name):
    """What has a material: the map, or the models, which are in luster itself."""
    where = loaded()
    return where if where and name in where.names else luster
