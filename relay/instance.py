"""One relay per installation, including during migration and credential renewal."""
import os
from pathlib import Path


class InstanceLock:
    def __init__(self,path):
        path=Path(path); path.parent.mkdir(parents=True,exist_ok=True)
        self.file=path.open('a+b')
        if path.stat().st_size==0: self.file.write(b'0'); self.file.flush()
        self.file.seek(0)
        try:
            if os.name=='nt':
                import msvcrt
                msvcrt.locking(self.file.fileno(),msvcrt.LK_NBLCK,1)
            else:
                import fcntl
                fcntl.flock(self.file,fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            self.file.close(); raise RuntimeError('Le relais de cette installation est deja actif / relay already running.')
    def close(self):
        if not self.file.closed: self.file.close()
