"""Install a local controller identity and provision only its public key in this build."""
from pathlib import Path
import os
from cryptography.hazmat.primitives import serialization as ser
from cryptography.hazmat.primitives.asymmetric import ec

ROOT = Path(__file__).resolve().parents[1]
DATA = Path.home()/".inkcard_music"
IDENTITY = DATA/"controller.pem"

def load_identity(create=False):
    if create and not IDENTITY.exists():
        DATA.mkdir(exist_ok=True,mode=0o700)
        k=ec.generate_private_key(ec.SECP256R1())
        with os.fdopen(os.open(IDENTITY,os.O_CREAT|os.O_EXCL|os.O_WRONLY,0o600),"wb") as f:
            f.write(k.private_bytes(ser.Encoding.PEM,ser.PrivateFormat.PKCS8,ser.NoEncryption()))
    k=ser.load_pem_private_key(IDENTITY.read_bytes(),password=None)
    if not isinstance(k,ec.EllipticCurvePrivateKey) or not isinstance(k.curve,ec.SECP256R1):
        raise ValueError("Invalid controller identity")
    return k

def public(k):
    return k.public_key().public_bytes(ser.Encoding.X962,ser.PublicFormat.UncompressedPoint)

if __name__=="__main__":
    point=public(load_identity(True))
    (ROOT/"project/ap/music_peer.h").write_bytes(("#pragma once\nstatic const unsigned char music_peer[65]={"+
        ",".join("0x%02x"%v for v in point)+"};\n").encode())
    print("Controller public key ready for build")
