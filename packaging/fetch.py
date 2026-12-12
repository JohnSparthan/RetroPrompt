"""Fetch the pinned UCRT archives and Pillow source into a build cache."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys

cache = Path(sys.argv[1]).resolve()
cache.mkdir(parents=True, exist_ok=True)
packages = json.loads(Path(__file__).with_name("packages.json").read_text())
items = [(p["FILENAME"], "https://repo.msys2.org/mingw/ucrt64/" + p["FILENAME"],
          p["SHA256SUM"], cache/"parts"/p["NAME"].removeprefix("mingw-w64-ucrt-x86_64-"))
         for p in packages]
items.append(("pillow.tar.gz", "https://files.pythonhosted.org/packages/source/p/pillow/pillow-12.3.0.tar.gz",
              "3b8182a766685eaa002637e28b4ec8d6b18819a0c71f579bf0dbaa5830297cce", cache))
for name, url, expected, target in items:
    archive = cache/name
    if not archive.exists():
        subprocess.run(["curl","--fail","--location","--retry","3",url,"-o",archive],check=True)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != expected:
        raise ValueError(f"Incorrect digest: {archive}")
    target.mkdir(parents=True,exist_ok=True)
    subprocess.run(["tar","xf",archive,"-C",target],check=True)
