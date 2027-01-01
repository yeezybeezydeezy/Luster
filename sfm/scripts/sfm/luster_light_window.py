"""The Lights tab of Luster's window."""
import sfmApp
from PySide import QtGui

import luster_light as light
from luster_light_settings import KEYS, KINDS
from luster_map import in_picture
from luster_parts import Click, Colour, Edit, Page, Slider

RGB = ("$lightred", "$lightgreen", "$lightblue")


class Lights(Page):
    def __init__(self, tool):
        Page.__init__(self, tool)
        form = self.group("Lights")
        text = QtGui.QLabel("Lights with the units of Blender, and shadows by rays. They shine on everything, next to SFM's own, in every shot that has Render on. SFM's own manipulators move and turn them, like any light of SFM. Aim and Place wait for a click into the viewport: on what it should shine at, or on the wall, floor or ceiling it should hang from.")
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
        self.which.activated.connect(lambda _: self.show_light())
        self.is_.activated.connect(self.change_kind)
        self.refresh()

    def chosen(self):
        """The shot and the light that is picked in the list."""
        shot, name = sfmApp.GetShotAtCurrentTime(), str(self.which.currentText())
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
        if not shot or not shot.camera:
            raise ValueError("Make a shot with a camera first.")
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
