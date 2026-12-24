# /// script
# requires-python = ">=3.11"
# dependencies = ["cryptography>=42", "pyserial==3.5"]
# ///
"""Local-only InkCard jukebox. No account, cookies, proxy endpoint or music library."""
import argparse
import collections
import hashlib
import hmac
import ipaddress
import json
from pathlib import Path
import re
import serial
from serial.tools.list_ports import comports
import socket
import struct
import subprocess
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlencode, urlsplit, urlunsplit

from cryptography.exceptions import InvalidTag
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from pair_music import DATA, public, load_identity

HERE=Path(__file__).resolve().parent
DEVICE=DATA/"address"
LIMIT=6*1024*1024
control_lock=threading.Lock()
provider_lock=threading.Lock()
catalog=collections.OrderedDict()
seen={}
stamps={}
phase_names=("空闲","正在缓冲","正在播放","播放完成","内存不足","已停止","音源加载失败","格式不支持","正在检测 MIC1","麦克风启动失败")

class Failure(Exception):
    pass

def private_ip(raw):
    try:
        addr=ipaddress.IPv4Address(raw.strip())
    except ValueError:
        raise Failure("请填写卡片设备状态页上的点歌地址。")
    if not any(addr in ipaddress.ip_network(net) for net in
               ("10.0.0.0/8","172.16.0.0/12","192.168.0.0/16")):
        raise Failure("仅支持局域网内的卡片地址。")
    return str(addr)

def address():
    if not DEVICE.exists():
        return ""
    return private_ip(DEVICE.read_text(encoding='ascii'))

def read_exact(s,count):
    result=bytearray()
    while len(result)<count:
        b=s.recv(count-len(result))
        if not b:
            raise Failure("卡片中断连接，请检查是否使用配套的点歌固件。")
        result+=b
    return bytes(result)

def pack_text(text,limit):
    return text.encode()[:limit-1].decode("utf-8","ignore").encode().ljust(limit,b"\0")

def read_text(b):
    return b.split(b"\0",1)[0].decode("utf8","replace")

USB_ID=DATA/"usb"
def adapter():
    if not USB_ID.exists():return None
    ident=USB_ID.read_text(encoding="ascii").strip()
    ports=[p.device for p in comports() if p.vid==0x1a86 and p.pid==0x55d3 and
           ident and p.serial_number==ident]
    return ports[0] if len(ports)==1 else None

def seal(key,ack,raw):
    if ack[:4]!=b"ICM1":raise Failure("该地址未运行 InkCard 点歌服务。")
    point=ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),ack[4:])
    shared=key.exchange(ec.ECDH(),point)
    k=hashlib.sha256(b"\2"+shared+public(key)+ack[4:]).digest()
    aes=AESGCM(hmac.digest(k,b"InkCard/Music/1","sha256"))
    return aes,aes.encrypt(b"C"+bytes(11),bytes(raw),None)

def usb_read(p,kind,size,timeout=4):
    end=time.monotonic()+timeout
    chunks={}
    pat=re.compile(rb'IK'+kind+rb'([0-6])=([0-9a-f]+)')
    pending=b''
    while time.monotonic()<end:
        # read_until can return just part of a CLI line at any timeout.
        # Keep its suffix across reads, including empty reads, without
        # extending the reply deadline or resending an operation.
        part=p.read_until(b'\n',size=512)
        if not part:continue
        pending=(pending+part)[-1024:]
        if not pending.endswith(b'\n'):continue
        line,pending=pending,b''
        for i,data in pat.findall(line):
            idx=int(i)
            if len(data)==min(size-32*idx,32)*2:
                piece=bytes.fromhex(data.decode('ascii'))
                if idx in chunks and piece!=chunks[idx]:
                    raise Failure("串口返回冲突分片。")
                chunks[idx]=piece
        if sum(map(len,chunks.values()))==size:
            return b''.join(chunks[i] for i in sorted(chunks))
    raise Failure("卡片未完整应答，请检查 USB 连接并刷新状态。")

def usb_exchange(p,key,raw):
    """Use an already-open exclusive stream. The owner can retain numeric
    telemetry observed during reply reads. Never reset the caller's port."""
    # A missing CLI line during the hello leaves the AP waiting up to
    # 4.8 s. No payload has been sent yet. Allow that session to expire
    # before requesting a fresh one. Never retry a command here.
    for attempt in range(2):
        p.write(b"\r\n")
        time.sleep(.045)
        p.write(b"ap_cmd inkmu.h\r\n")
        p.flush()
        try:
            hello=usb_read(p,b'H',69,6)
            break
        except Failure:
            if attempt:raise
    aes,enc=seal(key,hello,raw)
    for i in range(0,len(enc),32):
        line="ap_cmd inkmu.%d%s\r\n"%(i//32,enc[i:i+32].hex())
        p.write(line.encode('ascii'))
        p.flush()
        time.sleep(.046)
    slow=raw[:1]==b'D' and (raw[1] in (6,7) or raw[1]==1 and raw[2] in (15,19,20))
    return aes.decrypt(b"S"+bytes(11),usb_read(p,b'R',208,96 if slow else 6),None)

def usb_command(port,key,raw):
    p=serial.Serial(port=None,baudrate=115200,timeout=.15,write_timeout=1)
    p.port=port
    p.dtr=p.rts=False
    try:
        with p:
            p.reset_input_buffer()
            return usb_exchange(p,key,raw)
    except serial.SerialException:
        raise Failure("无法使用卡片 USB 接口，请关闭占用它的串口工具后重试。")

def command(op="Q",song=None,volume=46,target=None):
    raw=bytearray(192)
    raw[0]=ord(op)
    raw[1]=max(0,min(80,int(volume)))
    if song:
        raw[4:16]=song["id"].encode("ascii").ljust(12,b"\0")
        raw[16:20]=struct.pack("!I",song["length"])
        raw[20:52]=song["digest"]
        raw[52:152]=pack_text(song["name"],100)
        raw[152:192]=pack_text(song["artist"],40)
    addr=target or address()
    port=adapter() if not target else None
    if not port and not addr:raise Failure("请接上已绑定的 USB 线或填写卡片的点歌地址。")
    if scope.running:raise Failure("正在检测 MIC1，请先在频谱页停止检测。")
    if not control_lock.acquire(timeout=4):
        raise Failure("正在等待卡片响应，请稍后再试。")
    try:
        try:
            key=load_identity()
        except (ValueError,OSError):
            raise Failure("这台电脑缺少与固件匹配的点歌密钥。")
        try:
            if port:
                rec=usb_command(port,key,raw)
            else:
                with socket.create_connection((addr,7259),timeout=2.8) as s:
                    s.settimeout(4)
                    s.sendall(b"ICM1")
                    aes,enc=seal(key,read_exact(s,69),raw)
                    s.sendall(enc)
                    rec=aes.decrypt(b"S"+bytes(11),read_exact(s,208),None)
        except (ValueError,InvalidTag):
            raise Failure("设备校验失败，请核对配套固件。")
        except OSError:
            raise Failure("未连上卡片，请确认同一局域网和点歌地址。")
    finally:
        control_lock.release()
    phase,code,vol=rec[:3]
    if code==1:raise Failure("卡片忙，请先停止当前音乐、语音或传感器测试。")
    if code==3:raise Failure("请先给卡片配置 Wi-Fi，联网后才能获取音乐。")
    if code or phase>=len(phase_names): raise Failure("卡片未接受指令。")
    received,length,ms=struct.unpack_from("!III",rec,4)
    sid=read_text(rec[16:28])
    return dict(transport="USB" if port else "Wi-Fi",online=bool(rec[3]),phase=phase,state=phase_names[phase],volume=vol,received=received,
                length=length,ms=ms,id=sid,name=read_text(rec[28:128]),
                artist=read_text(rec[128:168]),duration=catalog.get(sid,{}).get("duration",0),address=addr)

def curl(*args,limit=1048576):
    try:
        p=subprocess.run(["curl","-q","--proto","=https","-fsS","--max-filesize",str(limit),
                "--connect-timeout","5","--max-time","22",*args],capture_output=True,timeout=25,
                creationflags=getattr(subprocess,"CREATE_NO_WINDOW",0))
    except (OSError,subprocess.TimeoutExpired):
        raise Failure("无法访问网易云音乐，请检查网络和 curl。")
    if p.returncode==63 or len(p.stdout)>limit:
        raise Failure("曲目超过卡片单次 6 MiB 缓冲上限，请选一首短一些的歌。")
    if p.returncode:
        raise Failure("该公开音源当前不可用，请换一首歌。")
    return p.stdout

def clean(value,limit):
    return " ".join(str(value or "").split())[:limit]

def search(q):
    q=clean(q,64)
    if not q:raise Failure("输入歌名或歌手。")
    with provider_lock:
        now=time.monotonic()
        cached=seen.get(q)
        if cached and now-cached[0]<180 and all(x['id'] in catalog for x in cached[1]):
            return cached[1]
        url="https://music.163.com/api/search/get?"+urlencode(dict(s=q,type=1,offset=0,limit=16))
        try:
            data=json.loads(curl(url))
            if data.get("code")!=200:raise Failure("网易云暂未接受本次搜索，请稍后重试。")
            rows=(data.get("result") or {}).get("songs") or []
        except (ValueError,AttributeError):
            raise Failure("搜索服务暂不可用。")
        songs=[]
        for item in rows[:16]:
            sid=str(item.get("id",""))
            if not re.fullmatch("[1-9][0-9]{0,11}",sid):continue
            artist=" / ".join(clean(x.get("name"),64) for x in item.get("artists",[]))
            entry=dict(id=sid,name=clean(item.get("name"),120),artist=artist or "未知歌手",
                       album=clean((item.get("album") or {}).get("name"),100),
                       duration=int(item.get("duration") or 0),locked=item.get("fee") in (1,4))
            if not entry['name']:continue
            catalog[sid]=entry
            catalog.move_to_end(sid)
            songs.append(entry)
        while len(catalog)>400:catalog.popitem(last=False)
        if len(seen)>40:seen.clear()
        seen[q]=(now,songs)
        return songs

def prepare(sid):
    with provider_lock:
        if sid not in catalog:raise Failure("请重新搜索后选择歌曲。")
        song=catalog[sid]
        if song['locked']:raise Failure("这首歌需要授权，暂不支持推送。")
        if sid in stamps and time.monotonic()-stamps[sid][0]<600:
            return {**song,**stamps[sid][1]}
        head=curl("-D","-","-o","NUL" if __import__("os").name=="nt" else "/dev/null",
                  "https://music.163.com/song/media/outer/url?id="+sid+".mp3")
        m=re.search(rb"(?im)^location:\s*([^\r\n]+)",head)
        if not m:raise Failure("该曲目没有可用的公开播放链接。")
        part=urlsplit(m.group(1).decode("ascii").strip())
        if part.scheme not in ("http","https") or not re.fullmatch(r"[a-z0-9-]+\.music\.126\.net",part.netloc):
            raise Failure("公开链接不在支持的音乐域名内。")
        audio=curl(urlunsplit(part._replace(scheme="https")),limit=LIMIT)
        if len(audio)<4096 or not (audio.startswith(b'ID3') or (audio[0]==255 and audio[1]&224==224)):
            raise Failure("音源未提供可播放的 MP3。")
        stamp={"length":len(audio),"digest":hashlib.sha256(audio).digest()}
        del audio
        if len(stamps)>64:stamps.clear()
        stamps[sid]=(time.monotonic(),stamp)
        return {**song,**stamp}

class Scope:
    """One explicitly started USB session. Only encrypted FFT results cross USB."""
    pattern=re.compile(rb'IKF(\d{1,6})\.([0-4])=([0-9a-f]{64})')
    def __init__(self):
        self.lock=threading.Lock()
        self.frames=collections.deque(maxlen=18)
        self.running=False
        self.reason=""
        self.stop=threading.Event()
        self.ident=0
        self.received=0
        self.ping=0
    def action(self,action,d):
        with self.lock:
            if action=="start":
                if self.running:raise Failure("已在检测，请先停止或关闭其他检测页。")
                if not adapter():raise Failure("请接上已绑定的 USB 数据线。")
                mode=d.get('mode',0)
                if type(mode)!=int or mode not in range(5):raise Failure("未知采集模式。")
                self.mode=mode
                self.frames.clear()
                self.received=0
                self.reason=""
                self.stop.clear()
                self.running=True
                self.ping=time.monotonic()
                self.ident+=1
                threading.Thread(target=self.run,daemon=True).start()
            elif d.get("sid")!=self.ident:
                raise Failure("本次检测已结束。")
            elif action=="stop":
                self.stop.set()
            elif action=="data":
                self.ping=time.monotonic()
            else:raise Failure("请求无效。")
            return dict(sid=self.ident,running=self.running,reason=self.reason,count=self.received,
                        frames=[f for f in self.frames if f["seq"]>int(d.get("last",0))])
    @staticmethod
    def decode(aes,seq,wire,mode=0):
        raw=aes.decrypt(b"F"+bytes(7)+struct.pack("!I",seq),wire,None)
        rms,peak,k,clip,dc,top,ms=struct.unpack_from("!hhHHhhI",raw)
        frame=dict(seq=seq,rms=rms/100,peak=peak/100,hz=k*31.25,clip=clip,
                   mode=mode,ms=ms,bands=list(raw[16:]))
        if mode==2:frame.update(dc=dc,top=top/100)
        else:frame.update(otherRms=dc/100,other=[-raw[10],-raw[11]])
        return frame
    def capture(self,p):
        p.reset_input_buffer()
        p.write(b"\r\n")
        time.sleep(.045)
        p.write(b"ap_cmd inkmu.h\r\n")
        aes,enc=seal(load_identity(),usb_read(p,b'H',69),b"M"+bytes([self.mode])+bytes(190))
        for i in range(0,len(enc),32):
            p.write(("ap_cmd inkmu.%d%s\r\n"%(i//32,enc[i:i+32].hex())).encode("ascii"))
            p.flush()
            time.sleep(.046)
        rec=aes.decrypt(b"S"+bytes(11),usb_read(p,b'R',208),None)
        if rec[1]==1:raise Failure("卡片忙，请先停止音乐或退出语音、配网和传感器测试。")
        if rec[1] or rec[0]!=8 or rec[168]!=0x16 or rec[169]!=self.mode:
            raise Failure("请确认卡片已安装支持 USB 频谱的显示版固件。")
        parts={}
        last=sent=time.monotonic()
        while not self.stop.is_set():
            now=time.monotonic()
            if now-self.ping>3.5:return "网页已断开，检测结束。"
            if now-last>3.2:raise Failure("没有收到完整频谱，请检查板子和 USB 连接。")
            if now-sent>=1:
                p.write(b"ap_cmd inkmu.k\r\n")
                sent=now
            line=p.read_until(b'\n',size=512)
            if b'IKEND ' in line:
                return "卡片已停止检测。" if self.received else "麦克风未启动，请检查卡片。"
            for seq,idx,data in self.pattern.findall(line):
                n=int(seq)
                if len(parts)>6:parts.pop(min(parts))
                chunk=parts.setdefault(n,{})
                chunk[int(idx)]=bytes.fromhex(data.decode('ascii'))
                if len(chunk)==5:
                    del parts[n]
                    try:frame=self.decode(aes,n,b''.join(chunk[k] for k in range(5)),self.mode)
                    except InvalidTag:continue
                    last=time.monotonic()
                    with self.lock:
                        if not self.frames or n>self.frames[-1]["seq"]:
                            self.frames.append(frame)
                            self.received+=1
        return "检测已停止。"
    def run(self):
        reason="USB 连接中断，请检查卡片后重试。"
        try:
            with control_lock:
                port=adapter()
                if not port:raise Failure("未检测到卡片的 USB 接口。")
                p=serial.Serial(port=None,baudrate=115200,timeout=.1,write_timeout=1)
                p.port=port
                p.dtr=p.rts=False
                with p:
                    try:reason=self.capture(p)
                    finally:
                        p.write(b"ap_cmd inkmu.x\r\n")
                        p.flush()
                        time.sleep(.15)
        except Failure as e:reason=str(e)
        except (ValueError,InvalidTag):reason="设备校验失败，请检查配套的控制密钥。"
        except OSError:pass
        finally:
            with self.lock:
                self.running=False
                self.reason=reason
                self.frames.clear()
scope=Scope()

class LocalServer(ThreadingHTTPServer):
    # Windows allows two SO_REUSEADDR listeners on the same endpoint.
    allow_reuse_address=not hasattr(socket,"SO_EXCLUSIVEADDRUSE")
    def server_bind(self):
        if hasattr(socket,"SO_EXCLUSIVEADDRUSE"):
            self.socket.setsockopt(socket.SOL_SOCKET,socket.SO_EXCLUSIVEADDRUSE,1)
        super().server_bind()

class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def send_bytes(self,body,mime="application/json; charset=utf-8",status=200):
        self.send_response(status)
        for k,v in (("Content-Type",mime),("Content-Length",str(len(body))),("Cache-Control","no-store"),
                    ("X-Content-Type-Options","nosniff"),("Referrer-Policy","no-referrer"),
                    ("Content-Security-Policy","default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; img-src data:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'")):
            self.send_header(k,v)
        self.end_headers()
        try:self.wfile.write(body)
        except OSError:pass
    def local(self):
        return self.headers.get("Host","") in self.server.allowed
    def do_GET(self):
        files={"/mic":"spectrum.html","/":"music.html","/music":"music.html","/companion.html":"companion.html","/nfc.html":"nfc.html"}
        if not self.local() or self.path not in files:
            return self.send_bytes(b"{}",status=404)
        self.send_bytes((HERE/files[self.path]).read_bytes(),"text/html; charset=utf-8")
    def do_POST(self):
        if not self.local() or self.headers.get("Origin")!="http://"+self.headers["Host"] or self.headers.get("X-InkCard")!="1":
            return self.send_bytes(b"{}",status=403)
        try:
            n=int(self.headers["Content-Length"])
            if n<2 or n>2048:raise Failure("请求无效")
            d=json.loads(self.rfile.read(n))
            if not isinstance(d,dict):raise Failure("请求无效")
            if self.path in ("/api/mic/start","/api/mic/data","/api/mic/stop"):
                data=scope.action(self.path.split("/")[-1],d)
            elif self.path=="/api/search":
                data={"songs":search(d["q"])}
            elif self.path=="/api/play":
                song=prepare(str(d["id"]))
                data=command("P",song,d["volume"])
            elif self.path=="/api/stop":data=command("S")
            elif self.path=="/api/volume":data=command("V",volume=d["volume"])
            elif self.path=="/api/status":data=command()
            elif self.path=="/api/address":
                addr=private_ip(d["address"])
                data=command(target=addr)
                DEVICE.write_text(addr,encoding="ascii")
            else:return self.send_bytes(b"{}",status=404)
        except Failure as e:
            data={"error":str(e)}
        except (TypeError,KeyError,ValueError,OSError):
            data={"error":"请求失败，请稍后重试。"}
        self.send_bytes(json.dumps(data,ensure_ascii=False).encode())

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--port",type=int,default=8952)
    p.add_argument("--open",action="store_true")
    p.add_argument("--mic",action="store_true")
    p.add_argument("--bind-usb",metavar="COM")
    args=p.parse_args()
    landing="/mic" if args.mic else "/"
    if args.bind_usb:
        eligible=[port for port in comports() if (port.vid,port.pid)==(0x1a86,0x55d3)
                  and port.serial_number and port.device==args.bind_usb]
        if len(eligible)!=1:p.error("未找到指定的 CH343P 卡片串口。")
        DATA.mkdir(exist_ok=True,mode=0o700)
        USB_ID.write_text(eligible[0].serial_number,encoding="ascii")
        print("已绑定 USB 串口")
        raise SystemExit
    try:
        server=LocalServer(("127.0.0.1",args.port),Handler)
    except OSError:
        if not args.open:raise
        import http.client
        import webbrowser
        existing=http.client.HTTPConnection("127.0.0.1",args.port,timeout=2)
        try:
            existing.request("GET","/")
            res=existing.getresponse()
            if res.status==200 and "<title>InkCard · 点歌台</title>".encode() in res.read(2048):
                webbrowser.open("http://127.0.0.1:%d%s"%(args.port,landing))
                raise SystemExit
        finally:
            existing.close()
        p.error("该端口已被其他服务占用，请关闭它或使用 --port 选择新端口。")
    with server as srv:
        port=srv.server_port
        srv.allowed={"127.0.0.1:"+str(port),"localhost:"+str(port)}
        url="http://127.0.0.1:%d%s"%(port,landing)
        print("InkCard",url,flush=True)
        if args.open:
            import webbrowser
            webbrowser.open(url)
        try:srv.serve_forever()
        except KeyboardInterrupt:pass
