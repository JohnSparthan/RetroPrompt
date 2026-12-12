"""Exercise the packaged dependencies and the actual R10 relay with a local stub."""
from io import BytesIO
from pathlib import Path
import socket
import ssl
import identity
import struct
import tempfile
from threading import Thread

from PIL import Image

from backups import backup, restore
from images import prepare_image
from settings import access
from storage import Store

class OfflineCatalog:
    def models(self):
        return {"qualification": {"isDefault": True}}

    def refresh_limits(self):
        return None


def request(server, code, operation):
    payload = code.encode("ascii") + b"\n"
    with socket.create_connection(server.server_address, timeout=5) as raw, identity.client_context(server.store.path.parent/"identity").wrap_socket(raw,server_hostname=identity.HOSTNAME) as conn:
        conn.sendall(b"R10" + operation + struct.pack("!I", len(payload)) + payload)
        with conn.makefile("rb") as stream:
            header = stream.read(8)
            if len(header) != 8:
                raise RuntimeError("Reponse du relais tronquee")
            return header[:4], stream.read(struct.unpack("!I", header[4:])[0])


def check_certificates(server, directory, temp):
    foreign = temp / "other-identity"
    identity.prepare(foreign)
    for authority, hostname in ((foreign, identity.HOSTNAME),
                                (directory/"identity", "wrong.local")):
        try:
            with socket.create_connection(server.server_address, timeout=5) as raw:
                with identity.client_context(authority).wrap_socket(raw, server_hostname=hostname):
                    raise RuntimeError("Certificat inattendu accepte")
        except ssl.SSLCertVerificationError:
            pass


def run(server_type):
    with tempfile.TemporaryDirectory(prefix="RetroPrompt Qualification ") as temp:
        root = Path(temp)
        directory = root / "donnees"
        database = directory / "retroprompt.sqlite3"
        store = Store(database)
        try:
            chat = store.create("Conversation de qualification")
            sample = BytesIO()
            Image.new("RGB", (16, 16), "navy").save(sample, "JPEG")
            image = prepare_image(sample.getvalue(), directory / "images")
            with Image.open(image) as saved:
                if saved.format != "PNG" or saved.size != (16, 16):
                    raise RuntimeError("Conversion Pillow incorrecte")
            with server_type(("127.0.0.1", 0), OfflineCatalog(), store) as server:
                thread = Thread(target=server.serve_forever)
                thread.start()
                try:
                    check_certificates(server, directory, root)
                    code = access(directory / "connexion.json")
                    kind, name = request(server, code, b"V")
                    if kind != b"R10U" or b"RetroPrompt 1.0" not in name:
                        raise RuntimeError("Controle d'identite R10 echoue")
                    kind, payload = request(server, code, b"L")
                    if kind != b"R10S" or chat.encode("ascii") not in payload:
                        raise RuntimeError("Lecture de la conversation R10 echouee")
                finally:
                    server.shutdown()
                    thread.join()
        finally:
            store.close()
        archive = root / "copie.zip"
        backup(directory, archive)
        restored = root / "restaure"
        restored.mkdir()
        restore(restored, archive, root / "avant.zip")
        restored_store = Store(restored / database.name)
        try:
            if restored_store.last() != chat or (restored / "images" / image.name).read_bytes() != image.read_bytes():
                raise RuntimeError("Donnees restaurees incorrectes")
        finally:
            restored_store.close()
    print("OK : TLS, refus des certificats incorrects, R10, SQLite, conversion JPEG/PNG, sauvegarde et restauration.")
    print("SSL embarque : " + ssl.OPENSSL_VERSION)
    return 0
