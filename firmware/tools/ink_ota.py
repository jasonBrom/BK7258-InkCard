"""InkCard local OTA, using the existing paired PC. Defaults to a RAM-only test."""
from pathlib import Path
import argparse, struct, socket, hashlib, json, time, zlib, sys
from cryptography.exceptions import InvalidTag
from jukebox import address, private_ip, seal, read_exact, load_identity, Failure
ROOT=Path(__file__).resolve().parents[1]
TARGET='INK-BK7258-462000-RBL1'
CAP=3400*1024
BLOCK=4096
class Problem(Exception): pass
def need(ok,why):
    if not ok:raise Problem(why)
def version(n):return '.'.join(str(x) for x in (n>>16,n>>8&255,n&255))
def check_rbl(d):
    need(96<len(d)<=CAP and d[:6]==b'RBL\0\2\1' and d[12:16]==b'app\0','需要本项目的 SDK app_pack.rbl 文件')
    body,_,raw,n,head=struct.unpack_from('<5I',d,76)
    need(len(d)==96+n and 1280*1024<raw<=4160*1024 and zlib.crc32(d[:92])==head and zlib.crc32(d[96:])==body,'升级包大小或 CRC 校验失败')
def load_bundle(p):
    meta=json.loads(p.read_text('utf8'))
    need(meta['target']==TARGET and meta['file']=='app_pack.rbl','不匹配的模组或分区')
    image=(p.parent/meta['file']).read_bytes()
    check_rbl(image)
    need(meta['bytes']==len(image) and hashlib.sha256(image).hexdigest()==meta['sha256'],'文件与构建清单不一致')
    v=meta['version']
    need(type(v)==int and v>>16==4,'版本格式错误')
    return v,image
def manifest(op,v,image):
    need(op in (0,1,2) and bool(op)==bool(image),'检查升级操作和包长度')
    if op:
        check_rbl(image)
        need(v>>16==4,'版本格式错误')
    raw=bytearray(192)
    struct.pack_into('!BBxxII',raw,0,ord('U'),op,len(image),v)
    raw[12:34]=TARGET.encode('ascii')
    digest=hashlib.sha256(image).digest()
    raw[40:72]=digest
    return raw,digest
def result(reply,stage,size):
    need(len(reply)==32,'应答长度不匹配')
    need(reply[:5]==b'IKU1'+bytes([stage]),'响应不匹配')
    err=reply[5]
    if err:raise Problem({1:'目标不符或不是更高版本',2:'请接外部供电并检查分区',3:'请停在空气主页，等设备空闲',4:'内存不足',5:'传输中断',6:'板端校验未通过',7:'确认失败',8:'OTA 暂存写入或回读失败'}.get(err,'固件拒绝请求'))
    ver,amount,cap,up=struct.unpack_from('!IIII',reply,8)
    need(cap==CAP and reply[7] and amount==size,'分区或包长度不匹配')
    return dict(version=ver,external=bool(reply[6]),uptime=up,bytes=amount)
def request(host,op=0,v=0,image=b''):
    raw,digest=manifest(op,v,image)
    key=load_identity()
    try:
        connection=socket.create_connection((private_ip(host),7259),timeout=6)
    except (TimeoutError,ConnectionRefusedError,OSError) as e:
        raise Problem('未连上卡片，尚未传包。请核对设备状态页的 IP，确认电脑和卡片处于可互访的局域网，检查访客网络或客户端隔离。') from e
    with connection as sock:
        sock.settimeout(20)
        sock.sendall(b'ICM1')
        aes,packet=seal(key,read_exact(sock,69),raw)
        def receive(stage):
            reply=aes.decrypt(bytes((82,stage))+bytes(10),read_exact(sock,48),None)
            return result(reply,stage,len(image))
        sock.sendall(packet)
        status=receive(0)
        if not op:return status
        if op==2:need(status['external'] and v>status['version'],'安装需要外部供电，且候选版本须更高')
        tick=0
        for at in range(0,len(image),BLOCK):
            part=image[at:at+BLOCK]
            sock.sendall(aes.encrypt(b'D'+bytes(7)+struct.pack('!I',at),part,None))
            done=(at+len(part))*4//len(image)
            if done>tick:
                tick=done
                print('已发送 %d%%'%(tick*25),flush=True)
        status=receive(1)
        if op==1:return status
        sock.settimeout(240)
        try:
            sock.sendall(aes.encrypt(b'A'+bytes(11),digest,None))
            return receive(2)
        except (OSError,InvalidTag,Failure) as e:
            raise Problem('安装确认后连接中断，写入状态未知。请保持供电并查询版本，勿重复提交。') from e
def main():
    ap=argparse.ArgumentParser(description='山岚局域网升级调试。默认只试传到 RAM，不写 Flash。')
    ap.add_argument('--host',help='卡片状态页的局域网 IP')
    ap.add_argument('--bundle',type=Path,default=ROOT/'bin/display/ota.json')
    g=ap.add_mutually_exclusive_group()
    g.add_argument('--status',action='store_true')
    g.add_argument('--install',metavar='版本号',help='明确指定待安装的新版本，例如 4.0.1。要求稳定外部供电。')
    args=ap.parse_args()
    host=args.host or address()
    need(host,'请用 --host 指定卡片局域网地址')
    s=request(host)
    print('卡片在线，版本',version(s['version']),'外部供电' if s['external'] else '电池供电','已运行',s['uptime']//1000,'秒',flush=True)
    if args.status:return
    v,img=load_bundle(args.bundle)
    if args.install:
        need(args.install==version(v) and s['external'] and v>s['version'],'目标版本不匹配、未接外部供电或版本未提高')
        print('即将安装',version(v),'请保持供电，等待启动验证',flush=True)
    start=time.monotonic()
    request(host,2 if args.install else 1,v,img)
    print('传输与板端校验通过',len(img),'字节，耗时 %.1f 秒'%(time.monotonic()-start),flush=True)
    if not args.install:
        print('仅 RAM 试传，未写 Flash，未重启')
        return
    print('暂存区已回读，等待卡片返回新版状态，请勿断电',flush=True)
    end=time.monotonic()+200
    while time.monotonic()<end:
        time.sleep(4)
        try:r=request(host)
        except (OSError,InvalidTag,Problem,Failure):continue
        if r['version']==v:
            print('新版本启动验证通过',version(v));return
    raise Problem('未能验证启动。保持供电，检查卡片屏幕、IP 和 USB 日志，勿重复提交')
if __name__=='__main__':
    try: main()
    except (Failure,Problem,OSError,ValueError,KeyError,TypeError,InvalidTag) as e:
        print('未完成。',str(e) or '配对验证失败，请确认卡片版本和已绑定电脑',file=sys.stderr);sys.exit(1)
