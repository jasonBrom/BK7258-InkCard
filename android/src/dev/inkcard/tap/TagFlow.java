package dev.inkcard.tap;

import java.net.URI;
import java.nio.ByteBuffer;
import java.nio.charset.Charset;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.Locale;

/** One public NDEF Text, HTTPS URI or the exact InkCard companion entry.
 * No card-specific commands. Both physical and demonstration tags go through
 * this class. The physical port always reads the tag, never the OS cache. */
final class TagFlow {
    static final int TEXT=1, URL=2, LINK=3, EMPTY=4, OTHER=5;
    static final String CONNECT="inkcard://connect";
    static final long WINDOW=30_000;
    static final class Stop extends Exception {
        Stop(String s) { super(s); }
    }
    static class Value {
        final int kind;
        final String text;
        Value(int k,String v){ kind=k; text=v; }
        String label(){
            switch(kind){
                case TEXT:return "文字";
                case URL:return "网址";
                case LINK:return "伴侣入口";
                case EMPTY:return "空标签";
                default:return "其他记录";
            }
        }
    }
    static final class Draft extends Value {
        final byte[] message;
        final int bytes;
        final boolean tf;
        Draft(int k,String s,byte[] m,boolean portable,int n){
            super(k,s);message=m;tf=portable;bytes=n;
        }
    }
    private static void check(boolean ok,String why) throws Stop {
        if(!ok)throw new Stop(why);
    }
    private static boolean allowed(String text,boolean lines){
        for(int i=0;i<text.length();){
            int c=text.codePointAt(i);
            i+=Character.charCount(c);
            if(lines && (c=='\n'||c=='\r'||c=='\t'))continue;
            if(Character.isISOControl(c)||Character.getType(c)==Character.FORMAT ||
                (c>=0xd800 && c<=0xdfff)||c==0x2028||c==0x2029||c==0x00ad)return false;
        }
        return true;
    }
    private static String address(String text,boolean allowHttp) throws Stop {
        try {
            URI u=new URI(text);
            String scheme=u.getScheme();
            if(("https".equalsIgnoreCase(scheme)||(allowHttp && "http".equalsIgnoreCase(scheme))) &&
                u.getHost()!=null && !u.getHost().endsWith(".") && u.getUserInfo()==null &&
                u.getPort()<=65535 && u.getPort()!=0 && !text.contains("\\") &&
                text.toLowerCase(Locale.ROOT).startsWith(scheme.toLowerCase(Locale.ROOT)+"://")) {
                return scheme.toLowerCase(Locale.ROOT)+u.toASCIIString().substring(scheme.length());
            }
        } catch(Exception ignored) {}
        throw new Stop("请使用完整的 HTTPS 地址，不含账号、密码或空格。");
    }
    static Draft draft(int kind,String input) throws Stop {
        check(kind>=TEXT && kind<=LINK,"请选择内容类型。");
        String value=kind==LINK?CONNECT:input;
        check(value!=null && !value.trim().isEmpty(),"请输入要写入的内容。");
        check(allowed(value,false),"请使用单行文字，移除隐藏字符。");
        if(kind==URL)value=address(value,false);
        byte[] body=value.getBytes(StandardCharsets.UTF_8);
        check(body.length<=840,"内容超过 840 字节，请缩短。");
        boolean text=kind==TEXT;
        int drop=kind==URL?8:0,extra=text?3:1;
        int len=body.length-drop+extra;
        boolean brief=len<256;
        byte[] buf=new byte[len+(brief?4:7)];
        ByteBuffer out=ByteBuffer.wrap(buf);
        out.put((byte)(brief?0xd1:0xc1)).put((byte)1);
        if(brief)out.put((byte)len); else out.putInt(len);
        if(text)out.put((byte)'T').put((byte)2).put((byte)'z').put((byte)'h');
        else out.put((byte)'U').put((byte)(kind==URL?4:0));
        out.put(body,drop,body.length-drop);
        boolean tf=kind==LINK || (text?
            body.length<=38 && value.codePointCount(0,value.length())==value.length() &&
            !value.startsWith("http://") && !value.startsWith("https://") && !value.equals(CONNECT):
            body.length<=48 && value.matches("https://[a-zA-Z0-9.-]+([/?#].*)?"));
        return new Draft(kind,value,buf,tf,body.length);
    }
    private static String decode(byte[] raw,int start,Charset cs) throws Exception {
        String s=cs.newDecoder().decode(ByteBuffer.wrap(raw,start,raw.length-start)).toString();
        if(s.startsWith("\ufeff"))s=s.substring(1);
        if(s.length()==0||!allowed(s,true))throw new IllegalArgumentException();
        return s;
    }
    static Value inspect(byte[] raw) {
        if(raw.length==0 || Arrays.equals(raw,new byte[]{(byte)0xd0,0,0}))
            return new Value(EMPTY,"尚无内容");
        Value other=new Value(OTHER,"仅支持一条普通文字、网址或伴侣入口。此记录仅供查看。");
        if(raw.length<5 || raw.length>4096 || raw[1]!=1)return other;
        int h=raw[0]&255;
        if(h!=0xd1 && h!=0xc1)return other;
        boolean brief=h==0xd1;
        int header=brief?4:7;
        if(raw.length<=header)return other;
        int len=brief?raw[2]&255:ByteBuffer.wrap(raw,2,4).getInt();
        if(len!=raw.length-header)return other;
        int flag=raw[header]&255;
        try {
            if(raw[header-1]=='T' && (flag&64)==0){
                int start=header+1+(flag&63);
                if(start>=raw.length)return other;
                for(int i=header+1;i<start;i++){
                    int c=raw[i]&255;
                    if(!(c=='-'||(c>='A' && c<='Z')||(c>='a' && c<='z')||(c>='0' && c<='9')))return other;
                }
                return new Value(TEXT,decode(raw,start,(flag&128)!=0?StandardCharsets.UTF_16:StandardCharsets.UTF_8));
            }
            if(raw[header-1]=='U' && flag<5){
                String[] prefix={"","http://www.","https://www.","http://","https://"};
                String v=prefix[flag]+decode(raw,header+1,StandardCharsets.UTF_8);
                if(v.equals(CONNECT))return new Value(LINK,v);
                if(!allowed(v,false))return other;
                return new Value(URL,address(v,true));
            }
        } catch(Exception ignored) {}
        return other;
    }

    static final class Snapshot {
        private final byte[] id,message;
        final int room,n;
        final boolean writable;
        final Value value;
        Snapshot(byte[] tagId,byte[] raw,int size,boolean canWrite){
            id=tagId==null?new byte[0]:tagId.clone();
            message=raw==null?new byte[0]:raw.clone();
            n=message.length; room=size; writable=canWrite;
            value=inspect(message);
        }
        boolean exact(Snapshot b){
            return room==b.room && writable==b.writable && Arrays.equals(id,b.id) && Arrays.equals(message,b.message);
        }
        boolean sameBody(byte[] payload){return Arrays.equals(message,payload);}
        boolean hasIdentity(){return id.length>0;}
    }
    interface Port {
        Snapshot read() throws Exception;
        void write(byte[] data) throws Exception;
    }
    interface Scope {
        boolean live();
        long clock();
    }
    static final class Review {
        final Snapshot old;
        final Draft next;
        private final byte[] expected;
        final long until;
        private boolean consumed;
        private Review(Snapshot s,Draft d,long now){
            old=s;next=d;expected=d.message.clone();until=now+WINDOW;
        }
    }
    static Review review(Snapshot s,Draft d,boolean owner,boolean replace,long now) throws Stop {
        check(owner,"请先确认这是自己的普通标签。");
        check(s.hasIdentity(),"无法在两次感应间识别同一标签，已停止。");
        check(s.writable,"这是只读标签，无法改写。");
        check(s.value.kind!=OTHER,"该标签包含其他类型的记录，已保护原内容。");
        check(d.message.length<=s.room,"可用容量不足，需要 "+d.message.length+" B。");
        check(!s.sameBody(d.message),"标签中已有相同内容，无需再次写入。");
        check(replace || s.value.kind==EMPTY,"标签已有内容。请先读取，核对后再允许覆盖。");
        return new Review(s,d,now);
    }
    static Snapshot commit(Review plan,Port tag,Scope scope) throws Stop {
        synchronized(plan){
            check(!plan.consumed,"本次确认已失效，请重新检查标签。");
            plan.consumed=true;
        }
        boolean writing=false;
        try {
            check(scope.live() && scope.clock()<plan.until,"确认已过期，未写入。");
            Snapshot seen=tag.read();
            check(plan.old.exact(seen),"标签、内容或状态已变化，未写入。");
            check(Arrays.equals(plan.next.message,plan.expected),"草稿已变化，未写入。");
            check(scope.live() && scope.clock()<plan.until,"已停止，未写入。");
            writing=true;
            tag.write(plan.expected.clone());
            Snapshot actual=tag.read();
            check(Arrays.equals(actual.id,seen.id) && actual.sameBody(plan.expected),
                  "写后回读不一致，请移开手机再重新读取。");
            return actual;
        } catch(Stop e){throw e;}
        catch(Exception e){
            throw new Stop(writing?"写入结果未确认，请重新读取。":"未读到同一标签，未写入。");
        }
    }
}
