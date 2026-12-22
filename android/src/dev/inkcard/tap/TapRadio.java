package dev.inkcard.tap;

import android.app.Activity;
import android.nfc.NdefMessage;
import android.nfc.NfcAdapter;
import android.nfc.Tag;
import android.nfc.tech.Ndef;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import java.io.IOException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/** Android reader mode is enabled only while the foreground owner has
 * explicitly requested a single tap. All tag I/O is off the main thread. */
final class TapRadio {
    interface Callback {
        void result(TagFlow.Snapshot read,TagFlow.Review review,String error);
    }
    static final int READ=1,PROBE=2,WRITE=3;
    final NfcAdapter adapter;
    private final Activity activity;
    private final Handler main=new Handler(Looper.getMainLooper());
    private final ExecutorService io=Executors.newSingleThreadExecutor();
    private final Memory example=new Memory();
    private volatile long epoch,deadline;
    private volatile boolean active;
    private volatile Ndef current;
    private boolean claimed,demo,readerEnabled;
    private int mode;
    private Callback callback;
    private TagFlow.Draft draft;
    private TagFlow.Review plan;
    private boolean owner,replace;
    private final Runnable timeout=()->failTimeout();

    private static class Memory implements TagFlow.Port {
        byte[] sample;
        Memory(){
            try {sample=TagFlow.draft(TagFlow.TEXT,"23.6°C  51.0% RH  IAQ 79").message;}
            catch(Exception e){throw new AssertionError(e);}
        }
        public synchronized TagFlow.Snapshot read(){
            return new TagFlow.Snapshot(new byte[]{1,2,3,4},sample,872,true);
        }
        public synchronized void write(byte[] value){sample=value.clone();}
    }
    private static class Device implements TagFlow.Port {
        private final Ndef ndef;
        Device(Ndef n){ndef=n;}
        public TagFlow.Snapshot read() throws Exception {
            // getCachedNdefMessage() is the original discovery snapshot.
            NdefMessage message=ndef.getNdefMessage();
            return new TagFlow.Snapshot(ndef.getTag().getId(),message==null?null:message.toByteArray(),
                                       ndef.getMaxSize(),ndef.isWritable());
        }
        public void write(byte[] value) throws Exception {
            ndef.writeNdefMessage(new NdefMessage(value));
        }
    }
    TapRadio(Activity host){
        activity=host;
        NfcAdapter n=null;
        try {n=NfcAdapter.getDefaultAdapter(host);} catch(RuntimeException ignored){}
        adapter=n;
    }
    boolean available(){
        try{return adapter!=null && adapter.isEnabled();}catch(RuntimeException e){return false;}
    }
    boolean busy(){return active;}
    boolean writing(){return active && mode==WRITE && claimed;}
    void stop(){
        active=false;
        ++epoch;
        main.removeCallbacks(timeout);
        draft=null;plan=null;callback=null;
        if(readerEnabled){
            try {adapter.disableReaderMode(activity);}catch(RuntimeException ignored){}
            readerEnabled=false;
        }
        Ndef device=current;
        if(device!=null)new Thread(()->close(device),"ink-tap-stop").start();
    }
    void destroy(){stop();io.shutdownNow();}
    private void failTimeout(){
        if(active)finish(epoch,null,null,writing()?"操作超时，写入结果未确认，请重新读取。":"等待超时，已停止感应。");
    }
    void listen(int op,boolean simulate,TagFlow.Draft d,TagFlow.Review review,
                boolean owns,boolean overwrite,Callback cb){
        stop();
        final long key=epoch;
        mode=op;demo=simulate;draft=d;plan=review;
        owner=owns;replace=overwrite;claimed=false;
        callback=cb;active=true;
        long now=SystemClock.elapsedRealtime();
        deadline=review!=null?review.until:now+TagFlow.WINDOW;
        if(now>=deadline){failTimeout();return;}
        main.postDelayed(timeout,deadline-now);
        if(demo)return;
        if(!available()){
            finish(key,null,null,"未检测到可用的 NFC，请检查手机设置。");return;
        }
        try{
            int flags=NfcAdapter.FLAG_READER_NFC_A|NfcAdapter.FLAG_READER_NFC_B|
                NfcAdapter.FLAG_READER_NFC_F|NfcAdapter.FLAG_READER_NFC_V|
                NfcAdapter.FLAG_READER_NO_PLATFORM_SOUNDS;
            adapter.enableReaderMode(activity,tag->main.post(()->claim(key,tag)),flags,null);
            readerEnabled=true;
        }catch(RuntimeException e){
            finish(key,null,null,"无法启动 NFC，请保持应用在前台。");
        }
    }
    void simulate(){
        if(demo && active)claim(epoch,null);
    }
    private static void close(Ndef n){
        try{n.close();}catch(IOException|RuntimeException ignored){}
    }
    private void claim(final long key,Tag tag){
        if(!active || claimed || key!=epoch || (tag==null)!=demo)return;
        if(SystemClock.elapsedRealtime()>=deadline){failTimeout();return;}
        claimed=true;
        final boolean virtual=demo,owns=owner,overwrite=replace;
        final int op=mode;
        final TagFlow.Draft d=draft;
        final TagFlow.Review checked=plan;
        final TagFlow.Scope scope=new TagFlow.Scope(){
            public boolean live(){return active && epoch==key && clock()<deadline;}
            public long clock(){return SystemClock.elapsedRealtime();}
        };
        io.execute(()->{
            Ndef link=null;
            try{
                if(!scope.live()){post(key,null,null,"会话已结束。");return;}
                TagFlow.Port port;
                if(virtual)port=example;
                else{
                    link=Ndef.get(tag);
                    if(link==null){post(key,null,null,"请使用已格式化的普通 NDEF 标签。");return;}
                    current=link;
                    if(!scope.live()){post(key,null,null,"会话已结束。");return;}
                    link.connect();
                    port=new Device(link);
                }
                if(op==WRITE){
                    TagFlow.Snapshot stored=TagFlow.commit(checked,port,scope);
                    post(key,stored,null,null);
                }else{
                    TagFlow.Snapshot seen=port.read();
                    if(!scope.live()){post(key,null,null,"读取超时。");return;}
                    if(op==PROBE){
                        TagFlow.Review permit=TagFlow.review(seen,d,owns,overwrite,scope.clock());
                        post(key,null,permit,null);
                    }else post(key,seen,null,null);
                }
            }catch(TagFlow.Stop e){post(key,null,null,e.getMessage());}
            catch(Exception e){post(key,null,null,op==WRITE?"未确认写入结果，请重新读取。":"读取未完成，请移开手机后再贴近。");}
            finally{
                if(link!=null){current=null;close(link);}
            }
        });
    }
    private void post(long key,TagFlow.Snapshot s,TagFlow.Review review,String why){
        main.post(()->finish(key,s,review,why));
    }
    private void finish(long key,TagFlow.Snapshot s,TagFlow.Review review,String error){
        if(!active || key!=epoch)return;
        Callback recipient=callback;
        stop();
        recipient.result(s,review,error);
    }
}
