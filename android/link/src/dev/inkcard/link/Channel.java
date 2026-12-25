package dev.inkcard.link;

import java.io.*;
import java.math.BigInteger;
import java.net.*;
import java.security.*;
import java.security.interfaces.ECPublicKey;
import java.security.spec.*;
import java.util.*;
import javax.crypto.*;
import javax.crypto.spec.*;
import static dev.inkcard.link.Card.*;

/** New device challenge for each operation. The only persistent stream is a
 * contiguous sequence of X frames or an authenticated B5 upload window. */
final class Channel implements Link {
    interface Wire {
        void write(byte[] bytes,boolean hello)throws Exception;
        byte[] read(int count,int timeout)throws Exception;
        void close();
    }
    interface CableWire extends Wire { }
    interface Code { void show(String digits); }
    interface Dialer { Wire open()throws Exception; }
    final KeyPair keys;
    final Dialer dial;
    final Wire radio;
    int slot;
    private volatile boolean closed;
    private volatile Wire live;
    private Session stream;
    private byte[] previous;
    Channel(KeyPair keys,int slot,Wire port,Dialer lan) {
        this.keys=keys;this.slot=slot;radio=port;dial=lan;
    }
    static KeyPair create()throws GeneralSecurityException{
        KeyPairGenerator gen=KeyPairGenerator.getInstance("EC");
        gen.initialize(new ECGenParameterSpec("secp256r1"));return gen.generateKeyPair();
    }
    static byte[] point(PublicKey k) {
        ECPoint p=((ECPublicKey)k).getW();
        byte[] out=new byte[65];out[0]=4;
        for(int j=0;j<2;j++){
            byte[] n=(j==0?p.getAffineX():p.getAffineY()).toByteArray();
            int size=Math.min(n.length,32);
            System.arraycopy(n,n.length-size,out,33+j*32-size,size);
        }
        return out;
    }
    static byte[] hash(byte[] b)throws GeneralSecurityException{return MessageDigest.getInstance("SHA-256").digest(b);}
    static SecretKey derive(KeyPair ours,byte[] remote,Code verify)throws Exception{
        require(remote.length==65&&remote[0]==4,"授权公钥格式无效");
        ECPublicKey mine=(ECPublicKey)ours.getPublic();
        ECPoint p=new ECPoint(new BigInteger(1,Arrays.copyOfRange(remote,1,33)),new BigInteger(1,Arrays.copyOfRange(remote,33,65)));
        PublicKey peer=KeyFactory.getInstance("EC").generatePublic(new ECPublicKeySpec(p,mine.getParams()));
        KeyAgreement agreement=KeyAgreement.getInstance("ECDH");
        agreement.init(ours.getPrivate());agreement.doPhase(peer,true);
        byte[] shared=agreement.generateSecret(),m=new byte[163],raw=null;
        try{
            require(shared.length==32,"握手参数不匹配");
            copy(m,1,shared);copy(m,33,point(mine));copy(m,98,remote);
            if(verify!=null){m[0]=1;verify.show(fmt("%06d",unsigned(big(hash(m),0))%1000000));}
            m[0]=2;raw=hash(m);
            Mac mac=Mac.getInstance("HmacSHA256");mac.init(new SecretKeySpec(raw,"HmacSHA256"));
            return new SecretKeySpec(mac.doFinal(utf("InkCard/Music/1")),"AES");
        }finally{
            Arrays.fill(shared,(byte)0);Arrays.fill(m,(byte)0);
            if(raw!=null)Arrays.fill(raw,(byte)0);
        }
    }
    static byte[] crypt(SecretKey key,boolean encrypt,int kind,int phase,int seq,byte[] data)throws GeneralSecurityException{
        byte[] iv=new byte[12];iv[0]=(byte)kind;iv[1]=(byte)phase;be(iv,8,seq);
        Cipher c=Cipher.getInstance("AES/GCM/NoPadding");
        c.init(encrypt?Cipher.ENCRYPT_MODE:Cipher.DECRYPT_MODE,key,new GCMParameterSpec(128,iv));
        return c.doFinal(data);
    }
    final class Session implements AutoCloseable{
        final Wire wire;
        final SecretKey aes;
        int seq;
        Session(Code verify)throws Exception {
            require(!closed,"连接已关闭");
            boolean pair=verify!=null;
            require(pair||slot>=0&&slot<=3,"请先在卡片的设置中授权本机");
            wire=dial==null?radio:dial.open();live=wire;
            try{
                require(!closed,"连接已关闭");
                byte[] magic=utf(pair?"IC2P":"IC2"+slot);
                byte[] hello=Arrays.copyOf(magic,pair?69:4);
                if(pair)copy(hello,4,point(keys.getPublic()));
                wire.write(hello,true);
                byte[] a=wire.read(69,8500);
                require(a.length==69&&Arrays.equals(magic,Arrays.copyOf(a,4)),"未能验证卡片，请重新配对");
                aes=derive(keys,Arrays.copyOfRange(a,4,69),verify);
            }catch(Exception ex){close();throw ex;}
        }
        byte[] frame(byte[] q,int timeout)throws Exception{
            wire.write(crypt(aes,true,'C',0,seq,q),false);
            byte[] answer=crypt(aes,false,'S',0,seq,wire.read(208,timeout));seq++;
            require(answer.length==192,"应答记录不完整");
            return answer;
        }
        @Override public void close(){
            if(dial!=null)wire.close();
            if(live==wire)live=null;
        }
    }
    boolean canPush(){return dial!=null||radio instanceof BleWire||radio instanceof CableWire;}
    private static void receipt(Session s,int phase,int position)throws Exception{
        byte[] reply=crypt(s.aes,false,'F',phase,phase==2?position:0,s.wire.read(48,47000));
        require(reply.length==32&&"ICF1".equals(string(reply,0,4))&&u(reply,4)==phase,"分块确认无效");
        checkError(u(reply,5),ERR);
        require(big(reply,8)==position,"分块写入位置不符");
    }
    void push(byte[] request,int base,byte[] data,int count,Progress bar)throws Exception{
        endStream();
        require(canPush()&&count>0&&count<=WINDOW&&count<=data.length,"分块长度无效");
        byte[] header=request.clone();
        header[0]='B';header[1]=5;put(header,4,base);put(header,16,count);
        try(Session s=new Session(null)){
            s.wire.write(crypt(s.aes,true,'C',0,0,header),false);
            receipt(s,0,base);
            boolean ble=s.wire instanceof BleWire,usb=s.wire instanceof CableWire;
            int step=usb?192:4096;
            for(int at=0;at<count;at+=step){
                int end=Math.min(count,at+step);
                byte[] raw=Arrays.copyOfRange(data,at,end);
                if(usb&&raw.length<step)raw=Arrays.copyOf(raw,step);
                byte[] part=crypt(s.aes,true,'B',0,base+at,raw);
                if(ble){
                    if(((BleWire)s.wire).block(at/4096,part))break;
                }else s.wire.write(part,false);
                if(usb&&end<count)receipt(s,2,base+end);
                if(end<count)bar.tick(base+end,get(header,8));
            }
            receipt(s,1,base+count);
        }
    }
    int pair(Code verify)throws Exception {
        require(verify!=null,"请先核对授权码");
        try(Session s=new Session(verify)){
            byte[] q=new byte[192];copy(q,0,utf("PAIR-LINK-2"));
            byte[] a=s.frame(q,72500);
            require(a[0]=='P',"授权响应格式错误");
            checkError(u(a,1),ERR);require(u(a,2)<4,"配对应答无效");
            return slot=u(a,2);
        }
    }
    private boolean continues(byte[] q){
        return previous!=null&&q[1]==previous[1]&&q[2]==previous[2]&&q[3]==previous[3]
            &&get(q,8)==get(previous,8)&&get(q,12)==get(previous,12)&&get(q,4)==get(previous,4)+176;
    }
    void endStream(){if(stream!=null)stream.close();stream=null;previous=null;}
    @Override public byte[] exchange(byte[] q)throws Exception {
        require(!closed&&q.length==192&&(q[0]=='D'||q[0]=='J'),"无效请求或已断开");
        boolean bulk=dial!=null&&q[0]=='D'&&(q[1]==5||q[1]==8);
        if(!bulk||!continues(q))endStream();
        Session s=stream!=null?stream:new Session(null);
        stream=null;
        try{
            byte[] out=q.clone();if(bulk)out[0]='X';
            byte[] a=s.frame(out,q[0]=='D'&&(q[1]==6||q[1]==16||q[1]==7||q[1]==13||q[1]==1&&(q[2]==15||q[2]==19||q[2]==20||q[2]==22))?96000:16000);
            if(bulk&&get(q,4)+176<get(q,8)&&a[0]=='D'&&a[1]==0){
                stream=s;previous=Arrays.copyOf(q,16);
            }
            return a;
        }finally{if(stream==null)s.close();}
    }
    @Override public void close(){
        closed=true;Wire w=live;
        if(w!=null&&w!=radio)w.close();
        if(radio!=null)radio.close();
    }
    static final String DIRECT="192.168.58.1";
    // A temporary AP may be reported even when reading over USB or BLE.
    // An empty result deliberately leaves the last verified LAN address alone.
    static String routerCandidate(String connected,String reported,boolean direct){
        if(direct)return "";
        String value=connected==null||connected.isEmpty()?reported:connected;
        if(value==null||value.isEmpty()||DIRECT.equals(value))return "";
        try{return local(value).getHostAddress();}
        catch(IOException e){return "";}
    }
    static InetAddress local(String host)throws IOException{
        String[] octets=host.split("\\.",-1);
        require(octets.length==4,"请输入设备显示的局域网 IPv4 地址");
        byte[] ip=new byte[4];
        for(int i=0;i<4;i++){
            require(octets[i].matches("0|[1-9][0-9]{0,2}")&&Integer.parseInt(octets[i])<=255,"IPv4 地址格式不正确");
            ip[i]=(byte)Integer.parseInt(octets[i]);
        }
        InetAddress addr=InetAddress.getByAddress(ip);
        require(addr.isSiteLocalAddress()||addr.isLinkLocalAddress(),"只支持局域网或本地链路地址");
        return addr;
    }
    static final class Lan implements Wire {
        final Socket socket;
        final DataInputStream in;
        final OutputStream out;
        Lan(InetAddress dest)throws IOException{this(dest,7259);}
        Lan(InetAddress dest,int port)throws IOException{this(dest,port,new Socket());}
        Lan(InetAddress dest,int port,Socket client)throws IOException{
            socket=client;
            try{
                socket.connect(new InetSocketAddress(dest,port),5500);
                socket.setTcpNoDelay(true);
                in=new DataInputStream(socket.getInputStream());out=socket.getOutputStream();
            }catch(IOException e){close();throw e;}
        }
        public void write(byte[] b,boolean hello)throws IOException{out.write(b);out.flush();}
        public byte[] read(int n,int timeout)throws IOException{
            socket.setSoTimeout(timeout);byte[] b=new byte[n];in.readFully(b);return b;
        }
        public void close(){try{socket.close();}catch(IOException ignored){}}
    }
}
