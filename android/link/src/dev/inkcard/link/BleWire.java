package dev.inkcard.link;

import java.io.IOException;
import static dev.inkcard.link.Card.*;

/** Numbered management fragments, plus the separate large OTA record channel.
 * Keep the first fragment of an early encrypted response until Upgrade reads it. */
final class BleWire implements Channel.Wire {
    interface Port {
        int width() throws Exception;
        void send(byte[] b,boolean fast) throws Exception;
        byte[] next() throws Exception;
        long now();
        void pause(int ms)throws Exception;
        void close();
    }
    private final Port port;
    private int tx;
    private byte[] queued;
    private boolean reliable;
    BleWire(Port port){this.port=port;}

    public void write(byte[] b,boolean hello)throws Exception{
        if(hello){tx=tx%255+1;queued=null;reliable=false;}
        for(int p=0;p<b.length;p+=18){
            int n=Math.min(18,b.length-p);
            byte[] part=new byte[n+2];part[0]=(byte)tx;part[1]=(byte)(p/18);
            System.arraycopy(b,p,part,2,n);port.send(part,false);
        }
    }
    public byte[] read(int count,int timeout)throws Exception{
        long due=port.now()+timeout;byte[] a=new byte[count];
        for(int p=0;p<count;){
            require(port.now()<due,"等待蓝牙应答超时，请重新打开「连接设备」");
            byte[] f=queued==null?port.next():queued;
            queued=null;
            if(f.length==0||f[0]==0){port.pause(38);continue;}
            int n=Math.min(18,count-p);
            require(f.length==n+2&&u(f,0)==tx&&u(f,1)*18==p,"蓝牙分片顺序不连续");
            System.arraycopy(f,2,a,p,n);p+=n;
        }
        return a;
    }
    boolean block(int seq,byte[] data)throws Exception{
        int pos=0,loss=0;
        require(seq>=0&&seq<850&&data.length>16&&data.length<=4112&&queued==null,"蓝牙数据块无效");
        long due=port.now()+42000;
        int width=port.width();
        require(width>=20&&width<=244,"蓝牙 MTU 异常");
        while(port.now()<due){
            while(pos<data.length){
                require(port.now()<due,"蓝牙传输超时，请靠近卡片重试");
                int n=Math.min(data.length-pos,(reliable?20:width)-6);
                byte[] f=new byte[n+6];
                f[1]=(byte)tx;f[2]=(byte)seq;f[3]=(byte)(seq>>8);
                f[4]=(byte)pos;f[5]=(byte)(pos>>8);
                System.arraycopy(data,pos,f,6,n);port.send(f,!reliable);pos+=n;
            }
            byte[] a=port.next();
            if(a.length==0||a.length==2&&a[0]==0&&a[1]==0){port.pause(12);continue;}
            if(u(a,0)==tx){queued=a;return true;}
            require(a.length==8&&a[0]==0&&a[1]=='U'&&u(a,2)==tx&&a[3]==1,"蓝牙进度不匹配");
            int next=word(a,4),have=word(a,6);
            if(next==seq+1&&have==0)return false;
            require(next==seq&&have<=data.length,"蓝牙分块序号不符");
            if(have==data.length){port.pause(8);continue;}
            require(++loss<=12,"连续丢包，请靠近卡片重试");
            pos=have;
            if(loss>=3)reliable=true;
            port.pause(20);
        }
        throw new IOException("蓝牙传输超时，请保持应用在前台");
    }
    public void close(){port.close();}
}
