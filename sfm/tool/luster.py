"""Luster materials for SFM: the same files with the shader's name changed.   python luster.py <addon folder> <folder to write to> [names...]"""
import json
import re
import shutil
import sys
from pathlib import Path

from PIL import Image

SHADERS = re.compile(r'\s*"?(VertexLitGeneric|LightmappedGeneric|UnlitGeneric)"?', re.I)


def convert(text):
    """None when the material doesn't use Luster."""
    found = SHADERS.match(text)
    if not found or not re.search(r'"?\$luster', text, re.I):
        return None
    lines = ["\t\"$envmap\" \"env_cubemap\""] if not re.search(r'"?\$envmap"?\s', text, re.I) else []
    if found.group(1).lower() == "vertexlitgeneric" and not re.search(r'"?\$model"?\s', text, re.I):
        lines.append("\t\"$model\" \"1\"")
    if re.search(r'"\$lusterthickness"\s+"32"', text):  # the gems
        lines.append("\t\"$lustergem\" \"1\"")
    head, body = text[found.end():].split("{", 1)
    return "\"Luster\"" + head + "{" + "".join("\n" + x for x in lines) + body


def main(source, out, names):
    source, out, count = Path(source), Path(out), 0
    wanted = lambda p: not names or any(p.stem == n or p.stem.startswith(n + "_") for n in names)
    for path in source.rglob("*"):
        if path.suffix not in (".vmt", ".vtf", ".mdl", ".vvd", ".vtx") or path.suffix in (".vmt", ".vtf") and not wanted(path):
            continue
        to = out / path.relative_to(source)
        to.parent.mkdir(parents=True, exist_ok=True)
        text = convert(path.read_text(encoding="utf8", errors="replace")) if path.suffix == ".vmt" else None
        if text:
            to.write_text(text, encoding="utf8", newline="\n")
            count += 1
        else:
            shutil.copy2(path, to)
    print(count, "materials converted")


def library(docs, out):
    """The list and the pictures for the window, from the page about the library."""
    out.mkdir(parents=True, exist_ok=True)
    groups = []
    for line in (docs / "MATERIALS.md").read_text(encoding="utf8").splitlines():
        if line.startswith("## "):
            groups.append((line[3:], []))
        for title, name in re.findall(r"<br>\*\*(.+?)\*\*<br>`(\w+)`", line):
            groups[-1][1].append((name, title))
            Image.open(docs / f"pictures/materials/{name}.jpg").resize((96, 96), Image.LANCZOS).save(out / (name + ".png"))
    groups = [g for g in groups if g[1]]
    (out / "library.json").write_text(json.dumps(groups, indent=1, ensure_ascii=False), encoding="utf8", newline="\n")
    print(sum(len(g[1]) for g in groups), "materials in", len(groups), "groups")


if __name__ == "__main__":
    library(Path(sys.argv[1]).parent, Path(sys.argv[2]) / "scripts/sfm/luster")
    main(sys.argv[1], sys.argv[2], sys.argv[3:])
