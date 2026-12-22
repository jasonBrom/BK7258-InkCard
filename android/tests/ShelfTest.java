package dev.inkcard.link;

import java.io.*;
import java.security.KeyPair;
import java.util.*;
import javax.crypto.*;
import javax.crypto.spec.SecretKeySpec;
import static dev.inkcard.link.Card.*;
import static dev.inkcard.link.Channel.*;

/** Exercise the native client with a local shelf and a simulated paired GATT peer. */
public final class ShelfTest {
    static final int EPOCH=0xf1112312,REV=0x81652723;
    static final class Shelf implements Link {
        int revision=REV,opened=-1,shown=-1,closed=0;
        boolean fail=false;
        int format=0;
        byte[] cover=new byte[40+101*2];
        Shelf(){
            copy(cover,0,utf("ICJ1"));put(cover,4,EPOCH);put(cover,8,REV);
            put(cover,12,3);put(cover,16,1003);put(cover,20,13|(101<<16));
            cover[24]=cover[25]=6;copy(cover,28,utf("日出小树"));
            Arrays.fill(cover,40,cover.length,(byte)0x55);
        }
        public void close(){}
        public byte[] exchange(byte[] q)throws Exception{
            byte[] a=packet(0,u(q,1),1);
            if(q[1]==3){
                put(a,8,EPOCH);a[68]=1;a[69]=5;a[79]=4;a[81]=a[82]=1;a[83]=(byte)format;put(a,84,revision);
                return a;
            }
            if(q[1]==10){closed++;return a;}
            if(q[1]==8){
                int off=get(q,4),sum=crc(cover);
                require(q[2]==20&&q[3]==3&&get(q,8)==cover.length&&get(q,12)==sum,"D8 manifest");
                put(a,4,off);put(a,8,cover.length);put(a,12,sum);
                System.arraycopy(cover,off,a,16,Math.min(176,cover.length-off));
                if(fail)a[16]^=1;
                return a;
            }
            require(get(q,4)==EPOCH,"epoch");
            if(get(q,8)!=revision){a[1]=7;return a;}
            if(q[1]==1&&q[2]==20){opened=u(q,3);return a;}
            if(q[1]==1&&q[2]==22){shown=u(q,3);return a;}
            if(q[1]==13){require(q[2]==20&&q[3]==3&&get(q,12)==format,"jacket index");put(a,8,cover.length);put(a,12,crc(cover));return a;}
            require(q[1]==12,"expected D12");
            a[4]=4;a[5]=q[2];a[6]=(byte)Math.min(3,4-a[5]);put(a,8,revision);
            for(int i=0;i<a[6];i++){
                int p=12+60*i,n=a[5]+i;
                byte[] name=utf(new String[]{"山间漫步","初心","第三本","尾页"}[n]);
                a[p]=(byte)new int[]{10,12,BOOK,10}[n];
                a[p+1]=(byte)new int[]{0,255,0,2}[n];
                a[p+2]=(byte)name.length;a[p+3]=(byte)(n==1?1:0);
                put(a,p+4,1000+n);copy(a,p+8,name);
            }
            return a;
        }
    }
    static void books()throws Exception{
        Shelf peer=new Shelf();Card device=new Card(peer);Index list=device.list();
        require(list.originals()&&list.catalog()&&list.books()==4&&list.free(10)==1,"index");
        Entry[] rows=device.shelf(list,0);
        require(rows.length==3&&rows[0].title.equals("山间漫步")&&rows[1].slot==255&&
            rows[1].title.equals("初心…")&&rows[2].type==BOOK,"direct/legacy/managed");
        Entry other=rows[1];
        rows=device.shelf(list,3);
        require(rows.length==1&&rows[0].slot==2&&rows[0].size==1003&&rows[0].index==3,"page 2");
        require(format("山间漫步.aZw3")==12&&format("书.prc")==11&&format("DOC.xhtml")==14,"extensions");
        CardTest.block(()->format("书.kfx"));
        device.openBook(list,3);require(peer.opened==3,"open by index");
        Entry entry=rows[0];
        Jacket j=device.jacket(list,entry,(n,m)->{});
        device.remember(list,entry,j);
        require(device.preview(new Index(list.raw.clone()),entry)==j,"thumbnail reuse");
        require(device.preview(list,other)==null,"separate titles");
        require(new Card(peer).preview(list,entry)==null,"connection boundary");
        for(int pos:new int[]{8,79,82,84}){
            byte[] stale=list.raw.clone();stale[pos]^=1;
            require(device.preview(new Index(stale),entry)==null,"stale shelf "+pos);
        }
        device.forgetJackets();
        require(device.preview(list,entry)==null,"manual refresh invalidates thumbnails");
        require(j.title.equals("日出")&&j.author.equals("小树")&&j.width==13&&j.height==101&&
            j.pixels.length==202&&j.pixels[201]==0x55&&peer.closed==1,"jacket");
        device.showJacket(list,3);require(peer.shown==3,"display cover");
        Shelf zip=new Shelf();zip.format=1;
        Card newer=new Card(zip);Index updated=newer.list();
        require(Arrays.equals(j.pixels,newer.jacket(updated,entry,(n,m)->{}).pixels),"raw fallback");
        zip.cover=Arrays.copyOf(peer.cover,47);zip.cover[3]='2';
        copy(zip.cover,40,new byte[]{1,85,85,(byte)129,0,(byte)185,0});
        CardTest.block(()->new Jacket(zip.cover,list,entry));
        require(Arrays.equals(j.pixels,newer.jacket(updated,entry,(n,m)->{}).pixels),"ICJ2 exact with padding");
        for(byte[] run:new byte[][]{{},{0},{(byte)128,0},{(byte)129},{1,85,85,(byte)129,0,(byte)186,0},
                {(byte)129,1,(byte)129,2},{5,1,2},{1,85,85,(byte)129,0,(byte)185,0,0,0}}){
            zip.cover=Arrays.copyOf(zip.cover,40+run.length);
            copy(zip.cover,40,run);
            CardTest.block(()->newer.jacket(updated,entry,(n,m)->{}));
        }
        require(zip.closed==10,"always release ICJ2");
        for(int at:new int[]{0,4,8,12,16,20,22,24,25,26,27,28}){
            byte[] broken=peer.cover.clone();broken[at]^=(byte)255;
            CardTest.block(()->new Jacket(broken,list,entry));
        }
        peer.fail=true;
        CardTest.block(()->device.jacket(list,entry,(n,m)->{}));
        require(peer.closed==2,"release after bad CRC");
        peer.revision++;
        CardTest.block(()->device.jacket(list,entry,(n,m)->{}));
        require(peer.closed==2,"never release a rejected manifest");
        CardTest.block(()->device.shelf(list,0));
        CardTest.block(()->device.openBook(list,1));
        CardTest.block(()->device.openBook(device.list(),4));
        require(peer.opened==3,"stale operation applied");
    }

    static final class Peer implements BleWire.Port {
        final KeyPair phone;
        final int mtu;
        final Upgrade.Image image;
        final ArrayDeque<byte[]> reply=new ArrayDeque<>();
        final ByteArrayOutputStream control=new ByteArrayOutputStream(),record=new ByteArrayOutputStream();
        long clock;
        int tx,blocks,losses,commits,version=0x40003,progress,queries,expectedLoss;
        boolean reliable,fail,dropReceipt,write,oldPower;
        SecretKey key;
        Peer(KeyPair keys,int width,Upgrade.Image bundle){phone=keys;mtu=width;image=bundle;}
        public int width(){return mtu;}
        public long now(){return clock;}
        public void pause(int ms){clock+=ms;}
        public void close(){}
        void queue(byte[] data){
            for(int p=0;p<data.length;p+=18){
                byte[] item=new byte[2+Math.min(18,data.length-p)];
                item[0]=(byte)tx;item[1]=(byte)(p/18);
                System.arraycopy(data,p,item,2,item.length-2);reply.add(item);
            }
        }
        void pair()throws Exception{
            KeyPair board=create();
            byte[] remote=point(board.getPublic()),seed=new byte[163];
            KeyAgreement agreement=KeyAgreement.getInstance("ECDH");
            agreement.init(board.getPrivate());agreement.doPhase(phone.getPublic(),true);
            seed[0]=2;copy(seed,1,agreement.generateSecret());copy(seed,33,point(phone.getPublic()));copy(seed,98,remote);
            Mac mac=Mac.getInstance("HmacSHA256");mac.init(new SecretKeySpec(hash(seed),"HmacSHA256"));
            key=new SecretKeySpec(mac.doFinal(utf("InkCard/Music/1")),"AES");
            byte[] b=new byte[69];copy(b,0,utf("IC22"));copy(b,4,remote);queue(b);
        }
        void report(int phase,int err)throws Exception{
            byte[] r=new byte[32];copy(r,0,utf("IKU1"));r[4]=(byte)phase;r[5]=(byte)err;r[6]=1;r[7]=1;
            be(r,8,version);be(r,12,image.data.length);be(r,16,Upgrade.MAX);
            queue(crypt(key,true,'R',phase,0,r));
        }
        public void send(byte[] f,boolean fast)throws Exception{
            if(f[0]!=0){
                require(!fast&&f.length<=20&&u(f,1)*18==control.size(),"management fragments");
                if(f.length==6&&f[1]==0){
                    require("IC22".equals(string(f,2,4)),"hello");
                    tx=u(f,0);pair();return;
                }
                require(tx==u(f,0),"transaction");
                control.write(f,2,f.length-2);
                if(control.size()==(write&&progress==image.data.length?48:208)){
                    byte[] b=control.toByteArray();control.reset();
                    if(b.length==48){
                        require(Arrays.equals(crypt(key,false,'A',0,0,b),image.sha),"commit hash");
                        commits++;
                        if(!dropReceipt)report(2,0);
                        return;
                    }
                    byte[] command=crypt(key,false,'C',0,0,b);
                    if(command[0]=='D'){
                        require(command[1]==0,"preflight");queries++;
                        byte[] a=packet(0,0,1);put(a,4,version);a[20]=(byte)(oldPower?0:1);
                        queue(crypt(key,true,'S',0,0,a));return;
                    }
                    require(command[0]=='U'&&big(command,4)==image.data.length&&big(command,8)==image.version&&
                        Arrays.equals(Arrays.copyOfRange(command,40,72),image.sha),"OTA command");
                    write=command[1]==2;report(0,0);
                }
                return;
            }
            require(f.length<=mtu&&u(f,1)==tx&&word(f,2)==blocks,"data header");
            if(!fast){reliable=true;require(f.length<=20,"fallback width");}
            if(word(f,4)!=record.size())return;
            if(blocks==0&&record.size()>0&&losses<expectedLoss){losses++;return;}
            record.write(f,6,f.length-6);
            int end=Math.min(image.data.length,progress+4096);
            if(record.size()==end-progress+16){
                require(Arrays.equals(crypt(key,false,'D',0,progress,record.toByteArray()),
                    Arrays.copyOfRange(image.data,progress,end)),"block contents");
                progress=end;blocks++;record.reset();
                if(fail||progress==image.data.length)report(1,fail?6:0);
            }
        }
        public byte[] next()throws Exception{
            if(!reply.isEmpty())return reply.removeFirst();
            if(commits>0&&dropReceipt)throw new IOException("link ended during reboot");
            byte[] p={0,'U',(byte)tx,1,0,0,0,0};put(p,4,blocks|(record.size()<<16));return p;
        }
    }

    static void radio()throws Exception{
        KeyPair phone=create();
        Upgrade.Image original=CardTest.firmware();
        Upgrade.Image sample=new Upgrade.Image(Upgrade.TARGET,"app_pack.rbl",0x40004,
            original.data.length,Upgrade.hex(original.sha),original.data);
        for(int width:new int[]{20,180,244}){
            for(int mode=0;mode<6;mode++){
                Peer peer=new Peer(phone,width,sample);
                boolean install=mode!=0;
                peer.expectedLoss=mode==0?3:1;
                peer.fail=mode==2;peer.dropReceipt=mode==3;
                if(mode==4)peer.version=0x40002;
                peer.oldPower=mode==5;
                Channel channel=new Channel(phone,2,new BleWire(peer),null);
                try{
                    if(mode<2){
                        Upgrade.Result r=Upgrade.run(channel,sample,install,CardTest.bar);
                        require(r.external&&r.version==peer.version&&peer.blocks==3&&peer.progress==sample.data.length&&
                            peer.commits==mode&&peer.losses==peer.expectedLoss&&peer.reliable==(mode==0),"BLE results");
                    }else{
                        CardTest.block(()->Upgrade.run(channel,sample,install,CardTest.bar));
                        require(peer.blocks==(mode==2?1:mode==3?3:0)&&peer.commits==(mode==3?1:0),"no implicit commit/replay");
                    }
                    require(peer.queries==1,"D0 preflight");
                }finally{channel.close();}
            }
        }
    }
    public static void main(String[] args)throws Exception{
        books();radio();
        System.out.println("PASS D12 shelf + revision / BLE OTA 20,180,244 / loss, early response, reboot, power, versions");
    }
}
