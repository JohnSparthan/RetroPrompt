"""Cross-build only Pillow's core against the selected UCRT Python/JPEG/zlib."""
import argparse
import ast
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
import tempfile


def build(src, parts, dest):
    lists = {}
    for node in ast.parse((src/"setup.py").read_text()).body:
        if isinstance(node, ast.Assign) and isinstance(node.targets[0], ast.Name):
            key = node.targets[0].id
            if key in ("_IMAGING", "_LIB_IMAGING"):
                lists[key] = ast.literal_eval(node.value)
    sources = [src/"src"/(s+".c") for s in ("_imaging", *lists["_IMAGING"])]
    sources += [src/"src/libImaging"/(s+".c") for s in ("Mode", *lists["_LIB_IMAGING"])]
    roots = [parts/p/"ucrt64" for p in ("python", "libjpeg-turbo", "zlib")]
    gcc = "x86_64-w64-mingw32-gcc"
    flags = ["-mcrtdll=ucrt", "-O2", "-DHAVE_LIBJPEG", "-DHAVE_LIBZ",
             '-DPILLOW_VERSION="12.3.0"', "-I"+str(roots[0]/"include/python3.14")]
    flags.extend("-I"+str(p/"include") for p in roots)
    with tempfile.TemporaryDirectory() as temp:
        (Path(temp) / "Windows.h").write_text("#include <windows.h>\n")
        flags.append("-I" + temp)
        def compile_one(source):
            obj = Path(temp)/(source.stem+".o")
            subprocess.run([gcc,*flags,"-c",source,"-o",obj],check=True)
            return obj
        with ThreadPoolExecutor(4) as pool:
            objects = list(pool.map(compile_one, sources))
        subprocess.run([gcc,"-mcrtdll=ucrt","-shared",*objects,
                        *["-L"+str(p/"lib") for p in roots],
                        "-lpython3.14","-ljpeg","-lz","-lgdi32","-luser32",
                        "-Wl,--no-insert-timestamp","-o",dest],check=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("source","parts","output"):
        p.add_argument(name, type=Path)
    a = p.parse_args()
    build(a.source.resolve(),a.parts.resolve(),a.output.resolve())
