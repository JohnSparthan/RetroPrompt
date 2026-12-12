"""RetroPrompt 1.0 : relais local, conversations persistantes et generation progressive."""
import identity
import ssl
import conversation_tools as ct
import argparse
import local_tools
import logging
from logging.handlers import RotatingFileHandler
import socket
import json
import os
from pathlib import Path
from settings import access, save_json
from instance import InstanceLock
from images import MAX_UPLOAD, prepare_image, unpack_images
import ipaddress
import secrets
import socketserver
import struct
import threading
import time
from codex_client import Client, RequestRefused
from quota import quota_text
from storage import Store, ansi, migrate, render


def read_exact(sock, size, deadline):
    data = bytearray()
    while len(data)<size:
        remaining = deadline-time.monotonic()
        if remaining<=0: raise TimeoutError('Delai depasse')
        sock.settimeout(remaining)
        chunk = sock.recv(size-len(data))
        if not chunk: raise ConnectionError('Connexion interrompue')
        data.extend(chunk)
    return bytes(data)


def field(data):
    return struct.pack('!I',len(data))+data


def envelope(server, ident, page=-1, error=None):
    store = server.store
    snap = store.snapshot(ident,page)
    rows = store.listing()
    running = int(server.job_id==ident and bool(ident))
    status = error or ((server.progress or 'Generation en cours...') if running else
             ('Envoi incertain : consulter/exporter puis creer un nouveau chat.' if snap['blocked'] else 'Pret. Sauvegarde automatique sur Windows 11.'))
    if ident and not error and not running and not snap['blocked']:
        flags=store.db.execute('SELECT pinned FROM chats WHERE id=?',(ident,)).fetchone()
        if flags and flags[0]: status+=' Chat epingle.'
    if snap.get('model') and snap['model'] not in server.catalog and not error and not running:
        status = 'Modele indisponible : choisir un autre modele dans Conversation.'
    body = field(ansi(server.quota)) + snap['id'].encode('ascii').ljust(32,b'\0')
    body += struct.pack('!5I',snap['page'],snap['pages'],snap['revision'],snap['blocked'],len(rows))
    pins = {row[0] for row in store.db.execute('SELECT id FROM chats WHERE pinned=1 AND deleted=0')}
    for key,title in rows:
        encoded = bytearray(key,'ascii')
        if key in pins:
            encoded[0] |= 128
        body += encoded + field(ansi(title))
    body += field(snap['text'])+field(snap['last'])
    body += field(ansi(snap.get('model','')))+field(ansi(snap.get('context','')))
    body += struct.pack('!2I',snap.get('context_pending',0),running)
    body += field(ansi(status)[:2000])+field('\n'.join(server.catalog).encode('ascii'))
    body += field(snap.get('language','fr').encode('ascii'))
    vision = 'image' in server.catalog.get(snap.get('model'),{}).get('inputModalities',['text'])
    body += struct.pack('!I',int(vision))
    body += field(ansi(server.default_model))+field(server.default_language.encode('ascii'))
    body += field('\n'.join(effort_levels(server.catalog.get(snap.get('model'), {}))).encode('ascii'))
    body += field(ansi(snap.get('effort', '')))
    labels=[]
    for name,item in server.catalog.items():
        display=' '.join((item.get('displayName') or name).split())
        labels.append(ansi(display)[:127] if display!=name else b'')
    packed_labels=b'\n'.join(labels)
    body += field(packed_labels if len(packed_labels)<32768 else b'')
    return body


def effort_levels(item):
    return [entry['reasoningEffort'] for entry in item.get('supportedReasoningEfforts', [])
            if isinstance(entry.get('reasoningEffort'), str)]

NEW_CHAT_TITLES = {
    'en': 'New conversation', 'fr': 'Nouvelle conversation',
    'de': 'Neues Gespräch', 'es': 'Nueva conversación',
    'it': 'Nuova conversazione', 'pt': 'Nova conversa',
}


class Handler(socketserver.BaseRequestHandler):
    def send(self, kind, data):
        self.request.settimeout(15)
        self.request.sendall(b'R10'+kind+struct.pack('!I',len(data))+data)

    def handle(self):
        s = self.server
        ident = ''
        page = -1
        pending_images = []
        try:
            deadline = time.monotonic()+10
            header = read_exact(self.request,8,deadline)
            size = struct.unpack('!I',header[4:])[0]
            if header[:3]!=b'R10' or header[3:4] not in [bytes([c]) for c in b'LNORDAXQPMCIBGYVFJKWUZSTHE'] or not 13<=size<=MAX_UPLOAD+5000: return
            credentials=read_exact(self.request,13,deadline)
            if credentials[12:13]!=b'\n' or not secrets.compare_digest(credentials[:12],s.access_code.encode('ascii')):
                logging.warning('access_denied peer=%s',self.client_address[0]); self.send(b'U',field(b'Code incorrect / invalid access code.')); return
            action=chr(header[3])
            with s.lock:
                peer=self.client_address[0]
                if peer not in s.peers: logging.info('client_active peer=%s',peer)
                s.peers[peer]=time.monotonic()
            if action not in ('V','P'): logging.info('request peer=%s operation=%s',self.client_address[0],action)
            if action!='B' and size>16500: raise ValueError('Requete trop grande / request too large.')
            body=read_exact(self.request,size-13,time.monotonic()+60)
            raw_image=None
            image_path=None
            filename=''
            if action=='V':
                self.send(b'U',field(b'RetroPrompt 1.0')); return
            if action=='B':
                if len(body)<40: raise ValueError('Image request truncated.')
                ident=body[:32].decode('ascii'); pos=32
                fields=[]
                for cap in (4095,255):
                    n=struct.unpack('!I',body[pos:pos+4])[0]; pos+=4
                    if n>cap or pos+n>len(body): raise ValueError('Image metadata invalid.')
                    fields.append(body[pos:pos+n].decode('cp1252')); pos+=n
                raw_image=body[pos:]
                if not raw_image or len(raw_image)>MAX_UPLOAD: raise ValueError('Image : maximum 8 Mo / 8 MB.')
                arg,filename=fields
                text=ident+'\n'+arg
                action='A'
            else:
                if b'\0' in body: raise ValueError('Requete invalide / invalid request.')
                text=body.decode('cp1252')
            if action=='E':
                ident,key=text.split('\n',1)
                stream=local_tools.download(s.store,ident,key,s.lock)
                with stream:
                    size=stream.seek(0,2)
                    if size>0x7fffffff: raise ValueError('Fichier trop volumineux.')
                    stream.seek(0)
                    self.request.settimeout(30)
                    self.request.sendall(b'R10X'+struct.pack('!I',size))
                    while chunk:=stream.read(65536):
                        self.request.sendall(chunk)
                return
            with s.lock:
                store = s.store
                if action=='W':
                    if s.job_id: raise ValueError('Generation en cours.')
                    self.send(b'W',ct.result_page(store,text))
                    return
                elif action=='U':
                    if s.job_id: raise ValueError('Generation en cours.')
                    ct.restore(store,text)
                    ident=text
                elif action in ('L','Q'):
                    if action=='Q' and text: raise ValueError('Requete invalide.')
                    ident=store.last()
                    requested, _, locale = text.partition('\n')
                    if action=='L' and requested:
                        try: store.chat(requested); ident=requested; store.select(ident)
                        except ValueError: pass
                    if action=='Q':
                        if s.job_id: raise ValueError('Actualisation du quota disponible apres la generation.')
                        s.client.check_account()
                        s.refresh_quota()
                    if not ident and action=='L':
                        ident = store.create(NEW_CHAT_TITLES.get(locale, NEW_CHAT_TITLES['en']))
                        store.settings(ident,model=s.default_model,language=s.default_language)
                elif action=='J':
                    if s.job_id: raise ValueError('Attendre la fin de la generation.')
                    ident=store.last()
                    try:
                        catalog=s.client.models()
                    except Exception as exc:
                        raise ValueError('Actualisation impossible. Catalogue precedent conserve.') from exc
                    default=next((k for k,v in catalog.items() if v.get('isDefault')),next(iter(catalog)))
                    row=store.db.execute("SELECT value FROM settings WHERE key='default_model'").fetchone()
                    s.catalog, s.catalog_default = catalog, default
                    s.default_model=row[0] if row and row[0] in catalog else default
                elif action=='F':
                    if s.job_id: raise ValueError('Generation in progress.')
                    model,sep,lang=text.partition('\n')
                    if model and model not in s.catalog: raise ValueError('Unknown default model.')
                    if lang not in ('fr','en','de','es','it','pt'): raise ValueError('Invalid default language.')
                    with store.db:
                        store.db.execute("INSERT OR REPLACE INTO settings VALUES('default_model',?)",(model,))
                        store.db.execute("INSERT OR REPLACE INTO settings VALUES('default_language',?)",(lang,))
                    s.default_model=model or s.catalog_default
                    s.default_language=lang
                    ident=store.last()
                elif action=='N':
                    if s.job_id: raise ValueError('Arrete ou termine la generation avant de changer de chat.')
                    ident = store.create(text or NEW_CHAT_TITLES['en'])
                    store.settings(ident,model=s.default_model,language=s.default_language)
                else:
                    ident,sep,arg = text.partition('\n')
                    if action=='T':
                        ident, _, locale = ident.partition(':')
                    chat = store.chat(ident)
                    if s.job_id and (ident!=s.job_id or action not in ('P','I','O','X')):
                        raise ValueError('Generation en cours. Arrete-la avant cette operation.')
                    if action in ('O','P'):
                        page = int(arg) if sep else -1
                        if page < -1: raise ValueError('Page invalide.')
                        if action=='O': store.select(ident)
                    elif action=='I':
                        if s.job_id==ident: s.stop.set()
                    elif action=='R':
                        store.rename(ident,arg); ident=store.last()
                    elif action=='D':
                        store.delete(ident); ident = store.last()
                    elif action=='Z':
                        with store.db:
                            store.db.execute('UPDATE chats SET pinned=1-pinned WHERE id=?',(ident,))
                    elif action=='S':
                        with store.db:
                            store.db.execute('UPDATE chats SET deleted=2 WHERE id=?',(ident,))
                        ident=store.last()
                    elif action=='T':
                        if not arg.strip() or len(ansi(arg))>16000: raise ValueError('Contexte invalide.')
                        ident=store.create(NEW_CHAT_TITLES.get(locale, NEW_CHAT_TITLES['en']))
                        store.settings(ident,model=chat['model'],language=chat['language'],context=arg)
                        with store.db:
                            store.db.execute('UPDATE chats SET effort=? WHERE id=?',(chat['effort'],ident))
                    elif action=='H':
                        model=chat['model']
                        if model not in s.catalog or s.failure:
                            raise ValueError(s.failure or 'Modele indisponible.')
                        label,prompt=ct.tool_request(store,chat,arg)
                        effort=chat['effort'] or s.catalog[model].get('defaultReasoningEffort')
                        if chat['effort'] and effort not in effort_levels(s.catalog[model]):
                            raise ValueError('Niveau indisponible.')
                        if len(store.listing())>=ct.MAX_CHATS: raise ValueError('Liste pleine.')
                        s.client.preflight()
                        thread=s.client.prepare_thread(None,model=model)
                        ident=store.create((label+' - '+chat['title'])[:80])
                        store.settings(ident,model=model,language=arg.split('\n')[1])
                        store.set_thread(ident,thread)
                        with store.db:
                            store.db.execute('UPDATE chats SET effort=? WHERE id=?',(chat['effort'],ident))
                        store.begin(ident,label+' : '+chat['title'])
                        s.job_id=ident
                        s.stop=threading.Event()
                        s.job=threading.Thread(target=s.generate,args=(ident,thread,model,prompt,None,effort))
                        s.job.start()
                    elif action=='M':
                        if arg not in s.catalog: raise ValueError('Modele absent de la liste fournie par Codex.')
                        keep=chat['effort'] if chat['effort'] in effort_levels(s.catalog[arg]) else ''
                        with store.db:
                            store.db.execute('UPDATE chats SET model=?, effort=? WHERE id=?',(arg,keep,ident))
                    elif action=='K':
                        if arg and arg not in effort_levels(s.catalog.get(chat['model'], {})):
                            raise ValueError('Niveau indisponible pour ce modele.')
                        with store.db: store.db.execute('UPDATE chats SET effort=? WHERE id=?',(arg,ident))
                    elif action=='G':
                        lang,sep,scope=arg.partition('\n')
                        if lang not in ('fr','en','de','es','it','pt') or scope not in ('','all'): raise ValueError('Invalid language scope.')
                        if scope=='all':
                            with store.db: store.db.execute('UPDATE chats SET language=? WHERE deleted=0',(lang,))
                        else: store.settings(ident,language=lang)
                    elif action=='C':
                        if len(ansi(arg))>16000: raise ValueError('Contexte trop long (16000 octets).')
                        store.settings(ident,context=arg)
                    elif action in ('X','Y'):
                        fmt=arg or 'T'
                        if fmt not in ('T','R'): raise ValueError('Format invalide / invalid format.')
                        if action=='Y':
                            row=store.db.execute("SELECT text FROM messages WHERE chat=? AND role='Codex' ORDER BY id DESC LIMIT 1",(ident,)).fetchone()
                            if not row: raise ValueError('Aucune reponse / no reply.')
                            parts=[('Codex',ansi(row[0]))]
                        else:
                            parts=[(role,ansi(value)) for role,value in store.db.execute('SELECT role,text FROM messages WHERE chat=? ORDER BY id',(ident,))]
                        data=render(parts) if fmt=='R' else (parts[0][1] if action=='Y' else b''.join(store.chunks(ident)))
                        if len(data)>32*1024*1024: raise ValueError('Export : maximum 32 Mo / MB.')
                        self.send(b'X',data)
                        return
                    elif action=='A':
                        if not sep or (not arg.strip() and raw_image is None) or len(ansi(arg))>4095: raise ValueError('Message vide ou trop long.')
                        if chat['blocked']: raise ValueError('Envoi precedent incertain. Cree un nouveau chat pour poursuivre.')
                        if s.failure: raise ValueError(s.failure)
                        model = chat['model']
                        if model not in s.catalog: raise ValueError('Selectionne un modele disponible dans Conversation > Modele de ce chat.')
                        if 'text' not in s.catalog[model].get('inputModalities',['text']):
                            raise ValueError('Ce modele ne prend pas en charge les messages texte de RetroPrompt.')
                        effort = chat['effort'] or s.catalog[model].get('defaultReasoningEffort')
                        if chat['effort'] and effort not in effort_levels(s.catalog[model]):
                            raise ValueError('Choisir un nouveau niveau de raisonnement pour ce chat.')
                        if raw_image is not None:
                            if 'image' not in s.catalog[model].get('inputModalities',['text']):
                                raise ValueError('Ce modele ne lit pas les images / this model does not support images.')
                            captions=[]
                            paths=pending_images
                            for caption,raw in unpack_images(raw_image,filename):
                                paths.append(prepare_image(raw,store.path.parent/'images'))
                                captions.append(caption)
                            image_path=paths if len(paths)>1 else paths[0]
                            if not arg.strip(): arg='Describe the attached image.' if chat['language']=='en' else "Decris l'image jointe."
                        s.client.preflight()
                        thread = s.client.prepare_thread(chat['thread'],model=model)
                        if not chat['thread']: store.set_thread(ident,thread)
                        context = chat['context'] if chat['context_pending'] else ''
                        prompt = ('Contexte fourni par l\'utilisateur :\n'+context+'\n\nMessage :\n' if context else '')+arg
                        instruction={'fr':'Reponds en francais.','en':'Answer in English.','de':'Antworte auf Deutsch.','es':'Responde en español.','it':'Rispondi in italiano.','pt':'Responda em português.'}[chat['language']]
                        prompt=instruction+'\n'+prompt
                        recorded=arg
                        if image_path:
                            recorded+=''.join('\n[Image : '+name+' | '+path.name+']' for name,path in zip(captions,paths))
                        # Durable record and context consumption are atomic before any model turn.
                        with store.db:
                            if context:
                                store.db.execute('INSERT INTO messages(chat,role,text) VALUES(?,?,?)',(ident,'Contexte',context))
                            store.db.execute('INSERT INTO messages(chat,role,text) VALUES(?,?,?)',(ident,'Vous',recorded))
                            if image_path:
                                store.db.executemany('INSERT INTO chat_assets VALUES(?,?,?)',((ident,p.name,n) for p,n in zip(paths,captions)))
                            store.db.execute('UPDATE chats SET blocked=1,context_pending=0,revision=revision+1 WHERE id=?',(ident,))
                        pending_images = []
                        store.select(ident)
                        s.job_id = ident
                        s.stop = threading.Event()
                        s.job = threading.Thread(target=s.generate,args=(ident,thread,model,prompt,image_path,effort),daemon=False)
                        s.job.start()
                data = envelope(s,ident,page)
            self.send(b'S',data)
        except (OSError,ConnectionError):
            pass
        except Exception as exc:
            logging.warning('request_failed peer=%s type=%s',self.client_address[0],type(exc).__name__)
            try:
                with s.lock:
                    try: s.store.chat(ident)
                    except ValueError: ident = ''
                    data = envelope(s,ident,page,str(exc))
                self.send(b'E',data)
            except OSError: pass
        finally:
            for path in pending_images:
                path.unlink(missing_ok=True)


class Server(socketserver.ThreadingTCPServer):
    daemon_threads = False
    allow_reuse_address = False
    def service_actions(self):
        with self.lock:
            for peer,seen in list(self.peers.items()):
                if time.monotonic()-seen>30:
                    logging.info('client_inactive peer=%s timeout=30s',peer)
                    del self.peers[peer]

    def __init__(self,address,client,store):
        self.tls = identity.server_context(store.path.parent/"identity")
        self.client, self.store = client,store
        self.catalog = client.models()
        self.default_model = next((k for k,v in self.catalog.items() if v.get('isDefault')),next(iter(self.catalog)))
        self.peers={}
        self.catalog_default=self.default_model
        saved=dict(store.db.execute("SELECT key,value FROM settings WHERE key IN ('default_model','default_language')"))
        self.default_model=saved.get('default_model') if saved.get('default_model') in self.catalog else self.default_model
        self.default_language=saved.get('default_language','en')
        if self.default_language not in ('fr','en','de','es','it','pt'): self.default_language='en'
        self.access_code = access(store.path.parent/'connexion.json')
        self.lock = threading.RLock()
        self.slots = threading.BoundedSemaphore(4)
        self.job_id = ''
        self.job = None
        self.stop = threading.Event()
        self.progress = ''
        self.failure = None
        self.quota = quota_text(None)
        self.refresh_quota()
        super().__init__(address,Handler)

    def refresh_quota(self):
        try: self.quota = quota_text(self.client.refresh_limits(timeout=10))
        except Exception: self.quota = quota_text(None)

    def generate(self,ident,thread,model,prompt,image_path,effort):
        last = [0.0]
        completed = ''
        def partial(text):
            now = time.monotonic()
            if now-last[0]<0.3: return
            with self.lock: self.store.partial(ident,completed + text)
            last[0] = now
        try:
            if isinstance(prompt, list):
                for i, part in enumerate(prompt, 1):
                    if self.stop.is_set():
                        break
                    with self.lock:
                        self.progress = f'Traduction {i}/{len(prompt)}'
                    result = self.client.ask(part,thread,model=model,effort=effort,callback=partial,stop=self.stop)
                    completed += result + '\n\n'
                    with self.lock:
                        self.store.partial(ident,completed)
                answer = completed.rstrip()
                if self.stop.is_set():
                    answer += '\n[Traduction interrompue.]'
            else:
                answer = self.client.ask(prompt,thread,model=model,effort=effort,callback=partial,stop=self.stop,image_path=image_path)
            with self.lock: self.store.finish(ident,answer)
            logging.info('generation_finished chat=%s interrupted=%s',ident,self.stop.is_set())
        except Exception as exc:
            logging.error('generation_failed chat=%s type=%s',ident,type(exc).__name__)
            with self.lock:
                self.failure = 'Erreur Codex. Redemarre le relais avant un nouvel envoi. Aucun renvoi automatique.'
                self.store.failure(ident,str(exc))
        finally:
            self.refresh_quota()
            with self.lock:
                self.job_id = self.progress = ''

    def process_request(self,request,address):
        if not self.slots.acquire(False): self.shutdown_request(request); return
        try: super().process_request(request,address)
        except BaseException: self.slots.release(); raise

    def process_request_thread(self,request,address):
        try:
            request.settimeout(8)
            with self.tls.wrap_socket(request,server_side=True) as secure:
                self.finish_request(secure,address)
        except (ssl.SSLError, OSError) as exc:
            logging.info("connexion TLS interrompue peer=%s erreur=%s",address[0],exc)
        finally:
            request.close()
            self.slots.release()

    def server_close(self):
        super().server_close()
        self.stop.set()
        if self.job: self.job.join()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data-dir", type=Path, required=True, help="Dossier de donnees du relais")
    parser.add_argument("--self-test", action="store_true", help="Verifier l’executable hors ligne")
    parser.add_argument('--hide-code',action='store_true',help='Do not write the access code to redirected launcher logs')
    parser.add_argument('--host',default=None)
    parser.add_argument('--port',type=int,default=8765)
    parser.add_argument('--renew-code',action='store_true',help='Renouveler le code, relais arrete')
    parser.add_argument('--importer',help='Base SQLite 0.6 (ou 0.5) a copier au premier demarrage')
    args = parser.parse_args()
    data_dir = args.data_dir.resolve()
    if args.self_test:
        from relay_self_test import run
        return run(Server)
    if not args.host:
        try: args.host=json.loads((data_dir/'relay_settings.json').read_text())['host']
        except (OSError,ValueError,KeyError):
            try: args.host=socket.gethostbyname(socket.gethostname())
            except OSError: args.host='127.0.0.1'
    ip = ipaddress.IPv4Address(args.host)
    if not(ip.is_private and not ip.is_unspecified and not ip.is_multicast): parser.error('Adresse IPv4 privee requise.')
    client = server = store = lock = None
    try:
        lock=InstanceLock(data_dir/'relais.lock')
        log=RotatingFileHandler(data_dir/'events.log',maxBytes=1024*1024,backupCount=3,encoding='utf-8')
        logging.basicConfig(level=logging.INFO,format='%(asctime)s %(levelname)s %(message)s',handlers=[log,logging.StreamHandler()])
        logging.info('relay_start version=1.0 host=%s port=%s',args.host,args.port)
        save_json(data_dir/'relay_settings.json',{'host':args.host})
        print('RetroPrompt 1.0 - connexion a Codex...',flush=True)
        destination = data_dir/'retroprompt.sqlite3'
        source = Path(args.importer) if args.importer else None
        if args.renew_code:
            print('Nouveau code : '+access(data_dir/'connexion.json',renew=True),flush=True)
            return 0
        if args.importer and not __import__('pathlib').Path(source).is_file(): raise ValueError('Base source introuvable.')
        import_marker=destination.parent/'import_assets.pending'
        if source and not destination.exists() and source.is_file():
            destination.parent.mkdir(parents=True,exist_ok=True)
            import_marker.write_text(str(Path(source).resolve()),encoding='utf-8')
        if source is None and not destination.exists():
            previous = data_dir / 'retrogpt.sqlite3'
            if previous.is_file():
                from contextlib import closing
                import sqlite3
                with closing(sqlite3.connect(previous.resolve().as_uri()+'?mode=ro', uri=True)) as old:
                    temporary = destination.with_suffix('.upgrade')
                    temporary.unlink(missing_ok=True)
                    with closing(sqlite3.connect(temporary)) as new:
                        old.backup(new)
                    temporary.replace(destination)
        migrate(destination,source)
        if import_marker.exists():
            import shutil
            asset_source=Path(import_marker.read_text(encoding='utf-8'))
            old_images=asset_source.parent/'images'
            if old_images.exists(): shutil.copytree(old_images,destination.parent/'images',dirs_exist_ok=True)
            old_code=asset_source.parent/'connexion.json'
            if old_code.exists() and not (destination.parent/'connexion.json').exists(): shutil.copy2(old_code,destination.parent/'connexion.json')
            import_marker.unlink()
        client = Client(work_directory=data_dir)
        client.request('initialize',{'clientInfo':{'name':'retroprompt','title':'RetroPrompt Windows 98','version':'1.0.0'}})
        client.send({'method':'initialized','params':{}})
        client.check_account()
        store = Store(destination)
        server = Server((args.host,args.port),client,store)
        print('Compte ChatGPT confirme. Modeles disponibles : '+str(len(server.catalog)),flush=True)
        print('Sauvegarde : '+str(store.path),flush=True)
        print('Adresse : %s:%d'%server.server_address,flush=True)
        if not args.hide_code: print('CODE ACCES : '+server.access_code,flush=True)
        print('Aucun prompt au demarrage. Chaque message utilise le quota Codex. Liaison LAN TLS.',flush=True)
        print('Garde cette fenetre ouverte. Ctrl+C pour arreter.',flush=True)
        control=data_dir/'relais_actif.json'
        nonce=secrets.token_hex(16)
        save_json(control,{'pid':os.getpid(),'nonce':nonce,'host':args.host,'port':server.server_address[1],'version':'1.0'})
        def watch_stop():
            flag=data_dir/'arret.json'
            while not closing.wait(.3):
                try: requested=json.loads(flag.read_text())
                except (OSError,ValueError): continue
                if requested.get('nonce')==nonce:
                    server.stop.set(); server.shutdown(); return
        closing=threading.Event()
        threading.Thread(target=watch_stop,daemon=True).start()
        try: server.serve_forever(poll_interval=.3)
        finally:
            closing.set()
            try:
                if json.loads(control.read_text()).get('nonce')==nonce: control.unlink()
            except (OSError,ValueError): pass
    except KeyboardInterrupt: print('\nArret demande...',flush=True)
    except Exception as exc:
        print('ERREUR : '+str(exc),flush=True); return 1
    finally:
        if server: server.server_close()
        if store: store.close()
        if client: client.close()
        if lock:
            logging.info('relay_stopped')
            lock.close()
    return 0

if __name__=='__main__': raise SystemExit(main())
