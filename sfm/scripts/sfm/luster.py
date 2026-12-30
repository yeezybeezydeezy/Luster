"""Luster in SFM: turns the materials of a model into physically based ones.

SFM looks into usermod/materials before anywhere else, so a changed material is a .vmt file there with the name of the original.
It stays after a restart, and taking it away brings the original back."""
import collections
import ctypes
import json
import math
import os
import re
import zipfile

import sfmApp

from luster_parts import Tool, find

NOTE = "// Made with Luster for SFM"
LIBRARY = "luster_library/"
KEPT = "$basetexture $bumpmap $compress $stretch $bumpcompress $bumpstretch $color $color2 $alphatest $alphatestreference $translucent $nocull $basetexturetransform $surfaceprop $additive".split()
OLD = ".before_luster"  # what a .vmt of the user's own is called while ours is in its place

# What there is to reflect. Many maps have no cubemaps, and metal is black without
SURROUNDINGS = [("Cubemap of the map", "env_cubemap")] + [(title, "luster_surroundings/" + name) for title, name in (
    ("Photo studio", "studio"), ("Light tubes", "tubes"), ("Loft with windows", "loft"), ("Clear day", "day"), ("Overcast", "overcast"), ("Sunset", "sunset"), ("Street at night", "street"), ("Neon", "neon"))]

# key: group, label, lowest, highest, default, help. A default of three numbers is a colour
KEYS = collections.OrderedDict([
    ("$lusterreflect", ("Surroundings", "Reflections", 0, 3, 1, "How bright they are on the material")),
    ("$lusterambient", ("Surroundings", "Light", 0, 2, 0, "How much they also light the matt part")),
    ("$lusterturn", ("Surroundings", "Turn", 0, 360, 0, "Turns them around the model, in degrees")),
    ("$color2", ("Base", "Tint", 0, 1, [1, 1, 1], "Multiplied with the colour of the texture")),
    ("$lusterroughen", ("Base", "Roughness", 0, 3, 1, "Times the roughness of the material. Low is a mirror, high is chalk")),
    ("$lustermetal", ("Base", "Metal", 0, 1, 0, "0 or 1. In between only for things like dusty metal")),
    ("$lusterdepth", ("Base", "Relief", 0, 4, 0, "Depth of the parallax in units. Needs a height map in the alpha of the normal map")),
    ("$specular_weight", ("Shine", "Strength", 0, 1, 1, "Reflection of everything that is not metal")),
    ("$specular_ior", ("Shine", "Index of refraction", 1, 3, 1.5, "1.33 is water, 1.5 plastic and glass, 1.77 ruby, 2.4 diamond")),
    ("$specular_color", ("Shine", "Colour", 0, 1, [1, 1, 1], "On metal it tints the edges")),
    ("$specular_roughness_anisotropy", ("Shine", "Brushed", 0, 0.95, 0, "Stretches the highlight, like on brushed steel or satin")),
    ("$lusterangle", ("Shine", "Brushed angle", 0, 180, 0, "Which way it is brushed, in degrees")),
    ("$coat_weight", ("Coat", "Amount", 0, 1, 0, "A layer of lacquer, varnish or water on top")),
    ("$coat_roughness", ("Coat", "Roughness", 0, 1, 0, "0.03 is car lacquer, 0.12 a waxed floor, 0.3 old leather")),
    ("$coat_color", ("Coat", "Colour", 0, 1, [1, 1, 1], "Tints what is below the coat, like candy paint")),
    ("$coat_ior", ("Coat", "Index of refraction", 1, 3, 1.6, "1.33 is water, 1.5 to 1.6 lacquer")),
    ("$coat_darkening", ("Coat", "Darkening", 0, 1, 1, "Light caught in the coat makes the base darker, like on wet stone")),
    ("$lusterflakes", ("Coat", "Metal flakes", 0, 1, 0, "Glitter in the paint")),
    ("$fuzz_weight", ("Fuzz", "Amount", 0, 1, 0, "Fine fibres that light up at the edges: velvet, felt, dust, skin")),
    ("$fuzz_roughness", ("Fuzz", "Roughness", 0.02, 1, 0.5, "Low is a thin rim, high a soft veil")),
    ("$fuzz_color", ("Fuzz", "Colour", 0, 1, [1, 1, 1], "Colour of the fibres")),
    ("$subsurface_weight", ("Below the surface", "Amount", 0, 1, 0, "Light that goes into it and comes out nearby: skin, wax, marble, leaves")),
    ("$subsurface_color", ("Below the surface", "Colour", 0, 1, [1, 1, 1], "Usually warmer than the base")),
    ("$transmission_weight", ("Glass", "Amount", 0, 1, 0, "How much can be seen through it")),
    ("$transmission_color", ("Glass", "Colour", 0, 1, [1, 1, 1], "Tints what is behind it")),
    ("$lusterthickness", ("Glass", "Thickness", 0, 40, 4, "How far it bends the view. 4 is a pane, 16 a ball, 32 a gem")),
    ("$lustergem", ("Glass", "Cut stone", 0, 1, 0, "Its back sends the light round inside, like the facets of a gem")),
    ("$thin_film_weight", ("Thin film", "Amount", 0, 1, 0, "The colours of oil, soap bubbles and heated steel")),
    ("$thin_film_thickness", ("Thin film", "Thickness", 0, 1, 0.5, "In micrometres. It sets which colours there are")),
    ("$thin_film_ior", ("Thin film", "Index of refraction", 1, 3, 1.4, "The further from the base, the stronger the colours")),
    ("$lusterglowscale", ("Glow", "Strength", 0, 20, 1, "Times the map of what glows")),
    ("$lusterglowtint", ("Glow", "Colour", 0, 1, [1, 1, 1], "Tints the glow")),
])


def window():
    import luster_window
    return luster_window.Window(tool)


tool = Tool("Luster", "luster", window)


def catalogue():
    """The material library: groups of (file name, title)."""
    with open(find("scripts/sfm/luster/library.json")) as f:
        return json.load(f)


def models(shot):
    """Every model in the shot, by the name of its animation set."""
    found = {}
    for animset in shot.animationSets:
        model = getattr(animset, "gameModel", None)
        if model and model.GetStudioHdr():
            found[str(animset.GetName())] = model
    return found


def folders():
    """The game folders SFM reads from, the first one counts most."""
    with open(os.path.join("usermod", "gameinfo.txt")) as f:
        names = re.findall(r'^\s*"?Game"?\s+"?([^"\s]+)"?', f.read(), re.M | re.I)
    return ["usermod" if "gameinfo_path" in name else name for name in names]


def path_of(name, mod="usermod"):
    return os.path.join(mod, "materials", *(name + ".vmt").split("/"))


def original(name):
    """The file a material had before Luster, or None."""
    for mod in folders():
        for path in (path_of(name, mod) + OLD, path_of(name, mod)):
            if os.path.exists(path) and not ours(path):
                return path


def ours(path):
    if not os.path.exists(path):
        return False
    with open(path) as f:
        return f.readline().startswith(NOTE)


def used(studio):
    """The material slots the meshes of a model use. Read from memory, SFM's Python has no way to the meshes."""
    base, slots = int(studio.this), set()
    number_at = lambda at: ctypes.c_int.from_address(at).value
    for part in range(studio.numbodyparts):
        part = base + studio.bodypartindex + 16 * part
        for shape in range(number_at(part + 4)):
            shape = part + number_at(part + 12) + 148 * shape
            for mesh in range(number_at(shape + 72)):
                slots.add(number_at(shape + number_at(shape + 76) + 116 * mesh))
    return sorted(slots)


def materials(model):
    """What a model wears with its current skin, as names below materials/."""
    studio, found = model.GetStudioHdr(), []
    skins = int(studio.pSkinref(0))
    skin = min(max(model.GetValue("skin"), 0), studio.numskinfamilies - 1)
    for slot in used(studio):
        i = ctypes.c_short.from_address(skins + 2 * (skin * studio.numskinref + slot)).value
        file_name = studio.pTexture(i).pszName().replace("\\", "/")
        for j in range(studio.numcdtextures):
            name = (studio.pCdtexture(j).replace("\\", "/") + file_name).lower().lstrip("/")
            if original(name) and name not in found:
                found.append(name)
                break
    return found


WORD = re.compile(r'//[^\n]*|"([^"]*)"|([{}])|([^\s"{}]+)')


def parse(text):
    """A .vmt as (shader, keys). Blocks inside it are dictionaries."""
    words = [("{}", m.group(2)) if m.group(2) else ("", m.group(1) if m.group(1) is not None else m.group(3)) for m in WORD.finditer(text) if not m.group(0).startswith("//")]

    def block(at):
        values = collections.OrderedDict()
        while at < len(words) and words[at] != ("{}", "}"):
            key = words[at][1].lower()
            if at + 1 < len(words) and words[at + 1] == ("{}", "{"):
                values[key], at = block(at + 2)
            elif at + 1 < len(words):
                values[key] = words[at + 1][1]
                at += 2
            else:
                break
        return values, at + 1

    whole, _ = block(0)
    for shader, keys in whole.items():
        if isinstance(keys, dict):
            return shader, keys
    raise ValueError("This material can't be read.")


def load(path):
    """A .vmt file, with the one it includes."""
    with open(path) as f:
        shader, keys = parse(f.read())
    if shader == "patch":
        name = re.sub(r"^materials/|\.vmt$", "", keys.get("include", "").replace("\\", "/").lower())
        base = original(name)
        if not base:
            raise ValueError("This material includes one that is missing: " + name)
        shader, whole = load(base)
        for part in ("insert", "replace"):
            whole.update(keys.get(part, {}))
        return shader, whole
    return shader, keys


def number(text, default):
    try:
        return float(text)
    except (TypeError, ValueError):
        return default


def own(name):
    """A material of the old kind with its own textures, as a Luster material."""
    shader, old = load(original(name))
    if shader.lower() == "luster":
        return old
    if shader.lower() == "pbr":
        return from_pbr(old)
    if shader.lower() not in ("vertexlitgeneric", "unlitgeneric", "phong", "character", "customhero"):
        raise ValueError("%s uses the shader %s, which has no counterpart in Luster." % (name, shader))
    new = collections.OrderedDict((key, old[key]) for key in KEPT if key in old)
    new["$lusterplain"] = "1"
    if "$bumpmap" in old:
        new["$luster"] = new.pop("$bumpmap")
    exponent = number(old.get("$phongexponent"), 20 if old.get("$phong") == "1" else 6)
    new["$lusterroughness"] = "%.3g" % min(0.9, (2.0 / (exponent + 2)) ** 0.25)  # the width of a Phong highlight as one of GGX
    if old.get("$selfillum") == "1" and "$selfillummask" in old:
        new["$lusterglow"], new["$lusterglowbase"] = old["$selfillummask"], "1"
    return new


PBR = {"$mraotexture": "$mraotexture", "$metalnessfactor": "$metalnessfactor", "$aofactor": "$aofactor", "$roughnessfactor": "$lusterroughen", "$ssaofactor": "$lustercontact",
       "$emissiontexture": "$lusterglow", "$emissivefactor": "$lusterglowscale", "$envmap": "$envmap"}


def from_pbr(old):
    """A material of ficool2's PBR shader. The maps stay the same ones."""
    new = collections.OrderedDict((key, old[key]) for key in KEPT if key in old)
    normal = new.pop("$bumpmap", None) or old.get("$normaltexture")
    if normal:
        new["$luster"] = normal
    new.update((PBR[key], old[key]) for key in PBR if key in old)
    new.setdefault("$mraotexture", "luster/mrao")
    if old.get("$parallax") == "1":
        new["$lusterdepth"] = "0.5"  # his depth is in parts of the texture, ours in units
    if "$thicknesstexture" in old:
        new["$subsurface_weight"] = "%.3g" % min(1, 0.5 * number(old.get("$sssintensity"), 1))
        new["$subsurface_color"] = old.get("$ssscolor", "[1 1 1]")
    if number(old.get("$useenvambient"), 0):
        new["$lusterambient"] = "1"
    return new


def from_library(choice):
    """A material of the library. It is one packed file, and the textures come out of it when they are first used."""
    with zipfile.ZipFile(find("scripts/sfm/luster/library.zip")) as pack:
        keys = parse(pack.read(choice + ".vmt"))[1]
        for value in keys.values():
            if isinstance(value, dict) or not value.startswith(LIBRARY):
                continue
            entry, path = pack.getinfo(value[len(LIBRARY):] + ".vtf"), os.path.join("usermod", "materials", *(value + ".vtf").split("/"))
            if os.path.exists(path) and os.path.getsize(path) == entry.file_size:
                continue
            if not os.path.isdir(os.path.dirname(path)):
                os.makedirs(os.path.dirname(path))
            with open(path, "wb") as f:
                f.write(pack.read(entry))
    return keys


def colour(text, default):
    values = [float(x) for x in re.findall(r"-?\d*\.?\d+(?:e-?\d+)?", text or "")]
    if len(values) != 3:
        return list(default)
    return [x / 255.0 for x in values] if "{" in text else values


def current(name):
    """The material as it is now: (choice from the library or "" for its own textures, keys), or None when it isn't changed."""
    path = path_of(name)
    if not ours(path):
        return None
    with open(path) as f:
        about, text = f.readline(), f.read()
    return about[len(NOTE):].strip(": \n"), parse(text)[1]


def values(keys):
    """The numbers and colours of the window for a material."""
    return dict((key, colour(keys.get(key), field[4]) if isinstance(field[4], list) else number(keys.get(key), field[4])) for key, field in KEYS.items())


def write(choice, keys):
    lines = [NOTE + (": " + choice if choice else ""), '"Luster"', "{"]
    for key, value in keys.items():
        if not isinstance(value, dict):
            lines.append('\t"%s" "%s"' % (key, value))
    return "\n".join(lines + ["}", ""])


def set_live(name, text):
    dll = ctypes.CDLL(find("addons/luster.dll"))
    dll.SetMaterial.restype = ctypes.c_bool
    if not dll.SetMaterial(name.encode("utf8"), text.encode("utf8")):
        raise RuntimeError("SFM has no material " + name)


def change(name, choice, keys, wanted=None, surroundings=None):
    """Writes a material and shows it at once. wanted: what the window says, for the keys that differ from their defaults."""
    keys = collections.OrderedDict(keys)
    if surroundings:
        keys["$envmap"] = surroundings
    for key, value in (wanted or {}).items():
        default = KEYS[key][4]
        text = "[%s]" % " ".join("%.4g" % x for x in value) if isinstance(default, list) else "%.4g" % value
        if key in keys or value != default:
            keys[key] = text
    keys["$envmap"], keys["$model"] = keys.get("$envmap", "env_cubemap"), "1"
    if number(keys.get("$transmission_weight"), 0) > 0:
        keys["$translucent"] = "1"
    path, text = path_of(name), write(choice, keys)
    if os.path.exists(path) and not ours(path):
        os.rename(path, path + OLD)
    if not os.path.isdir(os.path.dirname(path)):
        os.makedirs(os.path.dirname(path))
    with open(path, "w") as f:
        f.write(text)
    set_live(name, text)


def restore(name):
    """The material as it was before Luster."""
    path, before = path_of(name), original(name)
    if not ours(path):
        return
    os.remove(path)
    if os.path.exists(path + OLD):
        os.rename(path + OLD, path)
        before = path
    if before:
        with open(before) as f:
            set_live(name, f.read())
