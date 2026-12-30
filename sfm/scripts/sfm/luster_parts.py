"""The parts of the tool that have to do with SFM and not with what it does."""
import ctypes
import os

import sfmApp
import vs
from PySide import QtCore, QtGui, shiboken


def find(path):
    """A file in one of the folders this may be installed in."""
    for mod in ("usermod", "workshop"):
        full = os.path.join(mod, path)
        if os.path.exists(full):
            return os.path.abspath(full)
    raise IOError("Missing file: " + path)


class Edit(object):
    """A change to the session: one step for undo, and SFM only looks at new models after hearing of it."""
    def __init__(self, what):
        self.what = what

    def __enter__(self):
        self.guard = vs.CAppUndoScopeGuard(vs.NOTIFY_CHANGE_TOPOLOGICAL | vs.NOTIFY_SETDIRTYFLAG, self.what)

    def __exit__(self, *_):
        self.guard.Release()


def entry(menu, names):
    """An entry of SFM's script menu, by the names on the way to it. SFM names it after the file, and makes that small letters in a Workshop item."""
    for action in menu.actions():
        if action.text().lower() == names[0].lower():
            return entry(action.menu(), names[1:]) if action.menu() else action


class Tool(object):
    """A tab that is opened from the Scripts menu, with a plugin of the same name in addons."""
    def __init__(self, name, plugin, make):
        self.name, self.plugin, self.make = name, plugin, make
        self.jobs, self.tab = [], None

    def start(self):
        """Loads the shaders. SFM does that itself from usermod/addons, but not from a Workshop item, so there it gets a note for the next start."""
        dll = find("addons/%s.dll" % self.plugin)
        if not ctypes.windll.kernel32.GetModuleHandleA(self.plugin + ".dll") and not ctypes.CDLL(dll).Start():
            raise RuntimeError("SFM did not take the shaders of %s." % self.name)
        note = os.path.join("usermod", "addons", self.plugin + ".vdf")
        if os.path.basename(os.path.dirname(os.path.dirname(dll))) == "workshop" and not os.path.exists(note):
            if not os.path.isdir(os.path.dirname(note)):
                os.makedirs(os.path.dirname(note))
            with open(note, "w") as f:
                f.write('"Plugin"\n{\n\t"file"\t"../workshop/addons/%s"\n}\n' % self.plugin)

    def menu(self):
        """What SFM's menu runs: the job that is waiting, or else the window."""
        self.start()
        if self.jobs:
            self.jobs.pop(0)()
        else:
            self.show()

    def later(self, work):
        """Runs work from SFM's menu, once this script has ended. SFM only lets scripts started there make models and move the time,
        and it crashes when one is started while another still runs."""
        action = entry(sfmApp.GetScriptsMenu(), ("Wellby", self.name))
        if not action:
            raise RuntimeError("%s is missing in SFM's Scripts menu" % self.name)
        self.jobs.append(work)
        QtCore.QMetaObject.invokeMethod(action, "trigger", QtCore.Qt.QueuedConnection)

    def show(self):
        if self.tab is None:
            self.tab = self.make()
            sfmApp.RegisterTabWindow("Wellby" + self.name, self.name, shiboken.getCppPointer(self.tab)[0])
        else:
            self.tab.refresh()
        sfmApp.ShowTabWindow("Wellby" + self.name)


class Slider(QtGui.QWidget):
    """A slider and a number that follow each other."""
    changed = QtCore.Signal()
    STEPS = 1000

    def __init__(self, low, high, tip):
        QtGui.QWidget.__init__(self)
        self.low, self.high = float(low), float(high)
        self.bar = QtGui.QSlider(QtCore.Qt.Horizontal)
        self.bar.setRange(0, self.STEPS)
        self.box = QtGui.QDoubleSpinBox()
        self.box.setRange(low, high)
        self.box.setDecimals(0 if high > 100 else 2)
        self.box.setSingleStep((high - low) / 50.0)
        self.setToolTip(tip)
        line = QtGui.QHBoxLayout(self)
        line.setContentsMargins(0, 0, 0, 0)
        line.addWidget(self.bar, 1)
        line.addWidget(self.box)
        self.bar.valueChanged.connect(self.moved)
        self.box.valueChanged.connect(self.typed)
        self.bar.sliderReleased.connect(self.changed.emit)

    def moved(self, step):
        self.show_value(self.low + (self.high - self.low) * step / float(self.STEPS))
        if not self.bar.isSliderDown():
            self.changed.emit()

    def typed(self, value):
        self.show_value(value)
        self.changed.emit()

    def show_value(self, value):
        for part, number in ((self.bar, int(round((value - self.low) / (self.high - self.low) * self.STEPS))), (self.box, value)):
            part.blockSignals(True)
            part.setValue(number)
            part.blockSignals(False)

    def value(self):
        return self.box.value()


class Colour(QtGui.QPushButton):
    changed = QtCore.Signal()

    def __init__(self, tip):
        QtGui.QPushButton.__init__(self)
        self.setToolTip(tip)
        self.setMinimumHeight(24)
        self.clicked.connect(self.ask)

    def ask(self):
        colour = QtGui.QColorDialog.getColor(self.colour, self)
        if colour.isValid():
            self.show_value(colour.getRgbF()[:3])
            self.changed.emit()

    def show_value(self, rgb):
        self.colour = QtGui.QColor.fromRgbF(*rgb)
        self.setStyleSheet("background-color: %s" % self.colour.name())

    def value(self):
        return list(self.colour.getRgbF()[:3])


class Page(QtGui.QWidget):
    """A tab with groups of fields under each other."""
    def __init__(self, tool):
        QtGui.QWidget.__init__(self)
        self.tool, self.fields = tool, {}
        page = QtGui.QWidget()
        self.column = QtGui.QVBoxLayout(page)
        self.note = QtGui.QLabel()
        self.note.setWordWrap(True)
        scroll = QtGui.QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setHorizontalScrollBarPolicy(QtCore.Qt.ScrollBarAlwaysOff)
        scroll.setWidget(page)
        self.scroll = scroll
        whole = QtGui.QVBoxLayout(self)
        whole.setContentsMargins(0, 0, 0, 0)
        whole.addWidget(scroll)
        whole.addWidget(self.note)

    def showEvent(self, event):
        # there is no bar to scroll sideways, so everything has to fit
        self.scroll.setMinimumWidth(self.scroll.widget().minimumSizeHint().width() + self.scroll.verticalScrollBar().sizeHint().width() + 4)

    def group(self, title):
        box = QtGui.QGroupBox(title)
        self.column.addWidget(box)
        form = QtGui.QFormLayout(box)
        form.setFieldGrowthPolicy(QtGui.QFormLayout.AllNonFixedFieldsGrow)
        return form

    def buttons(self, *entries):
        line = QtGui.QHBoxLayout()
        for text, work in entries:
            button = QtGui.QPushButton(text)
            button.setMinimumWidth(40)
            button.clicked.connect(work)
            line.addWidget(button)
        return line

    def field(self, form, name, label, widget, work):
        form.addRow(label, widget)
        self.fields[name] = widget
        if work:
            widget.changed.connect(work)

    def fill(self, box, names):
        old = box.currentText()
        box.blockSignals(True)
        box.clear()
        box.addItems(list(names))
        box.setCurrentIndex(max(0, box.findText(old)))
        box.blockSignals(False)

    def say(self, text):
        self.note.setText(text)

    def run(self, words, work):
        """Does something from SFM's menu and says how it went."""
        def job():
            try:
                self.say(work() or words)
            except (ValueError, IOError, OSError, RuntimeError) as problem:
                self.say(str(problem))
        self.tool.later(job)
