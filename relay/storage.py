"""RetroPrompt 0.8: durable local conversations; no inference in this module."""
import sqlite3
from contextlib import closing
from display_text import quoted
import time
import uuid
from pathlib import Path

PAGE_SIZE = 24000
MAX_CHATS = 200

def ansi(text):
    return text.replace('\r\n', '\n').replace('\r', '\n').replace('\0', '').replace('\n', '\r\n').encode('cp1252', 'replace')

class Store:
    def __init__(self, path):
        self.path = Path(path)
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(self.path, check_same_thread=False)
        self.db.execute('PRAGMA foreign_keys=ON')
        self.db.execute('PRAGMA synchronous=FULL')
        self.db.executescript('''
        CREATE TABLE IF NOT EXISTS chats(
            id TEXT PRIMARY KEY, title TEXT NOT NULL, thread TEXT,
            updated REAL NOT NULL, revision INTEGER NOT NULL DEFAULT 0,
            blocked INTEGER NOT NULL DEFAULT 0, deleted INTEGER NOT NULL DEFAULT 0);
        CREATE TABLE IF NOT EXISTS messages(
            id INTEGER PRIMARY KEY, chat TEXT NOT NULL REFERENCES chats(id),
            role TEXT NOT NULL, text TEXT NOT NULL);
        CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY, value TEXT);
        ''')
        columns = {r[1] for r in self.db.execute('PRAGMA table_info(chats)')}
        for name, definition in [('pinned','INTEGER NOT NULL DEFAULT 0'), ('effort', "TEXT NOT NULL DEFAULT ''"), ('model', "TEXT NOT NULL DEFAULT 'gpt-5.6-luna'"),
                                 ('context', "TEXT NOT NULL DEFAULT ''"),
                                 ('context_pending', 'INTEGER NOT NULL DEFAULT 0'), ('language', "TEXT NOT NULL DEFAULT 'fr'")]:
            if name not in columns:
                self.db.execute('ALTER TABLE chats ADD COLUMN '+name+' '+definition)
        self.db.commit()
        from local_tools import migrate_assets
        migrate_assets(self)

    def close(self):
        self.db.close()

    def chat(self, ident):
        row = self.db.execute('SELECT id,title,thread,revision,blocked,model,context,context_pending,language,effort FROM chats WHERE id=? AND deleted=0', (ident,)).fetchone()
        if not row:
            raise ValueError('Conversation introuvable. Recharge la liste.')
        return dict(zip(('id','title','thread','revision','blocked','model','context','context_pending','language','effort'), row))

    def listing(self):
        return self.db.execute('SELECT id,title FROM chats WHERE deleted=0 ORDER BY pinned DESC, updated DESC,id').fetchall()

    def last(self):
        row = self.db.execute("SELECT value FROM settings WHERE key='last'").fetchone()
        if row:
            try:
                self.chat(row[0]); return row[0]
            except ValueError:
                pass
        rows = self.listing()
        return rows[0][0] if rows else ''

    def select(self, ident):
        if ident:
            self.chat(ident)
        with self.db:
            self.db.execute("INSERT OR REPLACE INTO settings VALUES('last',?)", (ident,))

    @staticmethod
    def title(text):
        text = text.strip()
        if not text or len(ansi(text)) > 80 or any(ord(c)<32 for c in text):
            raise ValueError('Titre requis : 1 a 80 caracteres, sur une seule ligne.')
        return text

    def create(self, title):
        title = self.title(title)
        if len(self.listing()) >= MAX_CHATS:
            raise ValueError('Limite de 200 chats atteinte. Supprime un ancien chat de la liste.')
        ident = uuid.uuid4().hex
        with self.db:
            self.db.execute('INSERT INTO chats(id,title,updated) VALUES(?,?,?)', (ident,title,time.time()))
            self.db.execute("INSERT OR REPLACE INTO settings VALUES('last',?)", (ident,))
        return ident

    def rename(self, ident, title):
        self.chat(ident)
        with self.db:
            self.db.execute('UPDATE chats SET title=? WHERE id=?', (self.title(title),ident))

    def delete(self, ident):
        self.chat(ident)
        with self.db:
            self.db.execute('UPDATE chats SET deleted=1 WHERE id=?', (ident,))
        self.select(self.last())

    def set_thread(self, ident, thread):
        self.chat(ident)
        if not isinstance(thread,str) or not thread:
            raise ValueError('Identifiant Codex invalide.')
        with self.db:
            self.db.execute('UPDATE chats SET thread=? WHERE id=?', (thread,ident))

    def begin(self, ident, text):
        if self.chat(ident)['blocked']:
            raise ValueError('Ce chat contient un envoi interrompu. Consulte son historique et cree un nouveau chat.')
        with self.db:
            self.db.execute('INSERT INTO messages(chat,role,text) VALUES(?,?,?)', (ident,'Vous',text))
            self.db.execute('UPDATE chats SET blocked=1,revision=revision+1,updated=? WHERE id=?', (time.time(),ident))

    def settings(self, ident, model=None, context=None, language=None):
        self.chat(ident)
        with self.db:
            if language is not None:
                if language not in ('fr','en','de','es','it','pt'): raise ValueError('Langue invalide / invalid language.')
                self.db.execute('UPDATE chats SET language=? WHERE id=?',(language,ident))
            if model is not None:
                self.db.execute('UPDATE chats SET model=? WHERE id=?', (model,ident))
            if context is not None:
                self.db.execute('UPDATE chats SET context=?,context_pending=? WHERE id=?', (context,int(bool(context.strip())),ident))

    def partial(self, ident, answer):
        with self.db:
            row = self.db.execute("SELECT id,role FROM messages WHERE chat=? ORDER BY id DESC LIMIT 1", (ident,)).fetchone()
            if row and row[1]=='Codex':
                self.db.execute('UPDATE messages SET text=? WHERE id=?', (answer,row[0]))
            else:
                self.db.execute('INSERT INTO messages(chat,role,text) VALUES(?,?,?)', (ident,'Codex',answer))
            self.db.execute('UPDATE chats SET revision=revision+1 WHERE id=?', (ident,))

    def consume_context(self, ident):
        with self.db:
            self.db.execute('UPDATE chats SET context_pending=0 WHERE id=?', (ident,))

    def finish(self, ident, answer):
        with self.db:
            self.partial(ident,answer)
            self.db.execute('UPDATE chats SET blocked=0,revision=revision+1,updated=? WHERE id=?', (time.time(),ident))

    def failure(self, ident, error):
        with self.db:
            self.db.execute('INSERT INTO messages(chat,role,text) VALUES(?,?,?)', (ident,'Relais',error))
            self.db.execute('UPDATE chats SET revision=revision+1 WHERE id=?', (ident,))

    def chunks(self, ident):
        self.chat(ident)
        for role, text in self.db.execute('SELECT role,text FROM messages WHERE chat=? ORDER BY id', (ident,)):
            yield ansi(role+' :\n'+text+'\n\n')
        if self.chat(ident)['blocked']:
            yield ansi('[Envoi interrompu ou resultat incertain. Aucun renvoi automatique. Ce chat reste consultable et exportable. Cree un nouveau chat pour poursuivre.]\n')

    def page_parts(self, ident):
        parts, used = [], 0
        emitted = False
        for role, text in self.db.execute('SELECT role,text FROM messages WHERE chat=? ORDER BY id', (ident,)):
            data = ansi(quoted(text) if role=="Codex" else text)
            while data:
                room = PAGE_SIZE-used
                cut = min(len(data), room)
                if cut < len(data):
                    # Keep the separator with the previous page; never discard bytes.
                    separators = [i+1 for i in range(cut) if data[i:i+1] in (b' ',b'\n',b'\t')]
                    if separators:
                        cut = separators[-1]
                    elif used:
                        yield parts
                        emitted = True
                        parts,used = [],0
                        continue
                    # A token larger than a whole page must be hard-wrapped.
                    if data[cut-1:cut+1] == b'\r\n': cut -= 1
                if cut == 0:
                    yield parts
                    emitted = True
                    parts,used = [],0
                    continue
                parts.append((role,data[:cut])); used += cut; data=data[cut:]
                if data or used>=PAGE_SIZE or len(parts)>=200:
                    yield parts
                    emitted=True
                    parts,used=[],0
        if parts or not emitted: yield parts

    def pages(self, ident):
        for parts in self.page_parts(ident): yield render(parts)

    def snapshot(self, ident, page=-1):
        if not ident:
            return dict(id='', title='', revision=0, blocked=0, page=0, pages=0, text=b'', last=b'')
        chat = self.chat(ident)
        # Keep one display page only in RAM, even for a large conversation.
        count = sum(1 for _ in self.page_parts(ident))
        index = count-1 if page<0 else min(page,count-1)
        text = render(next(p for i,p in enumerate(self.page_parts(ident)) if i==index))
        row = self.db.execute("SELECT text FROM messages WHERE chat=? AND role='Codex' ORDER BY id DESC LIMIT 1", (ident,)).fetchone()
        last = ansi(quoted(row[0])) if row else b''
        if len(last)>28000:
            last=last[:27800]+b'\r\n[Copie partielle. Utilise Enregistrer .txt pour la reponse complete.]'
        return dict(chat, page=index, pages=count, text=text, last=last)


def render(parts):
    out = [r'{\rtf1\ansi\ansicpg1252\deff0{\fonttbl{\f0 Arial;}}{\colortbl ;\red20\green65\blue130;\red0\green0\blue0;\red90\green90\blue90;}\viewkind4\uc1 ']
    for role, data in parts:
        style = r'\qr\li1440\ri120\cf1' if role=='Vous' else (r'\ql\li120\ri1440\cf2' if role=='Codex' else r'\ql\li480\ri480\cf3')
        out.append(r'\pard'+style+r'\f0\fs20\sb100\sa160 ')
        for c in data.replace(b'\r\n',b'\n'):
            if c==10: out.append(r'\line ')
            elif c==9: out.append(r'\tab ')
            elif c in (92,123,125): out.append('\\'+chr(c))
            elif 32<=c<127: out.append(chr(c))
            else: out.append("\\'%02x"%c)
        out.append(r'\par ')
    out.append('}')
    return ''.join(out).encode('ascii')


def migrate(destination, source=None):
    destination = Path(destination)
    if destination.exists():
        return
    if source is None or not Path(source).is_file():
        return
    destination.parent.mkdir(parents=True, exist_ok=True)
    backup = destination.parent / 'before_08.sqlite3'
    if backup.exists():
        raise RuntimeError('Sauvegarde before_08.sqlite3 deja presente : verifier la migration avant de continuer.')
    with closing(sqlite3.connect(Path(source).resolve().as_uri()+'?mode=ro', uri=True)) as old:
        if old.execute('PRAGMA integrity_check').fetchone()[0]!='ok':
            raise RuntimeError('Base source endommagee : migration annulee.')
        for table, required in [('chats',{'id','title','thread','updated','revision','blocked','deleted'}),
                                ('messages',{'id','chat','role','text'}),('settings',{'key','value'})]:
            columns = {row[1] for row in old.execute('PRAGMA table_info('+table+')')}
            if not required.issubset(columns):
                raise RuntimeError('La base source ne correspond pas au format RetroPrompt compatible (0.5 a 0.8).')
        with closing(sqlite3.connect(backup)) as copy:
            old.backup(copy)
        temporary = destination.with_suffix('.migration')
        with closing(sqlite3.connect(temporary)) as new:
            old.backup(new)
    temporary.replace(destination)
