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
import ink_ble_ota as bt
import asyncio,time,struct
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
    dll.radio_read.argtypes=[c.c_void_p]
    dll.radio_read.restype=c.c_uint
    dll.radio_write.argtypes=[c.c_char_p,c.c_uint]
    dll.radio_write.restype=None
    dll.radio_start.argtypes=[c.c_uint]
    dll.radio_start.restype=None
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
class Radio:
    properties=["write-without-response"]
    max_write_without_response_size=244
    mtu_size=247
    def __init__(self,dll,mode):
        self.dll,self.mode=dll,mode
        self.command=bytearray()
        self.hello=b''
        self.thread=None
        self.reboots=[]
        self.errors=[]
        self.dropped=False
        self.early_poll=mode=='corrupt'
        self.key=ec.generate_private_key(ec.SECP256R1())

    async def write_gatt_char(self,handle,packet,response):
        assert 2<len(packet)<=244
        if self.thread:
            if packet[0]:
                assert response and self.mode!='dry'
                if self.mode=='disconnect':
                    self.dll.radio_write(b'',0)
                    raise OSError('test disconnect')
            else:
                assert len(packet)>6
                _,_,seq,offset=struct.unpack_from('<BBHH',packet)
                if seq==1 and offset and not self.dropped:
                    self.dropped=True
                    return
                if self.mode=='drop_data' and seq==3 and offset==0:
                    self.dll.radio_write(b'',0)
                    raise OSError('lost link before final acknowledgement')
                if self.mode=='corrupt' and seq==3 and offset==0:
                    packet=packet[:-1]+bytes([packet[-1]^1])
                if offset==0:self.dll.radio_write(packet,len(packet))
            self.dll.radio_write(packet,len(packet))
            return
        assert response
        if packet[2:]==b'ICM1':
            self.id=packet[0]
            self.dll.radio_start(self.id)
            one=ec.generate_private_key(ec.SECP256R1())
            x=one.exchange(ec.ECDH(),self.key.public_key())
            channel=hashlib.sha256(b'\2'+x+public(self.key)+public(one)).digest()
            self.aes=AESGCM(hmac.digest(channel,b'InkCard/Music/1','sha256'))
            self.hello=b'ICM1'+public(one)
            return
        assert self.id==packet[0] and packet[1]*18==len(self.command)
        self.command.extend(packet[2:])
        if len(self.command)==208:
            plain=self.aes.decrypt(b'C'+bytes(11),bytes(self.command),None)
            assert plain[0]==ord('U')
            self.thread=threading.Thread(target=self.run,args=(plain,),daemon=True)
            self.thread.start()

    async def read_gatt_char(self,handle,use_cached):
        assert not use_cached
        if self.hello:
            part=bytes([self.id,(69-len(self.hello))//18])+self.hello[:18]
            self.hello=self.hello[18:]
            return part
        if self.thread and self.early_poll:
            self.early_poll=False
            return bytes([0,85,self.id,1,0,0,0,0])
        buf=c.create_string_buffer(20)
        n=self.dll.radio_read(buf)
        return buf.raw[:n]

    def run(self,plain):
        @bridge
        def io(what,nonce,n,src,dst):
            try:
                if what==5:time.sleep(.0002)
                elif what==2:c.memmove(dst,hashlib.sha256(c.string_at(src,n)).digest(),32)
                elif what==3:c.memmove(dst,self.aes.decrypt(c.string_at(nonce,12),c.string_at(src,n+16),None),n)
                elif what==4:c.memmove(dst,self.aes.encrypt(c.string_at(nonce,12),c.string_at(src,n),None),n+16)
                else:raise ValueError(what)
                return 0
            except bt.InvalidTag:
                if self.mode!='corrupt':self.errors.append('unexpected invalid tag')
                return -1
            except BaseException as exc:
                self.errors.append(exc)
                return -1
        self.reboots.append(self.dll.simulate(plain,io,3,payload,len(payload)))

async def radio_test(dll,mode):
    dev=Radio(dll,mode)
    link=bt.Transport(dev,dev)
    try:
        info=await link.update(dev.key,1 if mode=='dry' else 2,v+1,payload)
        assert mode in ('dry','apply') and info['bytes']==len(payload)
    except pc.Problem as exc:
        if mode=='disconnect':assert '勿重复' in str(exc)
        elif mode=='drop_data':assert '未发送安装确认' in str(exc) and f'{3*bt.BLOCK}/' in str(exc)
        elif mode=='corrupt':assert '校验未通过' in str(exc)
        else:raise
    finally:
        if dev.thread:dev.thread.join(8)
    assert dev.reboots==[int(mode=='apply')] and not dev.errors,(dev.reboots,dev.errors)
    assert dev.dropped and link.retries>=1 and not dev.early_poll
    print('PASS Bluetooth simulation',mode,len(payload),'bytes, dropped packet recovered, reboots',sum(dev.reboots))

with tempfile.TemporaryDirectory() as tmp:
    dll=build(Path(tmp))
    try:
        test(dll,0,0)
        test(dll,1,v)
        test(dll,2,v,refusal='目标不符')
        test(dll,2,v+1,allow=0,refusal='空闲')
        test(dll,2,v+1,cut=True,refusal='中断')
        test(dll,2,v+1)
        for mode in ["corrupt","drop_data","disconnect","dry","apply"]:asyncio.run(radio_test(dll,mode))
        print('PASS host only: status, full RAM transfer, reject equal, busy refusal, interrupted final ack, byte-identical simulated commit and reboot',len(payload))
    finally:
        if os.name=='nt':
            import _ctypes
            _ctypes.FreeLibrary(dll._handle)
