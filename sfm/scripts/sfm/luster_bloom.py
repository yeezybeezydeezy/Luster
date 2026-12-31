"""What is done to the finished picture: light that bounces between surfaces, and bloom in place of SFM's own. The settings are sliders of an
animation set called Render, so every shot has its own and all of them can be keyed."""
import os
import struct
import zlib

import sfmApp
import vs

import luster
from luster_parts import Edit, find
from luster_render_settings import KEYS, LOOKS

LUTS = "usermod/luster_luts"
NAME, MODEL, MATERIAL = "Render", "models/luster/bloom.mdl", "models/luster/bloom"

def of(shot):
    """The animation set and the material with the settings of a shot."""
    for animset in shot.animationSets:
        model = getattr(animset, "gameModel", None)
        if model and str(model.GetValue("modelName")).replace("\\", "/").lower() == MODEL:
            material = luster.override(model, MATERIAL)
            if material:
                return animset, material


def clock(shot, animset, material):
    """Tells the shader how far into the shot it is, for what moves by itself. No clock of the engine follows the playhead."""
    if material.HasAttribute("$shottime"):
        return
    material.AddAttribute("$shottime", vs.AT_FLOAT)
    channel, log = vs.CreateElement("DmeChannel", "shot time_channel", shot.GetFileId()), vs.CreateElement("DmeFloatLog", "float log", shot.GetFileId())
    channel.SetOutput(material, "$shottime")
    channel.SetMode(vs.CM_PLAY)
    channel.SetLog(log)
    for seconds in -10000, 10000:
        log.SetKey(vs.DmeTime_t(float(seconds)), float(seconds))
    luster.channels(animset, shot).channels.AddToTail(channel)


def add(shot):
    found = of(shot)
    if found:
        model = found[0].gameModel
        if not any(child.GetHandle() == model.GetHandle() for child in shot.scene.children):
            shot.scene.AddChild(model) # deleted from the scene, but not its sliders
        sliders(shot, *found) # those that came with a newer version
        clock(shot, *found)
        return
    find(MODEL)
    model = vs.CreateElement("DmeGameModel", NAME, shot.GetFileId())
    model.SetValue("modelName", MODEL)
    studio = model.GetStudioHdr()
    model.AddBones(studio, 0, studio.numbones)
    shot.scene.AddChild(model)
    animset = vs.CreateElement("DmeAnimationSet", NAME, shot.GetFileId())
    if not animset.HasAttribute("gameModel"):
        animset.AddAttribute("gameModel", vs.AT_ELEMENT)
    animset.SetValue("gameModel", model)
    shot.animationSets.AddToTail(animset)
    material = vs.CreateElement("DmeMaterial", "bloom", shot.GetFileId())
    material.SetValue("mtlName", MATERIAL)
    (model.GetValue("materials") if model.HasAttribute("materials") else model.AddAttribute("materials", vs.AT_ELEMENT_ARRAY)).AddToTail(material)
    sliders(shot, animset, material)
    clock(shot, animset, material)


def sliders(shot, animset, material):
    root = animset.GetRootControlGroup()
    for key, (group, label, low, high, value, _) in KEYS.items():
        if not material.HasAttribute(key):
            luster.slider(shot, animset, root.FindChildByName(group, False) or root.CreateControlGroup(group), title(key), material, key, low, high, value)


def title(key):
    return "%s: %s" % KEYS[key][:2]


def remove(shot):
    found = of(shot)
    if found:
        animset, model = found[0], found[0].gameModel
        track = shot.FindOrAddTrackGroup("channelTrackGroup").FindOrAddTrack("animSetEditorChannels", vs.DMECLIP_CHANNEL)
        clip = track.FindNamedClip(animset.GetName())
        if clip:
            track.RemoveClip(clip)
        for list_, one in (shot.animationSets, animset), (shot.scene.children, model):
            for i in reversed(range(len(list_))):
                if list_[i].GetHandle() == one.GetHandle():
                    del list_[i]


def values(shot):
    """What the settings are at the moment."""
    material = of(shot)[1]
    return dict((key, material.GetValue(key) if material.HasAttribute(key) else field[4]) for key, field in KEYS.items())


def change(shot, wanted):
    """Moves sliders. Those with keys of their own stay as they are."""
    animset, material = of(shot)
    kept = []
    for key, value in wanted.items():
        control, (_, _, low, high, _, _) = animset.FindControl(title(key)), KEYS[key]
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


def look(kind, name):
    """All the values of a look."""
    groups, more, looks = LOOKS[kind]
    return dict((key, dict(looks)[name].get(key, field[4])) for key, field in KEYS.items() if field[0] in groups or key in more)


def switch(shots, on):
    with Edit("Render Settings"):
        for shot in shots:
            (add if on else remove)(shot)


def read_cube(path):
    """Size, lowest and highest question, and colours of a .cube file, red first."""
    size, low, high, colours = 0, [0.0] * 3, [1.0] * 3, []
    for line in open(path):
        words = line.split("#")[0].split()
        if not words or words[0] in ("TITLE", "LUT_3D_INPUT_RANGE"):
            continue
        if words[0] == "LUT_1D_SIZE":
            raise IOError("This LUT has curves only. Luster takes 3D LUTs")
        try:
            if words[0] == "LUT_3D_SIZE":
                size = int(words[1])
            elif words[0] in ("DOMAIN_MIN", "DOMAIN_MAX"):
                (low if words[0] == "DOMAIN_MIN" else high)[:] = [float(w) for w in words[1:4]]
            else:
                colours.append([float(w) for w in words[:3]])
        except (ValueError, IndexError):
            raise IOError("Can't read this line of the LUT: " + line.strip()[:60])
    if not 2 <= size <= 129 or len(colours) != size ** 3 or any(len(c) != 3 for c in colours) or len(low) != 3 or len(high) != 3:
        raise IOError("This is not a whole 3D LUT")
    return size, low, high, colours


def set_lut(shots, path):
    """Gives shots the colours of a .cube file, or none."""
    number, name = 0, ""
    if path:
        size, low, high, colours = read_cube(path)
        level = lambda f: int(min(1.0, max(0.0, f)) * 65535 + 0.5)
        data = struct.pack("<i6f", size, *(low + high)) + "".join(struct.pack("<4H", level(r), level(g), level(b), 65535) for r, g, b in colours)
        number, name = zlib.crc32(data) & 0xffffff or 1, os.path.basename(path)  # a float holds 24 bits
        if not os.path.isdir(LUTS):
            os.makedirs(LUTS)
        with open("%s/%06x.lut" % (LUTS, number), "wb") as f:
            f.write(data)
    with Edit("LUT"):
        for shot in shots:
            found = of(shot)
            if found:
                for key, kind, value in ("$lutfile", vs.AT_FLOAT, float(number)), ("lutname", vs.AT_STRING, str(name)):
                    if not found[1].HasAttribute(key):
                        found[1].AddAttribute(key, kind)
                    found[1].SetValue(key, value)


def lut(shot):
    material = of(shot)[1]
    return str(material.GetValue("lutname")) if material.HasAttribute("lutname") else ""


def set_values(shots, wanted):
    kept = []
    with Edit("Change Render Settings"):
        for shot in shots:
            if of(shot):
                kept += change(shot, wanted)
    return kept
