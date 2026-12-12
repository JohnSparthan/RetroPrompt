"""Write only the distributable client files. Keep a rollback copy during updates."""
from configparser import RawConfigParser
from pathlib import Path
from tempfile import TemporaryDirectory
import ipaddress
import shutil


def export_client(folder, exe, certificate, host, code, name, english, license_file):
    host = str(ipaddress.IPv4Address(host))
    folder = Path(folder)
    folder.mkdir(exist_ok=True, parents=True)
    names = ("RetroPrompt.exe", "RETRO.CER", "retroprompt.ini", "RELAY.TXT", "BearSSL.txt", "COPYING.TXT", "MINGW.TXT")
    ini = RawConfigParser()
    ini.optionxform = str
    with TemporaryDirectory(dir=folder) as temp:
        stage = Path(temp)
        previous = stage / "old"
        previous.mkdir()
        for filename in names:
            target = folder / filename
            if target.exists():
                shutil.copyfile(target, previous / filename)
        settings = folder / "retroprompt.ini"
        previous_settings = settings if settings.exists() else folder / "retrogpt.ini"
        if previous_settings.exists():
            with previous_settings.open(encoding="latin1") as source:
                ini.read_file(source)
        section = next((s for s in ini if s.lower()=="connection"), "Connection")
        if not ini.has_section(section):
            ini.add_section(section)
        for key, value in (("Address", host), ("Code", code)):
            existing = next((k for k in ini[section] if k.lower()==key.lower()), key)
            ini.set(section, existing, value)
        with (stage / settings.name).open("w", encoding="latin1", newline="\r\n") as out:
            ini.write(out, space_around_delimiters=False)
        shutil.copyfile(exe, stage / names[0])
        shutil.copyfile(certificate, stage / names[1])
        shutil.copyfile(license_file, stage / names[4])
        shutil.copyfile(Path(license_file).parent.parent / "LICENSE", stage / "COPYING.TXT")
        shutil.copyfile(Path(license_file).parent / "MINGW.TXT", stage / "MINGW.TXT")
        note = ("Copy this whole folder to Windows 98 SE and open RetroPrompt.exe. Keep the relay awake."
                if english else "Copier ce dossier sur Windows 98 SE et ouvrir RetroPrompt.exe. Garder le relais allume.")
        (stage / "RELAY.TXT").write_text(f"{name} ({host}:8765)\n{note}\n", encoding="cp1252", errors="replace")
        committed = []
        try:
            for filename in names:
                (stage / filename).replace(folder / filename)
                committed.append(filename)
        except OSError:
            for filename in reversed(committed):
                if (previous / filename).exists():
                    (previous / filename).replace(folder / filename)
                else:
                    (folder / filename).unlink()
            raise
