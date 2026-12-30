"""The window of Luster: pick a model and one of its materials, then what it should be made of."""
import os

import sfmApp
from PySide import QtCore, QtGui

import luster
from luster_parts import Colour, Page, Slider, find

SIZE = 68


class Window(Page):
    def __init__(self, tool):
        Page.__init__(self, tool)
        self.model, self.material, self.kind = QtGui.QComboBox(), QtGui.QComboBox(), QtGui.QComboBox()
        self.model.setMinimumContentsLength(10)
        self.material.setMinimumContentsLength(10)
        self.choice, self.keys = None, {}

        form = self.group("Material")
        form.addRow("Model", self.model)
        form.addRow("Material", self.material)
        form.addRow(self.buttons(("Use Luster", self.convert), ("Original", self.restore), ("Refresh", self.refresh)))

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

        form = self.group("Surroundings")
        self.around = QtGui.QComboBox()
        self.around.addItems([title for title, _ in luster.SURROUNDINGS])
        self.around.setCurrentIndex(1)
        form.addRow("Reflects", self.around)
        groups = {"Surroundings": form}
        for key, (group, label, low, high, default, tip) in luster.KEYS.items():
            if group not in groups:
                groups[group] = self.group(group)
            self.field(groups[group], key, label, Colour(tip) if isinstance(default, list) else Slider(low, high, tip), self.adjust)
        groups["Surroundings"].addRow(self.buttons(("Same on the whole model", self.spread)))
        self.column.addStretch(1)

        self.model.currentIndexChanged.connect(self.chosen_model)
        self.material.currentIndexChanged.connect(self.chosen_material)
        self.kind.currentIndexChanged.connect(self.filter)
        self.search.textChanged.connect(self.filter)
        self.pictures.itemClicked.connect(self.pick)
        self.around.activated.connect(self.adjust)
        self.refresh()

    def refresh(self):
        shot = sfmApp.GetShotAtCurrentTime()
        self.models = luster.models(shot) if shot else {}
        self.fill(self.model, sorted(self.models))
        self.chosen_model()

    def chosen_model(self, *_):
        model = self.models.get(str(self.model.currentText()))
        self.names = dict((name.split("/")[-1], name) for name in luster.materials(model)) if model else {}
        self.fill(self.material, sorted(self.names))
        self.chosen_material()

    def name(self):
        return self.names.get(str(self.material.currentText()))

    def chosen_material(self, *_):
        name = self.name()
        now = luster.current(name) if name else None
        self.show_keys(*(now or (None, {})))
        others = self.sharing(name) if name else []
        if not self.models:
            self.say("There is no model in this shot. Add one, then press Refresh.")
        elif now:
            self.say("%s is a Luster material%s." % (name, " from the library: " + now[0] if now[0] else ""))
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
        paths = [path for _, path in luster.SURROUNDINGS]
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
                luster.change(name, choice, keys, self.surrounded(luster.values(keys)), around)
                self.chosen_material()
                return self.note.text()
            self.run("", work)

    def convert(self):
        self.use("", luster.own)

    def pick(self, item):
        choice = str(item.data(QtCore.Qt.UserRole))
        self.use(choice, lambda name: luster.from_library(choice))

    def restore(self):
        name = self.name()
        if name:
            def work():
                luster.restore(name)
                self.chosen_material()
                return "%s is as it was." % name
            self.run("", work)

    def surroundings(self):
        return luster.SURROUNDINGS[self.around.currentIndex()][1]

    def surrounded(self, values):
        """The values with what the window says about the surroundings."""
        return dict(values, **dict((key, self.fields[key].value()) for key, field in luster.KEYS.items() if field[0] == "Surroundings"))

    def spread(self):
        """Gives every changed material of the model the same surroundings."""
        names, around = sorted(self.names.values()), self.surroundings()

        def work():
            count = 0
            for name in names:
                now = luster.current(name)
                if now:
                    luster.change(name, now[0], now[1], self.surrounded(luster.values(now[1])), around)
                    count += 1
            return "%d materials changed." % count
        self.run("", work)

    def adjust(self, *_):
        name, around = self.name(), self.surroundings()
        if name and self.choice is not None:
            choice, keys, wanted = self.choice, self.keys, dict((key, widget.value()) for key, widget in self.fields.items())
            self.run("Saved.", lambda: self.save(name, choice, keys, wanted, around))

    def save(self, name, choice, keys, wanted, around):
        luster.change(name, choice, keys, wanted, around)
        self.keys = luster.current(name)[1]
