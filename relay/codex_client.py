"""RetroPrompt 0.8 - client Codex local Windows 11, Python standard uniquement.
Une conversation Codex distincte par chat RetroPrompt. Aucun port reseau ouvert par ce programme.
Les prompts consomment les limites Codex du compte ChatGPT connecte.
"""
import json
import os
from pathlib import Path
import queue
import shutil
import subprocess
import sys
import threading
import time
from quota import select_limits, exhausted

class RequestRefused(RuntimeError):
    pass

MODEL = 'gpt-5.6-luna'
ROOT = Path(__file__).resolve().parent


class Client:
    def __init__(self, work_directory=ROOT):
        self.work_directory = Path(work_directory)
        exe = shutil.which('codex')
        if not exe:
            candidate = Path(os.environ.get('LOCALAPPDATA', '')) / 'Programs/OpenAI/Codex/bin/codex.exe'
            if candidate.is_file():
                exe = str(candidate)
        if not exe:
            raise RuntimeError('Executable Codex introuvable.')
        self.messages = queue.Queue()
        self.counter = 0
        self.limits = None
        # Restore the normal Windows DLL search path while starting external Codex.
        kernel = None
        if os.name == 'nt' and getattr(sys, 'frozen', False):
            import ctypes
            kernel = ctypes.windll.kernel32
            if not kernel.SetDllDirectoryW(None):
                raise OSError('Impossible de retablir le chemin des DLL Windows.')
        try:
            self.proc = subprocess.Popen(
                [str(Path(exe).resolve()), 'app-server', '--stdio'], cwd=self.work_directory,
                stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                text=True, encoding='utf-8', errors='replace', bufsize=1)
        finally:
            if kernel is not None:
                kernel.SetDllDirectoryW(ctypes.c_wchar_p(sys._MEIPASS))
        threading.Thread(target=self.reader, daemon=True).start()
        threading.Thread(target=self.drain_errors, daemon=True).start()

    def reader(self):
        try:
            for line in self.proc.stdout:
                try:
                    self.messages.put(json.loads(line))
                except json.JSONDecodeError:
                    pass
        finally:
            self.messages.put(None)

    def drain_errors(self):
        # Drain stderr to prevent deadlock; no credentials or raw logs printed.
        for _ in self.proc.stderr:
            pass

    def send(self, message):
        self.proc.stdin.write(json.dumps(message, ensure_ascii=True) + '\n')
        self.proc.stdin.flush()

    def next_event(self, deadline):
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError('Delai depasse. Aucune nouvelle tentative automatique.')
        try:
            event = self.messages.get(timeout=remaining)
        except queue.Empty:
            raise TimeoutError('Codex ne repond plus. Aucune nouvelle tentative automatique.')
        if event is None:
            raise RuntimeError('App Server a ferme la connexion.')
        if 'method' in event and 'id' in event:
            self.send({'id': event['id'], 'error': {
                'code': -32601, 'message': 'Interaction non prise en charge par ce prototype.'}})
        if event.get('method') == 'account/rateLimits/updated':
            updated = select_limits(event.get('params', {}))
            if updated is not None:
                self.limits = updated
        return event

    def request(self, method, params, timeout=60):
        self.counter += 1
        ident = self.counter
        self.send({'id': ident, 'method': method, 'params': params})
        deadline = time.monotonic() + timeout
        while True:
            event = self.next_event(deadline)
            if event.get('id') == ident and 'method' not in event:
                if 'error' in event:
                    raise RuntimeError(str(event['error']))
                return event['result']

    def check_account(self):
        result = self.request('account/read', {'refreshToken': False})
        account = result.get('account') or {}
        if account.get('type') != 'chatgpt':
            raise RuntimeError('Arret : authentification ChatGPT non confirmee. Aucune requete au modele envoyee.')

    def refresh_limits(self, timeout=15):
        result = self.request('account/rateLimits/read', {}, timeout=timeout)
        self.limits = select_limits(result)
        return self.limits

    def preflight(self):
        self.check_account()
        self.refresh_limits()
        if exhausted(self.limits):
            raise RequestRefused('Limite incluse atteinte. Attendre son renouvellement puis actualiser le quota.')
    def prepare_thread(self, thread_id=None, model=MODEL):
        params = {'model': model, 'cwd': str(self.work_directory),
                  'approvalPolicy': 'never', 'sandbox': 'read-only'}
        if thread_id:
            params.update(threadId=thread_id, excludeTurns=True)
        result = self.request('thread/resume' if thread_id else 'thread/start', params)
        ident = result.get('thread', {}).get('id')
        if not ident or (thread_id and ident != thread_id):
            raise RuntimeError('Conversation Codex inattendue.')
        if result.get('sandbox', {}).get('type') != 'readOnly':
            raise RuntimeError('Lecture seule non confirmee.')
        return ident

    def models(self):
        catalog = {}
        cursor = None
        seen = set()
        while True:
            params = {'limit':100, 'includeHidden':False}
            if cursor: params['cursor'] = cursor
            result = self.request('model/list', params)
            for item in result.get('data',[]):
                name = item.get('model') or item.get('id')
                if (not isinstance(name,str) or not name or len(name)>127 or
                    not name.isascii() or any(ord(c)<=32 or ord(c)==127 for c in name) or item.get('hidden')):
                    continue
                catalog[name] = item
            cursor = result.get('nextCursor')
            if not cursor: break
            if cursor in seen: raise RuntimeError('Pagination des modeles invalide.')
            seen.add(cursor)
        if not catalog or sum(len(k)+1 for k in catalog)>13001:
            raise RuntimeError('Liste des modeles indisponible ou trop volumineuse.')
        return catalog

    def ask(self, text, thread_id, model=MODEL, effort='low', callback=None, stop=None, image_path=None):
        # Keep notifications arriving before turn/start's response: request() would discard them.
        self.counter += 1
        start_id = self.counter
        params = {'threadId':thread_id,'model':model,
                  'input':[{'type':'text','text':'Reponds au message et aux images jointes, sans lancer aucun outil ni lire ou modifier des fichiers externes.\n'+text}]}
        if image_path:
            for path in image_path if isinstance(image_path,list) else [image_path]:
                params['input'].append({'type':'localImage','path':str(path)})
        if effort: params['effort'] = effort
        self.send({'id':start_id,'method':'turn/start','params':params})
        deadline = time.monotonic()+420
        turn_id = None
        interrupt_id = None
        early = []
        answers = {}
        while True:
            if stop and stop.is_set() and turn_id and interrupt_id is None:
                self.counter += 1
                interrupt_id = self.counter
                self.send({'id':interrupt_id,'method':'turn/interrupt','params':{'threadId':thread_id,'turnId':turn_id}})
            if early and turn_id:
                event = early.pop(0)
            else:
                try:
                    event = self.next_event(min(deadline,time.monotonic()+0.15))
                except TimeoutError:
                    if time.monotonic()>=deadline: raise
                    continue
            if event.get('id')==start_id and 'method' not in event:
                if 'error' in event: raise RuntimeError(str(event['error']))
                turn_id = event['result']['turn']['id']
                continue
            if interrupt_id and event.get('id')==interrupt_id and 'error' in event:
                # Completion can win the race with interrupt. Wait for authoritative completion.
                continue
            p = event.get('params',{})
            if p.get('threadId')!=thread_id: continue
            if not turn_id:
                early.append(event)
                if len(early)>10000: raise RuntimeError('Trop de notifications avant turn/start.')
                continue
            method = event.get('method')
            if p.get('turnId')==turn_id:
                if method=='item/agentMessage/delta':
                    key = p['itemId']
                    answers[key] = answers.get(key,'')+p.get('delta','')
                    if callback: callback('\n'.join(answers.values()))
                elif method=='item/completed' and p.get('item',{}).get('type')=='agentMessage':
                    item = p['item']; answers[item['id']] = item.get('text','')
                    if callback: callback('\n'.join(answers.values()))
            if method=='turn/completed' and p.get('turn',{}).get('id')==turn_id:
                turn = p['turn']; status = turn.get('status')
                if status not in ('completed','interrupted'):
                    raise RuntimeError(str(turn.get('error') or status))
                for item in turn.get('items',[]):
                    if item.get('type')=='agentMessage': answers[item['id']] = item.get('text','')
                answer = '\n'.join(answers.values())
                if status=='interrupted': answer += '\n[Generation arretee a ta demande.]'
                return answer or '[Reponse textuelle vide]'

    def close(self):
        try:
            self.proc.stdin.close()
            self.proc.wait(timeout=5)
        except (OSError, subprocess.TimeoutExpired):
            self.proc.terminate()
            try:
                self.proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()

