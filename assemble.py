"""Assemble a private test ZIP from verified UCRT packages and the GCC client."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parent
SYSTEM = set(("advapi32 bcrypt bcryptprimitives comctl32 comdlg32 crypt32 gdi32 imm32 "
              "iphlpapi kernel32 msvcrt netapi32 ntdll ole32 oleaut32 propsys psapi rpcrt4 "
              "shell32 shlwapi ucrtbase user32 userenv version winmm ws2_32").split())
IGNORE = shutil.ignore_patterns("__pycache__", "*.pyc", "*.a", "test", "tests", "_test*.pyd")


def dependencies(runtime, parts):
    bins = {f.name.lower(): f for f in parts.glob("*/ucrt64/bin/*") if f.suffix.lower()==".dll"}
    pending = [f for f in runtime.rglob("*") if f.suffix.lower() in (".dll",".pyd",".exe")]
    scanned = set()
    while pending:
        f = pending.pop()
        if f in scanned:
            continue
        scanned.add(f)
        data = subprocess.check_output(["objdump","-p",f],text=True,errors="replace")
        for name in re.findall(r"DLL Name:\s*(\S+)", data):
            key = name.lower()
            if key.startswith("api-ms-win-") or key.removesuffix(".dll") in SYSTEM:
                continue
            if key not in bins:
                raise ValueError(f"{f.name} requires unresolved {name}")
            src = bins[key]
            dst = runtime/"bin"/src.name
            if not dst.exists():
                shutil.copyfile(src,dst)
                pending.append(dst)


def assemble(cache, output, personal):
    parts = cache/"parts"
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        stage = work/"stage"
        runtime = stage/"runtime"
        bins = runtime/"bin"
        bins.mkdir(parents=True)
        py = parts/"python/ucrt64"
        for name,origin in (("pythonw.exe","pythonw.exe"),("RetroPrompt_Relay.exe","python.exe")):
            shutil.copyfile(py/"bin"/origin,bins/name)
        std = runtime/"lib/python3.14"
        shutil.copytree(py/"lib/python3.14",std,ignore=IGNORE)
        for name in ("python-cffi","python-pycparser","python-cryptography"):
            site = Path("lib/python3.14/site-packages")
            shutil.copytree(parts/name/"ucrt64"/site,runtime/site,dirs_exist_ok=True,ignore=IGNORE)
        pil = std/"site-packages/PIL"
        shutil.copytree(cache/"pillow-12.3.0/src/PIL",pil,ignore=IGNORE)
        shutil.copyfile(cache/"_imaging.pyd",pil/"_imaging.cp314-mingw_x86_64_ucrt_gnu.pyd")
        for pkg, sub in (("tcl","lib/tcl8.6"),("tk","lib/tk8.6"),("openssl","lib/ossl-modules")):
            shutil.copytree(parts/pkg/"ucrt64"/sub,runtime/sub,ignore=IGNORE)
        dependencies(runtime,parts)
        licenses = stage/"licenses"
        licenses.mkdir()
        shutil.copyfile(ROOT/"licenses/MINGW.TXT",licenses/"MINGW.TXT")
        shutil.copyfile(ROOT/"licenses/BearSSL.txt",licenses/"BearSSL.txt")
        for pkg in sorted(parts.iterdir()):
            notices = pkg/"ucrt64/share/licenses"
            if notices.is_dir():
                shutil.copytree(notices,licenses/pkg.name)
        shutil.copyfile(cache/"pillow-12.3.0/LICENSE",licenses/"Pillow.txt")
        for pkg in ("tcl","tk"):
            shutil.copyfile(ROOT/"licenses"/(pkg+"-8.6.18.txt"),licenses/(pkg+".txt"))
        shutil.copytree(ROOT/"licenses/Rust",licenses/"Rust")
        for name in ("packages.json","upstream-sources.json"):
            shutil.copyfile(ROOT/"packaging"/name,licenses/name)
        shutil.copyfile(ROOT/"packaging/THIRD_PARTY.txt",licenses/"THIRD_PARTY.txt")
        shutil.copyfile(ROOT/"LICENSE",stage/"LICENSE")
        shutil.copyfile(ROOT/"docs/INSTALLATION.md",stage/"INSTALLATION.md")
        app = stage/"app"
        app.mkdir()
        for f in (ROOT/"relay").glob("*.py"):
            shutil.copyfile(f,app/f.name)
        shutil.copyfile(ROOT/"packaging/check_runtime.py",app/"check_runtime.py")
        if personal:
            shutil.copyfile(personal,app/"launcher_personal.py")
        (stage/"win98").mkdir()
        shutil.copyfile(ROOT/"client/build-mingw/RetroPrompt.exe",stage/"win98/RetroPrompt.exe")
        shutil.copyfile(ROOT/"client/RetroPrompt.ico",stage/"RetroPrompt.ico")
        subprocess.run(["x86_64-w64-mingw32-windres","resources.rc",work/"icon.o"],cwd=ROOT/"client",check=True)
        options = ['-DENTRY=L"launcher_personal.py"'] if personal else []
        subprocess.run(["x86_64-w64-mingw32-gcc","-Os","-mwindows",*options,
                        ROOT/"relay/bootstrap.c",work/"icon.o","-Wl,--no-insert-timestamp",
                        "-o",stage/"RetroPrompt_Launcher.exe"],check=True)
        shutil.copyfile(ROOT/"packaging/TEST_RELAIS.cmd",stage/"TEST_RELAIS.cmd")
        shutil.copyfile(ROOT/"licenses/CPython-3.14.10-notices.txt",licenses/"CPython-3.14.10-notices.txt")
        output.parent.mkdir(parents=True,exist_ok=True)
        with ZipFile(output,"w",ZIP_DEFLATED,compresslevel=5) as z:
            for path in sorted(stage.rglob("*")):
                if path.is_file():
                    z.write(path,path.relative_to(stage))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("cache", type=Path)
    p.add_argument("output", type=Path)
    p.add_argument("--personal", type=Path)
    args = p.parse_args()
    assemble(args.cache.resolve(),args.output.resolve(),args.personal)
