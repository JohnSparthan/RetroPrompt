"""Validate unsigned CI packages and record their source/build provenance."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'out'
# GitHub mounts the checkout with a different owner inside a job container.
# Trust only this source root, for these read-only Git commands.
GIT = ['git', '-c', f'safe.directory={ROOT}', '-C', str(ROOT)]


def command(*args):
    return subprocess.check_output(args, text=True, errors='replace').strip()


def digest(data):
    return hashlib.sha256(data).hexdigest()


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def main():
    OUT.mkdir(exist_ok=True)
    exe = ROOT / 'client/build-mingw/RetroPrompt.exe'
    imports = sorted(set(re.findall(r'DLL Name:\s*(\S+)', command('objdump', '-p', str(exe)))))
    allowed = {'wsock32.dll', 'advapi32.dll', 'comctl32.dll', 'shell32.dll',
               'comdlg32.dll', 'gdi32.dll', 'user32.dll', 'kernel32.dll', 'msvcrt.dll'}
    require({x.lower() for x in imports} <= allowed, f'Unexpected Win98 imports: {imports}')
    headers = command('objdump', '-p', str(exe))
    require('file format pei-i386' in headers, 'Client must be a 32-bit PE')
    for key, value in [('MajorOSystemVersion', '4'), ('MinorOSystemVersion', '0'),
                       ('MajorSubsystemVersion', '4'), ('MinorSubsystemVersion', '0')]:
        require(re.search(rf'^{key}\s+{value}$', headers, re.M), f'Wrong Win98 header: {key}')

    with ZipFile(OUT / 'RetroPrompt_1.0_Win11_Public.zip') as archive:
        require(archive.testzip() is None, 'Corrupt Windows 11 ZIP')
        names = set(archive.namelist())
        require(archive.read('win98/RetroPrompt.exe') == exe.read_bytes(), 'Client copy differs')
        required = {'RetroPrompt_Launcher.exe', 'runtime/bin/RetroPrompt_Relay.exe',
                    'app/launcher.py', 'app/relay.py', 'app/check_runtime.py',
                    'licenses/MINGW.TXT', 'licenses/BearSSL.txt', 'licenses/Pillow.txt',
                    'licenses/THIRD_PARTY.txt', 'licenses/CPython-3.14.10-notices.txt',
                    'LICENSE', 'INSTALLATION.md', 'TEST_RELAIS.cmd'}
        require(required <= names, f'Missing files: {required - names}')
        forbidden = ('vcruntime140', 'msvcp140', 'launcher_personal', 'filezilla')
        require(not any(any(x in name.lower() for x in forbidden) for name in names),
                'Unexpected private component or VC runtime DLL')
        require(not any(name.lower().endswith(('.cer', '.key', '.sqlite3')) for name in names),
                'User identity or database must not be packaged')
        require(not any(name.startswith(('donnees/', 'drafts/')) for name in names),
                'User data must not be packaged')
        payload = {name: digest(archive.read(name)) for name in sorted(names) if not name.endswith('/')}
        with tempfile.TemporaryDirectory() as temp:
            launcher = Path(temp) / 'launcher.exe'
            launcher.write_bytes(archive.read('RetroPrompt_Launcher.exe'))
            require('file format pei-x86-64' in command('objdump', '-p', str(launcher)),
                    'Launcher must be a 64-bit PE')

    with ZipFile(OUT / 'RetroPrompt_1.0_Win98.zip', 'w', ZIP_DEFLATED) as archive:
        for source, target in [(exe, 'RetroPrompt.exe'), (ROOT/'LICENSE', 'COPYING.TXT'),
                               (ROOT/'licenses/MINGW.TXT', 'MINGW.TXT'),
                               (ROOT/'licenses/BearSSL.txt', 'BearSSL.txt'),
                               (ROOT/'docs/README_EN.txt', 'README_EN.txt'),
                               (ROOT/'docs/README_FR.txt', 'README_FR.txt')]:
            archive.write(source, target)

    # Only tracked source files: no build cache, account information or generated data.
    tracked = subprocess.check_output([*GIT, 'ls-files', '-z']).decode().split('\0')
    with ZipFile(OUT/'RetroPrompt_Sources.zip', 'w', ZIP_DEFLATED) as archive:
        for name in sorted(filter(None, tracked)):
            archive.write(ROOT/name, name)
    provenance = {
        'commit': os.environ.get('GITHUB_SHA', command(*GIT, 'rev-parse', 'HEAD')),
        'run_url': (f"https://github.com/{os.environ['GITHUB_REPOSITORY']}/actions/runs/"
                    f"{os.environ['GITHUB_RUN_ID']}" if 'GITHUB_RUN_ID' in os.environ else None),
        'signed': False,
        'client_imports': imports,
        'tool_versions': {tool: command(tool, '--version').splitlines()[0] for tool in
                          ['i686-w64-mingw32-gcc', 'x86_64-w64-mingw32-gcc', 'objdump', 'python3']},
        'debian_packages': command('dpkg-query', '-W'),
        'dependency_manifest_sha256': digest((ROOT/'packaging/packages.json').read_bytes()),
        'win11_payload_sha256': payload,
    }
    (OUT/'BUILD_PROVENANCE.json').write_text(json.dumps(provenance, indent=2)+'\n')
    files = sorted(OUT.glob('*.zip')) + [OUT/'BUILD_PROVENANCE.json']
    (OUT/'SHA256SUMS.txt').write_text(''.join(f'{digest(p.read_bytes())}  {p.name}\n' for p in files))
    print('OK: Win98 PE headers/imports, client copies, notices, public package and SHA256 manifests.')


if __name__ == '__main__':
    main()
