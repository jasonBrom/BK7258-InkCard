"""PC to compiled update handler over socketpair, with temporary pairing keys."""
import ctypes as c,sys,socket,subprocess,os,tempfile,hashlib,hmac,threading
from pathlib import Path
from unittest.mock import patch
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
root=Path(__file__).resolve().parents[1]
ap=root/'project/ap'
sys.path.insert(0,str(root/'tools'))
import ink_ota as pc
from pair_music import public
bridge=c.CFUNCTYPE(c.c_int,c.c_uint,c.c_void_p,c.c_uint,c.c_void_p,c.c_void_p)
def build(d):
    s=(ap/'ink_update.inc').read_text()
    m=(ap/'music.inc').read_text()
    h=(root/'tests/test_ota_store.c').read_text()
    (d/'memory.inc').write_text('\n'.join(line for line in h.split('#include "store.inc"')[0].splitlines() if 'rtos_delay_milliseconds' not in line)+'\n')
    (d/'state.inc').write_text(s[s.index('enum { UP_FREE'):s.index('void ink_update_poll')])
    (d/'session.inc').write_text(m[m.index('static void put32'):m.index('#include "offline.h"')]+s[s.index('static bool up_layout'):])
    lib=d/('test.dll' if os.name=='nt' else 'test.so')
    subprocess.run(['gcc','-shared','-fPIC','-O2','-std=c11','-DBOOK_HOST_TEST','-I'+str(ap),'-I'+str(d),
                    str(root/'tests/test_ota_link.c'),str(ap/'badge_core.c'),'-o',str(lib)]+(['-lws2_32'] if os.name=='nt' else []),check=True)
    dll=c.CDLL(str(lib))
    dll.simulate.argtypes=[c.c_char_p,bridge,c.c_uint,c.c_char_p,c.c_uint]
    dll.simulate.restype=c.c_uint
    return dll
v,payload=pc.load_bundle(root/'bin/display/ota.json')
def test(lib,op,version,allow=1,refusal='',cut=False):
    key=ec.generate_private_key(ec.SECP256R1())
    image=payload if op else b''
    errors=[];results=[]
    left,right=socket.socketpair()
    right.settimeout(5)
    def run():
        try:
            with right:
                read=lambda n:pc.read_exact(right,n)
                assert read(4)==b'ICM1'
                one=ec.generate_private_key(ec.SECP256R1())
                x=one.exchange(ec.ECDH(),key.public_key())
                channel=hashlib.sha256(b'\2'+x+public(key)+public(one)).digest()
                aes=AESGCM(hmac.digest(channel,b'InkCard/Music/1','sha256'))
                right.sendall(b'ICM1'+public(one))
                plain=aes.decrypt(b'C'+bytes(11),read(208),None)
                assert plain[0]==ord('U')
                @bridge
                def io(what,nonce,n,src,dst):
                    try:
                        if what==0:
                            if cut and n==48:return -1
                            c.memmove(src,read(n),n)
                        if what==1:right.sendall(c.string_at(src,n))
                        if what==2:c.memmove(dst,hashlib.sha256(c.string_at(src,n)).digest(),32)
                        if what==3:c.memmove(dst,aes.decrypt(c.string_at(nonce,12),c.string_at(src,n+16),None),n)
                        if what==4:c.memmove(dst,aes.encrypt(c.string_at(nonce,12),c.string_at(src,n),None),n+16)
                        return 0
                    except BaseException as e:
                        errors.append(e);return -1
                results.append(lib.simulate(plain,io,allow,image,len(image)))
        except BaseException as e:errors.append(e)
    thread=threading.Thread(target=run,daemon=True);thread.start()
    with patch.object(pc,'load_identity',return_value=key),patch.object(socket,'create_connection',return_value=left):
        try:
            reply=pc.request('192.168.0.1',op,version,image)
            assert not refusal and not cut and reply['version']==v and reply['bytes']==len(image)
        except pc.Problem as e:
            if not refusal or refusal not in str(e):raise
        except (pc.Failure,OSError):
            if not cut:raise
    thread.join(6)
    if errors:raise errors[0]
    assert results==[int(op==2 and not refusal and not cut)],results
with tempfile.TemporaryDirectory() as tmp:
    dll=build(Path(tmp))
    try:
        test(dll,0,0)
        test(dll,1,v)
        test(dll,2,v,refusal='目标不符')
        test(dll,2,v+1,allow=0,refusal='空闲')
        test(dll,2,v+1,cut=True,refusal='中断')
        test(dll,2,v+1)
        print('PASS host only: status, full RAM transfer, reject equal, busy refusal, interrupted final ack, byte-identical simulated commit and reboot',len(payload))
    finally:
        if os.name=='nt':
            import _ctypes
            _ctypes.FreeLibrary(dll._handle)
