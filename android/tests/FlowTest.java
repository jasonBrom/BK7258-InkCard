package dev.inkcard.tap;

import static dev.inkcard.tap.TagFlow.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.Arrays;
import java.util.Random;

public final class FlowTest {
    interface Attempt {void go() throws Exception;}
    static int failures;
    static void stop(Attempt call,String expected) throws Exception {
        try{call.go();throw new AssertionError("expected block: "+expected);}
        catch(Stop e){assert e.getMessage().contains(expected):e.getMessage();failures++;}
    }
    static class Virtual implements Port,Scope {
        byte[] id={4,7},mem=new byte[0];
        int capacity=872,reads,writes;
        boolean active=true,writable=true,failRead,failWrite,mismatch,interrupt,late;
        long now=1;
        public boolean live(){return active;}
        public long clock(){return now;}
        public Snapshot read() throws Exception{
            if(failRead)throw new java.io.IOException();
            reads++;
            if(reads==2 && interrupt)active=false;
            if(reads==2 && late)now+=WINDOW;
            return new Snapshot(id,mem,capacity,writable);
        }
        public void write(byte[] x) throws Exception {
            writes++;mem=x;
            if(mismatch)mem[mem.length-1]^=1;
            if(failWrite)throw new java.io.IOException();
        }
        Review inspectFirst(Draft d) throws Exception{return review(read(),d,true,true,now);}
    }
    static final Draft label,link;
    static {
        try{label=draft(TEXT,"山岚 / InkCard");link=draft(LINK,"");}
        catch(Stop e){throw new AssertionError(e);}
    }
    static void wire() throws Exception {
        for(int n=1;n<=840;n++){
            char[] content=new char[n];Arrays.fill(content,'s');
            String text=new String(content);
            Draft d=draft(TEXT,text);
            assert d.tf==(n<=38);
            assert d.message.length==(n+3+(n+3<256?4:7));
            Value v=inspect(d.message);
            assert v.kind==TEXT && v.text.equals(text);
            assert inspect(Arrays.copyOf(d.message,d.message.length-1)).kind==OTHER;
        }
        assert inspect(new byte[]{(byte)0xd0,0,0}).kind==EMPTY;
        assert inspect(new byte[]{(byte)0xd1,1,9,'T',(byte)130,'z','h',-1,-2,0x71,0x5c,-102,0x5c}).text.equals("山岚");
        assert inspect(new byte[]{(byte)0xd1,1,9,'T',(byte)130,'z','h',-2,-1,0x5c,0x71,0x5c,-102}).text.equals("山岚");
        assert inspect(new byte[]{(byte)0xd1,1,5,'T',(byte)130,'z','h',(byte)0xd9,7}).kind==OTHER;
        assert inspect(new byte[]{(byte)0xd1,1,5,'T',2,'z','h',(byte)0xc0,(byte)0x80}).kind==OTHER;
        assert inspect(label.message).text.equals(label.text) && inspect(link.message).kind==LINK;
        assert draft(TEXT,"山岚的空气").tf && !draft(TEXT,"𠀀").tf && !draft(TEXT,CONNECT).tf;
        assert draft(URL,"HTTPS://example.com/path").tf && !draft(URL,"https://example.com:8443/x").tf;
        assert inspect(draft(URL,"https://example.com/你好").message).text.equals("https://example.com/%E4%BD%A0%E5%A5%BD");
        for(String s:new String[]{"http://a","ftp://b","bad","https://example.com@site/","https://ex..io/","https://-bad","https://host..a","https://host:92120","https://x\\y","https://a b","inkcard://connect?x"})
            stop(()->draft(URL,s),"HTTPS");
        for(String s:new String[]{"abc\n","hi\u2066","a\u200b","a\ufeff","\ud800","ab\u0000","a\u2028","a\u202e"})
            stop(()->draft(TEXT,s),"隐藏");
        stop(()->draft(TEXT,new String(new char[841]).replace('\0','a')),"840");
        Random r=new Random(145);
        for(int n=0;n<24000;n++){
            byte[] x=new byte[r.nextInt(1184)];
            r.nextBytes(x);
            if(x.length>=8 && n%2==0){
                x[0]=(byte)(x.length>=260?193:209);x[1]=1;
                if(x.length>=260){x[2]=0;x[3]=0;x[4]=(byte)((x.length-7)/256);x[5]=(byte)(x.length-7);x[6]='T';}
                else {x[2]=(byte)(x.length-4);x[3]=(byte)(n%3==0?'U':'T');}
            }
            Value v=inspect(x);assert v!=null && v.text!=null;
        }
    }
    static void guards() throws Exception{
        Virtual target=new Virtual();
        stop(()->review(target.read(),label,false,true,1),"自己的");
        target.writable=false;stop(()->target.inspectFirst(label),"只读");target.writable=true;
        target.capacity=2;stop(()->target.inspectFirst(label),"不足");target.capacity=872;
        target.mem=new byte[]{1,2};stop(()->target.inspectFirst(label),"保护");
        target.mem=label.message.clone();
        stop(()->target.inspectFirst(label),"相同");
        stop(()->review(target.read(),link,true,false,1),"已有");
        target.id=null;stop(()->target.inspectFirst(link),"识别");
        assert target.writes==0;
        for(int i=0;i<14;i++){
            Virtual t=new Virtual();
            Draft draft=draft(TEXT,"山岚");
            Review review=t.inspectFirst(draft);
            assert t.writes==0 && t.reads==1;
            switch(i){
                case 0: t.active=false;break;
                case 1: t.interrupt=true;break;
                case 2: t.now+=WINDOW;break;
                case 3: t.late=true;break;
                case 4: t.writable=false;break;
                case 5: t.id[0]^=1;break;
                case 6: t.mem=link.message;break;
                case 7: t.capacity--;break;
                case 8: t.failRead=true;break;
                case 9: draft.message[1]^=1;break;
                case 10: t.failWrite=true;break;
                case 11: t.mismatch=true;break;
                case 12: t.now+=WINDOW-1;break;
                default:break;
            }
            if(i<12)stop(()->commit(review,t,t),i==10?"未确认":i==11?"回读":"未写入");
            else {
                Snapshot s=commit(review,t,t);
                assert s.value.text.equals(draft.text) && s.sameBody(draft.message) && t.reads==3;
            }
            assert t.writes==(i>=10?1:0);
            stop(()->commit(review,t,t),"失效");
            assert t.writes==(i>=10?1:0);
        }
    }
    static void fixture(Path p) throws Exception{
        try (java.io.DataOutputStream w=new java.io.DataOutputStream(Files.newOutputStream(p))){
            for(int i=1;i<=38;i++){
                char[] s=new char[i];Arrays.fill(s,'b');output(w,draft(TEXT,new String(s)));
            }
            for(int i=10;i<=48;i++){
                char[] s=new char[i-10];Arrays.fill(s,'w');output(w,draft(URL,"https://x/"+new String(s)));
            }
            for(String v:new String[]{"山岚","23.6°C  51.0% RH  IAQ 79","气压 1012 hPa","𠀀","夏天的风","水".repeat(200),"j".repeat(840)})
                output(w,draft(TEXT,v));
            output(w,link);
            output(w,draft(URL,"https://example.com/山岚"));
            output(w,draft(URL,"https://example.com/"+"z".repeat(820)));
        }
    }
    static void output(java.io.DataOutputStream w,Draft d) throws Exception{
        byte[] utf=d.text.getBytes(StandardCharsets.UTF_8);
        w.writeByte(d.kind);w.writeBoolean(d.tf);w.writeShort(utf.length);
        w.writeShort(d.message.length);w.write(utf);w.write(d.message);
    }
    public static void main(String[] args)throws Exception{
        if(!FlowTest.class.desiredAssertionStatus())throw new AssertionError("Run with -ea");
        wire();guards();fixture(Paths.get(args[0]));
        System.out.println("PASS 840 text sizes, 24000 NDEF inputs, UTF-16, two taps, cancel, wrong tag, write and readback. Blocks "+failures);
    }
}
