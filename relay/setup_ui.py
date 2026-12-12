"""First-run setup shared by the Windows launchers."""
import ipaddress
import json
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess
import tkinter as tk
from tkinter import ttk, filedialog, messagebox
import webbrowser

from client_export import export_client
import identity
from instance import InstanceLock
from settings import access

INSTALL = "https://developers.openai.com/codex/cli/"
FLAGS = getattr(subprocess, "CREATE_NO_WINDOW", 0)

def codex_path():
    path = shutil.which("codex.exe") or shutil.which("codex")
    candidate = Path(os.environ.get("LOCALAPPDATA",""))/"Programs/OpenAI/Codex/bin/codex.exe"
    return path or (str(candidate) if candidate.is_file() else None)

def inspect_network():
    script = """$ErrorActionPreference='Stop'
@(Get-NetIPConfiguration | ForEach-Object {
 $c=$_; foreach($ip in $c.IPv4Address) {
 [pscustomobject]@{ip=$ip.IPAddress; profile=[string]$c.NetProfile.NetworkCategory}
 }}) | ConvertTo-Json -Compress"""
    data=subprocess.run(["powershell.exe","-NoProfile","-NonInteractive","-Command",script],
                        capture_output=True,text=True,timeout=12,creationflags=FLAGS,check=True)
    rows=json.loads(data.stdout or "[]")
    return {r["ip"]:r["profile"] for r in (rows if isinstance(rows,list) else [rows])}

class SetupUI:
    def words(self,en,fr):
        return en if self.language=="en" else fr

    def setup_client(self):
        if getattr(self,"wizard",None) and self.wizard.winfo_exists():
            self.wizard.lift()
            return
        w=self.wizard=tk.Toplevel(self.root)
        t=self.words
        w.title(t("Set up RetroPrompt","Configurer RetroPrompt"))
        f=ttk.Frame(w,padding=15)
        f.pack(fill="both",expand=True)
        def label(value):
            ttk.Label(f,text=value,wraplength=620).pack(anchor="w",pady=(8,2))
        def button(parent,en,fr,fn):
            ttk.Button(parent,text=t(en,fr),command=fn).pack(side="left",padx=2)
        def bar():
            row=ttk.Frame(f)
            row.pack(anchor="w",pady=4)
            return row
        label(t("1. Connect your ChatGPT account","1. Connecter le compte ChatGPT"))
        row=bar()
        button(row,"Install Codex…","Installer Codex…",lambda:webbrowser.open(INSTALL))
        def login():
            exe=codex_path()
            if exe:
                subprocess.Popen([exe,"login"],creationflags=subprocess.CREATE_NEW_CONSOLE)
            else:
                messagebox.showinfo("Codex",t("Install Codex first, then reopen the launcher.","Installer Codex puis rouvrir le lanceur."),parent=w)
        button(row,"Sign in","Se connecter",login)
        label(t("2. Select the relay IPv4 on your home network","2. Choisir l’adresse IPv4 du relais sur le réseau domestique"))
        addresses=ttk.Combobox(f,textvariable=self.host)
        addresses.pack(anchor="w")
        row=bar()
        button(row,"Network settings","Paramètres réseau",lambda:os.startfile("ms-settings:network-status"))
        button(row,"Firewall help","Aide pare-feu",lambda:messagebox.showinfo("TCP 8765",t("On your trusted home network select Private. Allow this application on Private networks:","Sur le réseau domestique de confiance, choisir Privé. Autoriser cette application sur le profil Privé :")+"\n"+str(self.base/"runtime"/"bin"/"RetroPrompt_Relay.exe"),parent=w))
        label(t("3. Start the relay and test the configuration","3. Démarrer le relais et tester la configuration"))
        status=tk.StringVar()
        row=bar()
        button(row,"Start relay","Démarrer le relais",self.start)
        def check():
            host=self.host.get().strip()
            status.set(t("Checking…","Vérification…"))
            def work():
                networks={}
                try: networks=inspect_network()
                except (ValueError,OSError,subprocess.SubprocessError): pass
                exe=codex_path()
                version="?"
                login_ok=False
                if exe:
                    try:
                        args=dict(capture_output=True,text=True,timeout=10,creationflags=FLAGS)
                        raw=subprocess.run([exe,"--version"],**args).stdout
                        match=re.search(r"\d+\.\d+\.\d+",raw)
                        if match: version=match.group()
                        result=subprocess.run([exe,"login","status"],**args)
                        login_ok=result.returncode==0 and "chatgpt" in (result.stdout+result.stderr).lower()
                    except (OSError,subprocess.SubprocessError): pass
                account=t("ChatGPT connected","Compte ChatGPT connecté") if login_ok else t("Sign in with ChatGPT","Connecter le compte ChatGPT")
                codex=("Codex "+version+" — "+account) if exe else t("Codex missing. Choose Install Codex.","Codex absent. Choisir Installer Codex.")
                good=self.local_ready(host)
                profile=networks.get(host) or t("unknown","inconnu")
                report="\n".join(["RetroPrompt 1.0 — "+socket.gethostname(),codex,
                    f"{host}:8765 — {profile}",
                    t("TLS relay ready locally","Relais TLS prêt localement") if good else t("Start the relay or check the address","Démarrer le relais ou vérifier l’adresse"),
                    self.remote_status(host)])
                if profile=="Public":
                    report+="\n"+t("Home network: select Private in Network settings.","Réseau domestique : choisir Privé dans les paramètres réseau.")
                self.events.put(("setup_result",(w,status,addresses,list(networks),report)))
            self.run(work)
        button(row,"Test configuration","Tester la configuration",check)
        def copy():
            self.root.clipboard_clear()
            self.root.clipboard_append(status.get())
        button(row,"Copy diagnostic","Copier le diagnostic",copy)
        ttk.Label(f,textvariable=status,wraplength=600).pack(anchor="w")
        label(t("4. Prepare the client folder and copy it to Windows 98. Keep this PC awake.","4. Préparer le dossier client et le copier sur Windows 98. Garder ce PC éveillé."))
        include=tk.BooleanVar(value=False)
        ttk.Checkbutton(f,text=t("Save the access code in this folder","Enregistrer le code d’accès dans ce dossier"),variable=include).pack(anchor="w")
        row=bar()
        button(row,"Prepare Windows 98 folder…","Préparer le dossier Windows 98…",lambda:self.export_folder(w,include.get()))
        button(row,"Done","Fermer",w.destroy)
        check()

    def export_folder(self,w,include):
        t=self.words
        try:
            host=str(ipaddress.IPv4Address(self.host.get().strip()))
            parent=filedialog.askdirectory(parent=w,title=t("Choose where to create or update RGT98","Choisir où créer ou mettre à jour RGT98"))
            if not parent: return
            folder=Path(parent)/"RGT98"
            if folder.resolve().is_relative_to(self.base/"donnees"): raise ValueError(t("Choose a transfer folder.","Choisir un dossier de transfert."))
            if folder.exists() and not messagebox.askyesno("RGT98",t("Update this client and replace its connection settings?","Mettre à jour ce client et remplacer ses paramètres de connexion ?")+"\n"+str(folder),parent=w): return
            directory=self.base/"donnees"
            if not (directory/"identity/current").exists() or not (directory/"connexion.json").exists():
                lock=InstanceLock(directory/"relais.lock")
                try:
                    identity.prepare(directory/"identity")
                    access(directory/"connexion.json")
                finally: lock.close()
            cert=identity.current(directory/"identity")/"RETRO.CER"
            export_client(folder,self.base/"win98/RetroPrompt.exe",cert,host,
                          access(directory/"connexion.json") if include else "",socket.gethostname(),
                          self.language=="en",self.base/"licenses/BearSSL.txt")
            self.persist()
            messagebox.showinfo("RetroPrompt",t("Copy this folder to Windows 98 and open RetroPrompt.exe.","Copier ce dossier sur Windows 98 puis lancer RetroPrompt.exe.")+"\n"+str(folder),parent=w)
        except Exception as exc:
            messagebox.showerror("RetroPrompt",str(exc),parent=w)
