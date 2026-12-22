"""Generate a Chinese badge image for the PCB1 firmware. Requires Pillow and Node.js.
By default use the card display renderer. --font opts into a custom legacy layout.
Usage: python make_badge.py profile.json --output SD_CARD_FOLDER [--font FONT]
The BKG1 header stores width/height and IEEE CRC32, all little-endian.
"""
from pathlib import Path
import argparse,json,struct,zlib,subprocess
from PIL import Image,ImageDraw,ImageFont

def make(profile,output,font_path=None):
    if font_path:
        return custom(profile,output,font_path)
    # No font installation. Node runs the same host-only WebAssembly as
    # the offline preview. Pillow only encodes the returned packed pixels.
    input_data=json.dumps(profile,ensure_ascii=False).encode()
    try:
        p=subprocess.run(['node',str(Path(__file__).with_name('badge_render.cjs'))],
                         input=input_data,capture_output=True,timeout=30)
    except FileNotFoundError:
        raise SystemExit('请安装 Node.js，或在离线样机「我的相框」中制作工牌。')
    if p.returncode:
        raise SystemExit(p.stderr.decode('utf-8','replace').strip())
    payload=p.stdout
    data=payload[12:]
    if len(data)!=48000 or payload[:12]!=struct.pack('<4sHHI',b'BKG1',480,800,zlib.crc32(data)):
        raise ValueError('工牌校验失败。')
    im=Image.frombytes('1',(480,800),data)
    output=Path(output)
    output.mkdir(parents=True,exist_ok=True)
    output.joinpath('BADGE.BIN').write_bytes(payload)
    im.save(output/'badge_preview.png')
    return {'bytes':len(payload),'crc32':f'{zlib.crc32(data):08x}','width':480,'height':800,'font':'MiSans'}

def custom(profile,output,font_path):
    if not Path(font_path).is_file():raise SystemExit('字体文件不存在。')
    im=Image.new('1',(480,800),1);d=ImageDraw.Draw(im)
    def text(s,y,size,center=True):
        s=str(s)
        while size>12:
            f=ImageFont.truetype(font_path,size)
            b=d.textbbox((0,0),s,font=f)
            if b[2]-b[0]<=416:break
            size-=1
        if b[2]-b[0]>416:raise ValueError('Text is too long: '+s)
        x=(480-(b[2]-b[0]))//2-b[0] if center else 32-b[0]
        d.text((x,y-b[1]),s,font=f,fill=0)
    d.rounded_rectangle((20,20,459,779),radius=18,outline=0,width=3)
    text(profile.get('organization','示例科技'),52,31)
    d.line((44,110,436,110),fill=0,width=2)
    text('员工工牌',142,24)
    text(profile['name'],225,78)
    text(profile['department'],350,32)
    text(profile.get('title',''),402,26)
    text('工号  '+str(profile['employee_id']),485,29)
    d.line((80,565,400,565),fill=0,width=2)
    text('NFC',602,30)
    text(profile.get('footer','演示工牌'),680,22)
    output=Path(output);output.mkdir(parents=True,exist_ok=True)
    data=im.tobytes();assert len(data)==48000
    payload=struct.pack('<4sHHI',b'BKG1',480,800,zlib.crc32(data))+data
    output.joinpath('BADGE.BIN').write_bytes(payload)
    im.save(output/'badge_preview.png')
    return {'bytes':len(payload),'crc32':f'{zlib.crc32(data):08x}','width':480,'height':800}

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('profile');p.add_argument('--output',default='badge-out');p.add_argument('--font',help='选用旧布局及自有字体文件')
    p.add_argument('--replace',action='store_true',help='允许覆盖指定目录内的工牌及预览图')
    a=p.parse_args()
    if not a.replace and any((Path(a.output)/name).exists() for name in ('BADGE.BIN','badge_preview.png')):
        p.error('工牌文件已存在。请先备份，然后更换输出目录或添加 --replace。')
    print(json.dumps(make(json.loads(Path(a.profile).read_text(encoding='utf-8')),a.output,a.font),ensure_ascii=False))
