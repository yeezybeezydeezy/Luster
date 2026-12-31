"""The Render tab of Luster's window."""
import sfmApp
from PySide import QtGui

import luster_bloom as bloom
from luster_parts import Page, Slider


class Bloom(Page):
    def __init__(self, tool):
        Page.__init__(self, tool)
        form = self.group("Render")
        text = QtGui.QLabel("Ray traced reflections and bounce light, fog, shadows where things touch, colour, and bloom in place of SFM's own. The bloom settings of the camera do nothing in shots that have it. Path traced wants 64 samples or more, which the camera's depth of field and motion blur quality give.")
        text.setWordWrap(True)
        form.addRow(text)
        self.where = QtGui.QComboBox()
        self.where.addItems(["This shot", "All shots"])
        form.addRow("Changes", self.where)
        form.addRow(self.buttons(("Turn on", lambda: self.switch(True)), ("Turn off", lambda: self.switch(False)), ("Refresh", self.refresh)))
        for kind, (_, _, looks) in bloom.LOOKS.items():
            box, line = QtGui.QComboBox(), QtGui.QHBoxLayout()
            box.addItems([name for name, _ in looks])
            line.addWidget(box, 1)
            line.addLayout(self.buttons(("Use", lambda kind=kind, box=box: self.use(kind, str(box.currentText())))))
            form.addRow(kind, line)
        self.lut = QtGui.QLabel("None")
        line = QtGui.QHBoxLayout()
        line.addWidget(self.lut, 1)
        line.addLayout(self.buttons(("Open...", self.open_lut), ("None", lambda: self.use_lut(None))))
        form.addRow("LUT", line)
        groups = {}
        for key, (group, label, low, high, default, tip) in bloom.KEYS.items():
            if group not in groups:
                groups[group] = self.section(group, group in ("Bounce light", "Glow"))
            self.field(groups[group], key, label, Slider(low, high, tip), lambda key=key: self.moved(key), default)
        self.column.addStretch(1)
        self.where.activated.connect(self.refresh)
        self.refresh()

    def shots(self):
        return list(sfmApp.GetShots()) if self.where.currentIndex() else [sfmApp.GetShotAtCurrentTime()]

    def refresh(self, *_):
        shot = sfmApp.GetShotAtCurrentTime()
        found = shot and bloom.of(shot)
        for key, value in (bloom.values(shot) if found else dict((key, field[4]) for key, field in bloom.KEYS.items())).items():
            self.fields[key].show_value(value)
        for part, _ in self.sections:
            part.setEnabled(bool(found))
        self.lut.setText(found and bloom.lut(shot) or "None")
        self.say("Every setting is also a slider of the animation set Render, to be keyed there." if found else "This shot is as SFM makes it.")

    def switch(self, on):
        def work():
            bloom.switch(self.shots(), on)
            self.refresh()
            return self.note.text()
        self.run("", work)

    def use(self, kind, name):
        def work():
            shots = self.shots()
            bloom.switch(shots, True)
            kept = bloom.set_values(shots, bloom.look(kind, name))
            self.refresh()
            return self.told(kept) or name + " is on."
        self.run("", work)

    def open_lut(self):
        path = QtGui.QFileDialog.getOpenFileName(self, "Open a LUT", "", "3D LUT (*.cube)")[0]
        if path:
            self.use_lut(path)

    def use_lut(self, path):
        def work():
            if path:
                bloom.switch(self.shots(), True)
            bloom.set_lut(self.shots(), path)
            self.refresh()
        self.run("LUT changed.", work)

    def moved(self, key):
        shots, wanted = self.shots(), {key: self.fields[key].value()}
        self.run("Changed.", lambda: self.told(bloom.set_values(shots, wanted)))

    def told(self, kept):
        return "Left alone, because they have keys: %s. Change those in the animation set." % ", ".join(sorted(set(kept))) if kept else None
