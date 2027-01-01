"""Luster's lights: sun, point, spot and area, with the units and controls of Blender's. Each one is an animation set with a transform like any light of SFM
and a slider for every setting, so it is moved, keyed and locked to other things the same way."""
import ctypes
import math

import vs

import luster
import luster_bloom as bloom
from luster_parts import Edit, find, plugin, text
from luster_light_settings import KEYS, KINDS

MODEL, MATERIAL = "models/luster/light.mdl", "models/luster/light"
NAMES = ("Point", "Sun", "Spot", "Area", "Area")
AWAY = 40  # how far from a wall a light is put


def of(shot):
    """Name, animation set and material of every light in a shot."""
    found = []
    for animset in shot.animationSets:
        model = getattr(animset, "gameModel", None)
        if model and str(model.GetValue("modelName")).replace("\\", "/").lower() == MODEL:
            material = luster.override(model, MATERIAL)
            if material:
                found.append((text(animset.GetName()), animset, material))
    return found


def title(key):
    return "%s: %s" % KEYS[key][:2]


def transform(shot, animset, model):
    """The control that SFM's own lights have as well."""
    control, to = vs.CreateElement("DmeTransformControl", "transform", shot.GetFileId()), model.transform
    for value, slot, what, kind, at in (("valuePosition", "positionChannel", "position", vs.AT_VECTOR3, to.GetPosition()), ("valueOrientation", "orientationChannel", "orientation", vs.AT_QUATERNION, to.GetOrientation())):
        control.SetValue(value, at)
        channel = vs.CreateElement("DmeChannel", "transform_" + slot, shot.GetFileId())
        channel.SetInput(control, value)
        channel.SetOutput(to, what)
        channel.SetMode(vs.CM_PLAY)
        channel.CreateLog(kind).SetKey(vs.DmeTime_t(0), at)
        if not control.HasAttribute(slot):
            control.AddAttribute(slot, vs.AT_ELEMENT)
        control.SetValue(slot, channel)
        luster.channels(animset, shot).channels.AddToTail(channel)
    animset.controls.AddToTail(control)
    animset.GetRootControlGroup().AddControl(control)


def sliders(shot, animset, material):
    """Those that its kind has and that aren't there yet."""
    root, kind = animset.GetRootControlGroup(), int(material.GetValue("$lightkind") + 0.5)
    for key, (group, _, low, high, value, _, kinds) in KEYS.items():
        if kind in kinds and not material.HasAttribute(key):
            luster.slider(shot, animset, root.FindChildByName(group, False) or root.CreateControlGroup(group), title(key), material, key, low, high, value)


def turned(way):
    """The turn with which a light shines that way."""
    size = math.sqrt(sum(way[i] * way[i] for i in range(3))) or 1  # SFM's vectors have no end for a loop
    down, left = -math.asin(max(-1.0, min(1.0, way[2] / size))) / 2, math.atan2(way[1], way[0]) / 2
    return vs.Quaternion(-math.sin(down) * math.sin(left), math.sin(down) * math.cos(left), math.cos(down) * math.sin(left), math.cos(down) * math.cos(left))


def seen(x=0.5, y=0.5):
    """Where the picture is taken from, where it looks at a place in it, what is there and where that faces. The last two are None for the sky.
    It is what the viewport shows, be that the shot's camera or the work camera."""
    dll, out = plugin("luster"), (ctypes.c_float * 12)()
    dll.Seen.restype = ctypes.c_int
    found = dll.Seen(ctypes.c_float(x), ctypes.c_float(y), out)
    if not found:
        raise ValueError("SFM has drawn nothing with Render on yet. Open the viewport and try again.")
    parts = [vs.Vector(*out[i:i + 3]) for i in range(0, 12, 3)]
    return parts if found > 1 else parts[:2] + [None, None]


def work_camera():
    """SFM's own camera for looking around. It belongs to no session."""
    data = vs.g_pDataModel
    at, count = data.FirstAllocatedElement(), data.GetAllocatedElementCount()
    for _ in range(count):
        one = data.GetElement(at)
        if one and one.GetTypeString() == "DmeCamera" and one.GetName() == "work camera":
            return one
        at = data.NextAllocatedElement(at)
    raise ValueError("SFM's work camera can't be found.")


def put(shot, light, at=None, turn=None, step=Edit):
    """Moves a light, or only turns it. One that moves by itself stays as it is. step is what the change is to undo."""
    name, animset, _ = light
    model, control = animset.gameModel, animset.FindControl("transform")
    for value, slot, to in (("valuePosition", "positionChannel", at), ("valueOrientation", "orientationChannel", turn)):
        if to is not None and control.GetValue(slot).GetLog().GetKeyCount() > 1:
            raise ValueError("%s has keys for where it is. Move it in SFM." % name)
    with step("Move Light"):
        if at is not None:
            model.SetAbsPosition(at)
        if turn is not None:
            model.SetAbsOrientation(turn)
        for value, slot, now in ("valuePosition", "positionChannel", model.transform.GetPosition()), ("valueOrientation", "orientationChannel", model.transform.GetOrientation()):
            control.SetValue(value, now)
            log = control.GetValue(slot).GetLog()
            if log.GetKeyCount() < 2:
                log.ClearKeys()
                log.SetKey(vs.DmeTime_t(0), now)


def new(shot, kind, like=None):
    """A light where the viewport looks from, which may be as another one is."""
    bloom.add(shot)  # without it nothing of this is drawn
    if like:
        at, turn = like[1].gameModel.GetAbsPosition(), like[1].gameModel.GetAbsOrientation()
    else:
        try:
            at, way = seen()[:2]
            turn = turned(way)
        except ValueError:
            at, turn = luster.camera_of(shot).GetAbsPosition(), shot.camera.GetAbsOrientation()
    made = add(shot, kind, at, turn)
    if like:
        change(shot, made, dict((key, value) for key, value in values(like[2]).items() if kind in KEYS[key][6]))
    return made


def remove(shot, light):
    _, animset, _ = light
    track = shot.FindOrAddTrackGroup("channelTrackGroup").FindOrAddTrack("animSetEditorChannels", vs.DMECLIP_CHANNEL)
    clip = track.FindNamedClip(animset.GetName())
    if clip:
        track.RemoveClip(clip)
    for list_, one in (shot.animationSets, animset), (shot.scene.children, animset.gameModel):
        for i in reversed(range(len(list_))):
            if list_[i].GetHandle() == one.GetHandle():
                del list_[i]


def add(shot, kind, at, turn):
    """A new light of a kind, at a place and turned like a camera that looks where it shines."""
    find(MODEL)
    taken, number = [str(a.GetName()) for a in shot.animationSets], 1
    while "%s light %d" % (NAMES[kind], number) in taken:
        number += 1
    name = "%s light %d" % (NAMES[kind], number)
    model = vs.CreateElement("DmeGameModel", name, shot.GetFileId())
    model.SetValue("modelName", MODEL)
    studio = model.GetStudioHdr()
    model.AddBones(studio, 0, studio.numbones)
    model.transform.SetPosition(at)
    model.transform.SetOrientation(turn)
    shot.scene.AddChild(model)
    animset = vs.CreateElement("DmeAnimationSet", name, shot.GetFileId())
    if not animset.HasAttribute("gameModel"):
        animset.AddAttribute("gameModel", vs.AT_ELEMENT)
    animset.SetValue("gameModel", model)
    shot.animationSets.AddToTail(animset)
    material = vs.CreateElement("DmeMaterial", "light", shot.GetFileId())
    material.SetValue("mtlName", MATERIAL)
    material.AddAttribute("$lightkind", vs.AT_FLOAT).SetValue(float(kind))
    (model.GetValue("materials") if model.HasAttribute("materials") else model.AddAttribute("materials", vs.AT_ELEMENT_ARRAY)).AddToTail(material)
    transform(shot, animset, model)
    sliders(shot, animset, material)
    return name, animset, material


def values(material):
    return dict((key, material.GetValue(key) if material.HasAttribute(key) else field[4]) for key, field in KEYS.items())


def change(shot, light, wanted):
    """Moves sliders. Those with keys of their own stay as they are, and are returned."""
    _, animset, material = light
    if "$lightkind" in wanted:
        material.SetValue("$lightkind", float(wanted.pop("$lightkind")))
    sliders(shot, animset, material)  # also those that came with a newer version
    kind = int(material.GetValue("$lightkind") + 0.5)
    wanted = dict((key, value) for key, value in wanted.items() if kind in KEYS[key][6])
    return luster.move_sliders(animset, material, KEYS, title, wanted)
