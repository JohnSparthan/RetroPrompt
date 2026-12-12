"""One private TLS identity per installation. Only RETRO.CER is exported."""
from datetime import datetime, timedelta, timezone
from pathlib import Path
import ssl
import uuid
import os
modules = Path(__file__).resolve().parent.parent / "runtime/lib/ossl-modules"
if modules.is_dir():
    os.environ["OPENSSL_MODULES"] = str(modules)
from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import rsa
from cryptography.x509.oid import NameOID

HOSTNAME = "retroprompt.local"

def current(directory):
    name = (directory / "current").read_text("ascii").strip()
    if uuid.UUID(hex=name).hex != name:
        raise ValueError("Identite TLS invalide")
    return directory / name

def prepare(directory, renew=False):
    """Call under the installation lock. Commit the pointer after all files exist."""
    directory.mkdir(parents=True, exist_ok=True)
    pointer = directory / "current"
    if pointer.exists() and not renew:
        return current(directory)
    now = datetime.now(timezone.utc)
    def build(subject, issuer, key, ca):
        return (x509.CertificateBuilder().subject_name(subject).issuer_name(issuer)
            .public_key(key.public_key()).serial_number(x509.random_serial_number())
            .not_valid_before(now-timedelta(days=1)).not_valid_after(now+timedelta(days=1095))
            .add_extension(x509.SubjectKeyIdentifier.from_public_key(key.public_key()),False)
            .add_extension(x509.KeyUsage(digital_signature=not ca, content_commitment=False, key_encipherment=not ca, data_encipherment=False, key_agreement=False, key_cert_sign=ca, crl_sign=ca, encipher_only=False, decipher_only=False),True)
            .add_extension(x509.BasicConstraints(ca=ca,path_length=0 if ca else None),True))
    root_key = rsa.generate_private_key(public_exponent=65537,key_size=2048)
    key = rsa.generate_private_key(public_exponent=65537,key_size=2048)
    authority = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME,"RetroPrompt local CA")])
    subject = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME,HOSTNAME)])
    root = build(authority,authority,root_key,True).sign(root_key,hashes.SHA256())
    leaf = (build(subject,authority,key,False)
        .add_extension(x509.AuthorityKeyIdentifier.from_issuer_public_key(root_key.public_key()),False)
        .add_extension(x509.SubjectAlternativeName([x509.DNSName(HOSTNAME)]),False)
        .add_extension(x509.ExtendedKeyUsage([x509.oid.ExtendedKeyUsageOID.SERVER_AUTH]),False)
        .sign(root_key,hashes.SHA256()))
    folder = directory / uuid.uuid4().hex
    folder.mkdir(mode=0o700)
    (folder/"RETRO.CER").write_bytes(root.public_bytes(serialization.Encoding.DER))
    (folder/"server.pem").write_bytes(leaf.public_bytes(serialization.Encoding.PEM))
    (folder/"key.pem").write_bytes(key.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.NoEncryption()))
    tmp = directory / (folder.name+".tmp")
    tmp.write_text(folder.name,"ascii")
    tmp.replace(pointer)
    return folder

def server_context(directory):
    folder = prepare(directory)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version = ssl.TLSVersion.TLSv1_2
    ctx.set_ciphers("ECDHE-RSA-AES128-GCM-SHA256")
    ctx.load_cert_chain(folder/"server.pem",folder/"key.pem")
    return ctx

def client_context(directory):
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.load_verify_locations(cadata=(current(directory)/"RETRO.CER").read_bytes())
    return ctx
