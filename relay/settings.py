"""Persistent relay access. No ChatGPT credentials are stored here."""
import json
import os
import secrets
from pathlib import Path


def save_json(path, value):
    path=Path(path); path.parent.mkdir(parents=True,exist_ok=True)
    temporary=path.with_suffix(path.suffix+'.tmp')
    with temporary.open('w',encoding='utf-8') as out:
        json.dump(value,out,ensure_ascii=False,indent=2)
        out.flush(); os.fsync(out.fileno())
    temporary.replace(path)


def access(path, renew=False):
    path=Path(path)
    data=json.loads(path.read_text(encoding='utf-8')) if path.exists() else {}
    code=data.get('access_code','')
    if code and (len(code)!=12 or any(c not in '0123456789abcdef' for c in code)):
        raise ValueError('Code invalide dans la configuration du relais.')
    if renew or not code:
        data['access_code']=secrets.token_hex(6)
        save_json(path,data)
    return data['access_code']
