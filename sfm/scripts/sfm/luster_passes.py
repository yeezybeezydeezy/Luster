"""Pictures for compositing: depth, normals, a mask for every character, and the reflections on their own."""
import ctypes
import math
import os
import re
import time

import sfmApp
import vs
from PySide import QtGui

import luster
import luster_map
from luster_parts import plugin

KINDS = [("picture", "Picture"), ("depth", "Depth"), ("normals", "Normals"), ("masks", "Mask for each character"), ("reflections", "Reflections")]
SMOOTH = 8  # looks at every frame, each a part of a pixel away from the others, so masks have soft edges

stopped = []


def stop():
    stopped.append(True)


def file_name(folder, what, frame, ending):
    folder = os.path.join(unicode(folder), what)
    if not os.path.isdir(folder):
        os.makedirs(folder)
    return os.path.join(folder, "%s_%04d.%s" % (what, frame, ending))


def redrawn(dll):
    """Waits for a picture of the shot the way it is now."""
    with luster.Quiet():
        pass
    before, end = dll.Drawn(), time.time() + 0.4
    while dll.Drawn() == before and time.time() < end:
        sfmApp.ProcessEvents()


def finished(dll, picture, wide, high):
    """Waits until SFM has put all its samples into the picture. Tells whether there is anything but black in it."""
    redrawn(dll)
    end, old, same, again = time.time() + 60, None, 0, 3
    while same < 6:
        if time.time() > end:
            raise ValueError("SFM doesn't finish this frame. Let the viewport show the shot, and try again.")
        sfmApp.ProcessEvents()
        time.sleep(0.02)
        dll.Frame(picture, ctypes.byref(wide), ctypes.byref(high))
        same = same + 1 if picture.raw == old else 0
        old = picture.raw
        if same == 6 and again and not old.translate(None, "\0\xff"):
            # SFM sometimes shows black where there is a picture, so it has to draw it anew. If it stays black, the shot may be.
            redrawn(dll)
            same, again = 0, again - 1
    return bool(old.translate(None, "\0\xff"))


def save(pixels, wide, high, path):
    if not QtGui.QImage(pixels, wide, high, wide * 4, QtGui.QImage.Format_RGB32).save(path):
        raise ValueError("Could not write " + path)


def export(folder, kinds, first, last, distance, tell):
    """Writes the frames from first to last. distance: what is that far from the camera is white in the depth pictures.
    tell(text) is called on the way. Gives how many frames there are, the seconds, and the frames that came out black."""
    rate = sfmApp.GetFramesPerSecond()
    for shot in sfmApp.GetShots():
        start = shot.GetStartTime().GetSeconds() * rate
        if start <= last and start + shot.GetDuration().GetSeconds() * rate > first:
            luster.camera_of(shot)
    dll = plugin("luster")
    for name in "Frame", "AddFrame", "AddMask", "SaveDepth", "SaveNormals":
        getattr(dll, name).restype = ctypes.c_bool
    wide, high = ctypes.c_int(), ctypes.c_int()
    if not dll.Frame(None, ctypes.byref(wide), ctypes.byref(high)):
        raise ValueError("SFM shows no picture yet. Open the viewport and try again.")
    picture, darker = ctypes.create_string_buffer(wide.value * high.value * 4), ctypes.create_string_buffer(wide.value * high.value * 4)
    refinement, where = sfmApp.GetDocumentRoot().settings.renderSettings.ProgressiveRefinement, luster_map.loaded()
    del stopped[:]
    black = []
    now, usual, count, start = sfmApp.GetHeadTimeInFrames(), refinement.GetValue("on"), 0, time.time()
    geometry = [kind for kind in kinds if kind in ("depth", "normals", "masks")]
    try:
        if "picture" in kinds or "reflections" in kinds:
            for frame in range(first, last + 1):
                if stopped:
                    break
                sfmApp.SetHeadTimeInFrames(frame)
                if not finished(dll, picture, wide, high):
                    black.append(frame)
                if "picture" in kinds:
                    save(picture, wide.value, high.value, file_name(folder, "picture", frame, "png"))
                if "reflections" in kinds:
                    dll.Reflections(False)
                    finished(dll, darker, wide, high)
                    dll.Reflections(True)
                    dll.Difference(picture, darker, wide.value * high.value)
                    save(picture, wide.value, high.value, file_name(folder, "reflections", frame, "png"))
                count += 1
                tell("Pictures: frame %d of %d" % (count, last - first + 1))
        if geometry and not stopped:
            # some shaders of SFM leave the depth of the map out, and one picture without samples has everything in one place
            if where:
                where.plain_all()
            with luster.Quiet():
                refinement.SetValue("on", False)
            count = 0
            for frame in range(first, last + 1):
                if stopped:
                    break
                sfmApp.SetHeadTimeInFrames(frame)
                look(dll, folder, geometry, frame, wide.value, high.value, picture, distance)
                count += 1
                tell("Depth, normals and masks: frame %d of %d" % (count, last - first + 1))
    finally:
        dll.Reflections(True)
        with luster.Quiet():
            refinement.SetValue("on", usual)
        if geometry and where:
            where.back_all()
        sfmApp.SetHeadTimeInFrames(now)
    return count, time.time() - start, black


def look(dll, folder, kinds, frame, wide, high, picture, distance):
    shot = sfmApp.GetShotAtCurrentTime()
    camera, characters = luster.camera_of(shot), sorted(luster.models(shot).items()) if "masks" in kinds else []
    characters = [(name, model) for name, model in characters if model.GetValue("visible")]
    place = camera.transform.GetOrientation()
    usual = vs.Quaternion(place.x, place.y, place.z, place.w)
    whole, (ahead, left, up) = vs.matrix3x4_t(), [vs.Vector() for _ in range(3)]
    camera.GetAbsTransform(whole)
    for i, axis in enumerate((ahead, left, up)):
        vs.mathlib.MatrixGetColumn(whole, i, axis)
    pixel = 2 * math.tan(math.radians(camera.GetFOVx()) / 2) / wide
    dll.StartFrame(len(characters))
    try:
        for i in range(SMOOTH if "masks" in kinds or "normals" in kinds else 1):
            if i:
                # the same camera turned by a part of a pixel
                x, y = (i * 0.7549 + 0.5) % 1 - 0.5, (i * 0.5698 + 0.5) % 1 - 0.5
                small, turned = vs.Quaternion(), vs.Quaternion()
                vs.mathlib.AngleQuaternion(vs.QAngle(math.degrees(y * pixel), math.degrees(x * pixel), 0), small)
                vs.mathlib.QuaternionMult(usual, small, turned)
                with luster.Quiet():
                    camera.transform.SetOrientation(turned)
            redrawn(dll)
            if not dll.AddFrame():
                raise ValueError("SFM shows no picture to take the depth from.")
            for k, (_, model) in enumerate(characters):
                with luster.Quiet():
                    model.SetValue("visible", False)
                redrawn(dll)
                dll.AddMask(k)
                with luster.Quiet():
                    model.SetValue("visible", True)
    finally:
        with luster.Quiet():
            camera.transform.SetOrientation(usual)
    if "depth" in kinds and not dll.SaveDepth(file_name(folder, "depth", frame, "exr"), ctypes.c_float(camera.GetValue("zfar") / distance)):
        raise ValueError("Could not write to " + folder)
    if "normals" in kinds:
        axes = (ctypes.c_float * 9)(-left.x, -left.y, -left.z, up.x, up.y, up.z, -ahead.x, -ahead.y, -ahead.z)
        if not dll.SaveNormals(file_name(folder, "normals", frame, "exr"), axes):
            raise ValueError("Could not write to " + folder)
    for k, (name, _) in enumerate(characters):
        dll.GetMask(k, picture)
        save(picture, wide, high, file_name(folder, "mask " + re.sub(r'[\\/:*?"<>|]', "", name), frame, "png"))
