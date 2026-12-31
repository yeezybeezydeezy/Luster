"""Compiles the shaders and the plugin: python build.py [shaders [name] | plugin]"""
import hashlib, lzma, os, struct, subprocess, sys, tempfile, zlib
from concurrent.futures import ThreadPoolExecutor
from itertools import product
from pathlib import Path

HERE = Path(__file__).resolve().parent
SDK = HERE.parent / "ref/sfm_pbr/src"
OUT = HERE / "bin"
FXC = sorted(Path("C:/Program Files (x86)/Windows Kits/10/bin").glob("10.*/x86/fxc.exe"))[-1]
VCVARS = "C:/Program Files/Microsoft Visual Studio/2022/Community/VC/Auxiliary/Build/vcvarsall.bat"

# name: source, defines, static combos, dynamic combos (first one counts fastest), which of them exist
SHADERS = {
    "sfmhair_vs30": ("hair.hlsl", ["VERTEX"], {}, {"SKINNING": 2}, lambda c: True),
    "sfmhair_ps30": ("hair.hlsl", [], {"FILTER": 3, "PASS": 3}, {"LIGHTS": 5, "SHADOWS": 2, "UBERLIGHT": 2},
                     lambda c: (c["PASS"] != 1 or not c["LIGHTS"]) and (c["PASS"] == 1 or not (c["FILTER"] or c["SHADOWS"] or c["UBERLIGHT"]))),
    "luster_vs30": ("luster.hlsl", ["VERTEX"], {"BRUSH": 2}, {"SKINNING": 2, "COMPRESSED_VERTS": 2}, lambda c: not (c["BRUSH"] and (c["SKINNING"] or c["COMPRESSED_VERTS"]))),
    "luster_ps30": ("luster.hlsl", [], {"FILTER": 3, "PASS": 3, "ARM": 2, "LAYERS": 2, "GLASS": 2, "BRUSH": 2, "WRINKLE": 2, "WEATHER": 2, "LIVE": 2}, {"LIGHTS": 5, "SHADOWS": 2, "UBERLIGHT": 2}, lambda c:
                    (c["PASS"] == 0 or not (c["BRUSH"] or c["GLASS"])) and (c["PASS"] != 1 or not c["LIGHTS"]) and (c["PASS"] == 1 or not (c["FILTER"] or c["SHADOWS"] or c["UBERLIGHT"]))
                    and not (c["BRUSH"] and c["LIGHTS"]) and not (c["PASS"] == 2 and (c["LAYERS"] or c["WEATHER"])) and not (c["WRINKLE"] and (c["BRUSH"] or c["GLASS"])) and not (c["LIVE"] and (c["PASS"] or c["GLASS"] or c["WRINKLE"]))),
    "luster_pbr_vs30": ("pbr/pbr.hlsl", ["VERTEX"], {"LIGHTMAPPED": 2}, {"SKINNING": 2, "COMPRESSED_VERTS": 2}, lambda c: not (c["LIGHTMAPPED"] and (c["SKINNING"] or c["COMPRESSED_VERTS"]))),
    "luster_pbr_ps30": ("pbr/pbr.hlsl", [], {"FLASHLIGHTDEPTHFILTERMODE": 3, "PASS": 3, "LIGHTMAPPED": 2, "USEENVAMBIENT": 2, "EMISSIVE": 2, "SPECULAR": 2, "PARALLAXOCCLUSION": 2, "WRINKLEMAP": 2, "WARP": 3},
                        {"NUM_LIGHTS": 5, "FLASHLIGHTSHADOWS": 2, "UBERLIGHT": 2}, lambda c:
                        (c["PASS"] == 0 or not (c["USEENVAMBIENT"] or c["EMISSIVE"])) and (c["PASS"] != 1 or not c["NUM_LIGHTS"]) and (c["PASS"] == 1 or not (c["FLASHLIGHTDEPTHFILTERMODE"] or c["FLASHLIGHTSHADOWS"] or c["UBERLIGHT"]))
                        and not (c["PASS"] == 2 and (c["SPECULAR"] or c["WARP"])) and not (c["LIGHTMAPPED"] and (c["NUM_LIGHTS"] or c["WRINKLEMAP"] or c["WARP"] == 2)) and not (c["PARALLAXOCCLUSION"] and (c["WRINKLEMAP"] or c["WARP"] == 2))),
}


def combos(sizes):
    for i, values in enumerate(product(*(range(n) for n in reversed(sizes.values())))):
        yield i, dict(zip(reversed(sizes), values))


def compile(source, stage, defines):
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "o"
        args = [FXC, "/nologo", "/T", f"{stage}_3_0", "/E", "main", "/O3", "/Gec", "/I", SDK / "materialsystem/stdshaders", "/Fo", out, HERE / source]
        for name, value in {f"SHADER_MODEL_{stage.upper()}_3_0": 1, **defines}.items():
            args += ["/D", f"{name}={value}"]
        # what the preprocessor makes of it says whether it has to be compiled again
        text = Path(tmp) / "i"
        subprocess.run([FXC, "/nologo", "/P", text, "/I", SDK / "materialsystem/stdshaders", *args[12:]], capture_output=True, check=True)
        code = b"".join(l for l in text.read_bytes().splitlines(True) if not l.startswith(b"#line") and l.strip())
        kept = OUT / "obj/shaders" / hashlib.sha1(stage.encode() + code).hexdigest()
        if kept.exists():
            return kept.read_bytes()
        run = subprocess.run(args, capture_output=True, text=True)
        if run.returncode:
            raise SystemExit(f"{source} {defines}\n" + "\n".join(l for l in run.stderr.splitlines() if ": error" in l))
        kept.parent.mkdir(parents=True, exist_ok=True)
        kept.write_bytes(out.read_bytes())
        return out.read_bytes()


def block(raw):
    data = lzma.compress(raw, lzma.FORMAT_RAW, filters=[{"id": lzma.FILTER_LZMA1, "dict_size": 1 << 16, "lc": 3, "lp": 0, "pb": 2}])
    data = b"LZMA" + struct.pack("<2IBI", len(raw), len(data), 93, 1 << 16) + data
    return struct.pack("<I", 0x40000000 | len(data)) + data


def pack(static, dynamic, codes):
    """vcs version 6. codes: {static: {dynamic: code}}"""
    count = len(codes) + 1
    offset = 28 + 8 * count + 4
    records, body = b"", b""
    for s in sorted(codes):
        records += struct.pack("<2I", s, offset + len(body))
        raw = b""
        for d, code in sorted(codes[s].items()):
            piece = struct.pack("<2I", d, len(code)) + code
            if raw and len(raw) + len(piece) > 1 << 17:
                body += block(raw)
                raw = b""
            raw += piece
        body += block(raw) + b"\xff" * 4
    records += struct.pack("<2I", 0xffffffff, offset + len(body))
    crc = zlib.crc32(b"".join(c for s in codes.values() for c in s.values()))
    return struct.pack("<7I", 6, static * dynamic, dynamic, 0, 0, count, crc) + records + struct.pack("<I", 0) + body


def shaders(only=""):
    (OUT / "shaders/fxc").mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        for name, (source, defines, static, dynamic, exists) in SHADERS.items():
            if only not in name:
                continue
            jobs = {}
            for s, a in combos(static):
                for d, b in combos(dynamic):
                    if exists({**a, **b}):
                        jobs[s, d] = pool.submit(compile, source, name[-4:-2], {**dict.fromkeys(defines, 1), **a, **b})
            codes = {}
            for (s, d), job in jobs.items():
                codes.setdefault(s, {})[d] = job.result()
            n = [1, 1]
            for i, sizes in enumerate((static, dynamic)):
                for size in sizes.values():
                    n[i] *= size
            (OUT / f"shaders/fxc/{name}.vcs").write_bytes(pack(*n, codes))
            print(name, len(jobs), "shaders")


# what is in each product's plugin
PRODUCTS = {"sfmhair": ["hair.cpp", "motion.cpp", "make.cpp", "head.cpp", "groom.cpp", "styles.cpp"], "luster": ["luster.cpp", "material.cpp", "around.cpp", "passes.cpp", "last.cpp", "pbr/pbr.cpp"]}


def plugin(name):
    lib, std = SDK / "materialsystem/shaderlib", SDK / "materialsystem/stdshaders"
    sources = [HERE / "plugin.cpp", *(HERE / s for s in PRODUCTS[name]), std / "BaseVSShader.cpp", lib / "BaseShader.cpp", lib / "ShaderDLL.cpp", lib / "shaderlib_cvar.cpp"]
    defines = "WIN32 _WIN32 NDEBUG _LIB _CRT_SECURE_NO_DEPRECATE _CRT_NONSTDC_NO_DEPRECATE COMPILER_MSVC32 COMPILER_MSVC LIBNAME=shaderlib _DLL_EXT=.dll FAST_MATERIALVAR_ACCESS".split()
    includes = [std, lib, SDK / "public", SDK / "public/tier0", SDK / "public/tier1", SDK / "materialsystem"]
    obj = OUT / "obj" / name
    obj.mkdir(parents=True, exist_ok=True)
    libs = "interfaces tier0 vstdlib tier1 mathlib legacy_stdio_definitions user32 dxguid".split()
    lines = ["/nologo /LD /MP /O2 /MT /GR /EHsc /W0 /permissive /Zc:strictStrings-", *(f"/D{d}" for d in defines), *(f'/I"{i}"' for i in includes), *(f'"{s}"' for s in sources),
             f'/Fo"{obj.as_posix()}/" /Fe"{OUT / (name + ".dll")}"']
    link = f'/link /LIBPATH:"{SDK / "lib/public"}" ' + " ".join(f"{l}.lib" for l in libs)
    (obj / "args.rsp").write_text("\n".join(lines))
    (obj / "build.bat").write_text(f'@call "{VCVARS}" x86 >nul 2>nul\n@cl @"{obj / "args.rsp"}" {link}\n')
    if subprocess.run(["cmd", "/c", str(obj / "build.bat")], cwd=obj).returncode:
        raise SystemExit("plugin failed")


if __name__ == "__main__":
    if sys.argv[1:2] != ["plugin"]:
        shaders(*sys.argv[2:])
    if sys.argv[1:2] != ["shaders"]:
        with ThreadPoolExecutor() as pool:
            list(pool.map(plugin, PRODUCTS))
