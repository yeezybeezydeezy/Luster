"""The window of Luster: pick a model and one of its materials, then what it should be made of."""
import os

import sfmApp
from PySide import QtCore, QtGui

import luster
import luster_bloom_window
import luster_map
import luster_passes
from luster_parts import Colour, Page, Slider, find

SIZE = 68
MAP = "The map"


class Click(QtCore.QObject):
    """Waits for one click into the viewport and tells where it was, from 0 to 1 across and down."""
    def __init__(self, found):
        QtCore.QObject.__init__(self)
        self.found = found
        QtGui.QApplication.setOverrideCursor(QtCore.Qt.CrossCursor)
        QtGui.QApplication.instance().installEventFilter(self)

    def eventFilter(self, widget, event):
        if event.type() == QtCore.QEvent.KeyPress and event.key() == QtCore.Qt.Key_Escape:
            self.end(None)
            return True
        if event.type() != QtCore.QEvent.MouseButtonPress or not isinstance(widget, QtGui.QWidget):
            return False
        inside = widget.objectName() == "QViewportArea"
        self.end((event.pos().x(), event.pos().y(), widget.width(), widget.height()) if inside else None)
        return inside

    def end(self, place):
        QtGui.QApplication.instance().removeEventFilter(self)
        QtGui.QApplication.restoreOverrideCursor()
        self.found(place)


class Tabs(QtGui.QTabWidget):
    def __init__(self, tool):
        QtGui.QTabWidget.__init__(self)
        self.pages = [Window(tool), luster_bloom_window.Bloom(tool)]
        for page, title in zip(self.pages, ("Materials", "Render")):
            self.addTab(page, title)

    def refresh(self):
        for page in self.pages:
            page.refresh()


class Window(Page):
    def __init__(self, tool):
        Page.__init__(self, tool)
        self.model, self.material, self.kind = QtGui.QComboBox(), QtGui.QComboBox(), QtGui.QComboBox()
        self.model.setMinimumContentsLength(10)
        self.material.setMinimumContentsLength(10)
        self.whose, self.mine, self.moving = QtGui.QComboBox(), QtGui.QComboBox(), QtGui.QComboBox()
        self.whose.addItems(["Every model that wears it", "Only this character"])
        self.whose.setToolTip("SFM shares materials between models and sessions. A character can get its own, which nothing else wears")
        self.choice, self.keys = None, {}

        form = self.group("Material")
        form.addRow("Model", self.model)
        form.addRow("Material", self.material)
        form.addRow("Changes", self.whose)
        form.addRow(self.buttons(("Pick on the map", self.wait_for_click), ("Whole map", self.whole_map)))
        form.addRow(self.buttons(("Use Luster", self.convert), ("Original", self.restore), ("Refresh", self.refresh)))
        form.addRow(self.buttons(("Undo", self.undo), ("Redo", self.redo), ("Copy", self.copy), ("Paste", self.paste)))

        form = self.group("Library")
        self.search = QtGui.QLineEdit()
        self.search.setPlaceholderText("Search")
        self.kind.addItem("All")
        self.pictures = QtGui.QListWidget()
        self.pictures.setViewMode(QtGui.QListView.IconMode)
        self.pictures.setIconSize(QtCore.QSize(SIZE, SIZE))
        self.pictures.setGridSize(QtCore.QSize(SIZE + 26, SIZE + 36))
        self.pictures.setResizeMode(QtGui.QListView.Adjust)
        self.pictures.setMovement(QtGui.QListView.Static)
        self.pictures.setUniformItemSizes(True)
        self.pictures.setWordWrap(True)
        self.pictures.setTextElideMode(QtCore.Qt.ElideRight)
        font = self.pictures.font()
        font.setPointSize(font.pointSize() - 1)
        self.pictures.setFont(font)
        self.pictures.setMinimumHeight(270)
        folder = find("scripts/sfm/luster")
        for group, entries in luster.catalogue():
            self.kind.addItem(group)
            for name, title in entries:
                item = QtGui.QListWidgetItem(QtGui.QIcon(os.path.join(folder, name + ".png")), title, self.pictures)
                item.setData(QtCore.Qt.UserRole, name)
                item.setData(QtCore.Qt.UserRole + 1, group)
                item.setToolTip(title)
        line = QtGui.QHBoxLayout()
        line.addWidget(self.kind)
        line.addWidget(self.search, 1)
        form.addRow(line)
        form.addRow(self.pictures)

        form = self.group("My materials")
        self.title = QtGui.QLineEdit()
        self.title.setPlaceholderText("Name for this material")
        form.addRow(self.mine)
        form.addRow(self.buttons(("Use", self.use_mine), ("Delete", self.forget)))
        line = QtGui.QHBoxLayout()
        line.addWidget(self.title, 1)
        line.addLayout(self.buttons(("Save", self.keep)))
        form.addRow(line)

        form = self.group("Keyframes")
        for key, field in luster.KEYS.items():
            if not isinstance(field[4], list) and key != "$lusterlive":
                self.moving.addItem("%s: %s" % (field[0], field[1]), key)
        form.addRow("Value", self.moving)
        form.addRow(self.buttons(("Add slider", self.add_slider), ("Remove sliders", self.remove_sliders)))

        form = self.group("Surroundings")
        self.around = QtGui.QComboBox()
        self.list_surroundings()
        self.around.setCurrentIndex(1)
        form.addRow("Reflects", self.around)
        form.addRow(self.buttons(("Capture from the shot", self.capture)))
        groups = {"Surroundings": form}
        for key, (group, label, low, high, default, tip) in luster.KEYS.items():
            if group not in groups:
                groups[group] = self.group(group)
            self.field(groups[group], key, label, Colour(tip) if isinstance(default, list) else Slider(low, high, tip), self.adjust)
        groups["Surroundings"].addRow(self.buttons(("Same on the whole model or map", lambda: self.spread("Surroundings"))))
        groups["Weather and wear"].addRow(self.buttons(("Same on the whole model or map", lambda: self.spread("Weather and wear"))))

        form = self.group("Render passes")
        self.folder, self.kinds = QtGui.QLineEdit(os.path.abspath(os.path.join("usermod", "elements", "luster_passes"))), {}
        line = QtGui.QHBoxLayout()
        line.addWidget(self.folder, 1)
        line.addLayout(self.buttons(("Browse", self.browse)))
        form.addRow(line)
        for kind, title in luster_passes.KINDS:
            self.kinds[kind] = QtGui.QCheckBox(title)
            self.kinds[kind].setChecked(kind != "picture")
            form.addRow(self.kinds[kind])
        self.first, self.last, self.distance = [QtGui.QSpinBox() for _ in range(3)]
        for box, tip in (self.first, "Frame of the session"), (self.last, "Frame of the session"), (self.distance, "What is this far from the camera is white in the depth pictures, in units"):
            box.setRange(0, 1000000)
            box.setToolTip(tip)
        self.distance.setValue(1000)
        form.addRow("From frame", self.first)
        form.addRow("To frame", self.last)
        form.addRow("Depth ends at", self.distance)
        form.addRow(self.buttons(("This shot", self.this_shot), ("Export", self.export), ("Stop", luster_passes.stop)))
        self.column.addStretch(1)

        self.model.currentIndexChanged.connect(self.chosen_model)
        self.material.currentIndexChanged.connect(self.chosen_material)
        self.kind.currentIndexChanged.connect(self.filter)
        self.search.textChanged.connect(self.filter)
        self.pictures.itemClicked.connect(self.pick)
        self.around.activated.connect(self.adjust)
        self.whose.activated.connect(self.set_whose)
        self.refresh()
        self.this_shot()

    def refresh(self):
        shot = sfmApp.GetShotAtCurrentTime()
        self.models = luster.models(shot) if shot else {}
        self.map = luster_map.loaded()
        self.fill(self.model, sorted(self.models) + ([MAP] if self.map else []))
        self.fill(self.mine, luster.saved())
        self.list_surroundings()
        self.chosen_model()

    def list_surroundings(self):
        self.places = list(luster.SURROUNDINGS) + [("My shot: " + title, luster.MINE + title) for title in luster.captured()]
        self.fill(self.around, [title for title, _ in self.places])

    def character(self):
        return self.models.get(str(self.model.currentText()))

    def on_map(self):
        return self.map is not None and str(self.model.currentText()) == MAP

    def wearer(self):
        """Where the functions for the chosen material are."""
        return self.map if self.on_map() else luster

    def chosen_model(self, *_):
        model = self.character()
        self.whose.setEnabled(model is not None)
        self.whose.setCurrentIndex(1 if model and luster.alone(model) else 0)
        self.names = dict((name.split("/")[-1], name) for name in luster.materials(model)) if model else {}
        if self.on_map():
            self.names = dict((name, name) for name in self.map.names)
        self.fill(self.material, sorted(self.names))
        self.chosen_material()

    def name(self):
        return self.names.get(str(self.material.currentText()))

    def chosen_material(self, *_):
        name = self.name()
        now = luster.current(name) if name else None
        self.show_keys(*(now or (None, {})))
        others = self.sharing(name) if name and not self.on_map() else []
        if not self.models and not self.map:
            self.say("There is no model in this shot and no map. Add one, then press Refresh.")
        elif now:
            self.say("%s is a Luster material%s." % (luster.before(name), " from the library: " + now[0] if now[0] else ""))
        else:
            self.say("Press Use Luster to keep its textures, or pick a material from the library.")
        if others:
            self.say("%s It also changes on %s." % (self.note.text(), ", ".join(others)))

    def sharing(self, name):
        """The other models in the shot that wear this material."""
        mine = str(self.model.currentText())
        return [other for other in sorted(self.models) if other != mine and name in luster.materials(self.models[other])]

    def show_keys(self, choice, keys):
        self.choice, self.keys = choice, keys
        paths = [path for _, path in self.places]
        if keys.get("$envmap") in paths:
            self.around.setCurrentIndex(paths.index(keys["$envmap"]))
        for key, value in luster.values(keys).items():
            self.fields[key].show_value(value)
            self.fields[key].setEnabled(choice is not None)

    def filter(self, *_):
        words, kind = self.search.text().lower().split(), self.kind.currentText()
        for i in range(self.pictures.count()):
            item = self.pictures.item(i)
            text = (item.text() + " " + item.data(QtCore.Qt.UserRole + 1)).lower()
            item.setHidden(kind not in ("All", item.data(QtCore.Qt.UserRole + 1)) or not all(word in text for word in words))

    def use(self, choice, make):
        """Gives the chosen material new keys."""
        name, around = self.name(), self.surroundings()
        if name:
            def work():
                keys = make(name)
                luster.remember([name])
                self.wearer().change(name, choice, keys, self.surrounded(luster.values(keys)), around)
                self.chosen_material()
                return self.note.text()
            self.run("", work)

    def convert(self):
        self.use("", self.wearer().own)

    def pick(self, item):
        choice = str(item.data(QtCore.Qt.UserRole))
        self.use(choice, lambda name: luster.from_library(choice))

    def restore(self):
        name = self.name()
        if name:
            def work():
                luster.remember([name])
                self.wearer().restore(name)
                self.chosen_material()
                return "%s is as it was." % luster.before(name)
            self.run("", work)

    def surroundings(self):
        return self.places[self.around.currentIndex()][1]

    def surrounded(self, values, group="Surroundings"):
        """The values with what the window says in one of its groups."""
        return dict(values, **dict((key, self.fields[key].value()) for key, field in luster.KEYS.items() if field[0] == group))

    def spread(self, group):
        """Gives every changed material of the model or map the same surroundings or weather."""
        names, around = sorted(self.names.values()), self.surroundings() if group == "Surroundings" else None

        def work():
            count, where = 0, self.wearer()
            luster.remember(names)
            for name in names:
                now = luster.current(name)
                if now:
                    where.change(name, now[0], now[1], self.surrounded(luster.values(now[1]), group), around)
                    count += 1
            return "%d material%s changed." % (count, "" if count == 1 else "s")
        self.run("", work)

    def whole_map(self):
        """Makes every plain material of the map a Luster one with its own textures."""
        if not self.map:
            self.say("There is no map. Load one, then press Refresh.")
            return
        around = self.surroundings()

        def work():
            names = [name for name in self.map.simple() if not luster.current(name)]
            luster.remember(names)
            for name in names:
                keys = self.map.own(name)
                self.map.change(name, "", keys, self.surrounded(luster.values(keys)), around)
            self.model.setCurrentIndex(self.model.findText(MAP))
            self.chosen_material()
            return "%d materials of the map are Luster now, with their own textures. Undo takes all of them back." % len(names)
        self.say("Working on the map...")
        self.run("", work)

    def wait_for_click(self):
        if self.map:
            self.say("Click a floor, a wall or the ground in the viewport. Escape stops it.")
            self.click = Click(self.clicked)
        else:
            self.say("There is no map. Load one, then press Refresh.")

    def clicked(self, place):
        if not place:
            self.say("Nothing picked.")
            return

        def work():
            name = self.map.picked(*place)
            if not name:
                return "That isn't a part of the map that can be changed. Models are in the list above."
            self.model.setCurrentIndex(self.model.findText(MAP))
            self.material.setCurrentIndex(self.material.findText(name))
            return self.note.text()
        self.say("Looking...")
        self.run("", work)

    def browse(self):
        folder = QtGui.QFileDialog.getExistingDirectory(self, "Folder for the passes", self.folder.text())
        if folder:
            self.folder.setText(folder)

    def this_shot(self):
        shot = sfmApp.GetShotAtCurrentTime()
        if shot:
            rate, start = sfmApp.GetFramesPerSecond(), shot.GetStartTime().GetSeconds()
            self.first.setValue(int(round(start * rate)))
            self.last.setValue(int(round((start + shot.GetDuration().GetSeconds()) * rate)) - 1)

    def export(self):
        folder, kinds = self.folder.text(), [kind for kind, _ in luster_passes.KINDS if self.kinds[kind].isChecked()]
        first, last, distance = self.first.value(), self.last.value(), float(max(1, self.distance.value()))
        if not kinds or last < first:
            self.say("Tick what to export, and let the last frame come after the first.")
            return

        def work():
            count, seconds, black = luster_passes.export(folder, kinds, first, last, distance, self.say)
            text = "%d frames in %d seconds, in %s" % (count, seconds, folder)
            if black:
                text += ". Black, look at these again: " + ", ".join(str(frame) for frame in black[:20]) + (" and more" if len(black) > 20 else "")
            return text
        self.run("", work)

    def adjust(self, *_):
        name, around = self.name(), self.surroundings()
        if name and self.choice is not None:
            choice, keys, wanted = self.choice, self.keys, dict((key, widget.value()) for key, widget in self.fields.items())
            self.run("Saved.", lambda: self.save(name, choice, keys, wanted, around))

    def save(self, name, choice, keys, wanted, around):
        luster.remember([name])
        self.wearer().change(name, choice, keys, wanted, around)
        self.keys = luster.current(name)[1]

    def set_whose(self, index):
        model = self.character()
        if model:
            def work():
                (luster.separate if index else luster.together)(model)
                self.chosen_model()
                return "Changes only show on this character now." if index else "It wears the shared materials again. Undo gives it its own back."
            self.run("", work)

    def undo(self):
        self.step(luster.steps, luster.undone, "Undone.")

    def redo(self):
        self.step(luster.undone, luster.steps, "Done again.")

    def step(self, source, target, words):
        def work():
            luster.back(source, target)
            self.chosen_model()
            return words
        self.run("", work)

    def copy(self):
        if self.choice is None:
            self.say("Press Use Luster or pick a material first, then copy it.")
        else:
            luster.copied[:] = [self.choice, dict(self.keys)]
            self.say("Copied. Choose another material and press Paste.")

    def paste(self):
        if luster.copied:
            self.take(*luster.copied)
        else:
            self.say("Copy a material first.")

    def take(self, choice, keys):
        """Puts a copied or saved material on the chosen one."""
        name = self.name()
        if name:
            def work():
                luster.remember([name])
                self.wearer().change(name, *luster.mixed(name, choice, keys, self.wearer().own))
                self.chosen_material()
                return self.note.text()
            self.run("", work)

    def keep(self):
        if self.choice is None:
            self.say("Press Use Luster or pick a material first, then save it.")
            return
        try:
            title = luster.save(self.title.text(), self.choice, self.keys)
        except (ValueError, IOError, OSError) as problem:
            self.say(str(problem))
            return
        self.fill(self.mine, luster.saved())
        self.mine.setCurrentIndex(self.mine.findText(title))
        self.say("Saved as %s." % title)

    def use_mine(self):
        if self.mine.currentText():
            self.take(*luster.load_saved(self.mine.currentText()))

    def forget(self):
        title = self.mine.currentText()
        if title and QtGui.QMessageBox.question(self, "Luster", "Delete %s?" % title, QtGui.QMessageBox.Yes | QtGui.QMessageBox.No) == QtGui.QMessageBox.Yes:
            luster.forget(title)
            self.fill(self.mine, luster.saved())

    def add_slider(self):
        model, name, key = self.character(), self.name(), str(self.moving.itemData(self.moving.currentIndex()))
        if self.on_map():
            self.say("Only materials of models can have sliders.")
        elif name:
            self.run("", lambda: "Added \"%s\" to the animation set, in the group Luster." % luster.add_slider(model, name, key))

    def remove_sliders(self):
        model, name = self.character(), self.name()
        if name and model:
            def work():
                count = luster.remove_sliders(model, name)
                return "%d slider%s removed." % (count, "" if count == 1 else "s")
            self.run("", work)

    def capture(self):
        model, title = self.character(), str(self.model.currentText())
        if model or self.on_map():
            def work():
                made = luster.look_around(model, title)
                self.list_surroundings()
                self.around.setCurrentIndex([path for _, path in self.places].index(luster.MINE + made))
                name = self.name()
                if luster.current(name):
                    self.save(name, self.choice, self.keys, dict((key, widget.value()) for key, widget in self.fields.items()), self.surroundings())
                return "Saved as \"%s\" under Reflects. \"Same on the whole model\" gives it to the other materials." % made
            self.say("Looking around...")
            self.run("", work)
