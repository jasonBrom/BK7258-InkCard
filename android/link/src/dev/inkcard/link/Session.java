package dev.inkcard.link;

import java.io.IOException;
import java.util.Arrays;

/** A single connection. All GATT operations are serialized by the worker.
 * No device values are returned until both sides have confirmed. */
final class Session implements AutoCloseable {
    interface Port {
        void write(byte[] data) throws Exception;
        byte[] read(int index) throws Exception;
        long now();
        void pause(int ms) throws Exception;
    }
    private final Port port;
    private final Pairing pairing;
    private long limit;
    private volatile boolean board,accepted,sent,closed;
    private Reading prior;
    Session(Port p) throws Exception {
        port=p;
        pairing=new Pairing();
        limit=p.now()+120000;
    }
    private void check() throws IOException {
        if(closed||port.now()>=limit)throw new IOException("授权已结束，请重新配对。");
    }
    private void write(int kind,byte[] bytes) throws Exception {
        Pairing.packets(kind,bytes,part->{check();port.write(part);});
    }
    String begin() throws Exception {
        check();
        if(Reading.phase(port.read(1))!=1)throw new IOException("请重新打开卡片的「Wi-Fi 配网」页面。");
        write(1,pairing.point());
        int phase=1;
        for(int i=0;i<50&&phase==1;i++){
            port.pause(200);check();phase=Reading.phase(port.read(1));
        }
        if(phase!=2)throw new IOException("请重新配对，看到两边号码后再确认。");
        byte[] device=new byte[65];
        for(int i=0;i<4;i++){
            check();
            byte[] value=port.read(i+3);
            if(value==null||value.length!=(i==3?14:17))throw new IOException("卡片回复不完整。");
            System.arraycopy(value,0,device,i*17,value.length);
        }
        check();
        return pairing.exchange(device);
    }
    boolean boardReady() throws Exception {
        check();
        int phase=Reading.phase(port.read(1));
        if(phase==3){
            if(!board){
                long now=port.now();pairing.acknowledged(now);
                limit=now+300000;board=true;
            }
            return true;
        }
        if(board||phase!=2)throw new IOException("卡片已结束本次配对。");
        return false;
    }
    void confirm() throws Exception {
        check();
        if(!board||accepted||!boardReady()||!pairing.accept(port.now()))
            throw new IOException("请先在卡片确认号码。");
        accepted=true;
    }
    private byte[] status() throws Exception {
        check();if(!accepted)throw new IllegalStateException();
        byte[] b=port.read(1);
        if(Reading.phase(b)!=3)throw new IOException("卡片已断开连接。");
        return b;
    }
    Reading sample() throws Exception {
        Reading reading=null;
        for(int i=0;i<2;i++){
            long start=port.now();
            byte[] base=status();
            check();byte[] extra=port.read(7);check();
            reading=new Reading(base,extra,prior,start);
            if(reading.matched)break;
        }
        prior=reading;
        return reading;
    }
    void submit(byte[] clear) throws Exception {
        try{
            if(!accepted||sent)throw new IllegalStateException();
            byte[] s=status();
            if((s[3]&4)!=0)throw new IOException("卡片已收到一次网络配置，请勿重复发送。");
            byte[] message=pairing.protect(clear,port.now());sent=true;
            try{write(2,message);}finally{Arrays.fill(message,(byte)0);}
        }finally{Arrays.fill(clear,(byte)0);}
    }
    @Override public void close(){closed=true;pairing.close();prior=null;}
}
