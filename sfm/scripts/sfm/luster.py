"""Luster in SFM: turns the materials of a model into physically based ones.

SFM looks into usermod/materials before anywhere else, so a changed material is a .vmt file there with the name of the original.
It stays after a restart, and taking it away brings the original back."""
import collections
import ctypes
import json
import math
import os
import re
import struct
import sys
import time
import uuid
import zipfile

import sfmApp
import vs

from luster_parts import Edit, Tool, find, plugin, text

NOTE = "// Made with Luster for SFM"
LIBRARY = "luster_library/"
KEPT = "$basetexture $bumpmap $compress $stretch $bumpcompress $bumpstretch $color $color2 $alphatest $alphatestreference $translucent $nocull $basetexturetransform $surfaceprop $additive".split()
APART = "luster_own/"  # models and materials that only one character has: luster_own/<id>/<the name it had before>
COPY = "// Kept apart by Luster for SFM"
MINE = "luster_surroundings/mine/"  # what was captured from shots
SAVED = os.path.join("usermod", "luster_saved")
OLD = ".before_luster"  # what a .vmt of the user's own is called while ours is in its place

# What there is to reflect. Many maps have no cubemaps, and metal is black without
SURROUNDINGS = [("Cubemap of the map", "env_cubemap")] + [(title, "luster_surroundings/" + name) for title, name in (
    ("Photo studio", "studio"), ("Light tubes", "tubes"), ("Loft with windows", "loft"), ("Clear day", "day"), ("Overcast", "overcast"), ("Sunset", "sunset"), ("Street at night", "street"), ("Neon", "neon"))]

# key: group, label, lowest, highest, default, help. A default of three numbers is a colour
KEYS = collections.OrderedDict([
    ("$lusterreflect", ("Surroundings", "Reflections", 0, 3, 1, "How bright they are on the material")),
    ("$lusterambient", ("Surroundings", "Light", 0, 2, 0, "How much they also light the matt part")),
    ("$lusterturn", ("Surroundings", "Turn", 0, 360, 0, "Turns them around the model, in degrees")),
    ("$lusterlive", ("Surroundings", "Live", 0, 1, 0, "Reflects what is on the screen: characters, what moves and what is lit. The surroundings fill in what the camera doesn't see. Press Whole map first: SFM's own walls can't be reflected live")),
    ("$color2", ("Base", "Tint", 0, 1, [1, 1, 1], "Multiplied with the colour of the texture")),
    ("$lusterroughen", ("Base", "Roughness", 0, 3, 1, "Times the roughness of the material. Low is a mirror, high is chalk")),
    ("$lustermetal", ("Base", "Metal", 0, 1, 0, "0 or 1. In between only for things like dusty metal")),
    ("$lustersize", ("Texture", "Size", 0.05, 8, 1, "2 makes the pattern twice as large, 0.5 half as large")),
    ("$lusterspin", ("Texture", "Angle", 0, 360, 0, "Turns the textures, in degrees")),
    ("$lustermovex", ("Texture", "Across", -1, 1, 0, "Moves the textures sideways. 1 is a whole texture")),
    ("$lustermovey", ("Texture", "Up", -1, 1, 0, "Moves the textures up or down")),
    ("$lusterwarp", ("Base", "Light warp", 0, 1, 1, "How much of the material's own light warp to keep: the colours it goes through from shadow to light. 0 is natural light. Nothing changes on materials without one")),
    ("$lusterwarplamps", ("Base", "Light warp of lamps", 0, 1, 1, "The same in the light of SFM's lamps. SFM's own shaders only warp the light of the map, LUX and PBR materials both")),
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
    ("$lusterprism", ("Coat", "Holographic flakes", 0, 2, 0, "Split every light into bands of colour, like holographic wrap")),
    ("$lusterprismsize", ("Coat", "Width of the bands", 0.3, 2, 1, "How far around a light they reach")),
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
    ("$lusterwet", ("Weather and wear", "Wet", 0, 1, 0, "From the first damp patches to soaked, with drops on it and pools on the ground")),
    ("$lustersnow", ("Weather and wear", "Snow", 0, 1, 0, "It lies on what faces up and then grows down the sides")),
    ("$lusterdust", ("Weather and wear", "Dust", 0, 1, 0, "Settles on top first")),
    ("$lusterdustcolor", ("Weather and wear", "Dust colour", 0, 1, [0.3, 0.25, 0.19], "Dark brown makes it mud, grey makes it ash")),
    ("$lusterblood", ("Weather and wear", "Blood", 0, 1, 0, "From splashes to covered, thick parts darker")),
    ("$lusterbloodcolor", ("Weather and wear", "Blood colour", 0, 1, [0.22, 0.006, 0.004], "Black makes it oil, green makes it slime")),
    ("$lusterscratches", ("Weather and wear", "Scratches", 0, 1, 0, "Cuts through paint, coat and dirt below them")),
    ("$lusterburnt", ("Weather and wear", "Burnt", 0, 1, 0, "Chars it in patches that grow together")),
    ("$lusterembers", ("Weather and wear", "Embers", 0, 10, 0, "How bright the burnt parts glow")),
    ("$lusterpatches", ("Weather and wear", "Patch size", 0.2, 5, 1, "How large the patches of all these are")),
])

LAYERS = ("$specular_roughness_anisotropy", "$coat_weight", "$lusterflakes", "$lusterprism", "$fuzz_weight", "$subsurface_weight", "$transmission_weight", "$thin_film_weight")  # above 0 they need the larger shader
WEATHER = ("$lusterwet", "$lustersnow", "$lusterdust", "$lusterblood", "$lusterscratches", "$lusterburnt")  # and these one more


def window():
    import luster_window
    return luster_window.Tabs(tool)


def late():
    import luster_map
    luster_map.wake()


tool = Tool("Luster", "luster", window, late)


def catalogue():
    """The material library: groups of (file name, title)."""
    with open(find("scripts/sfm/luster/library.json")) as f:
        return json.load(f)


def camera_of(shot):
    """The camera of a shot. New sessions have none, and SFM crashes when a shot that had one is left without."""
    if not shot or not shot.camera:
        raise ValueError("This shot has no camera yet. Press + in the Animation Set Editor and make one for a new camera.")
    return shot.camera


def models(shot):
    """Every model in the shot, by the name of its animation set. Luster's lights and Render are made of models as well, but aren't any to the user."""
    found = {}
    for animset in shot.animationSets:
        model = getattr(animset, "gameModel", None)
        if model and model.GetStudioHdr() and not str(model.GetValue("modelName")).replace("\\", "/").lower().startswith("models/luster/"):
            found[text(animset.GetName())] = model
    return found


def folders():
    """The game folders SFM reads from, the first one counts most."""
    with open(os.path.join("usermod", "gameinfo.txt")) as f:
        names = re.findall(r'^\s*"?Game"?\s+"?([^"\s]+)"?', f.read(), re.M | re.I)
    return ["usermod" if "gameinfo_path" in name else name for name in names]


def before(name):
    """The name a material or model had before it was made for one character only."""
    return name.split("/", 2)[2] if name.startswith(APART) else name


def path_of(name, mod="usermod"):
    return os.path.join(mod, "materials", *(name + ".vmt").split("/"))


def original(name):
    """The file a material had before Luster, or None."""
    name = before(name)
    for mod in folders():
        for path in (path_of(name, mod) + OLD, path_of(name, mod)):
            if os.path.exists(path) and not ours(path):
                return path


def worn_now(name):
    """The file SFM takes a material from, or None."""
    for mod in folders():
        if os.path.exists(path_of(name, mod)):
            return path_of(name, mod)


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


def full_name(studio, i):
    """The name below materials/ of one of the textures a model file lists, or None when there is no such material."""
    file_name = studio.pTexture(i).pszName().replace("\\", "/")
    for j in range(studio.numcdtextures):
        name = (studio.pCdtexture(j).replace("\\", "/") + file_name).lower().lstrip("/")
        if original(name):
            return name


def materials(model):
    """What a model wears with its current skin, as names below materials/."""
    studio, found = model.GetStudioHdr(), []
    skins = int(studio.pSkinref(0))
    skin = min(max(model.GetValue("skin"), 0), studio.numskinfamilies - 1)
    for slot in used(studio):
        i = ctypes.c_short.from_address(skins + 2 * (skin * studio.numskinref + slot)).value
        name = full_name(studio, i)
        if name and name not in found:
            found.append(name)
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


def stock(shader):
    """The shader of SFM that a material is written for. The LUX addon has them all under the same name with LUX_ in front, with the same keys."""
    shader = shader.lower()
    return shader[4:] if shader.startswith("lux_") else shader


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
    if stock(shader) not in ("vertexlitgeneric", "unlitgeneric", "phong", "character", "customhero"):
        raise ValueError("%s uses the shader %s, which has no counterpart in Luster." % (name, shader))
    new = collections.OrderedDict((key, old[key]) for key in KEPT if key in old)
    new["$lusterplain"] = "1"
    if "$bumpmap" in old:
        new["$luster"] = new.pop("$bumpmap")
    exponent = number(old.get("$phongexponent"), 20 if old.get("$phong") == "1" else 6)
    new["$lusterroughness"] = "%.3g" % min(0.9, (2.0 / (exponent + 2)) ** 0.25)  # the width of a Phong highlight as one of GGX
    if old.get("$selfillum") == "1" and "$selfillummask" in old:
        new["$lusterglow"], new["$lusterglowbase"] = old["$selfillummask"], "1"
    elif "$selfillumtexture" in old:  # only LUX has this one: the light in its own colours
        new["$lusterglow"] = old["$selfillumtexture"]
    return warped(new, old, old.get("$phongdisablehalflambert") != "1" if old.get("$phong") == "1" else old.get("$halflambert") == "1", lux=stock(shader) != shader.lower())


def warped(new, old, half, lux=None, scale=None):
    """Gives a Luster material the light warp of the old one."""
    if "$lightwarptexture" in old:
        new["$lightwarptexture"], new["$lusterwarphalf"] = old["$lightwarptexture"], "1" if half else "0"
        if lux:
            new["$lusterwarplux"] = "1"
        elif lux is False:  # SFM's own shaders
            new["$lusterwarplamps"] = "0"
        if scale:
            new["$lusterwarpscale"] = scale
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
    return new if "$thicknesstexture" in old else warped(new, old, True, scale="1")  # his shader has only one of the two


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


def plain(shader, keys):
    """The text of a .vmt, without the blocks for other games and for what moves."""
    return "\n".join(['"%s"' % shader, "{"] + ['\t"%s" "%s"' % (key, value) for key, value in keys.items() if not isinstance(value, dict)] + ["}", ""])


def write(choice, keys):
    return NOTE + (": " + choice if choice else "") + "\n" + plain("Luster", keys)


def set_live(name, text):
    dll = plugin("luster")
    dll.SetMaterial.restype = ctypes.c_bool
    if not dll.SetMaterial(name.encode("utf8"), text.encode("utf8")):
        raise RuntimeError("SFM has no material " + name)


def write_file(name, text, show=True):
    """Puts a material into usermod, where SFM looks first, and shows it. A file of the user's own in that place is kept."""
    path = path_of(name)
    if os.path.exists(path) and not ours(path) and not name.startswith(APART):
        os.rename(path, path + OLD)
    if not os.path.isdir(os.path.dirname(path)):
        os.makedirs(os.path.dirname(path))
    with open(path, "w") as f:
        f.write(text)
    if show:
        set_live(name, text)


def merged(keys, wanted=None, surroundings=None):
    """The keys of a material with what the window says. wanted has a value for each of KEYS, and those that are the default are left out."""
    keys = collections.OrderedDict(keys)
    if surroundings:
        keys["$envmap"] = surroundings
    for key, value in (wanted or {}).items():
        default = KEYS[key][4]
        text = "[%s]" % " ".join("%.4g" % x for x in value) if isinstance(default, list) else "%.4g" % value
        if key in keys or value != default:
            keys[key] = text
    keys.setdefault("$envmap", "env_cubemap")
    if "$lusterbase" in keys:  # it comes from a map
        keys["$basetexture"] = keys.pop("$lusterbase")
    if number(keys.get("$transmission_weight"), 0) > 0:
        keys["$translucent"] = "1"
    return keys


def change(name, choice, keys, wanted=None, surroundings=None):
    """Writes a material and shows it at once."""
    keys = merged(keys, wanted, surroundings)
    keys["$model"] = "1"
    keyed = [key for shot in sfmApp.GetShots() for model in models(shot).values() for key in slid(model, name)]
    if any(key in LAYERS for key in keyed):
        keys["$lusterlayered"] = "1"
    if any(key in WEATHER for key in keyed):
        keys["$lusterweathered"] = "1"
    if "$transmission_weight" in keyed:
        keys["$translucent"] = "1"
    write_file(name, write(choice, keys))
    follow(name, values(keys))


def take_away(name):
    """Removes our file of a material. Gives the user's own file, when there was one in its place."""
    path = path_of(name)
    if ours(path):
        os.remove(path)
        if os.path.exists(path + OLD):
            os.rename(path + OLD, path)
            return path


def restore(name):
    """The material as it was before Luster."""
    path, first = path_of(name), original(name)
    if not ours(path):
        return
    if name.startswith(APART):
        with open(first) as f:
            return write_file(name, COPY + "\n" + f.read())
    first = take_away(name) or first
    if first:
        with open(first) as f:
            set_live(name, f.read())


# Undo

steps, undone = [], []


def now(names, wearers=()):
    """How materials and models are, to go back to."""
    files = {}
    for name in names:
        path = path_of(name)
        files[name] = None
        if ours(path) or name.startswith(APART) and os.path.exists(path):
            with open(path) as f:
                files[name] = f.read()
    return files, [(model, str(model.GetModelName())) for model in wearers]


def remember(names, wearers=()):
    """Call before a change."""
    steps.append(now(names, wearers))
    del steps[:-100], undone[:]


def back(source=steps, target=undone):
    """One step back, or forward with the lists the other way round."""
    import luster_map
    if not source:
        raise ValueError("There is nothing to %s." % ("undo" if source is steps else "redo"))
    files, wearers = source.pop()
    target.append(now(files, [model for model, _ in wearers]))
    for name, text in files.items():
        where = luster_map.wearer(name)
        if text is None:
            where.restore(name)
        elif where is not sys.modules[__name__]:
            where.put(name, text)
        else:
            write_file(name, text)
            follow(name, values(parse(text)[1]))
    for model, path in wearers:
        wear(model, path)


# Materials of one character only. SFM shares a material between all models, so the character gets a copy of its model file that names others.

def alone(model):
    return str(model.GetModelName()).replace("\\", "/").startswith("models/" + APART)


def same(model):
    """This character in all shots. SFM keeps one model for each."""
    handle, path = model.GetHandle(), str(model.GetModelName())
    names = [name for shot in sfmApp.GetShots() for name, other in models(shot).items() if other.GetHandle() == handle]
    return [other for shot in sfmApp.GetShots() for name, other in models(shot).items() if name in names and str(other.GetModelName()) == path] or [model]


def wear(model, path):
    """Gives a model another file with the same bones and shapes. Sliders of its materials go along."""
    old = [full_name(model.GetStudioHdr(), i) for i in range(model.GetStudioHdr().numtextures)]
    with Edit("Change Model File"):
        model.SetValue("modelName", path)
        new = [full_name(model.GetStudioHdr(), i) for i in range(model.GetStudioHdr().numtextures)]
        for material in overrides(model):
            name = str(material.GetValue("mtlName")).replace("\\", "/").lower()
            if name in old and new[old.index(name)]:
                material.SetValue("mtlName", new[old.index(name)])


def separate(model):
    """Makes the materials of a character its own, in every shot."""
    if alone(model):
        return
    path = os.path.splitext(str(model.GetModelName()).replace("\\", "/"))[0][len("models/"):].lower()
    base = [os.path.join(mod, "models", path) for mod in folders() if os.path.exists(os.path.join(mod, "models", path + ".mdl"))]
    if not base:
        raise ValueError("The file of this model was not found: " + path)
    folder, studio, names = APART + uuid.uuid4().hex[:8] + "/", model.GetStudioHdr(), {}
    for i in range(studio.numtextures):
        name = full_name(studio, i)
        if name:
            names[i] = folder + before(name)
            with open(worn_now(name)) as f:
                text = f.read()
            to = path_of(names[i])
            if not os.path.isdir(os.path.dirname(to)):
                os.makedirs(os.path.dirname(to))
            with open(to, "w") as f:
                f.write(text if text.startswith(NOTE) else COPY + "\n" + text)
    to = os.path.join("usermod", "models", folder + path)
    if not os.path.isdir(os.path.dirname(to)):
        os.makedirs(os.path.dirname(to))
    for ending in ".vvd", ".dx90.vtx", ".phy":
        if os.path.exists(base[0] + ending):
            with open(base[0] + ending, "rb") as a, open(to + ending, "wb") as b:
                b.write(a.read())
    with open(base[0] + ".mdl", "rb") as f:
        whole = renamed(f.read(), names, folder + path + ".mdl")
    with open(to + ".mdl", "wb") as f:
        f.write(whole)
    wearers = same(model)
    remember((), wearers)
    for one in wearers:
        wear(one, "models/" + folder + path + ".mdl")


def renamed(data, names, title):
    """A .mdl file with other names for some of its textures. They go to the end, so nothing else has to move."""
    data = bytearray(data)
    at = lambda where: struct.unpack_from("<i", data, where)[0]

    def add(raw):
        data.extend(b"\0" * (-len(data) % 4))
        where = len(data)
        data.extend(raw)
        return where

    textures, count, folders_at = at(208), at(212), at(216)
    for i, name in names.items():
        place = textures + 64 * i
        struct.pack_into("<i", data, place, add(name.encode("latin1") + b"\0") - place)
    empty = add(b"\0")  # a folder without a name, for names that are whole
    table = add(struct.pack("<%di" % (count + 1), *([at(folders_at + 4 * k) for k in range(count)] + [empty])))
    struct.pack_into("<2i", data, 212, count + 1, table)
    data[12:76] = title.encode("latin1")[:63].ljust(64, b"\0")
    second = at(400)  # the second header has the name once more, and SFM finds the model by it
    if second and at(second + 20):
        struct.pack_into("<i", data, second + 20, add(title.encode("latin1") + b"\0") - second)
    struct.pack_into("<i", data, 76, len(data))
    return bytes(data)


def together(model):
    """Gives a character the shared materials again. Its own files stay, for Undo and for other sessions."""
    if not alone(model):
        return
    wearers, path = same(model), "models/" + before(str(model.GetModelName()).replace("\\", "/")[len("models/"):])
    remember((), wearers)
    for one in wearers:
        wear(one, path)


# Sliders in SFM's animation set editor. They move an override material, which SFM puts over the .vmt while it draws that one model.

def home(model):
    for shot in sfmApp.GetShots():
        for animset in shot.animationSets:
            other = getattr(animset, "gameModel", None)
            if other and other.GetHandle() == model.GetHandle():
                return shot, animset
    raise ValueError("This model is not in the session any more. Press Refresh.")


def overrides(model):
    return list(model.GetValue("materials")) if model.HasAttribute("materials") else []


def override(model, name, add=False):
    """What SFM puts over a material on this model."""
    for material in overrides(model):
        if str(material.GetValue("mtlName")).replace("\\", "/").lower() == name:
            return material
    if add:
        material = vs.CreateElement("DmeMaterial", name.split("/")[-1], home(model)[0].GetFileId())
        material.SetValue("mtlName", name)
        (model.GetValue("materials") if model.HasAttribute("materials") else model.AddAttribute("materials", vs.AT_ELEMENT_ARRAY)).AddToTail(material)
        return material


def slider_name(name, key):
    return "%s %s %s" % (name.split("/")[-1], KEYS[key][0].lower(), KEYS[key][1].lower())


def slid(model, name):
    """The sliders a material has, by key."""
    found = {}
    if override(model, name):
        animset = home(model)[1]
        for key in KEYS:
            control = animset.FindControl(slider_name(name, key))
            if control:
                found[key] = control
    return found


def follow(name, numbers):
    """Moves the sliders without movement of their own to what the material says now."""
    for shot in sfmApp.GetShots():
        for model in models(shot).values():
            sliders = slid(model, name)
            if sliders:
                with Edit("Change Material"):
                    for key, control in sliders.items():
                        log, (_, _, low, high, _, _) = control.GetValue("channel").GetLog(), KEYS[key]
                        if log.GetKeyCount() < 2:
                            part = min(1.0, max(0.0, (numbers[key] - low) / float(high - low)))
                            control.SetValue("value", part)
                            log.ClearKeys()
                            log.SetKey(vs.DmeTime_t(0), part)
                            override(model, name).SetValue(key, float(numbers[key]))


def channels(animset, shot):
    """The clip with everything that is keyed in an animation set."""
    track = shot.FindOrAddTrackGroup("channelTrackGroup").FindOrAddTrack("animSetEditorChannels", vs.DMECLIP_CHANNEL)
    clip = track.FindNamedClip(animset.GetName())
    if not clip:
        clip = vs.CreateElement("DmeChannelsClip", str(animset.GetName()), shot.GetFileId())
        clip.SetStartTime(shot.ToChildMediaTime(shot.GetStartTime(), False))
        clip.SetDuration(shot.GetDuration())
        track.AddClip(clip)
    return clip


def group_of(animset, add=False):
    root = animset.GetRootControlGroup()
    for group in root.children:
        if str(group.GetName()) == "Luster":
            return group
    return root.CreateControlGroup("Luster") if add else None


def slider(shot, animset, group, title, material, key, low, high, value):
    """A slider in an animation set that moves one value of an override material."""
    part = min(1.0, max(0.0, (value - low) / float(high - low)))
    if not material.HasAttribute(key):
        material.AddAttribute(key, vs.AT_FLOAT)
    material.SetValue(key, float(value))
    control = animset.FindOrAddControl(title, False)
    for attribute in "value", "defaultValue":
        control.AddAttribute(attribute, vs.AT_FLOAT).SetValue(part)
    scale = vs.CreateElement("DmeExpressionOperator", title + "_scale", shot.GetFileId())
    scale.SetValue("expr", "lerp(value, lo, hi)")
    for attribute, start in ("value", part), ("lo", low), ("hi", high):
        if not scale.HasAttribute(attribute):
            scale.AddAttribute(attribute, vs.AT_FLOAT)
        scale.SetValue(attribute, float(start))
    channel = vs.CreateElement("DmeChannel", title + "_channel", shot.GetFileId())
    channel.SetInput(control, "value")
    channel.SetOutput(scale, "value")
    channel.SetMode(vs.CM_PLAY)
    log = vs.CreateElement("DmeFloatLog", "float log", shot.GetFileId())
    channel.SetLog(log)
    log.SetKey(vs.DmeTime_t(0), part)
    control.AddAttribute("channel", vs.AT_ELEMENT).SetValue(channel)
    channels(animset, shot).channels.AddToTail(channel)
    link = vs.CreateElement("DmeConnectionOperator", title + "_link", shot.GetFileId())
    link.SetInput(scale, "result")
    link.AddOutput(material, key)
    animset.AddOperator(scale)
    animset.AddOperator(link)
    group.AddControl(control)


def move_sliders(animset, material, keys, title, wanted):
    """Moves sliders. Those with keys of their own stay as they are, and are returned."""
    kept = []
    for key, value in wanted.items():
        control, (low, high) = animset.FindControl(title(key)), keys[key][2:4]
        if not control:  # its slider was deleted from the animation set
            material.SetValue(key, float(value))
            continue
        log = control.GetValue("channel").GetLog()
        if log.GetKeyCount() > 1:
            kept.append(title(key))
            continue
        part = min(1.0, max(0.0, (value - low) / float(high - low)))
        control.SetValue("value", part)
        log.ClearKeys()
        log.SetKey(vs.DmeTime_t(0), part)
        material.SetValue(key, float(value))
    return kept


def add_slider(model, name, key):
    """A slider for one value of a material, so that it can be keyed like everything else."""
    shot, animset = home(model)
    title, (_, _, low, high, _, _) = slider_name(name, key), KEYS[key]
    changed = current(name)
    if not changed:
        raise ValueError("Press Use Luster or pick a material first.")
    if animset.FindControl(title):
        raise ValueError("It has a slider already: %s" % title)
    with Edit("Add Material Slider"):
        slider(shot, animset, group_of(animset, True), title, override(model, name, True), key, low, high, values(changed[1])[key])
    change(name, *changed)
    return title


def remove_sliders(model, name):
    """Takes away the sliders of a material with their keys. The material keeps what its file says."""
    shot, animset = home(model)
    sliders, clip = slid(model, name), channels(animset, shot)
    with Edit("Remove Material Sliders"):
        for key, control in sliders.items():
            channel, title = control.GetValue("channel"), str(control.GetName())
            for i in reversed(range(len(clip.channels))):
                if clip.channels[i].GetHandle() == channel.GetHandle():
                    del clip.channels[i]
            for operator in list(animset.GetValue("operators")):
                if str(operator.GetName()) in (title + "_scale", title + "_link"):
                    animset.RemoveOperator(operator)
            animset.RemoveControlFromGroups(title)
            animset.RemoveControl(control)
            override(model, name).RemoveAttribute(key)
        group = group_of(animset)
        if group and not len(group.controls):
            groups = animset.GetRootControlGroup().children
            del groups[[str(g.GetName()) for g in groups].index("Luster")]
    return len(sliders)


# Copy, paste and materials of the artist's own

copied = []


def mixed(name, choice, keys, make=own):
    """What a copied or saved material becomes on another one: (choice, keys). One from the library comes whole. Otherwise the other keeps its textures and takes the look."""
    if choice:
        return choice, dict(from_library(choice), **keys)
    mine = current(name) or ("", make(name))
    look = dict((key, value) for key, value in keys.items() if key in KEYS or key in ("$envmap", "$lusterlayered", "$lusterweathered"))
    left = collections.OrderedDict((key, value) for key, value in mine[1].items() if key not in KEYS)
    left.update(look)
    return mine[0], left


def saved():
    """Names of the materials the artist has saved. The files are theirs and stay when the addon goes."""
    return sorted(name[:-5] for name in os.listdir(SAVED) if name.endswith(".json")) if os.path.isdir(SAVED) else []


def save(name, choice, keys):
    name = re.sub(r'[\\/:*?"<>|.\x00-\x1f]', "", name).strip()
    if not name:
        raise ValueError("Give it a name with letters or numbers.")
    if not os.path.isdir(SAVED):
        os.makedirs(SAVED)
    with open(os.path.join(SAVED, name + ".json"), "w") as f:
        json.dump({"library": choice, "keys": keys}, f, indent=1)
    return name


def load_saved(name):
    with open(os.path.join(SAVED, name + ".json")) as f:
        whole = json.load(f, object_pairs_hook=collections.OrderedDict)
    return str(whole["library"]), collections.OrderedDict((str(key), str(value)) for key, value in whole["keys"].items() if not isinstance(value, dict))


def forget(name):
    os.remove(os.path.join(SAVED, name + ".json"))


# Surroundings from the shot

def captured():
    folder = os.path.join("usermod", "materials", *MINE.split("/"))
    return sorted(name[:-4] for name in os.listdir(folder) if name.endswith(".vtf")) if os.path.isdir(folder) else []


def middle(model):
    places = [bone.GetDag().GetAbsPosition() for bone in model.bones]
    return vs.Vector(*[(min(p[i] for p in places) + max(p[i] for p in places)) / 2 for i in range(3)])


class Quiet(object):
    """Changes that are gone again before anyone could undo them."""
    def __init__(self, _=None):
        pass

    def __enter__(self):
        self.guard = vs.CAppDisableUndoScopeGuard("Look Around", vs.NOTIFY_CHANGE_TOPOLOGICAL)

    def __exit__(self, *_):
        self.guard.Release()


def look_around(model, title):
    """Six pictures of the shot from the middle of a model, without it, as something for its materials to reflect. Gives its name.
    Without a model they are taken from where the shot's camera is."""
    dll, shot = plugin("luster"), home(model)[0] if model else sfmApp.GetShotAtCurrentTime()
    dll.Frame.restype = dll.Surroundings.restype = ctypes.c_bool
    wide, high = ctypes.c_int(), ctypes.c_int()
    if not dll.Frame(None, ctypes.byref(wide), ctypes.byref(high)):
        raise ValueError("SFM shows no picture yet. Open the viewport and try again.")
    pictures = [ctypes.create_string_buffer(wide.value * high.value * 4) for _ in range(12)]
    usual, hidden = camera_of(shot), []
    place = middle(model) if model else usual.GetAbsPosition()
    mine = set(bone.GetDag().GetHandle() for bone in model.bones) | set([model.GetHandle()]) if model else ()
    try:
        with Quiet():
            camera = vs.CreateElement("DmeCamera", "luster", shot.GetFileId())
            camera.SetFOVx(math.degrees(2 * math.atan(float(wide.value) / high.value)))
            for key, value in ("bloomScale", 0.0), ("znear", 1.0), ("SSAOStrength", 0.0):
                camera.SetValue(key, value)
            camera.transform.SetPosition(place)
            shot.scene.AddChild(camera)
            shot.camera = camera
            lamp = vs.CreateElement("DmeProjectedLight", "luster", shot.GetFileId())
            lamp.SetValue("intensity", 0.0)
            shot.scene.children.AddToTail(lamp)  # without any light in the shot SFM moves the camera only once
            for dag in ([model] if model else []) + [dag for dag in shot.scene.children if dag.HasAttribute("sfmhair_head") and dag.GetValue("sfmhair_head").GetHandle() in mine]:
                if dag.GetValue("visible"):
                    hidden.append(dag)
                    dag.SetValue("visible", False)
        for i in range(12):
            turn = vs.Quaternion()
            vs.mathlib.AngleQuaternion(vs.QAngle(*((0, 0, 0), (0, 90, 0), (0, 180, 0), (0, 270, 0), (-90, 0, 0), (90, 0, 0))[i % 6]), turn)
            with Quiet():
                camera.transform.SetOrientation(turn)
                camera.SetValue("toneMapScale", 1.0 if i < 6 else 0.125)
            settle(dll, pictures[i], wide, high)
    finally:
        with Quiet():
            shot.camera = usual
            shot.scene.RemoveChild(len(shot.scene.children) - 1)  # the lamp
            shot.scene.RemoveChild(camera)
            for dag in hidden:
                dag.SetValue("visible", True)
        sfmApp.ProcessEvents()
    if len(set(picture.raw for picture in pictures[:6])) < 3:
        raise ValueError("The viewport did not follow. Let it show the shot's camera instead of the work camera, then try again.")
    title = re.sub(r"[^a-z0-9_ -]", "", title.lower()).strip() or "shot"
    count = 1
    while "%s %d" % (title, count) in captured():
        count += 1
    title = "%s %d" % (title, count)
    folder = os.path.join("usermod", "materials", *MINE.split("/"))
    if not os.path.isdir(folder):
        os.makedirs(folder)
    if not dll.Surroundings(os.path.join(folder, title + ".vtf").encode("mbcs"), (ctypes.c_void_p * 12)(*[ctypes.addressof(p) for p in pictures]), wide, high, ctypes.c_float(8)):
        raise ValueError("The picture could not be saved.")
    return title


def settle(dll, picture, wide, high):
    """Waits until SFM has drawn the shot the way it is now."""
    end = time.time() + 5  # a busy computer can take seconds for one picture
    old = ctypes.create_string_buffer(len(picture))
    dll.Frame(old, ctypes.byref(wide), ctypes.byref(high))
    start, moved = old.raw, 0
    while time.time() < end and moved < 3:
        sfmApp.ProcessEvents()
        time.sleep(0.02)
        dll.Frame(picture, ctypes.byref(wide), ctypes.byref(high))
        if moved or picture.raw != start:
            moved += 1
