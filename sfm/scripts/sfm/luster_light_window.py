"""The Lights tab of Luster's window."""
import sfmApp
from PySide import QtCore, QtGui

import vs

import luster
import luster_light as light
from luster_light_settings import KEYS, KINDS
from luster_map import in_picture
from luster_parts import Click, Colour, Edit, Page, Slider

RGB = ("$lightred", "$lightgreen", "$lightblue")


class Flight(object):
    """SFM's work camera carries a light, until the viewport shows something else."""
    def __init__(self, shot, one):
        self.shot, self.name = shot.GetHandle(), one[0]
        self.camera, self.back = light.work_camera(), not self.shown()
        model = one[1].gameModel
        self.start = self.now = self.copy(model.GetAbsPosition(), model.GetAbsOrientation())
        light.put(shot, one, *(self.start + (luster.Quiet,)))  # says so if it has keys
        to = self.camera.transform
        self.before = self.copy(to.GetPosition(), to.GetOrientation())
        self.place(self.start)
        if self.back:
            self.toggle()

    def copy(self, at, turn):
        return vs.Vector(at.x, at.y, at.z), vs.Quaternion(turn.x, turn.y, turn.z, turn.w)

    def place(self, there):
        with luster.Quiet():
            self.camera.transform.SetPosition(there[0])
            self.camera.transform.SetOrientation(there[1])

    def viewport(self):
        """The primary viewport, and the name of the camera it shows."""
        for editor in QtGui.QApplication.allWidgets():
            try:
                if editor.metaObject().className() == "CQPrimaryViewportEditor":
                    for button in editor.findChildren(QtGui.QWidget):
                        if button.toolTip() == "Camera":
                            return editor, button.property("text")
            except RuntimeError:  # closed meanwhile
                pass
        raise ValueError("Open the primary viewport first.")

    def shown(self):
        return self.viewport()[1] == "Work Camera"

    def toggle(self):
        QtCore.QMetaObject.invokeMethod(self.viewport()[0], "ToggleWorkCamera")

    def find(self):
        """(shot, light), or None when a session without them was opened or the light was removed."""
        for shot in sfmApp.GetShots():
            if shot.GetHandle() == self.shot:
                for one in light.of(shot):
                    if one[0] == self.name:
                        return shot, one

    def follow(self):
        """Brings the light to the camera. False when it is over."""
        found, shot = self.find(), sfmApp.GetShotAtCurrentTime()
        try:
            if not found or not shot or shot.GetHandle() != self.shot or not self.shown():
                return False
        except ValueError:
            return False
        to = self.camera.transform
        here = self.copy(to.GetPosition(), to.GetOrientation())
        if any(abs(getattr(a, k) - getattr(b, k)) > 1e-5 for a, b, keys in zip(here, self.now, ("xyz", "xyzw")) for k in keys):
            light.put(*(found + here + (luster.Quiet,)))
            self.now = here
        return True

    def land(self):
        """One step for undo, and the viewport as it was."""
        found = self.find()
        if found and self.now is not self.start:
            light.put(*(found + self.start + (luster.Quiet,)))
            light.put(*(found + self.now))
        self.place(self.before)
        if self.back and self.shown():
            self.toggle()
        if not found:
            return "The light is gone."


class Lights(Page):
    def __init__(self, tool):
        Page.__init__(self, tool)
        form = self.group("Lights")
        text = QtGui.QLabel("Lights with the units of Blender, and shadows by rays. They shine on everything, next to SFM's own, in every shot that has Render on. SFM's own manipulators move and turn them, like any light of SFM. Fly looks through a light and moves it like a camera. Aim and Place wait for a click into the viewport: on what it should shine at, or on the wall, floor or ceiling it should hang from.")
        text.setWordWrap(True)
        form.addRow(text)
        self.kind, line = QtGui.QComboBox(), QtGui.QHBoxLayout()
        self.kind.addItems(KINDS)
        line.addWidget(self.kind, 1)
        line.addLayout(self.buttons(("Add", self.add)))
        form.addRow("New", line)
        self.which = QtGui.QComboBox()
        self.which.setMinimumContentsLength(10)
        form.addRow("Light", self.which)
        self.is_ = QtGui.QComboBox()
        self.is_.addItems(KINDS)
        form.addRow("Kind", self.is_)
        form.addRow(self.buttons(("Aim", lambda: self.click(False)), ("Place", lambda: self.click(True)), ("To view", self.to_view)))
        line = self.buttons(("Fly", self.fly))
        self.flies = line.itemAt(0).widget()
        self.flies.setCheckable(True)
        self.flies.setToolTip("Looks through the light, like SFM does with its own. Move as with the work camera and the light comes along")
        form.addRow(line)
        form.addRow(self.buttons(("Duplicate", self.duplicate), ("Remove", self.remove), ("Refresh", self.refresh)))
        groups = {}
        for key, (group, label, low, high, default, tip, _) in KEYS.items():
            if key == "$lightkind" or key in RGB[1:]:
                continue
            if group not in groups:
                groups[group] = self.section(group, group != "Influence")
            if key == RGB[0]:
                self.field(groups[group], RGB, "Colour", Colour(""), lambda: self.moved(RGB), [1, 1, 1])
            else:
                self.field(groups[group], key, label, Slider(low, high, tip), lambda key=key: self.moved(key), default)
        self.column.addStretch(1)
        self.flight, self.timer = None, QtCore.QTimer(self)
        self.timer.timeout.connect(self.follow)
        self.which.activated.connect(lambda _: self.show_light())
        self.is_.activated.connect(self.change_kind)
        self.refresh()

    def chosen(self):
        """The shot and the light that is picked in the list."""
        shot, name = sfmApp.GetShotAtCurrentTime(), self.which.currentText()
        for one in light.of(shot) if shot else ():
            if one[0] == name:
                return shot, one
        raise ValueError("Add a light first.")

    def refresh(self, *_):
        shot = sfmApp.GetShotAtCurrentTime()
        self.fill(self.which, [name for name, _, _ in light.of(shot)] if shot else [])
        self.show_light()

    def show_light(self):
        try:
            now = light.values(self.chosen()[1][2])
        except ValueError:
            now = None
        for part, _ in self.sections:
            part.setEnabled(now is not None)
        self.is_.setEnabled(now is not None)
        if now is None:
            now = dict((key, field[4]) for key, field in KEYS.items())
        kind = int(now["$lightkind"] + 0.5)
        self.is_.setCurrentIndex(kind)
        for key, widget in self.fields.items():
            widget.show_value([now[k] for k in RGB] if key == RGB else now[key])
            has = key == RGB or kind in KEYS[key][6]
            for _, form in self.sections:
                name = form.labelForField(widget)
                if name:
                    name.setVisible(has)
            widget.setVisible(has)
        self.say("Every setting is also a slider of the light's animation set, to be keyed there." if self.which.count() else "No lights of Luster in this shot.")

    def choose(self, name):
        self.refresh()
        self.which.setCurrentIndex(self.which.findText(name))
        self.show_light()

    def make(self, kind, like):
        shot = sfmApp.GetShotAtCurrentTime()
        luster.camera_of(shot)
        with Edit("Add Light"):
            name = light.new(shot, kind, like)[0]
        self.choose(name)
        return name + (" is where the other one is. Move it." if like else " is where the viewport looks from, and shines where it looks.")

    def add(self):
        kind = self.kind.currentIndex()
        self.run("", lambda: self.make(kind, None))

    def duplicate(self):
        def work():
            like = self.chosen()[1]
            return self.make(int(like[2].GetValue("$lightkind") + 0.5), like)
        self.run("", work)

    def remove(self):
        def work():
            shot, one = self.chosen()
            with Edit("Remove Light"):
                light.remove(shot, one)
            self.refresh()
            return one[0] + " is gone."
        self.run("", work)

    def change_kind(self, kind):
        def work():
            shot, one = self.chosen()
            with Edit("Change Light"):
                light.change(shot, one, {"$lightkind": kind})
            self.show_light()
        self.run("Changed.", work)

    def moved(self, key):
        value = self.fields[key].value()
        wanted = dict(zip(RGB, value)) if key == RGB else {key: value}

        def work():
            shot, one = self.chosen()
            with Edit("Change Light"):
                kept = light.change(shot, one, wanted)
            return "Left alone, because it has keys: %s. Change it in the animation set." % ", ".join(kept) if kept else None
        self.run("Changed.", work)

    def fly(self):
        if self.flight:
            self.land()
            return

        def work():
            self.flies.setChecked(False)
            shot, one = self.chosen()
            self.flight = Flight(shot, one)
            self.flies.setChecked(True)
            self.timer.start(40)
            return "You look through %s. Hold the left mouse button in the viewport and move with W, A, S and D. Press Fly again when it is right." % one[0]
        self.run("", work)

    def follow(self):
        if not self.tool.jobs and not self.flight.follow():
            self.land()

    def land(self):
        self.timer.stop()
        flight, self.flight = self.flight, None
        self.flies.setChecked(False)
        self.run("The light stays here.", flight.land)

    def to_view(self):
        def work():
            shot, one = self.chosen()
            at, way = light.seen()[:2]
            light.put(shot, one, at, light.turned(way))
        self.run("It is where the viewport looks from.", work)

    def click(self, puts):
        self.say(("Click where it should be. It faces away from what is there." if puts else "Click what it should shine at.") + " Escape stops it.")
        self.clicking = Click(lambda place: self.clicked(place, puts))

    def clicked(self, place, puts):
        if not place:
            self.say("Nothing picked.")
            return

        def work():
            shot, one = self.chosen()
            inside = in_picture(*place)
            if not inside:
                raise ValueError("That was beside the picture.")
            _, way, there, face = light.seen(*inside[:2])
            if puts and not there:
                raise ValueError("There is nothing to put it at.")
            if puts:
                light.put(shot, one, there + face * light.AWAY, light.turned(face))
            else:
                light.put(shot, one, None, light.turned(there - one[1].gameModel.GetAbsPosition() if there else way))
        self.run("Moved." if puts else "Turned.", work)
