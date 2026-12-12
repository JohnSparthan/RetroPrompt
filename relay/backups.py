"""Private, offline relay snapshots. Caller holds the installation's InstanceLock."""
from contextlib import closing
import json
from pathlib import Path
import re
import shutil
import sqlite3
import tempfile
import uuid
from zipfile import ZipFile, ZIP_DEFLATED

FILES = ('retroprompt.sqlite3', 'images', 'launcher.json', 'connexion.json', 'relay_settings.json')
IDENT = 'RetroPrompt relay backup v1'
IMAGE = re.compile(r'images/[0-9a-f]{32}\.png\Z')


def validate(directory):
    db = directory / FILES[0]
    with closing(sqlite3.connect(db.resolve().as_uri()+'?mode=ro', uri=True)) as conn:
        if conn.execute('PRAGMA integrity_check').fetchall() != [('ok',)]:
            raise ValueError('Base SQLite endommagee.')
        for table, columns in [('chats','id,title,thread,updated,revision,blocked,deleted'), ('messages','id,chat,role,text'), ('settings','key,value')]:
            conn.execute(f'SELECT {columns} FROM {table} LIMIT 0')
    for file in directory.glob('*.json'):
        if file.name in FILES and not isinstance(json.loads(file.read_text('utf-8')), dict):
            raise ValueError('Reglages invalides.')


def backup(directory, dest):
    dest = Path(dest)
    validate(directory)
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        target = Path(tmp)/'snapshot.zip'
        with ZipFile(target,'w',ZIP_DEFLATED) as z:
            z.comment = IDENT.encode()
            # SQLite backup includes committed WAL data when present.
            copy = Path(tmp)/FILES[0]
            with closing(sqlite3.connect((directory/FILES[0]).resolve().as_uri()+'?mode=ro',uri=True)) as source, closing(sqlite3.connect(copy)) as out:
                source.backup(out)
            z.write(copy,FILES[0])
            for name in FILES[2:]:
                if (directory/name).exists():
                    z.write(directory/name,name)
            if (directory/'images').exists():
                for path in (directory/'images').iterdir():
                    name = 'images/'+path.name
                    if not IMAGE.fullmatch(name) or not path.is_file():
                        raise ValueError('Fichier image inattendu : '+path.name)
                    z.write(path,name)
        target.replace(dest)


def restore(directory, archive, safety):
    with tempfile.TemporaryDirectory(dir=directory.parent) as temp:
        stage = Path(temp)
        with ZipFile(archive) as z:
            names = z.namelist()
            old_format = z.comment == b'RetroGPT relay backup v1'
            database = 'retrogpt.sqlite3' if old_format else FILES[0]
            if (not old_format and z.comment != IDENT.encode()) or database not in names or len(set(names)) != len(names):
                raise ValueError('Sauvegarde RetroPrompt invalide.')
            for name in names:
                if name not in (database, *FILES[2:]) and not IMAGE.fullmatch(name):
                    raise ValueError('Entree inconnue.')
                dst = stage/(FILES[0] if name == database else name)
                dst.parent.mkdir(exist_ok=True)
                with z.open(name) as src, dst.open('xb') as out:
                    shutil.copyfileobj(src,out)
        validate(stage)
        if (directory/FILES[0]).exists():
            try:
                backup(directory,safety)
            except (sqlite3.DatabaseError, ValueError):
                # A damaged live database can still be recovered from a sound archive.
                # Preserve all original files below even if SQLite cannot back them up.
                pass
        # Keep moved originals outside the temporary directory until commit.
        old = directory.parent/('avant-restauration-'+uuid.uuid4().hex)
        old.mkdir()
        moved, installed = [], []
        try:
            for name in (*FILES, *(FILES[0]+ext for ext in ('-wal','-shm','-journal'))):
                if (directory/name).exists():
                    (directory/name).rename(old/name)
                    moved.append(name)
            for name in FILES:
                if (stage/name).exists():
                    (stage/name).rename(directory/name)
                    installed.append(name)
        except BaseException:
            for name in reversed(installed):
                (directory/name).rename(stage/name)
            for name in moved:
                (old/name).rename(directory/name)
            raise
        if Path(safety).exists() or not moved:
            shutil.rmtree(old)
            return Path(safety) if Path(safety).exists() else None
        return old
