"""Read existing conversations and attachments without contacting Codex."""
from itertools import islice
from pathlib import Path
import re
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile

LEGACY_IMAGE = re.compile(r'^\[Image : ([^\r\n]{1,259}) \| ([0-9a-f]{32}\.png)\]$')
IMAGE_NAME = re.compile(r'[0-9a-f]{32}\.png')
DEVICE_NAME = re.compile(r'(?:con|nul|aux|prn|com[1-9]|lpt[1-9])(?:\.|$)', re.I)


def migrate_assets(store):
    """RC1 appended the attachment records at the end of each user message."""
    if store.db.execute("SELECT 1 FROM sqlite_master WHERE name='chat_assets'").fetchone():
        return
    with store.db:
        store.db.execute('BEGIN')
        store.db.execute('CREATE TABLE chat_assets(chat TEXT REFERENCES chats(id), '
                         'file TEXT PRIMARY KEY, caption TEXT NOT NULL)')
        owners = {}
        for chat, text in store.db.execute("SELECT chat,text FROM messages WHERE role='Vous' ORDER BY id"):
            records = []
            for line in reversed(text.splitlines()):
                match = LEGACY_IMAGE.fullmatch(line)
                if not match:
                    break
                records.append(match.groups())
            for caption, name in reversed(records):
                if name not in owners:
                    owners[name] = (chat, caption)
                elif owners[name] and owners[name][0] != chat:
                    owners[name] = None
        store.db.executemany('INSERT INTO chat_assets VALUES(?,?,?)', (
            (owner[0], name, owner[1]) for name, owner in owners.items()
            if owner and (store.path.parent/'images'/name).is_file()
        ))


def assets(store, chat):
    store.chat(chat)
    rows = store.db.execute('SELECT file,caption FROM chat_assets WHERE chat=? ORDER BY rowid', (chat,))
    for name, caption in rows:
        if not IMAGE_NAME.fullmatch(name):
            raise ValueError('Reference image invalide.')
        path = store.path.parent / 'images' / name
        if not path.is_file() or path.is_symlink():
            raise ValueError('Image manquante : ' + caption[:255])
        stem = Path(caption.replace('\\', '/')).stem
        label = re.sub(r'[^\w .()-]', '_', stem)[:75].strip(' .') or 'image'
        if DEVICE_NAME.match(label):
            label = 'image-' + label
        yield path, label + '.png'


def file_menu(store, chat, offset):
    rows = list(islice(assets(store, chat), offset, offset + 41))
    lines = [str(int(len(rows) > 40))]
    lines.extend(f'{path.stem}\t{path.stat().st_size}\t{name}' for path, name in rows[:40])
    return ('\n'.join(lines) + '\n').encode('cp1252', 'replace')


def download(store, chat, key, lock):
    if key != 'zip':
        with lock:
            for path, _ in assets(store, chat):
                if key == path.stem:
                    return path.open('rb')
        raise ValueError('Image absente de ce chat.')

    stream = tempfile.TemporaryFile()
    try:
        with ZipFile(stream, 'w', ZIP_DEFLATED) as archive:
            with lock:
                attachments = list(assets(store, chat))
                with archive.open('conversation.txt', 'w') as text:
                    for chunk in store.chunks(chat):
                        text.write(chunk)
            # Sent images are immutable. Let other requests use the database
            # while the potentially much larger image payloads are copied.
            for index, (path, name) in enumerate(attachments, 1):
                archive.write(path, f'images/{index:04d}-{name}')
        stream.seek(0)
        return stream
    except BaseException:
        stream.close()
        raise


def occurrence(store, chat, query, index):
    store.chat(chat)
    if not query.strip() or len(query) > 80:
        raise ValueError('Recherche vide ou trop longue.')
    needle = query.lower()
    total = target_page = page_index = 0
    for page, parts in enumerate(store.page_parts(chat)):
        hits = sum(data.decode('cp1252', 'replace').lower().count(needle) for _, data in parts)
        if total <= index < total + hits:
            target_page, page_index = page, index - total
        total += hits
    if index and index >= total:
        raise ValueError('Resultats modifies. Relancer la recherche.')
    return f'{total} {target_page} {page_index}'.encode('ascii')
