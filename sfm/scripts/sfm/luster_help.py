"""The first steps, and how to get rid of all of it again."""
import glob
import os
import shutil
import tempfile

from PySide import QtCore, QtGui

import luster
from luster_parts import Page

ITEM = "3866628734"
GUIDE = "https://github.com/yeezybeezydeezy/Luster/tree/main/sfm"

STEPS = [
    ("Change a material", """Load a map and add a model, as for any shot.<br>
        1. In <b>Materials</b>, choose the model and one of its materials. Press <b>Refresh</b> if it isn't in the list.<br>
        2. Click a picture in the library. Or press <b>Use Luster</b> to keep the model's own textures.<br>
        3. Move the sliders below: roughness, metal, coat and the others.<br>
        <b>Original</b> puts it back."""),
    ("Ray tracing, fog, bloom and colour", """1. Open <b>Render</b> and press <b>Turn on</b>.<br>
        2. Choose a look and press <b>Use</b>, or open a section and move its sliders.<br>
        3. Work in <b>Fast</b>. Change to <b>Path traced</b> before the export.<br>
        It needs a camera, and ambient occlusion has to be on in SFM's render settings."""),
    ("Lights", """1. Open <b>Lights</b>, choose a kind and press <b>Add</b>.<br>
        2. Press <b>Aim</b> and click what it should shine at. <b>Place</b> puts it where you click. <b>Fly</b> looks through it, to move it like a camera.<br>
        3. Set its power, size and colour."""),
    ("Export", """File &gt; Export &gt; Movie, as always. With Render settings in the shot, choose 64 samples or more."""),
]


def files_of_item():
    """What SFM unpacked from the Workshop, by its own list."""
    root, record = os.path.abspath("workshop"), os.path.join("workshop", "metadata", ITEM + ".dat")
    if not os.path.exists(record):
        return []
    with open(record, "rb") as f:
        names = [os.path.abspath(part) for part in f.read().split(b"\0") if b":\\" in part]
    inside = os.path.normcase(root) + os.sep
    return [name for name in names if os.path.normcase(name).startswith(inside)] + [os.path.abspath(record)]


def delete(path):
    """SFM still has some of the files open. Those can't be deleted, but they can move out of its folders."""
    try:
        os.remove(path)
    except OSError:
        try:
            os.rename(path, os.path.join(tempfile.mkdtemp("luster"), os.path.basename(path)))
        except OSError:
            return not os.path.exists(path)
    return True


def remove(everything):
    """Takes Luster out of SFM. Gives the files that could not go."""
    note = os.path.join("usermod", "addons", "luster.vdf")
    left = [] if delete(note) else [note]
    top = os.path.join("usermod", "materials")
    for folder, _, names in os.walk(top):
        for name in names:
            path = os.path.join(folder, name)
            material = os.path.relpath(path, top).replace(os.sep, "/")[:-4]
            if name.endswith(".vmt") and luster.ours(path) and luster.original(material):  # a model may have been made for Luster and have no other
                try:
                    luster.restore(material)
                except RuntimeError:  # not loaded, so there is nothing to show
                    pass
    gone = ["materials/luster_library", "luster_luts"]
    if everything:
        gone += ["materials/luster_own", "models/luster_own", "materials/luster_surroundings", "luster_saved"]
    for folder in gone:
        shutil.rmtree(os.path.join("usermod", *folder.split("/")), True)
    files = files_of_item()
    for path in files + [path for mine in ("addons/luster_????????.dll", "addons/luster.bin", "scripts/sfm/luster*.py*") for path in glob.glob(os.path.abspath("workshop/" + mine))]:
        for each in (path, path + "c") if path.endswith(".py") else (path,):
            if os.path.exists(each) and not delete(each):
                left.append(each)
    root = os.path.abspath("workshop")
    for folder in sorted(set(os.path.dirname(path) for path in files), key=len, reverse=True):
        while os.path.dirname(folder) != root and os.path.normcase(folder) != os.path.normcase(root):
            try:
                os.rmdir(folder)
            except OSError:  # other addons have something in it
                break
            folder = os.path.dirname(folder)
    return left


class Help(Page):
    def __init__(self, tool):
        Page.__init__(self, tool)
        for title, text in STEPS:
            self.text(self.group(title), text)
        form = self.group("More")
        self.text(form, 'Every setting is explained in the <a href="%s">guide</a>. Hold the mouse over a name to see what it does.' % GUIDE)
        form = self.group("Remove Luster")
        self.text(form, """SFM leaves the files of an addon in its folders when you unsubscribe. Unsubscribe on the Workshop first, then press this.
            It gives all models their old materials and deletes what Luster has put into SFM.""")
        form.addRow(self.buttons(("Remove Luster...", self.ask)))
        self.column.addStretch(1)

    def text(self, form, words):
        label = QtGui.QLabel(words)
        label.setTextFormat(QtCore.Qt.RichText)
        label.setWordWrap(True)
        label.setOpenExternalLinks(True)
        form.addRow(label)

    def refresh(self):
        pass

    def ask(self):
        self.box = QtGui.QMessageBox(QtGui.QMessageBox.Question, "Remove Luster", "All models get their old materials back, and Luster's files are deleted. This can't be undone.\n\n"
            "Keep what you made yourself: saved materials, captured surroundings and characters with materials of their own?", parent=self)
        self.box.setWindowModality(QtCore.Qt.WindowModal)
        keep = self.box.addButton("Remove, keep mine", QtGui.QMessageBox.AcceptRole)
        everything = self.box.addButton("Remove everything", QtGui.QMessageBox.DestructiveRole)
        self.box.addButton(QtGui.QMessageBox.Cancel)
        self.box.buttonClicked.connect(lambda button: self.go(button is everything or button == everything) if button in (keep, everything) else None)
        self.box.show()

    def go(self, everything):
        """Not as a job of the menu: SFM would hold the script that runs those open."""
        self.say("Removing...")

        def work():
            left = remove(everything)
            self.tool.tab.setEnabled(False)  # there is nothing behind it any more
            self.say("Luster is removed. Close SFM now." if not left else "Close SFM, then delete these yourself: " + ", ".join(left))
        QtCore.QTimer.singleShot(50, work)
