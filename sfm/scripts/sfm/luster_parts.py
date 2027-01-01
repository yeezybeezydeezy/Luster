"""The parts of the tool that have to do with SFM and not with what it does."""
import ctypes
import glob
import os
import zlib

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


COPIES = {}


def copied(name):
    """Where the plugin of a tool is. It is a copy named after what is in it: SFM can't replace a file that is in use,
    and when it meets one in an update it leaves that and all files after it as they were, without a word."""
    if name not in COPIES:
        source = find("addons/%s.bin" % name)
        with open(source, "rb") as f:
            data = f.read()
        path = "%s_%08x.dll" % (source[:-4], zlib.crc32(data) & 0xffffffff)
        if not os.path.exists(path):
            with open(path + ".part", "wb") as f:
                f.write(data)
            os.rename(path + ".part", path)
        COPIES[name] = path
    return COPIES[name]


def plugin(name):
    return ctypes.CDLL(copied(name))


def text(name):
    """What SFM calls something, or what went wrong, in any language."""
    try:
        return unicode(name)
    except UnicodeError:
        return str(name).decode("utf8", "replace")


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
    """A tab that is opened from the Scripts menu, with a plugin of its own."""
    def __init__(self, name, plugin, make, late=None):
        """late is called when the shaders came after SFM has already loaded materials."""
        self.name, self.plugin, self.make, self.late = name, plugin, make, late
        self.jobs, self.tab, self.first = [], None, False

    def start(self):
        """Loads the shaders, and leaves SFM a note to do that itself from the next start on. False if an older plugin is already running."""
        path = copied(self.plugin)
        folder, running = os.path.dirname(path), ctypes.windll.kernel32.GetModuleHandleA
        older = False
        for other in glob.glob(os.path.join(folder, self.plugin + "_*.dll")) + [os.path.join(folder, self.plugin + ".dll")]:
            if os.path.basename(other) == os.path.basename(path):
                continue
            if running(os.path.basename(other)):
                older = True
            else:
                try:
                    os.remove(other)
                except OSError:  # not there, or held by something else: no reason not to start
                    pass
        note = os.path.join("usermod", "addons", self.plugin + ".vdf")
        text = '"Plugin"\n{\n\t"file"\t"../%s/addons/%s"\n}\n' % (os.path.basename(os.path.dirname(folder)), os.path.basename(path)[:-4])
        self.first = self.first or not os.path.exists(note)
        if not os.path.exists(note) or open(note).read() != text:
            if not os.path.isdir(os.path.dirname(note)):
                os.makedirs(os.path.dirname(note))
            with open(note, "w") as f:
                f.write(text)
        if not older and not running(os.path.basename(path)):
            if not plugin(self.plugin).Start():
                raise RuntimeError("SFM did not take the shaders of %s." % self.name)
            if self.late:
                self.late()
        return not older

    def menu(self):
        """What SFM's menu runs: the job that is waiting, or else the window."""
        if not self.start():
            del self.jobs[:]
            self.box = QtGui.QMessageBox(QtGui.QMessageBox.Information, self.name, "%s was updated. Close SFM and start it once more to use the new version." % self.name)
            self.box.show()  # exec_ would keep this script running, and SFM crashes when another starts meanwhile
        elif self.jobs:
            try:
                self.jobs[0]()
            finally:
                self.jobs.pop(0)
                if self.jobs:
                    QtCore.QTimer.singleShot(50, self.trigger)
        else:
            self.show()

    def later(self, work):
        """Runs work from SFM's menu, once this script and the jobs before it have ended. SFM only lets scripts started there make models
        and move the time, and it crashes when one is started while another still runs."""
        self.jobs.append(work)
        if len(self.jobs) == 1:
            self.trigger()

    def trigger(self):
        action = entry(sfmApp.GetScriptsMenu(), ("Wellby", self.name))
        if not action:
            del self.jobs[:]
            raise RuntimeError("%s is missing in SFM's Scripts menu" % self.name)
        QtCore.QMetaObject.invokeMethod(action, "trigger", QtCore.Qt.QueuedConnection)

    def show(self):
        if self.tab is None:
            self.tab = self.make()
            sfmApp.RegisterTabWindow("Wellby" + self.name, self.name, shiboken.getCppPointer(self.tab)[0])
        else:
            self.tab.refresh()
        sfmApp.ShowTabWindow("Wellby" + self.name)


class Click(QtCore.QObject):
    """Waits for one click into the viewport and tells where it was and how large that is."""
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


class Name(QtGui.QLabel):
    """The name of a field. A double click sets the field back."""
    def __init__(self, text, widget, usual, changed):
        QtGui.QLabel.__init__(self, text)
        self.widget, self.usual, self.changed = widget, usual, changed
        self.setToolTip(widget.toolTip() + ("\n" if widget.toolTip() else "") + "Double click: as usual")

    def mouseDoubleClickEvent(self, event):
        self.widget.show_value(self.usual)
        if self.changed:
            self.changed()


class Section(QtGui.QWidget):
    """A part of a page that folds away."""
    def __init__(self, title, open_):
        QtGui.QWidget.__init__(self)
        self.head = QtGui.QToolButton()
        self.head.setText(title)
        self.head.setCheckable(True)
        self.head.setToolButtonStyle(QtCore.Qt.ToolButtonTextBesideIcon)
        self.head.setSizePolicy(QtGui.QSizePolicy.Expanding, QtGui.QSizePolicy.Fixed)
        self.head.setStyleSheet("QToolButton { border: none; padding: 5px; font-weight: bold; background: rgba(255, 255, 255, 22) }")
        self.body = QtGui.QWidget()
        column = QtGui.QVBoxLayout(self)
        column.setContentsMargins(0, 0, 0, 0)
        column.setSpacing(0)
        column.addWidget(self.head)
        column.addWidget(self.body)
        self.head.toggled.connect(self.fold)
        self.head.setChecked(open_)
        self.fold(open_)

    def fold(self, open_):
        self.head.setArrowType(QtCore.Qt.DownArrow if open_ else QtCore.Qt.RightArrow)
        self.body.setVisible(open_)


class Page(QtGui.QWidget):
    """A tab with groups of fields under each other."""
    def __init__(self, tool):
        QtGui.QWidget.__init__(self)
        self.tool, self.fields, self.sections = tool, {}, []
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
        self.whole = whole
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

    def section(self, title, open_=False):
        """A group that folds away, and that search finds."""
        part = Section(title, open_)
        self.column.addWidget(part)
        form = QtGui.QFormLayout(part.body)
        form.setFieldGrowthPolicy(QtGui.QFormLayout.AllNonFixedFieldsGrow)
        self.sections.append((part, form))
        return form

    def search(self, text):
        """Shows only the fields with a word in their name or in what they do. All of them for an empty text."""
        text = text.strip().lower()
        for part, form in self.sections:
            any_ = False
            for row in range(form.rowCount()):
                name, field = [form.itemAt(row, role) for role in (QtGui.QFormLayout.LabelRole, QtGui.QFormLayout.FieldRole)]
                if name and field and name.widget() and field.widget():
                    found = not text or text in name.widget().text().lower() or text in name.widget().toolTip().lower()
                    name.widget().setVisible(found)
                    field.widget().setVisible(found)
                    any_ = any_ or found
            part.setVisible(any_ or not text)
            if text:
                part.head.setChecked(any_)

    def buttons(self, *entries):
        line = QtGui.QHBoxLayout()
        for text, work in entries:
            button = QtGui.QPushButton(text)
            button.setMinimumWidth(40)
            button.clicked.connect(work)
            line.addWidget(button)
        return line

    def field(self, form, name, label, widget, work, usual=None):
        form.addRow(label if usual is None else Name(label, widget, usual, work), widget)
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
                self.say(text(problem))
            except Exception as problem:
                self.say("That went wrong: %s. SFM's console has more about it." % text(problem))
                raise
        self.tool.later(job)
