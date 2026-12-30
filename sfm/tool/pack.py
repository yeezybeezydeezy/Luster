"""Packs the material library into one file, which the window takes single materials out of:   python pack.py <luster_library folder> <library.zip>
SFM can't read compressed Workshop items, and unpacked it would take 300 MB from everybody."""
import sys
import zipfile
from pathlib import Path

source, out = Path(sys.argv[1]), Path(sys.argv[2])
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as pack:
    for path in sorted(source.iterdir()):
        pack.write(path, path.name)
print(len(pack.namelist()), "files,", round(out.stat().st_size / 1e6, 1), "MB")
