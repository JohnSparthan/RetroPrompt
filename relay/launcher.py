"""RetroPrompt 1.0 Windows 11 launcher; no automatic prompt or service stop."""
import json
import backups
import uuid
import identity
import shutil
import os
from pathlib import Path
import queue
import re
import socket
import struct
import subprocess
import sys
import threading
import time
import tkinter as tk
from tkinter import ttk, messagebox, filedialog
from settings import access, save_json
from instance import InstanceLock

ROOT=Path(sys.executable).resolve().parent if getattr(sys,'frozen',False) else Path(__file__).resolve().parent
APP=ROOT
if ROOT.name=='app': ROOT=ROOT.parent
CONFIG=ROOT/'donnees'/'launcher.json'
CONTROL=ROOT/'donnees'/'relais_actif.json'
CREATE_NO_WINDOW=getattr(subprocess,'CREATE_NO_WINDOW',0)


def read_json(path):
    try: return json.loads(path.read_text(encoding='utf-8'))
    except (OSError,ValueError): return {}


def probe(host,port,code):
    try:
        with socket.create_connection((host,port),timeout=2) as raw, identity.client_context(CONFIG.parent/'identity').wrap_socket(raw,server_hostname=identity.HOSTNAME) as sock:
            sock.settimeout(.6); payload=code.encode()+b'\n'
            sock.sendall(b'R10V'+struct.pack('!I',len(payload))+payload)
            head=b''
            while len(head)<8:
                chunk=sock.recv(8-len(head))
                if not chunk: return False
                head+=chunk
            size=struct.unpack('!I',head[4:])[0]
            if size>1024: return False
            body=b''
            while len(body)<size:
                chunk=sock.recv(size-len(body))
                if not chunk: break
                body+=chunk
            return head[:4]==b'R10U' and body == struct.pack('!I', len(b'RetroPrompt 1.0')) + b'RetroPrompt 1.0'
    except (OSError,ValueError): return False


RUN_KEY=r"Software\Microsoft\Windows\CurrentVersion\Run"
RUN_NAME='RetroPrompt 1.0'

def startup_command():
    args=[sys.executable]
    if not getattr(sys,'frozen',False):
        args.extend(['-E','-s','-B',str(Path(sys.argv[0]).resolve())])
    return subprocess.list2cmdline(args+['--autostart'])

def autostart_enabled():
    if os.name!='nt': return False
    import winreg
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER,RUN_KEY) as key:
            return winreg.QueryValueEx(key,RUN_NAME)[0]==startup_command()
    except FileNotFoundError: return False

def set_autostart(enabled):
    import winreg
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER,RUN_KEY) as key:
        if enabled:
            winreg.SetValueEx(key,RUN_NAME,0,winreg.REG_SZ,startup_command())
        elif autostart_enabled():
            winreg.DeleteValue(key,RUN_NAME)

EN={'Adresse IPv4 du PC Windows 11': 'Windows 11 PC IPv4 address',
 'Arret demande : interruption de la generation et fermeture propre...': 'Stopping generation and shutting '
                                                                         'down...',
 "Arrete d'abord le relais.\n": 'Stop the relay first.\n',
 'Arreter proprement': 'Stop relay',
 'Aucun journal cree pour le moment.': 'No log has been created yet.',
 "Aucun relais pret a recevoir une demande d'arret. Si le demarrage est en cours, attends quelques secondes.": 'The '
                                                                                                               'relay '
                                                                                                               'cannot '
                                                                                                               'accept '
                                                                                                               'a '
                                                                                                               'stop '
                                                                                                               'request '
                                                                                                               'yet. '
                                                                                                               'If '
                                                                                                               'it '
                                                                                                               'is '
                                                                                                               'starting, '
                                                                                                               'wait '
                                                                                                               'a '
                                                                                                               'few '
                                                                                                               'seconds.',
 'Choisir python.exe...': 'Choose python.exe...',
 'Choisir un fichier hors du dossier donnees.': 'Choose a file outside the data folder.',
 'Code : ': 'Code: ',
 'Code : demarrer le relais pour le creer': 'Start the relay to create an access code',
 'Code : pas encore cree': 'Access code not created yet',
 "Demarrage du relais a l'ouverture de session": 'Start relay at sign-in',
 'Demarrer le relais': 'Start relay',
 "Invalider l'ancien code ? Il faudra saisir le nouveau sur Windows 98.": 'Invalidate the old code? Enter '
                                                                          'the new one on Windows 98.',
 'Journal': 'Log',
 'Port client : 8765': 'Client port: 8765',
 'Relais : actif (%s:%s)': 'Relay active (%s:%s)',
 'Relais : arrete ou inaccessible (voir Journal si erreur)': 'Relay stopped or unreachable (see log)',
 'Relais : demarrage / operation en cours...': 'Relay starting or busy...',
 'Relais : demarrage...': 'Starting relay...',
 'Relais : verification...': 'Checking relay...',
 'Relais deja actif. Aucun second demarrage.': 'Relay already running.',
 'Relais deja lance.': 'Relay already started.',
 'Remplacer les donnees du relais ? Une copie de secours sera conservee.': 'Replace relay data? A safety '
                                                                           'copy will be kept.',
 'Renouveler le code': 'Renew access code',
 'Restauration terminee. Rouvrir le lanceur.': 'Restore complete. Reopen the launcher.',
 'Restaurer le relais...': 'Restore relay...',
 'RetroPrompt 1.0 - Lanceur Windows 11': 'RetroPrompt 1.0 - Windows 11 launcher',
 'Sauvegarder le relais...': 'Back up relay...'}

from setup_ui import SetupUI, codex_path
EN.update({"Configurer Win98...":"Guided setup / Windows 98 folder…",
           "Renouveler le certificat...":"Renew certificate…",
           "Connexion TLS 1.2":"TLS 1.2 connection"})
class Launcher(SetupUI):
    base=ROOT

    def __init__(self,root):
        self.config=read_json(CONFIG)
        self.language=self.config.get('language','en')
        self.root=root; root.title(self.tr('RetroPrompt 1.0 - Lanceur Windows 11'))
        try: root.iconbitmap(str(ROOT/'RetroPrompt.ico'))
        except tk.TclError: pass
        root.geometry('760x620'); root.minsize(680,580)
        self.events=queue.Queue(); self.process=None; self.log_handle=None
        self.host=tk.StringVar(value=self.config.get('host',read_json(ROOT/'donnees'/'relay_settings.json').get('host',socket.gethostbyname(socket.gethostname()))))
        self.port=tk.StringVar(value=str(self.config.get('port',8765)))
        self.state=tk.StringVar(value=self.tr('Relais : verification...'))
        self.code=tk.StringVar(value=self.tr('Code : demarrer le relais pour le creer'))
        frame=ttk.Frame(root,padding=14); frame.pack(fill='both',expand=True)
        ttk.Label(frame,text='RetroPrompt 1.0 — '+socket.gethostname(),font=('Segoe UI',16,'bold')).grid(row=0,column=0,columnspan=4,sticky='w',pady=(0,14))
        ttk.Label(frame,text=self.tr('Adresse IPv4 du PC Windows 11')).grid(row=1,column=0,sticky='w')
        ttk.Entry(frame,textvariable=self.host,width=22).grid(row=1,column=1,sticky='w')
        ttk.Label(frame,text=self.tr('Port client : 8765')).grid(row=1,column=2,columnspan=2,sticky='w')
        ttk.Label(frame,text=self.tr('Connexion TLS 1.2')).grid(row=2,column=0,columnspan=4,sticky='w',pady=6)
        ttk.Label(frame,textvariable=self.state).grid(row=3,column=0,columnspan=4,sticky='w',pady=8)
        ttk.Label(frame,textvariable=self.code).grid(row=4,column=0,columnspan=4,sticky='w')
        buttons=ttk.Frame(frame); buttons.grid(row=5,column=0,columnspan=4,sticky='w',pady=10)
        ttk.Button(buttons,text=self.tr('Demarrer le relais'),command=self.start).pack(side='left',padx=3)
        ttk.Button(buttons,text=self.tr('Arreter proprement'),command=self.stop).pack(side='left',padx=3)
        ttk.Button(buttons,text=self.tr('Renouveler le code'),command=self.renew).pack(side='left',padx=3)
        ttk.Button(buttons,text=self.tr('Journal'),command=self.open_log).pack(side='left',padx=3)
        ttk.Separator(frame).grid(row=6,column=0,columnspan=4,sticky='ew',pady=12)
        self.extra_controls(frame)
        options=ttk.Frame(frame)
        options.grid(row=13,column=0,columnspan=4,sticky='w')
        startup=autostart_enabled()
        self.auto=tk.BooleanVar(value=startup and self.config.get('auto_relay',True))

        backupbar=ttk.Frame(frame)
        backupbar.grid(row=15,columnspan=4,sticky='w',pady=8)
        for restore,label in ((False,'Sauvegarder le relais...'),(True,'Restaurer le relais...')):
            ttk.Button(backupbar,text=self.tr(label),command=lambda r=restore:self.snapshot(r)).pack(side='left')
        ttk.Checkbutton(options,text=self.tr("Demarrage du relais a l'ouverture de session"),variable=self.auto,command=self.toggle_startup).pack(side='left')
        ttk.Label(options,text='  Langue / Language').pack(side='left')
        combo=ttk.Combobox(options,values=('Français','English'),state='readonly',width=12)
        combo.pack(side='left')
        combo.current(int(self.language=='en'))
        def choose_language(event):
            self.config['language']=('fr','en')[combo.current()]
            self.persist()
            self.reopen()
        combo.bind('<<ComboboxSelected>>',choose_language)
        for i in range(4): frame.columnconfigure(i,weight=1)
        tools=ttk.Frame(frame); tools.grid(row=16,columnspan=4,sticky='w')
        for label, fn in [("Configurer Win98...",self.setup_client),("Renouveler le certificat...",self.rotate)]:
            ttk.Button(tools,text=self.tr(label),command=fn).pack(side='left',padx=3)
        root.protocol('WM_DELETE_WINDOW',self.close)
        if not (CONFIG.parent/'identity'/'current').exists(): root.after(350,self.setup_client)
        self.refresh(); root.after(150,self.drain); root.after(2500,self.periodic)

    def extra_controls(self,frame): pass
    def refresh_extra(self): pass
    def start_extra(self): pass
    def extra_event(self,kind,value): return False
    def wants_startup(self): return self.auto.get()

    def tr(self,text):
        return EN.get(text,text) if self.language=='en' else text

    def reopen(self):
        subprocess.Popen([sys.executable,'-E','-s','-B',str(Path(sys.argv[0]).resolve())],cwd=ROOT)
        if self.log_handle: self.log_handle.close()
        self.root.destroy()

    def local_ready(self,host):
        return bool(read_json(CONTROL)) and probe(host,8765,read_json(CONFIG.parent/'connexion.json').get('access_code',''))

    def remote_status(self,host):
        seen=False
        recent=[]
        try:
            with (CONFIG.parent/'events.log').open(encoding='utf-8') as log:
                for line in log:
                    if ' INFO relay_start ' in line or ' INFO relay_stopped' in line: seen=False
                    for marker in ('access_denied','connexion TLS interrompue','generation_failed','request_failed'):
                        if marker in line:
                            recent.append(line[:19]+' '+marker)
                            recent=recent[-3:]
                    match=re.search(r' INFO client_active peer=([0-9.]+)',line)
                    if match and match[1] not in (host,'127.0.0.1'): seen=True
        except OSError: pass
        return (self.words("Remote client authenticated this session","Client distant authentifié pendant cette session") if seen
                else self.words("Waiting for a connection from Windows 98","En attente d’une connexion depuis Windows 98")) + ("\n"+"\n".join(recent) if recent else "")

    def rotate(self):
        if not messagebox.askyesno(self.words("Certificate","Certificat"),self.words("Replace the relay certificate? Export an updated folder for each client afterwards.","Renouveler le certificat ? Préparer ensuite un dossier à jour pour chaque client.")): return
        try:
            lock=InstanceLock(CONFIG.parent/'relais.lock')
            try: identity.prepare(CONFIG.parent/'identity',renew=True)
            finally: lock.close()
            self.setup_client()
        except Exception as exc: messagebox.showerror(self.words("Certificate","Certificat"),str(exc))

    def toggle_startup(self):
        try:
            set_autostart(self.wants_startup())
            self.config.update(auto_relay=self.auto.get())
            self.persist()
        except OSError as exc:
            self.auto.set(autostart_enabled())
            messagebox.showerror('RetroPrompt',str(exc))

    def snapshot(self,restore):
        options=dict(filetypes=[('RetroPrompt ZIP','*.zip')],defaultextension='.zip')
        name=(filedialog.askopenfilename if restore else filedialog.asksaveasfilename)(**options)
        if not name: return
        if restore and not messagebox.askyesno('RetroPrompt',self.tr('Remplacer les donnees du relais ? Une copie de secours sera conservee.')):
            return
        directory=CONFIG.parent
        try:
            if Path(name).resolve().is_relative_to(directory.resolve()):
                raise ValueError(self.tr('Choisir un fichier hors du dossier donnees.'))
            lock=InstanceLock(directory/'relais.lock')
            try:
                if restore:
                    safety=ROOT/('avant-restauration-'+uuid.uuid4().hex+'.zip')
                    previous=backups.restore(directory,name,safety)
                    messagebox.showinfo('RetroPrompt',self.words('Restore complete. The relay is stopped.','Restauration terminée. Le relais est arrêté.') + ('\n'+str(previous) if previous else ''))
                    self.root.after_idle(self.reopen)
                else:
                    self.persist()
                    backups.backup(directory,name)
                    messagebox.showinfo('RetroPrompt',str(name))
            finally:
                lock.close()
        except Exception as exc:
            messagebox.showerror('RetroPrompt',str(exc))

    def persist(self):
        self.config.update(host=self.host.get().strip(),port=8765)
        save_json(CONFIG,self.config)
    def run(self,work):
        def task():
            try: work()
            except Exception as exc: self.events.put(('error',str(exc)))
        threading.Thread(target=task,daemon=True).start()
    def drain(self):
        try:
            while True:
                kind,value=self.events.get_nowait()
                if kind=='error': messagebox.showerror('RetroPrompt',value)
                elif kind=='setup_result':
                    w,status,combo,ips,report=value
                    if w.winfo_exists():
                        combo.configure(values=ips)
                        status.set(report)
                elif self.extra_event(kind,value): pass
                elif kind=='state': self.state.set(value)
                elif kind=='refresh': self.refresh()
        except queue.Empty: pass
        self.root.after(150,self.drain)
    def refresh(self):
        self.refresh_extra()
        self.poll_relay()
    def poll_relay(self):
        state=read_json(CONTROL); cfg=read_json(ROOT/'donnees'/'connexion.json')
        code=cfg.get('access_code',''); self.code.set(self.tr('Code : ')+code if code else self.tr('Code : pas encore cree'))
        host=state.get('host',self.host.get()); port=state.get('port',8765)
        def work():
            good=bool(state and code) and probe(host,port,code)
            if good: text=self.tr('Relais : actif (%s:%s)')%(host,port)
            elif self.process and self.process.poll() is None: text=self.tr('Relais : demarrage / operation en cours...')
            else: text=self.tr('Relais : arrete ou inaccessible (voir Journal si erreur)')
            self.events.put(('state',text))
        self.run(work)
    def periodic(self): self.poll_relay(); self.root.after(3000,self.periodic)
    def start(self):
        if not codex_path():
            messagebox.showwarning('Codex',self.words('Codex is missing. Use Install Codex in guided setup, then sign in.','Codex est absent. Installer Codex depuis l’assistant puis connecter le compte.'))
            self.setup_client()
            return
        self.persist()
        if self.process and self.process.poll() is None: self.state.set(self.tr('Relais deja lance.')); return
        state=read_json(CONTROL); cfg=read_json(ROOT/'donnees'/'connexion.json')
        if state and probe(state.get('host','127.0.0.1'),state.get('port',8765),cfg.get('access_code','')):
            self.state.set(self.tr('Relais deja actif. Aucun second demarrage.')); return
        try:
            lock=InstanceLock(ROOT/'donnees'/'relais.lock'); lock.close()
            (ROOT/'donnees').mkdir(exist_ok=True)
            if self.log_handle: self.log_handle.close()
            self.log_handle=(ROOT/'donnees'/'relais.log').open('a',encoding='utf-8')
            command=([str(ROOT/'relay'/'RetroPrompt_Relay.exe')] if getattr(sys,'frozen',False) else [str((ROOT/'runtime'/'bin'/'RetroPrompt_Relay.exe') if (ROOT/'runtime').is_dir() else sys.executable),'-E','-s','-B',str(APP/'relay.py')])
            self.process=subprocess.Popen(command+['--data-dir',str(ROOT/'donnees'),'--hide-code','--host',self.host.get().strip()],cwd=ROOT,stdout=self.log_handle,stderr=subprocess.STDOUT,creationflags=CREATE_NO_WINDOW)
            self.state.set(self.tr('Relais : demarrage...'))
        except Exception as exc: messagebox.showerror('RetroPrompt',str(exc))
    def stop(self):
        state=read_json(CONTROL)
        if not state.get('nonce'):
            messagebox.showinfo('RetroPrompt',self.tr('Aucun relais pret a recevoir une demande d\'arret. Si le demarrage est en cours, attends quelques secondes.')); return
        save_json(ROOT/'donnees'/'arret.json',{'nonce':state['nonce']})
        self.state.set(self.tr('Arret demande : interruption de la generation et fermeture propre...'))
    def renew(self):
        try:
            lock=InstanceLock(ROOT/'donnees'/'relais.lock')
            try:
                if not messagebox.askyesno('RetroPrompt',self.tr('Invalider l\'ancien code ? Il faudra saisir le nouveau sur Windows 98.')): return
                self.code.set(self.tr('Code : ')+access(ROOT/'donnees'/'connexion.json',renew=True))
            finally: lock.close()
        except Exception as exc: messagebox.showinfo('RetroPrompt',self.tr('Arrete d\'abord le relais.\n')+str(exc))
    def open_log(self):
        path=ROOT/'donnees'/'relais.log'
        if path.exists(): os.startfile(path)
        else: messagebox.showinfo('RetroPrompt',self.tr('Aucun journal cree pour le moment.'))
    def close(self):
        self.persist()
        if self.log_handle: self.log_handle.close()
        self.root.destroy()

def main(launcher=Launcher):
    tcl_dir = ROOT / "runtime" / "lib" / "tcl8.6"
    if tcl_dir.is_dir():
        os.environ["TCL_LIBRARY"] = str(tcl_dir)
        os.environ["TK_LIBRARY"] = str(tcl_dir.parent / "tk8.6")
    root=tk.Tk()
    app=launcher(root)
    if '--autostart' in sys.argv:
        root.iconify()
        app.start_extra()
        if app.auto.get(): root.after(100,app.start)
    root.mainloop()

if __name__=='__main__': main()
