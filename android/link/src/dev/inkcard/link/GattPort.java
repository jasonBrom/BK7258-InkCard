package dev.inkcard.link;

import android.annotation.SuppressLint;
import android.bluetooth.*;
import android.bluetooth.le.*;
import android.content.Context;
import android.os.Build;
import android.os.ParcelUuid;
import android.os.SystemClock;
import java.io.IOException;
import java.util.*;
import java.util.concurrent.*;

/** One foreground scan and at most one GATT connection. Only called after
 * the nearby device grant. No persistent identifiers or background service. */
@SuppressLint("MissingPermission")
final class GattPort implements Session.Port,BleWire.Port,AutoCloseable {
    private final Context context;
    private volatile boolean closed,connected;
    private volatile int frameWidth=20;
    private boolean negotiated;
    private volatile BluetoothGatt gatt;
    private volatile Operation current;
    private final CountDownLatch scanWait=new CountDownLatch(1);
    private final BluetoothGattCharacteristic[] fields=new BluetoothGattCharacteristic[9];
    private static UUID id(int n){
        return UUID.fromString("52a8000"+n+"-6386-45a5-94a2-a768b77e55b1");
    }
    static final class Choice {
        private final BluetoothDevice device;
        final int strength;
        Choice(ScanResult r){device=r.getDevice();strength=r.getRssi();}
    }
    GattPort(Context context){this.context=context.getApplicationContext();}
    @Override public long now(){return SystemClock.elapsedRealtime();}
    @Override public void pause(int ms)throws Exception{Thread.sleep(ms);active();}
    private void active() throws IOException {
        if(closed)throw new IOException("本次连接已结束。");
    }
    List<Choice> scan() throws Exception {
        active();
        BluetoothManager mgr=context.getSystemService(BluetoothManager.class);
        BluetoothAdapter ad=mgr==null?null:mgr.getAdapter();
        if(ad==null)throw new IOException("此手机没有可用的蓝牙适配器。");
        if(!ad.isEnabled())throw new IOException("请先在系统设置里打开蓝牙。");
        BluetoothLeScanner le=ad.getBluetoothLeScanner();
        if(le==null)throw new IOException("无法开始扫描，请稍后重试。");
        Map<BluetoothDevice,Choice> seen=new ConcurrentHashMap<>();
        int[] error={0};
        ScanCallback cb=new ScanCallback(){
            @Override public void onScanResult(int type,ScanResult result){
                if(!closed&&result!=null&&result.getDevice()!=null){
                    ScanRecord r=result.getScanRecord();
                    if(r==null||r.getServiceUuids()==null||!r.getServiceUuids().contains(new ParcelUuid(id(0))))return;
                    seen.put(result.getDevice(),new Choice(result));
                }
            }
            @Override public void onBatchScanResults(List<ScanResult> items){
                for(ScanResult r:items)onScanResult(0,r);
            }
            @Override public void onScanFailed(int code){error[0]=code;scanWait.countDown();}
        };
        ScanFilter filter=new ScanFilter.Builder().setServiceUuid(new ParcelUuid(id(0))).build();
        ScanSettings cfg=new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build();
        active();
        le.startScan(Collections.singletonList(filter),cfg,cb);
        try{scanWait.await(4200,TimeUnit.MILLISECONDS);}finally{le.stopScan(cb);}
        active();
        if(error[0]!=0)throw new IOException("扫描暂不可用，请稍后重试。");
        List<Choice> list=new ArrayList<>(seen.values());
        list.sort((a,b)->Integer.compare(b.strength,a.strength));
        return list;
    }
    private static final class Operation {
        final int kind;
        final UUID id;
        final CountDownLatch ready=new CountDownLatch(1);
        private int status=-1;
        private byte[] data;
        Operation(int kind,int index){this.kind=kind;id=index==0?null:GattPort.id(index);}
        synchronized void complete(int value,byte[] bytes){
            if(ready.getCount()==0)return;
            status=value;data=bytes==null?null:bytes.clone();ready.countDown();
        }
    }
    private synchronized Operation start(int kind,int index)throws IOException{
        active();
        if(current!=null||kind!=0&&!connected)throw new IOException("蓝牙已断开。");
        return current=new Operation(kind,index);
    }
    private byte[] await(Operation task,boolean issued)throws Exception{
        try{
            if(!issued||!task.ready.await(task.kind==0?14:6,TimeUnit.SECONDS))
                throw new IOException("等待卡片超时。请将设备靠近，再重新配对。");
            active();
            if(task.status!=BluetoothGatt.GATT_SUCCESS||!connected)
                throw new IOException("蓝牙连接已中断或卡片已结束授权。");
            return task.data;
        }finally{if(task==current)current=null;}
    }
    private void done(BluetoothGatt source,int kind,UUID uuid,int result,byte[] data){
        Operation op=current;
        if(!closed&&source==gatt&&op!=null&&op.kind==kind&&Objects.equals(uuid,op.id))op.complete(result,data);
    }
    private final BluetoothGattCallback callback=new BluetoothGattCallback(){
        @Override public void onConnectionStateChange(BluetoothGatt g,int status,int state){
            synchronized(GattPort.this){
                if(g!=gatt||closed)return;
                if(status==BluetoothGatt.GATT_SUCCESS&&state==BluetoothProfile.STATE_CONNECTED){
                    connected=true;done(g,0,null,status,null);
                }else if(state==BluetoothProfile.STATE_DISCONNECTED||status!=BluetoothGatt.GATT_SUCCESS){
                    connected=false;
                    Operation op=current;
                    if(op!=null)op.complete(-1,null);
                }
            }
        }
        @Override public void onMtuChanged(BluetoothGatt g,int mtu,int status){
            if(g!=gatt||closed)return;
            if(status==BluetoothGatt.GATT_SUCCESS)frameWidth=Math.min(244,Math.max(20,mtu-3));
            done(g,4,null,BluetoothGatt.GATT_SUCCESS,null);
        }
        @Override public void onServicesDiscovered(BluetoothGatt g,int status){done(g,1,null,status,null);}
        @Override public void onCharacteristicRead(BluetoothGatt g,BluetoothGattCharacteristic c,int status){
            if(Build.VERSION.SDK_INT<33)done(g,2,c.getUuid(),status,c.getValue());
        }
        @Override public void onCharacteristicRead(BluetoothGatt g,BluetoothGattCharacteristic c,byte[] value,int status){
            done(g,2,c.getUuid(),status,value);
        }
        @Override public void onCharacteristicWrite(BluetoothGatt g,BluetoothGattCharacteristic c,int status){
            done(g,3,c.getUuid(),status,null);
        }
    };
    void connect(Choice selected)throws Exception{
        Operation op=start(0,0);
        synchronized(this){
            active();
            gatt=selected.device.connectGatt(context,false,callback,BluetoothDevice.TRANSPORT_LE);
        }
        await(op,gatt!=null);
        BluetoothGatt g=gatt;
        active();
        await(start(1,0),g.discoverServices());
        BluetoothGattService service=g.getService(id(0));
        if(service==null)throw new IOException("未找到山岚蓝牙服务。");
        fields[8]=service.getCharacteristic(id(8));
        for(int i=1;i<=7;i++){
            fields[i]=service.getCharacteristic(id(i));
            int expected=i==2?BluetoothGattCharacteristic.PROPERTY_WRITE:BluetoothGattCharacteristic.PROPERTY_READ;
            if(fields[i]==null||(fields[i].getProperties()&expected)==0)
                throw new IOException("请确认山岚版本，返回卡片连接页再试。");
        }
    }
    @Override public byte[] read(int index)throws Exception{
        if(index<1||index>8||index==2||fields[index]==null)throw new IOException("缺少管理通道，请升级到山岚 4.x。");
        BluetoothGatt g=gatt;
        Operation op=start(2,index);
        byte[] value=await(op,g.readCharacteristic(fields[index]));
        if(value==null||index!=8&&value.length==0||value.length>20)throw new IOException("卡片未返回有效数据。");
        return value;
    }
    @Override public void write(byte[] data)throws Exception{
        writeField(2,data);
    }
    @Override public int width()throws Exception{
        if(!negotiated){
            active();negotiated=true;
            BluetoothGatt g=gatt;
            Operation op=start(4,0);
            // Some Android stacks accept the request but never call back.
            // Losing the MTU hint must not prevent the 20-byte path.
            try{
                if(g.requestMtu(247))op.ready.await(5,TimeUnit.SECONDS);
                active();
                if(!connected)throw new IOException("协商传输长度时蓝牙已断开。");
            }finally{if(current==op)current=null;}
        }
        return frameWidth;
    }
    @Override public byte[] next()throws Exception{return read(8);}
    @Override public void send(byte[] data,boolean fast)throws Exception{writeField(8,data,fast);}
    void writeField(int index,byte[] data)throws Exception{writeField(index,data,false);}
    private void writeField(int index,byte[] data,boolean fast)throws Exception{
        if((index!=2&&index!=8)||fields[index]==null||data.length<(index==8?3:4)||data.length>(index==8&&data.length>0&&data[0]==0?frameWidth:20))
            throw new IOException("未找到管理通道，请在卡片设置中打开「连接设备」。");
        BluetoothGatt g=gatt;
        BluetoothGattCharacteristic c=fields[index];
        Operation op=start(3,index);
        int kind=fast&&(c.getProperties()&BluetoothGattCharacteristic.PROPERTY_WRITE_NO_RESPONSE)!=0?
            BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE:BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT;
        boolean ok;
        if(Build.VERSION.SDK_INT>=33)ok=g.writeCharacteristic(c,data,kind)==BluetoothStatusCodes.SUCCESS;
        else{c.setWriteType(kind);ok=c.setValue(data)&&g.writeCharacteristic(c);}
        await(op,ok);
    }
    @Override public void close(){
        BluetoothGatt g;
        synchronized(this){
            if(closed)return;
            closed=true;connected=false;
            scanWait.countDown();g=gatt;gatt=null;
            if(current!=null)current.complete(-1,null);
        }
        if(g!=null){
            try{g.disconnect();}catch(RuntimeException ignored){}
            try{g.close();}catch(RuntimeException ignored){}
        }
    }
}
