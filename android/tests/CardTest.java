package dev.inkcard.link;

import java.io.*;
import java.net.*;
import java.nio.file.*;
import java.security.*;
import java.security.interfaces.ECPublicKey;
import java.util.*;
import java.util.concurrent.*;
import javax.crypto.*;
import javax.crypto.spec.SecretKeySpec;
import static dev.inkcard.link.Card.*;
import static dev.inkcard.link.Channel.*;

public final class CardTest {
    interface Attempt{void run()throws Exception;}
    static void block(Attempt fn)throws Exception{
        try{fn.run();throw new AssertionError("accepted invalid data");}
        catch(IOException|GeneralSecurityException expected){}
    }
    static final Progress bar=(a,b)->{assert a>=0&&a<=b;};
    static void trial16()throws Exception{
        class Panel implements Card.Link{
            byte[] state=packet(0,0,1);
            int scans,writes;
            boolean lost;
            public byte[] exchange(byte[] q)throws Exception{
                if(q[1]==0){scans++;return state.clone();}
                assert u(q,1)==1&&u(q,2)==23&&u(q,3)==35;
                writes++;
                if(lost)throw new IOException("lost acknowledgement");
                return packet(0,1,1);
            }
            public void close(){}
        }
        for(int view:new int[]{0,45,2,41,-1})for(boolean late:new boolean[]{false,true}){
            boolean cover=view==0||view==45;
            Panel panel=new Panel();
            byte[] raw=panel.state;
            put(raw,4,0x4001b);put(raw,60,80000);
            raw[20]=1;raw[64]=(byte)(cover?3:1);raw[65]=(byte)Math.max(0,view);
            raw[76]=2;raw[77]=3;raw[135]=(byte)(cover?67:3);
            Card client=new Card(panel);
            Air shown=client.preview16(new Air(raw.clone()),ms->{
                int expected=panel.scans>1?6600:cover?2800:3300;
                assert ms<=expected&&ms>expected-500;
                if(!cover)raw[65]=2;
                if(!late||panel.scans>1)raw[135]=(byte)(cover?0xf3:0x8f);
            });
            assert panel.scans==(late?3:2)&&panel.writes==1&&shown.fast16()&&shown.grayShown();
        }
        for(int index:new int[]{4,20,60,64,65,124,183,188,-1,-2,-3}){
            Panel panel=new Panel();
            byte[] raw=panel.state;
            put(raw,4,index==-1?0x4001a:0x4001b);put(raw,60,80000);
            raw[20]=1;raw[64]=3;raw[135]=67;
            Air seen=new Air(raw.clone());Card client=new Card(panel);
            if(index==-1){
                assert !seen.fast16();
                assert client.preview16(seen,ms->{assert ms>6000&&ms<=6600;raw[135]=(byte)0xf3;}).bookGray()==3;
            }else{
                panel.lost=index==-2;
                block(()->client.preview16(seen,ms->{
                    if(index>=0){raw[135]=(byte)0xf3;if(index==60)put(raw,60,0);else raw[index]=(byte)(index==20?0:raw[index]+1);}
                }));
            }
            assert panel.writes==1&&panel.scans==(index==-2?1:index==-3?3:2);
        }
        System.out.println("PASS GC16 fast D0, delayed state, legacy, wrong subject, lost ACK, no replay");
    }
    static void files(Path path)throws Exception{
        trial16();
        require(Media.validate(GAME,Files.readAllBytes(path)).contains("6 关"),"game module");
        byte[] game=Files.readAllBytes(path);game[147]=7;put(game,4,crc(game,8,248));
        block(()->Media.validate(GAME,game));
        byte[] summit=Files.readAllBytes(path.resolveSibling("../summit/G01.IGP"));
        require(Media.validate(GAME,summit).contains("2 种开局"),"IGP2 package");
        for(int pos:new int[]{8,9,10,11,12,13,16,47,48,63,64,67,79,86,88,255}){
            byte[] copy=summit.clone();
            copy[pos]=(byte)255;put(copy,4,crc(copy,8,248));
            block(()->Media.validate(GAME,copy));
        }
        for(int seed:new int[]{0,1,413,-1,Integer.MAX_VALUE,Integer.MIN_VALUE}){
            Ridge route=new Ridge(summit,1,seed);
            assert route.seed==413&&route.slide(5)==route;
            Ridge first=route.slide(3);
            assert first.score==256&&first.seed==2022313431&&first.spawn==3;
            Ridge win=first.slide(0).slide(0);
            assert win.state==Ridge.WON&&win.moves==3&&win.score==1792&&win.cells[0]==10&&win.spawn==-1;
            assert win.slide(2)==win&&route.moves==0;
            Ridge free=new Ridge(summit,0,seed);
            assert free.slide(1).score==4&&Arrays.equals(free.slide(1).cells,free.slide(1).cells);
        }
        Ridge climb=new Ridge(summit,0,1);
        String route=Files.readString(path.resolveSibling("../summit/replay.txt")).trim();
        for(int i=0;i<route.length();i++){
            Ridge after=climb.slide("URDL".indexOf(route.charAt(i)));
            assert after!=climb;
            climb=after;
        }
        assert climb.state==Ridge.WON && climb.score==9192 && climb.moves==456 && climb.cells[3]==10;
        System.out.println("PASS IGP2, 456-move climb, repeatable summit challenge and invalid layouts");
        byte[] p=Media.bits(new int[]{0xff000000,0xffffffff,0xff000000},3,1,true);
        assert p.length==1&&u(p,0)==0x5f;
        assert Arrays.equals(Halftone.luma(new int[]{0,0xff000000,0xffff0000},100),new byte[]{-1,0,54});
        byte[] dots=new byte[48000];
        for(int i=0;i<dots.length;i++)dots[i]=(byte)((i/60%2)==0?0x55:0xaa);
        for(int shade:Halftone.previewPixels(dots,240,400))assert shade==0xff808080;
        for(int shade:Halftone.previewPixels(dots,127,211))assert (shade&255)>=110&&(shade&255)<=145;
        int[] source=Halftone.previewPixels(dots,480,800);
        assert source[0]==0xff000000&&source[1]==0xffffffff&&source[480]==0xffffffff;
        byte[] levels=new byte[480*800];
        for(int y=0;y<800;y++)for(int x=0;x<480;x++)
            levels[480*y+x]=(byte)((((x*17+y*3+(x^y))%256)>>4)*17);
        int[][] grayCrc={{0xd57ce91a,0xeb0b1992},{0xe5cf4f51,0xee7c6920}};
        byte[] copy=levels.clone();
        for(int level=1;level<=2;level++){
            byte[] planes=Halftone.grayProof(levels,level);
            assert planes.length==96000;
            for(int i=0;i<2;i++)assert crc(planes,i*48000,48000)==grayCrc[level-1][i];
            int sum=0,mask=0;
            for(int shade:Halftone.previewPixels(planes,480,800)){
                int light=shade&255;
                assert light%85==0;
                mask|=1<<(light/85);
                sum+=light;
            }
            assert mask==15;
            assert (Halftone.previewPixels(planes,1,1)[0]&255)==(sum+192000)/384000;
            assert Arrays.equals(copy,levels);
        }
        int[] golden={0,0xb6dc47fb,0x7a2529c3,0x87d0bfbe,0xda4a5161};
        byte[] deep=Halftone.grayProof(levels,3);
        assert deep.length==192000&&Arrays.equals(copy,levels);
        int[] deepCrc={0xd57ce91a,0x18b34476,0x6cec13eb,0x53220dd3};
        for(int i=0;i<4;i++)assert crc(deep,i*48000,48000)==deepCrc[i];
        int lightSum=0,seen=0;
        for(int argb:Halftone.previewPixels(deep,480,800)){
            assert (argb&255)%17==0;
            seen|=1<<((argb&255)/17);lightSum+=argb&255;
        }
        assert seen==65535&&(Halftone.previewPixels(deep,1,1)[0]&255)==(lightSum+192000)/384000;
        int[] input=new int[12],reduced=new int[3];
        Arrays.fill(input,0xff000000);
        input[0]=input[1]=input[6]=input[5]=input[11]=0;
        Halftone.quarters(input,reduced,3,0);
        assert Arrays.equals(Halftone.luma(reduced,200),new byte[]{(byte)254,0,(byte)128});
        for(int i=1;i<=4;i++){
            byte[] packed=Halftone.pack(levels,i);
            byte[] original=Halftone.unpack(packed);
            assert !Arrays.equals(original,Halftone.adjust(original,175));
            assert Arrays.equals(packed,Halftone.pack(Halftone.adjust(original,100),i));
            assert packed[12]==i&&packed.length==192016&&crc(Halftone.preview(packed))==golden[i];
            for(int j=0;j<20;j++){
                packed[j]^=128;block(()->Halftone.preview(packed));packed[j]^=128;
            }
            packed[13]=1;put(packed,8,crc(packed,12,packed.length-12));block(()->Halftone.preview(packed));
        }
        byte[] dm=packet(0,0,1);put(dm,4,0x40005);put(dm,16,16384|32);put(dm,56,-33);put(dm,140,-328);dm[135]=1;
        assert new Air(dm).canPrint()&&new Air(dm).metric(4).equals("-32.8");
        assert !new Air(dm).canGray();
        dm[64]=3;dm[135]=(byte)(3|64|128|4|32);
        Air four=new Air(dm);
        assert four.canGray()&&four.grayCover()&&four.grayShown()&&four.frameGray()==1&&four.bookGray()==2;
        dm[135]=(byte)255;assert !new Air(dm).canGray();
        byte[] shot=dm.clone();put(shot,4,0x4001a);
        shot[135]=67;shot[20]=1;
        Air album=new Air(shot.clone());assert album.trialReady();
        shot[183]++;assert !new Air(shot).sameStill(album);
        shot[135]=(byte)0xf3;assert new Air(shot).bookGray()==3&&!new Air(shot).trialReady();
        shot[64]=1;shot[65]=2;shot[76]=2;shot[77]=3;shot[135]=3;
        Air frame=new Air(shot.clone());assert frame.sameStill(new Air(shot));
        shot[76]--;assert !new Air(shot).sameStill(frame);
        shot[76]++;shot[20]=0;assert !new Air(shot).trialReady();
        shot[20]=1;shot[135]=(byte)0x8f;assert new Air(shot).frameGray()==3;
        put(shot,4,0x40019);assert !new Air(shot).canGray();
        assert !canReplay(packet(1,23,35));
        dm[64]=0;put(dm,16,32);dm[135]=0;
        assert !new Air(dm).canPrint()&&new Air(dm).metric(4).equals("-33");
        System.out.println("PASS four print modes, BKG4, signed decimetres and legacy card");
        byte[] photo=Media.photo(new byte[48000]);
        Media.validate(PHOTO,photo);photo[11]++;block(()->Media.validate(PHOTO,photo));
        Media.validate(COVER,Media.jacket(utf("一页"),"书名","作者",new byte[3],7,3));
        block(()->Media.validate(BOOK,new byte[]{-1,0,99}));
        block(()->Media.validate(NFC,utf("http://example.com")));
        block(()->Media.validate(NFC,utf("https://example.com:8080/")));
        Media.validate(NFC,utf("inkcard://connect"));
        Media.validate(NFC,utf("https://example.com/a"));
        byte[] model=new byte[356];copy(model,0,utf("ICL1"));model[4]=2;model[5]=10;put(model,6,354);
        copy(model,8,utf("air"));copy(model,40,utf("mint"));put(model,352,crc(model,0,352));
        assert Media.validate(MODEL,model).contains("mint");
        model[42]=0;block(()->Media.validate(MODEL,model));
        byte[] reply=new byte[192];put(reply,4,0x40000);put(reply,16,63);
        put(reply,28,-375);put(reply,44,703);put(reply,56,-38);
        Air air=new Air(reply);
        assert air.metric(0).equals("70")&&air.metric(1).equals("-3.8")&&air.metric(4).equals("-38");
        put(reply,12,20000);assert new Air(reply).metric(0).equals("—");
        for(String addr:new String[]{"example.com","127.0.0.1","0.0.0.0","::1","10.1.1.1000","10.1.1.000","224.1.2.3","8.8.8.8"})
            block(()->Channel.local(addr));
        require(Channel.local("192.168.3.101").isSiteLocalAddress(),"private address");
        String router="192.168.3.101", relay="10.0.2.2";
        assert Channel.routerCandidate(null,router,false).equals(router);
        assert Channel.routerCandidate(relay,router,false).equals(relay);
        assert Channel.routerCandidate(null,Channel.DIRECT,true).isEmpty();
        assert Channel.routerCandidate(Channel.DIRECT,router,true).isEmpty();
        assert Channel.routerCandidate(null,Channel.DIRECT,false).isEmpty();
        assert Channel.routerCandidate(null,"",false).isEmpty();
        assert Channel.routerCandidate("", "8.8.8.8",false).isEmpty();
    }
    static final class Disk implements Link {
        int closes,commits;boolean error;
        byte[] data,tmp;
        public void close(){}
        public byte[] exchange(byte[] q){
            int op=q[1],p=get(q,4);byte[] a=packet(0,op,1);
            switch(op){
                case 4:tmp=new byte[get(q,8)];break;
                case 5:
                    int n=Math.min(tmp.length-p,176);System.arraycopy(q,16,tmp,p,n);put(a,4,p+n);break;
                case 6:data=tmp;tmp=null;commits++;return a;
                case 7:put(a,8,data.length);put(a,12,crc(data));return a;
                case 8:
                    System.arraycopy(data,p,a,16,Math.min(data.length-p,176));put(a,4,p);
                    if(error)a[21]++;break;
                case 10:closes++;tmp=null;return a;
                default:throw new AssertionError();
            }
            System.arraycopy(q,8,a,8,8);return a;
        }
    }
    static void transfer()throws Exception{
        Disk disk=new Disk();Card c=new Card(disk);
        byte[] book=utf("样章 开始。\n".repeat(40));
        c.transfer(BOOK,0,book,false,true,bar);
        assert Arrays.equals(c.transfer(BOOK,0,null,false,false,bar),book);
        block(()->c.transfer(BOOK,0,utf("未完成".repeat(100)),false,true,(p,n)->{if(p>0)throw new IOException("cancel");}));
        disk.error=true;
        block(()->c.transfer(BOOK,0,null,false,false,bar));
        block(()->c.transfer(MODEL,0,null,true,false,bar));
        block(()->c.transfer(AIR,0,book,false,false,bar));
        assert disk.closes==3&&disk.commits==1&&Arrays.equals(disk.data,book)&&disk.tmp==null;
    }
    static final class Job implements Link{
        boolean bad;
        public void close(){}
        public byte[] exchange(byte[] q){
            int segment=u(q,12),row=u(q,13),part=u(q,14);
            byte[] a=Capture.request(0,19);a[2]=3;a[184]=17;
            System.arraycopy(q,12,a,32,3);
            if(segment==0){
                copy(a,40,utf("J017"));put(a,44,19);put(a,48,71);a[52]=1;a[53]=2;a[54]=1;a[55]=1;
                put(a,56,crc(a,40,16));return a;
            }
            a[35]=2;
            if(row==0){a[36]=1;a[37]=1;return a;}
            byte[] raw=new byte[200];int ticks=(row-1)*77;
            int[] durations={5,2,10,30,5,5,5,5,5,5};
            for(int j=0;j<10;j++){
                ticks+=durations[j];int i=j*20;
                put(raw,i,row);put(raw,i+2,ticks*140);put(raw,i+6,2400);put(raw,i+8,5000);put(raw,i+10,101200);
                put(raw,i+13,3400000);raw[i+17]=(byte)j;raw[i+18]=(byte)ticks;raw[i+19]=1;
                if(bad&&row==2&&j==4)raw[i+18]++;
            }
            put(a,36,crc(raw));System.arraycopy(raw,part*100,a,40,100);return a;
        }
    }
    static void capture()throws Exception{
        Job j=new Job();Capture controller=new Capture(new Card(j));
        Capture.Batch b=controller.fetch(19,1,bar);
        assert b.count==2&&!b.partial&&b.hp==1&&strict(b.csv,0,b.csv.length).split("\n").length==20;
        j.bad=true;block(()->controller.fetch(19,1,bar));
        block(()->controller.start(19,0,10,1,0));block(()->controller.fetch(19,2,bar));
    }
    static byte[] read(DataInputStream in,int n)throws IOException{byte[] b=new byte[n];in.readFully(b);return b;}
    static Upgrade.Image firmware()throws Exception{
        byte[] image=new byte[8521];
        copy(image,0,new byte[]{'R','B','L',0,2,1});copy(image,12,utf("app"));
        put(image,84,2340567);put(image,88,image.length-96);
        put(image,76,crc(image,96,image.length-96));put(image,92,crc(image,0,92));
        String sum=Upgrade.hex(hash(image));image[100]=1;
        block(()->new Upgrade.Image(Upgrade.TARGET,"app_pack.rbl",0x40001,image.length,sum,image));image[100]=0;
        return new Upgrade.Image(Upgrade.TARGET,"app_pack.rbl",0x40001,image.length,sum,image);
    }
    static void receive(Socket socket,KeyPair phone,int op,String[] code,Upgrade.Image image)throws Exception{
        try(Socket peer=socket){
            peer.setSoTimeout(3500);
            DataInputStream in=new DataInputStream(peer.getInputStream());OutputStream out=peer.getOutputStream();
            byte[] hello=read(in,4);
            require(new String(hello).equals(op==0?"IC2P":"IC22"),"channel");
            byte[] pub=point(phone.getPublic());
            if(op==0)require(Arrays.equals(read(in,65),pub),"pairing public key");
            KeyPair board=create();byte[] remote=point(board.getPublic());out.write(hello);out.write(remote);
            KeyAgreement agree=KeyAgreement.getInstance("ECDH");agree.init(board.getPrivate());agree.doPhase(phone.getPublic(),true);
            byte[] seed=new byte[163];copy(seed,1,agree.generateSecret());copy(seed,33,pub);copy(seed,98,remote);
            if(op==0){seed[0]=1;code[0]=fmt("%06d",unsigned(big(hash(seed),0))%1000000);}
            seed[0]=2;
            Mac mac=Mac.getInstance("HmacSHA256");mac.init(new SecretKeySpec(hash(seed),"HmacSHA256"));
            SecretKey key=new SecretKeySpec(mac.doFinal(utf("InkCard/Music/1")),"AES");
            for(int seq=0;seq<(op==2?3:1);seq++){
                byte[] q=crypt(key,false,'C',0,seq,read(in,208)),a=new byte[192];
                if(op==0){
                    require("PAIR-LINK-2".equals(string(q,0,192)),"enroll");a[0]='P';a[2]=2;
                }else if(op==1){
                    require(q[0]=='D'&&q[1]==0,"D0");a[0]='D';a[3]=1;put(a,4,0x40000);
                }else if(op==2){
                    require(q[0]=='X'&&q[1]==5&&get(q,4)==seq*176,"stream");a[0]='D';a[2]=5;a[3]=1;
                }else{
                    require(q[0]=='U'&&q[1]==1&&big(q,4)==image.data.length&&big(q,8)==image.version&&
                        Arrays.equals(Arrays.copyOfRange(q,40,72),image.sha),"OTA command");
                    byte[] report=new byte[32];copy(report,0,utf("IKU1"));report[6]=1;report[7]=1;be(report,8,0x40000);
                    be(report,12,image.data.length);be(report,16,Upgrade.MAX);
                    out.write(crypt(key,true,'R',0,0,report));
                    for(int p=0;p<image.data.length;p+=4096){
                        int n=Math.min(4096,image.data.length-p);
                        require(Arrays.equals(crypt(key,false,'D',0,p,read(in,n+16)),Arrays.copyOfRange(image.data,p,p+n)),"OTA payload");
                    }
                    report[4]=1;out.write(crypt(key,true,'R',1,0,report));
                    require(in.read()==-1,"rehearsal must not commit");return;
                }
                out.write(crypt(key,true,'S',0,seq,a));
            }
        }
    }
    static void protocol()throws Exception{
        KeyPair phone=create();String[] digits=new String[2];Upgrade.Image update=firmware();
        try(ServerSocket server=new ServerSocket(0,4,InetAddress.getLoopbackAddress())){
            server.setSoTimeout(9500);
            FutureTask<Void> device=new FutureTask<>(()->{
                for(int i=0;i<4;i++)receive(server.accept(),phone,i,digits,update);
                return null;
            });
            Thread worker=new Thread(device);worker.setDaemon(true);worker.start();
            Channel link=new Channel(phone,-1,null,()->new Lan(server.getInetAddress(),server.getLocalPort()));
            try{
                require(link.pair(v->digits[1]=v)==2&&digits[1].length()==6,"slot");
                require(new Card(link).air().firmware==0x40000,"version");
                for(int j=0;j<3;j++){
                    byte[] q=packet(5,2,0);put(q,4,j*176);put(q,8,470);
                    new Card(link).send(q);
                }
                require(Upgrade.run(link,update,false,bar).version==0x40000,"OTA version");
            }finally{link.close();device.get(10,TimeUnit.SECONDS);}
            require(digits[0].equals(digits[1]),"pair digits");
        }
    }
    private static void shortFrameTest()throws Exception{
        for(int i=0;i<3;i++){
            final int test=i;
            Card t=new Card(new Card.Link(){
                public byte[] exchange(byte[] q){
                    byte[] a=new byte[192];
                    a[0]='D';a[1]=6;a[2]=q[1];a[3]=1;
                    a[88]='T';a[89]='F';a[90]=(byte)(test==1?0:1);
                    return a;
                }
                public void close(){}
            });
            try{t.send(packet(test==2?7:3,0,0));throw new AssertionError("expected I/O failure");}
            catch(java.io.IOException e){
                require(e.getMessage().contains(test==0?"卡片没有响应":"读写失败"),"SD timeout scope");
            }
        }
        for(int i=0;i<256;i++){
            byte[] q=packet(i,0,0);
            require(canReplay(q)==(i==0||i==3||i==5||i==8||i==12||i==17||i==18||i==20),"D retry");
            q[0]='J';require(canReplay(q)==(i==0||i==3),"J retry");
        }
        int[] calls={0};
        Card c=new Card(new Card.Link(){
            public byte[] exchange(byte[] q)throws Exception{
                if(++calls[0]!=2)throw new ShortUsbFrame();
                byte[] a=packet(0,0,1);a[181]=1;a[65]=37;put(a,4,0x40001);return a;
            }
            public void close(){}
        });
        require(c.air().mayLeavePairing()&&calls[0]==2,"USB D0 query");
        try{c.action(0,0);throw new AssertionError("unconfirmed action");}
        catch(ShortUsbFrame e){require(calls[0]==3,"action must never replay");}
        int[] changes={0};
        Card settings=new Card(new Card.Link(){
            public byte[] exchange(byte[] q)throws Exception{
                if(q[1]==20){
                    byte[] a=packet(0,20,1);a[4]=1;a[6]=5;
                    return a;
                }
                require(q[1]==2&&q[2]==5&&q[3]==1&&q[4]==2&&q[5]==5&&
                    string(q,8,4).equals("ICP1"),"panel change");
                changes[0]++;throw new ShortUsbFrame();
            }
            public void close(){}
        });
        require(settings.panel()[1]==5,"D20 read");
        try{settings.panelChange(1,2,5);throw new AssertionError("missing response");}
        catch(ShortUsbFrame e){require(changes[0]==1,"never repeat a setting");}
        for(int i=0;i<PANEL.length;i++){
            try{settings.panelChange(i,VALUES[i].length,0);throw new AssertionError("out of range");}
            catch(IOException e){require(changes[0]==1,"invalid option was sent");}
        }
    }
    public static void main(String[] args)throws Exception{
        shortFrameTest();
        byte[] d=new byte[192];d[0]='D';d[2]=17;d[3]=1;d[4]=1;
        assert batteryPeriod(d).contains("升级到");
        d[46]=1;assert batteryPeriod(d).contains("还没有");
        d[47]=2;put(d,48,90000);put(d,56,30000);put(d,96,150000);put(d,128,54);
        String summary=batteryPeriod(d);
        assert summary.contains("上次电池供电    4 分 30 秒")&&summary.contains("54 次");
        assert summary.contains("暂停监测    2 分 30 秒");
        assert summary.contains("允许休眠的等待");
        d[132]='W';d[133]='A';d[134]='K';d[135]='1';
        assert batteryPeriod(d).contains("还没有定时采样");
        int[] counts={-1,15,3,4,650,5,7500,231,2,7012,8};
        for(int i=0;i<counts.length;i++)put(d,136+i*4,counts[i]);
        String total=batteryPeriod(d);
        assert !total.contains("允许休眠") && total.contains("4294967295 次");
        assert total.contains("采样 231 次，时序告警 2 次\n最大延迟 7012 ms\n拨轮和中键 8 次");
        assert total.contains("采样 650 次，时序告警 5 次\n最大延迟 7500 ms\n拨轮和中键 15 次");
        d[47]=0;assert batteryPeriod(d).contains("所有电池时段");
        d[135]='2';assert !batteryPeriod(d).contains("所有电池时段");
        d[47]=1;put(d,52,1);assert batteryPeriod(d).contains("本次电池供电");
        put(d,124,2);
        try{batteryPeriod(d);throw new AssertionError("corrupt energy counter");}
        catch(java.io.IOException e){assert e.getMessage().contains("记录时长");}
        System.out.println("PASS battery session, backward compatibility, unsigned counters and invalid input");
        if(!CardTest.class.desiredAssertionStatus())throw new AssertionError("run with -ea");
        files(Paths.get(args[0]));transfer();capture();protocol();
        System.out.println("PASS native controller / media / TF abort and CRC / HP-354 / pairing / LAN stream / OTA rehearsal");
    }
}
