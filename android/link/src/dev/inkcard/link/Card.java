package dev.inkcard.link;

import java.io.*;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.Locale;
import java.util.zip.CRC32;

/** Management records shared with firmware/project/ap/control*. All I/O is
 * serialized by the caller, including the complete lifetime of a TF transfer. */
final class Card {
    static final int PROJECT=21, WINDOW=256*1024, MAX_ORIGINAL=512*1024*1024;
    static final int PHOTO=1, BOOK=2, COVER=3, GAME=4, NFC=5, MODEL=6, AIR=7, CLIMATE=8;
    static final int[] LIMIT={0,Halftone.PACKED,2*1024*1024,19420,256,48,2141,4*1024*1024,4*1024*1024,0,
        4194304,4194304,4194304,4194304,4194304,4194304,4194304,4194304,4194304,4194304};
    static final String[] EXT={"EPUB","MOBI","AZW3","AZW","HTML","FB2","DOCX","MD","TXT","PDB"};
    static boolean original(int type){return type>=10&&type<10+EXT.length;}
    static int format(String name)throws IOException{
        int dot=name.lastIndexOf('.');
        String ext=dot>=0?name.substring(dot+1).toUpperCase(Locale.ROOT):"";
        if("PRC".equals(ext))return 11;
        if("HTM".equals(ext)||"XHTML".equals(ext))return 14;
        if("MARKDOWN".equals(ext))return 17;
        for(int i=0;i<EXT.length;i++)if(EXT[i].equals(ext))return 10+i;
        throw new IOException("请选择 EPUB、MOBI、AZW3 等支持的原书文件");
    }
    static final String[] PAGES={"空气质量","我的相框","小智助手","电子书","气体识别","设备信息","游戏","控制中心"};
    static final String[] ERR={"","卡片正忙，请结束当前操作后重试","参数与固件不匹配","未检测到 TF 卡","未找到文件",
        "内容、长度或 CRC 未通过校验","TF 卡读写失败，请检查卡片连接和文件系统","文件或会话已改变，请重新读取","请接入 USB 供电",
        "请在卡片上确认，或先将小智切换到按键模式","卡片暂存空间不足","参数越界","设备操作超时，请先核对结果",
        "配对已满。请在卡片「连接设备」中忘记所有配对设备后重试","当前固件不支持此操作","文件已存在或其他客户端正在传输"};
    interface Link extends AutoCloseable {
        byte[] exchange(byte[] request) throws Exception;
        void close();
    }
    interface Progress { void tick(int done,int total) throws Exception; }
    final Link link;
    Card(Link link){this.link=link;}
    static void require(boolean ok,String reason)throws IOException{if(!ok)throw new IOException(reason);}
    static byte[] utf(String s){return s.getBytes(StandardCharsets.UTF_8);}
    static String string(byte[] a,int start,int count){
        int end=start;while(end<start+count&&a[end]!=0)end++;
        return new String(a,start,end-start,StandardCharsets.UTF_8);
    }
    static String strict(byte[] a,int start,int count)throws IOException {
        return StandardCharsets.UTF_8.newDecoder().decode(ByteBuffer.wrap(a,start,count)).toString();
    }
    static void copy(byte[] dest,int at,byte[] src){System.arraycopy(src,0,dest,at,src.length);}
    static int u(byte[] a,int i){return a[i]&255;}
    static int word(byte[] a,int i){return u(a,i)|(u(a,i+1)<<8);}
    static int get(byte[] a,int i){return word(a,i)|(word(a,i+2)<<16);}
    static long unsigned(int n){return n&0xffffffffL;}
    static void put(byte[] a,int i,int n){for(int j=0;j<4;j++)a[i+j]=(byte)(n>>>(j*8));}
    static void be(byte[] a,int i,int n){put(a,i,Integer.reverseBytes(n));}
    static int big(byte[] a,int i){return Integer.reverseBytes(get(a,i));}
    static int crc(byte[] a,int i,int n){CRC32 c=new CRC32();c.update(a,i,n);return(int)c.getValue();}
    static int crc(byte[] a){return crc(a,0,a.length);}
    static String ver(int code){return (code>>>16)+"."+(code>>>8&255)+"."+(code&255);}
    static String fmt(String format,Object...values){return String.format(Locale.ROOT,format,values);}
    static byte[] packet(int op,int type,int index){
        byte[] d=new byte[192];d[0]='D';d[1]=(byte)op;d[2]=(byte)type;d[3]=(byte)index;return d;
    }
    static void checkError(int code,String[] messages)throws IOException{
        if(code!=0)throw new IOException(code<messages.length?messages[code]:"设备操作失败（"+code+"）");
    }
    static long duration(byte[] data,int offset)throws IOException{
        long high=unsigned(get(data,offset+4));
        require(high<0x200000L,"统计时长超出范围");
        return (high<<32)+unsigned(get(data,offset));
    }
    static String elapsed(long millis){
        return millis<60000 ? fmt("%.1f 秒",millis/1000.0) : fmt("%d 分 %02d 秒",millis/60000,millis/1000%60);
    }
    static String sampleTiming(byte[] d,int offset){
        long n=unsigned(get(d,offset));
        return n==0?"还没有定时采样":"采样 "+n+" 次，时序告警 "+unsigned(get(d,offset+4))+
            " 次\n最大延迟 "+unsigned(get(d,offset+8))+" ms";
    }
    static String batteryPeriod(byte[] d)throws IOException{
        require(d.length==192&&d[0]=='D'&&d[1]==0&&d[2]==17&&d[3]==1&&d[4]==1&&
            u(d,5)<3&&u(d,6)<2&&u(d,7)<2&&u(d,44)<5&&u(d,45)<2,"卡片未返回有效的休眠统计");
        // WAK1 spans every battery interval since boot, not just the last.
        boolean wake=d[132]=='W'&&d[133]=='A'&&d[134]=='K'&&d[135]=='1';
        String live=wake?"本次开机 · 所有电池时段\n"+sampleTiming(d,164)+
            "\n拨轮和中键 "+unsigned(get(d,176))+" 次\n\n含 USB 的开机总计\n"+sampleTiming(d,152)+
            "\n拨轮和中键 "+unsigned(get(d,140))+" 次\n按键中断 "+unsigned(get(d,136))+
            " 次，轮询捕获 "+unsigned(get(d,144))+" 次\nUSB 电平中断 "+unsigned(get(d,148))+" 次":
            "开机以来允许休眠的等待时间\n"+elapsed(duration(d,28));
        if(d[46]!=1)return live+"\n\n升级到 4.0.18 后可查看电池运行记录。";
        require(u(d,47)<3,"无法识别电池统计区间");
        if(d[47]==0)return live+"\n\n本次开机还没有持续的电池供电记录。";
        String[] labels={"常规刷新","节能刷新","环境稳定","跟随变化","低电量节能","其他页面","暂停监测"};
        long total=0;
        StringBuilder list=new StringBuilder();
        for(int i=0;i<labels.length;i++){
            long ms=duration(d,48+i*8);total+=ms;
            if(ms>0)list.append('\n').append(labels[i]).append("    ").append(elapsed(ms));
        }
        long wifi=duration(d,104),drive=duration(d,112),sleep=duration(d,120);
        require(total<(1L<<53)&&Math.max(wifi,Math.max(drive,sleep))<=total,"电池统计超过了记录时长");
        return (d[47]==1?"本次电池供电    ":"上次电池供电    ")+elapsed(total)+list+
            "\n\n墨水屏刷新    "+unsigned(get(d,128))+" 次，驱动 "+elapsed(drive)+
            "\n请求联网    "+elapsed(wifi)+(wake?"\n\n"+live:"\n允许休眠的等待    "+elapsed(sleep))+
            "\n\n按工作时间统计，未测量电流。重启清零。";
    }

    static final class ShortUsbFrame extends IOException {
        ShortUsbFrame(){super("USB 未响应，请打开「设置 → 连接设备」后重试");}
    }
    static boolean canReplay(byte[] q){
        return (q[0]=='D'&&(q[1]==0||q[1]==3||q[1]==5||q[1]==8||q[1]==12||q[1]==17||q[1]==18||q[1]==20))||
               (q[0]=='J'&&(q[1]==0||q[1]==3));
    }
    byte[] send(byte[] q)throws Exception {
        byte[] a;
        for(int attempt=0;;attempt++){
            try{a=link.exchange(q);break;}
            catch(ShortUsbFrame e){
                if(attempt>=2||!canReplay(q))throw e;
                Thread.sleep(attempt==0?350:1800);
            }
        }
        require(a.length==192&&a[0]==q[0]&&a[2]==q[1],"设备应答与请求不符");
        if(q[0]=='D')require(a[3]==1,"管理协议版本不匹配");
        if(q[0]=='J')require("INKJOB01".equals(string(a,176,8))&&a[184]==17,"采集协议版本不匹配");
        if(q[0]=='D' && q[1]==3 && a[1]==6 && a[88]=='T' && a[89]=='F' && a[90]==1)
            throw new IOException("卡槽已检测到 TF 卡，但卡片没有响应。请将设备完全断电后重新插卡，再读取目录。");
        checkError(u(a,1),q[0]=='J'?Capture.WHY:ERR);
        return a;
    }
    static final class Air {
        final byte[] raw;
        final int firmware,seq,flags,view,page,volts,voice,qnh;
        final String ip;
        final boolean power,charging,beacon,paused;
        Air(byte[] a)throws IOException {
            require(a!=null&&a.length==192&&get(a,4)>>>16==4&&u(a,64)<8,"请使用山岚 4.x 显示固件");
            raw=a;firmware=get(a,4);seq=get(a,8);flags=get(a,16);page=u(a,64);view=u(a,65);
            volts=get(a,24);ip=string(a,80,16);voice=u(a,69);beacon=a[68]!=0;qnh=get(a,72);
            power=(a[20]&1)!=0;charging=(a[20]&3)==3;paused=(flags&64)!=0;
        }
        boolean modernFiles(){return (flags&32768)!=0;}
        boolean withoutCard(){return modernFiles()&&(flags&65536)==0;}
        boolean canPrint(){return (raw[135]&1)!=0&&u(raw,133)<Halftone.STYLE.length&&u(raw,134)<Halftone.METHOD.length;}
        boolean canGray(){
            int b=u(raw,135),photo=b>>2&3,book=b>>4&3;
            boolean deep=firmware>=0x4001a&&(b&128)!=0&&(
                (photo==3&&book<3&&page==1&&view==2)||
                (book==3&&photo<3&&page==3&&(b&64)!=0));
            return canPrint()&&(b&2)!=0&&((photo<3&&book<3)||deep);
        }
        boolean can16(){return firmware>=0x4001a&&canGray();}
        boolean fast16(){return firmware>=0x4001b&&canGray();}
        boolean trialReady(){
            return can16()&&power&&frameGray()!=3&&bookGray()!=3&&((grayCover()&&(view==0||view==45))||
                (printPage()&&u(raw,76)>=2&&u(raw,76)<u(raw,77)));
        }
        boolean sameSubject(Air seen){
            return power&&can16()&&firmware==seen.firmware&&page==seen.page&&
                get(raw,124)==get(seen.raw,124)&&unsigned(get(raw,60))>=unsigned(get(seen.raw,60))&&
                (page==1?(view==seen.view||view==2)&&raw[76]==seen.raw[76]&&u(raw,76)<u(raw,77)&&
                   raw[133]==seen.raw[133]&&raw[134]==seen.raw[134]:
                 grayCover()&&view==seen.view&&raw[183]==seen.raw[183]&&get(raw,188)==get(seen.raw,188));
        }
        boolean sameStill(Air seen){
            return trialReady()&&seen.trialReady()&&view==seen.view&&sameSubject(seen);
        }
        int frameGray(){return canGray()?u(raw,135)>>2&3:0;}
        int bookGray(){return canGray()?u(raw,135)>>4&3:0;}
        boolean grayCover(){return canGray()&&page==3&&(raw[135]&64)!=0;}
        boolean grayShown(){return canGray()&&(raw[135]&128)!=0;}
        boolean printPage(){return page==1&&(view==0||view==2||view==41);}
        boolean fresh(){return unsigned(get(raw,12))<20000;}
        boolean valid(int bit){return fresh()&&(flags&(1<<bit))!=0;}
        String metric(int i){
            final int[] bit={2,0,0,0,5,3,4,1},at={44,28,32,36,56,48,52,40};
            if(!valid(bit[i]))return "—";
            int x=get(raw,at[i]);
            switch(i){
                case 0:return ""+Math.round(x/10f);
                case 1:case 2:case 3:return fmt("%.1f",x/100.0);
                case 4:return (flags&16384)!=0?fmt("%.1f",get(raw,140)/10.0):Integer.toString(x);
                case 7:return fmt("%.1f",x/1000.0);
                default:return ""+x;
            }
        }
        String screen(){
            switch(view){
                case 1:return "空气趋势";case 7:return "连接设备";case 10:return "设备信息";case 25:return "海拔计";
                case 20:return "显示设置";case 21:return "按键设置";case 34:return "小智设置";
                case 39:return "忘记配对";case 46:return "电池与续航";case 48:return "深度清屏";
                case 42:return "电脑副屏";case 40:return "书架";case 36:return "Home Assistant";case 37:return "连接设备";case 38:return "等待确认";
                default:return PAGES[page];
            }
        }
        boolean mayLeavePairing(){return view==37 && raw[181]==1;}
        String ownerStatus(){
            if(mayLeavePairing())return "已连接，点此返回空气主页";
            return raw[181]==2?"有配对申请，请先在卡片上核对":"在卡片上按住中键 2 秒回到空气主页";
        }
        String supply(){
            return (volts>=1500&&volts<=5000?fmt("%.2f V   ",volts/1000.0):"")+(charging?"充电中":power?"USB 供电":"电池供电");
        }
    }
    Air air()throws Exception{return new Air(send(packet(0,0,0)));}
    static final String[] PANEL={"刷新方式","静置清屏","默认图片","拨轮方向","长按时长","相框样式","相框算法"};
    static final String[][] VALUES={
        {"局部刷新","全局刷新"},{"关闭","5 分钟","15 分钟","30 分钟","60 分钟","120 分钟"},
        {"柔和黑白","纯黑白","纯四灰","平滑四灰"},{"正常","反向"},
        {"0.8 秒","0.6 秒","1.1 秒"},{"满屏","留白","题签","负片"},
        {"跟随系统","按文件","柔和黑白","有序网点","柔和颗粒","纯黑白","纯四灰","平滑四灰"}
    };
    int[] panel()throws Exception{
        byte[] reply=send(packet(20,0,0));
        require(reply[4]==1,"显示设置版本不匹配");
        int[] values=new int[PANEL.length];
        for(int i=0;i<values.length;i++){
            values[i]=u(reply,5+i);
            require(values[i]<VALUES[i].length,"未知的显示或按键设置");
        }
        return values;
    }
    void panelChange(int i,int value,int old)throws Exception{
        require(i>=0&&i<PANEL.length&&value>=0&&value<VALUES[i].length&&
            old>=0&&old<VALUES[i].length&&value!=old,"请重新读取卡片设置");
        byte[] q=packet(2,5,i);
        q[4]=(byte)value;q[5]=(byte)old;copy(q,8,utf("ICP1"));send(q);
    }
    void homeReporting(boolean wasOn)throws Exception{
        byte[] q=packet(2,6,wasOn?0:1);
        q[4]=(byte)(wasOn?1:0);copy(q,8,utf("IHW1"));send(q);
    }
    void action(int target,int param)throws Exception{send(packet(1,target,param));}
    interface Pause {void sleep(long ms)throws InterruptedException;}
    Air preview16(Air seen,Pause pause)throws Exception{
        Air now=air();
        require(now.sameStill(seen),"卡片的画面或供电已变化，请重新确认");
        long started=System.nanoTime();
        action(23,0x23);  // D1 is never replayed, including on a short ACK
        // The full-screen photo may take longer than a book cover. Poll only D0.
        int[] times=now.fast16()?new int[]{now.page==1?3300:2800,6600}:new int[]{6600};
        for(int at:times){
            long wait=at-(System.nanoTime()-started)/1000000L;
            if(wait>0)pause.sleep(wait);
            Air last=air();
            require(last.sameSubject(now),"供电或画面已变，无法核对本次结果。请勿连续重试。");
            if(last.grayShown()&&(last.page==1?last.frameGray():last.bookGray())==3)return last;
        }
        throw new IOException("未确认 16 灰显示。请检查原图是否保留灰阶，勿连续重试。");
    }
    void setting(int kind,int...args)throws Exception{
        require(kind>=1&&kind<=7&&args.length==(kind>4?0:kind==4?4:1),"设置字段错误");
        byte[] q=kind>4?packet(11,kind-4,0):packet(2,kind,kind<=2?args[0]:0);
        if(kind>4)copy(q,16,utf("CONFIRM"));
        else if(kind>2)for(int i=0;i<args.length;i++)put(q,4+i*4,args[i]);
        send(q);
    }
    static final class Index {
        final byte[] raw;
        Index(byte[] d){raw=d;}
        int size(int type){return original(type)?0:get(raw,32+type*4);}
        boolean originals(){return raw[68]==1;}
        boolean catalog(){return raw[81]==1;}
        boolean jackets(){return catalog()&&raw[82]==1;}
        boolean packedJackets(){return raw[83]==1;}
        int books(){return u(raw,79);}
        boolean cut(){return raw[80]!=0;}
        byte[] bind(byte[] q)throws IOException{
            require(catalog()&&books()<=128,"此固件暂不支持书架列表");
            put(q,4,get(raw,8));put(q,8,get(raw,84));return q;
        }
        boolean has(int type,int slot){
            if(original(type))return (u(raw,69+type-10)&(1<<slot))!=0;
            if(type!=PHOTO&&type!=GAME)return size(type)>0;
            return (raw[(type==PHOTO?16:30)+(slot>>3)]&(1<<(slot&7)))!=0;
        }
        int free(int type){for(int i=0;i<slots(type);i++)if(!has(type,i))return i;return -1;}
    }
    Index list()throws Exception{return new Index(send(packet(3,0,0)));}
    static final class Entry{
        final int index,type,slot,size;
        final String title;
        Entry(byte[] a,int i)throws Exception{
            int p=12+60*i,len=u(a,p+2);
            index=u(a,5)+i;type=u(a,p);slot=u(a,p+1);size=get(a,p+4);
            require(len<=52&&(type==BOOK&&slot==0||original(type)&&(slot<8||slot==255)),"书架条目无效");
            title=strict(a,p+8,len)+(a[p+3]==0?"":"…");
        }
    }
    Entry[] shelf(Index source,int start)throws Exception{
        require(start>=0&&start<=source.books(),"无效的书架位置");
        byte[] a=send(source.bind(packet(12,start,0)));
        require(get(a,8)==get(source.raw,84)&&u(a,4)==source.books()&&u(a,5)==start&&
            u(a,6)==Math.min(3,source.books()-start),"书架已变化，请刷新");
        Entry[] entries=new Entry[u(a,6)];
        for(int i=0;i<entries.length;i++)entries[i]=new Entry(a,i);
        return entries;
    }
    void openBook(Index source,int index)throws Exception{
        require(index>=0&&index<source.books(),"请选择书架内的书");
        send(source.bind(packet(1,20,index)));
    }
    static final class Jacket {
        final String title,author;
        final int width,height;
        final byte[] pixels;
        private static byte[] unpack(byte[] b,int at,int stride,int size)throws IOException{
            byte[] out=new byte[size];
            int p=0;
            while(at<b.length){
                int code=u(b,at++),n=code<128?code+1:257-code;
                require(code!=128&&n<=size-p&&at+(code<128?n:1)<=b.length,"封面压缩数据超出范围");
                if(code<128){System.arraycopy(b,at,out,p,n);at+=n;}
                else Arrays.fill(out,p,p+n,b[at++]);
                p+=n;
            }
            require(p==size,"封面压缩数据不完整");
            for(int i=stride;i<size;i++)out[i]^=out[i-stride];
            return out;
        }
        Jacket(byte[] b,Index shelf,Entry entry)throws IOException{
            require(b.length>=28&&b.length<=LIMIT[COVER],"封面数据无效");
            boolean packed=shelf.packedJackets()&&get(b,0)==0x324a4349;
            require(packed||get(b,0)==0x314a4349,"封面格式不支持");
            require(get(b,4)==get(shelf.raw,8)&&get(b,8)==get(shelf.raw,84)&&get(b,12)==entry.index&&
                get(b,16)==entry.size,"书架内容已变化，请刷新");
            width=word(b,20);height=word(b,22);
            int nt=u(b,24),na=u(b,25),offset=28+nt+na;
            int stride=(width+7)/8,size=stride*height;
            require(nt>0&&nt<=120&&na<=72&&word(b,26)==0&&width<=384&&height<=400&&
                (width==0)==(height==0)&&(packed?offset<b.length&&b.length<offset+size:offset+size==b.length),
                "封面尺寸或文字长度有误");
            title=strict(b,28,nt);author=strict(b,28+nt,na);
            pixels=packed?unpack(b,offset,stride,size):Arrays.copyOfRange(b,offset,b.length);
        }
    }
    /* The six visible rows share a small, connection-local thumbnail cache.
     * Retain only already verified jacket bytes; never save them to disk. */
    private static final class Preview {
        final Index shelf;
        final Entry row;
        final Jacket image;
        Preview(Index i,Entry e,Jacket j){shelf=i;row=e;image=j;}
        boolean matches(Index i,Entry e){
            return i.jackets()&&i.books()==shelf.books()&&
                get(i.raw,8)==get(shelf.raw,8)&&get(i.raw,84)==get(shelf.raw,84)&&
                e.index==row.index&&e.type==row.type&&e.slot==row.slot&&
                e.size==row.size&&row.title.equals(e.title);
        }
    }
    private final Preview[] previews=new Preview[6];
    void forgetJackets(){Arrays.fill(previews,null);}
    void remember(Index i,Entry e,Jacket j){previews[e.index%previews.length]=new Preview(i,e,j);}
    Jacket preview(Index i,Entry e){
        Preview hit=previews[e.index%previews.length];
        return hit!=null&&hit.matches(i,e)?hit.image:null;
    }

    Jacket jacket(Index source,Entry entry,Progress bar)throws Exception{
        require(source.jackets()&&entry.index>=0&&entry.index<source.books(),"书架已变化或固件不支持封面");
        byte[] q=source.bind(packet(13,20,entry.index));
        if(source.packedJackets())put(q,12,1);
        return new Jacket(exchangeFile(q,LIMIT[COVER],null,false,bar),source,entry);
    }
    void showJacket(Index source,int index)throws Exception{
        require(source.jackets()&&index>=0&&index<source.books(),"书架已变化或固件不支持封面");
        send(source.bind(packet(1,22,index)));
    }
    static int slots(int t){return t==PHOTO?100:t==GAME?16:original(t)?8:1;}
    static String file(int type,int slot){
        if(original(type))return fmt("ICB%02d.%s",slot,EXT[type-10]);
        String[] names={"",slot==0?"BADGE.BIN":fmt("IMG%03d.BIN",slot),"BOOK.TXT","BOOK.ICV",
            fmt("G%02d.IGP",slot),"NFC.TXT","GASMODEL.BIN","AIR2.CSV","BADGE.CSV"};
        return names[type];
    }
    boolean canPush(){return link instanceof Channel&&((Channel)link).canPush();}
    void project(byte[] src,Progress bar)throws Exception{
        Media.validate(PHOTO,src);
        byte[] q=packet(4,PROJECT,0);
        put(q,8,src.length);put(q,12,crc(src));
        exchangeFile(q,LIMIT[PHOTO],src,false,bar);
    }
    static final class Original {
        final int type,size,crc;
        Original(int t,int n,int sum){type=t;size=n;crc=sum;}
        static Original inspect(InputStream in,int type)throws Exception{
            require(in!=null&&original(type),"无法读取原书");
            CRC32 sum=new CRC32();int size=0;
            byte[] block=new byte[32768],header=new byte[128];
            for(int n;(n=in.read(block))!=-1;){
                require(n>0&&n<=MAX_ORIGINAL-size,"原书为空或超过 512 MiB");
                if(size<header.length)System.arraycopy(block,0,header,size,Math.min(n,header.length-size));
                if(Thread.currentThread().isInterrupted())throw new InterruptedException();
                sum.update(block,0,n);size+=n;
            }
            Media.validate(type,Arrays.copyOf(header,Math.min(size,header.length)));
            return new Original(type,size,(int)sum.getValue());
        }
    }
    void uploadBook(InputStream in,Original book,int slot,Progress bar)throws Exception{
        require(in!=null&&canPush()&&original(book.type)&&slot>=0&&slot<8,"当前连接不支持原书分块传输");
        byte[] q=packet(4,book.type,slot);q[5]=1;
        put(q,8,book.size);put(q,12,book.crc);
        byte[] a=send(q);
        boolean close=true;
        try{
            require("B4K1".equals(string(a,16,4))&&a[20]==1&&get(a,8)==book.size&&get(a,12)==book.crc,"请更新卡片后再传原书");
            byte[] buf=new byte[WINDOW];
            DataInputStream data=new DataInputStream(in);
            CRC32 sum=new CRC32();
            for(int at=0;at<book.size;){
                int n=Math.min(buf.length,book.size-at);
                bar.tick(at,book.size);data.readFully(buf,0,n);sum.update(buf,0,n);
                ((Channel)link).push(q,at,buf,n,bar);
                at+=n;q[1]=16;put(q,4,at);
                byte[] reply=send(q);
                require(get(reply,4)==at&&get(reply,8)==book.size&&get(reply,12)==book.crc,"写入位置不一致");
            }
            require(data.read()==-1&&(int)sum.getValue()==book.crc,"原书已变化，请重新选择");
            bar.tick(book.size,book.size);q[1]=6;send(q);close=false;
        }finally{
            if(close)try{send(packet(10,0,0));}catch(Exception ignored){}
        }
    }
    byte[] transfer(int type,int slot,byte[] src,boolean remove,boolean replace,Progress bar)throws Exception{
        boolean upload=src!=null;
        require((type>=1&&type<=8||original(type))&&slot>=0&&slot<slots(type),"文件或编号无效");
        require(!(remove&&upload)&&(!remove||type<MODEL||original(type))&&(!upload||type<=MODEL||original(type))&&(!original(type)||!replace),"不允许修改日志或移除模型");
        byte[] q=packet(upload?4:7,type,slot);
        if(upload){
            Media.validate(type,src);
            q[4]=(byte)(replace?1:0);put(q,8,src.length);put(q,12,crc(src));
        }
        return exchangeFile(q,LIMIT[type],src,remove,bar);
    }
    private byte[] exchangeFile(byte[] q,int limit,byte[] src,boolean remove,Progress bar)throws Exception{
        boolean upload=src!=null;
        byte[] a=send(q);
        boolean close=true;
        try{
            int size=get(a,8),sum=get(a,12);
            require(size>0&&size<=limit&&(!upload||size==src.length&&get(q,12)==sum),"文件清单不匹配");
            byte[] b=packet(remove?9:upload?5:8,u(q,2),u(q,3));
            put(b,8,size);put(b,12,sum);
            if(remove){copy(b,16,utf("REMOVE"));send(b);close=false;return new byte[0];}
            byte[] out=upload?src:new byte[size];bar.tick(0,size);
            if(upload&&canPush()&&size>=4096&&"B4K1".equals(string(a,16,4))){
                for(int pos=0;pos<size;pos+=WINDOW){
                    int n=Math.min(WINDOW,size-pos);
                    ((Channel)link).push(b,pos,pos==0?src:Arrays.copyOfRange(src,pos,pos+n),n,bar);
                    bar.tick(pos+n,size);
                }
            }else for(int pos=0;pos<size;pos+=176){
                int end=Math.min(pos+176,size);put(b,4,pos);
                if(upload){Arrays.fill(b,16,192,(byte)0);System.arraycopy(src,pos,b,16,end-pos);}
                byte[] r=send(b);
                require(get(r,4)==(upload?end:pos)&&get(r,8)==size&&get(r,12)==sum,"传输位置或校验不一致");
                if(!upload)System.arraycopy(r,16,out,pos,end-pos);
                bar.tick(end,size);
            }
            require(crc(out)==sum,"文件 CRC 不符");
            if(upload){b[1]=6;Arrays.fill(b,16,192,(byte)0);send(b);close=false;}
            return out;
        }finally{
            if(close)try{send(packet(10,0,0));}catch(Exception ignored){}
        }
    }
}
