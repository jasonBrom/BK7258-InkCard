package dev.inkcard.link;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.TimeUnit;

/** JDK-only state and firmware interoperability tests, no Android or real radio. */
final class LinkTest {
    private interface Step { void run() throws Exception; }
    private static void reject(Step test)throws Exception{
        try{test.run();throw new AssertionError("unexpected success");}
        catch(IllegalStateException|IllegalArgumentException|IOException expected){}
    }
    private static void require(boolean v){if(!v)throw new AssertionError();}
    private static byte[] unhex(String s){
        byte[] bin=new byte[s.length()/2];
        for(int k=0;k<bin.length;k++)bin[k]=(byte)Integer.parseInt(s.substring(k*2,k*2+2),16);
        return bin;
    }
    private static byte[] status(byte[] wire){return Arrays.copyOf(wire,20);}
    private static byte[] detail(byte[] wire){return Arrays.copyOfRange(wire,20,40);}
    private static final class Device implements Session.Port {
        long time=0;int phase=1,reads=0,parts=0;
        final DataInputStream input;
        final DataOutputStream output;
        final byte[] wire,point=new byte[65];
        final boolean tty;
        String digits;boolean retry;
        Device(Process p,byte[] row){
            wire=row;tty=p==null;
            input=new DataInputStream(p==null?System.in:p.getInputStream());
            output=new DataOutputStream(p==null?System.out:p.getOutputStream());
        }
        public long now(){return time;}
        public void pause(int ms){time+=ms;}
        public void write(byte[] bytes)throws Exception{
            require(bytes.length>=4&&bytes.length<=20&&((phase==1&&bytes[0]==1)||(phase==3&&bytes[0]==2)));
            parts++;
            if(tty){
                StringBuilder line=new StringBuilder("@");
                for(byte b:bytes)line.append(String.format(Locale.ROOT,"%02X",b&255));
                output.write((line.toString()+"\n").getBytes(StandardCharsets.US_ASCII));
            }else{output.write(bytes.length);output.write(bytes);}
            output.flush();
            if(bytes[1]+bytes.length-3==bytes[2]){
                if(tty){
                    StringBuilder line=new StringBuilder();
                    while(true){
                        int b=input.read();if(b<0||line.length()>200)throw new IOException("Peer ended");
                        if(b=='\n')break;
                        if(b!='\r')line.append((char)b);
                    }
                    if(bytes[0]==1){
                        if(line.length()!=136)throw new IOException("Peer data size");
                        System.arraycopy(unhex(line.substring(0,130)),0,point,0,65);
                        digits=line.substring(130);phase=2;
                    }else require(line.toString().equals("OK"));
                }else if(bytes[0]==1){
                    input.readFully(point);byte[] confirm=new byte[6];
                    input.readFully(confirm);digits=new String(confirm,StandardCharsets.US_ASCII);phase=2;
                }else require(input.readUnsignedByte()==1);
            }
        }
        public byte[] read(int index){
            reads++;
            if(index==1){byte[] b=phase==3?status(wire):new byte[20];b[0]=1;b[1]=(byte)phase;return b;}
            if(index==7){
                byte[] b=detail(wire);
                if(retry){b[1]--;retry=false;}
                return b;
            }
            int k=(index-3)*17;
            return Arrays.copyOfRange(point,k,Math.min(k+17,65));
        }
    }
    public static void main(String[] args)throws Exception{
        boolean pipe=args.length==2&&"--pipe".equals(args[1]);
        PrintStream log=pipe?System.err:System.out;
        List<String> lines=Files.readAllLines(Paths.get(args[0]));
        List<byte[]> test=new ArrayList<>();
        long now=100000L;
        for(String line:lines){
            byte[] w=unhex(line);test.add(w);
            Reading r=new Reading(status(w),detail(w),null,now);
            require(r.matched);
            require(Arrays.stream(r.metrics(now+7501)).allMatch("—"::equals));
            Reading next=new Reading(status(w),detail(w),r,now+7700);
            require(!next.fresh(now+7700));
            byte[] stale=detail(w);stale[1]++;
            require(!new Reading(status(w),stale,r,now).fresh(now));
            for(int len=0;len<20;len++){
                final int l=len;
                reject(()->new Reading(Arrays.copyOf(status(w),l),detail(w),null,now));
                reject(()->new Reading(status(w),Arrays.copyOf(detail(w),l),null,now));
            }
        }
        require(test.size()==8);
        byte[] w=test.get(7);
        Reading r=new Reading(status(w),detail(w),null,now);
        require(r.fresh(now+7000)&&!r.fresh(now+7001));
        require(Arrays.equals(r.metrics(now),new String[]{"79","23.6","51.0","1012.0","128.4","88.2","174"}));
        require(r.grade(now).equals("校准 3/3")&&r.supply().endsWith("3.910 V"));
        byte[] b=status(w),e=detail(w);
        require(new Reading(status(test.get(0)),detail(test.get(0)),null,now).metrics(now)[1].equals("-3.9"));
        require(new Reading(status(test.get(2)),detail(test.get(2)),null,now).status(now).contains("恢复"));
        for(int i=0;i<8;i++){
            byte[] t=e.clone();
            if(i==0)t[16]=4;if(i==1)t[3]=0;if(i==2)t[2]|=16;if(i==3)t[2]|=128;
            if(i==4)t[1]++;if(i==5)t[7]=50;if(i==6)t[15]=127;if(i==7)t[5]=50;
            require(!new Reading(b,t,null,now).fresh(now));
        }
        b[3]|=4;b[18]=4;require(new Reading(b,e,null,now).outcome().contains("保存失败"));
        b[18]=5;require(new Reading(b,e,null,now).outcome().contains("连接失败"));
        b[18]=3;reject(()->new Reading(b,e,null,now));
        log.println("PASS 8 production packets, units, 320 truncations, timing, mismatches, Wi-Fi replies");
        String[] names={"x","山岚-样机","01234567890123456789012345678901"};
        String[] words={"00000000","测试数据123!","012345678901234567890123456789012345678901234567890123456789012"};
        for(int a=0;a<36;a++)for(int p=0;p<67;p++){
            String name=new String(new char[a]).replace('\0','s'),pass=new String(new char[p]).replace('\0','x');
            if(a>0&&a<=32&&p>=8&&p<=63)require(Pairing.credentials(name,pass).length==2+a+p);
            else reject(()->Pairing.credentials(name,pass));
        }
        reject(()->Pairing.credentials("十个汉字之后多一个字字",words[0]));
        reject(()->Pairing.credentials(names[0],"abcdefgh\u0000"));
        reject(()->Pairing.credentials(names[0],"\ud80512345678"));
        try(Pairing fresh=new Pairing()){
            require(!fresh.accept(now));
            reject(()->fresh.protect(new byte[20],now));
        }
        log.println("PASS 2412 name/password boundaries, malformed UTF-16, embedded NUL, no early consent");
        if(args.length==1)return;
        Process peer=pipe?null:new ProcessBuilder(Arrays.copyOfRange(args,1,args.length)).redirectError(ProcessBuilder.Redirect.INHERIT).start();
        try{
            for(int i=0;i<12;i++){
                Device d=new Device(peer,w);
                try(Session s=new Session(d)){
                    reject(s::sample);reject(s::confirm);
                    require(s.begin().equals(d.digits));
                    require(d.parts==4&&!s.boardReady());
                    reject(s::confirm);reject(s::sample);d.phase=3;
                    require(s.boardReady());reject(s::sample);
                    byte[] refuse=Pairing.credentials(names[0],words[0]);
                    reject(()->s.submit(refuse));require(Arrays.equals(refuse,new byte[refuse.length]));
                    s.confirm();reject(s::confirm);
                    int n=d.reads;d.retry=true;
                    require(s.sample().matched&&d.reads==n+4);
                    byte[] buf=Pairing.credentials(names[i%3],words[i%3]);
                    s.submit(buf);
                    require(Arrays.equals(buf,new byte[buf.length]));
                    require(d.parts==4+(buf.length+28+16)/17);
                    reject(()->s.submit(new byte[15]));
                    d.time+=300000;
                    reject(s::sample);
                }
            }
            if(peer!=null)require(peer.waitFor(20,TimeUnit.SECONDS)&&peer.exitValue()==0);
        }finally{if(peer!=null&&peer.isAlive())peer.destroyForcibly();}
        log.println("PASS 12 JCA to firmware Mbed TLS round trips, bilateral consent, 17-byte packets, retry, one-shot, expiry");
    }
}
