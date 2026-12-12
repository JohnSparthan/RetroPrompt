"""Cross-build the ANSI Windows 98 SE client and its TLS library from source."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent
BEAR = ROOT / "vendor" / "bearssl"


def build(output, prefix):
    gcc = prefix + "gcc"
    flags = ["-Os", "-march=i486", "-mno-sse", "-fno-tree-vectorize",
             "-D_WIN32_WINNT=0x0400", "-D_WIN32_IE=0x0400",
             "-D_USE_32BIT_TIME_T", "-D__USE_MINGW_ANSI_STDIO=0",
             "-DBR_AES_X86NI=0", "-DBR_SSE2=0", "-DBR_RDRAND=0",
             "-DBR_USE_WIN32_RAND=0", "-DBR_USE_WIN32_TIME=0",
             "-I" + str(BEAR / "inc"), "-I" + str(BEAR / "src")]
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as temp:
        work = Path(temp)
        def compile_one(source):
            obj = work / (source.stem + ".o")
            subprocess.run([gcc, *flags, "-c", source, "-o", obj], check=True)
            return obj
        sources = sorted((BEAR / "src").rglob("*.c"))
        if len(set(p.stem for p in sources)) != len(sources):
            raise ValueError("Duplicate BearSSL object name")
        with ThreadPoolExecutor(4) as pool:
            objects = list(pool.map(compile_one, sources))
        library = work / "bearssl.a"
        subprocess.run([prefix+"ar", "rcs", library, *objects], check=True)
        resource = work / "resources.o"
        subprocess.run([prefix+"windres", "resources.rc", str(resource)], cwd=ROOT, check=True)
        exe = work / "RetroPrompt.exe"
        subprocess.run([gcc, *flags, "-nostdlib", "-mwindows", "-Wl,--subsystem,windows:4.0",
                        "-Wl,--major-os-version,4,--minor-os-version,0,--disable-dynamicbase",
                        "-Wl,--entry,_rp_entry,--no-insert-timestamp,-Map,"+str(output/"client.map"),
                        ROOT/"RetroPrompt.c", ROOT/"startup.c", resource, library,
                        "-lwsock32", "-ladvapi32", "-lcomctl32", "-lshell32", "-lcomdlg32",
                        "-lgdi32", "-luser32", "-lkernel32", "-lmsvcrt", "-lgcc", "-o", exe], check=True)
        exe.replace(output / exe.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=ROOT / "build-mingw")
    parser.add_argument("--prefix", default="i686-w64-mingw32-")
    args = parser.parse_args()
    build(args.out.resolve(), args.prefix)
