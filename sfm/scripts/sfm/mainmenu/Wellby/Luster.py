import os
import sys

for mod in ("usermod", "workshop"):
    folder = os.path.abspath(os.path.join(mod, "scripts", "sfm"))
    if os.path.exists(os.path.join(folder, "luster.py")) and folder not in sys.path:
        sys.path.append(folder)

import luster
luster.tool.menu()
