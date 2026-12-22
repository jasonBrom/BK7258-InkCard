package dev.inkcard.link;

import java.io.IOException;
import java.util.Arrays;
import static dev.inkcard.link.Card.*;
import static dev.inkcard.link.Channel.*;

/** Wi-Fi and BLE update. Inspect and rehearse are read-only on the firmware partition.
 * Installation is deliberately never retried after sending the commit frame. */
final class Upgrade {
    static final String TARGET="INK-BK7258-462000-RBL1";
    static final int MAX=3400*1024;
    static final String[] ERRORS={"","版本或设备不符","请检查外部供电和分区","卡片忙，请回到空气主页",
        "内存不足","传输中断","设备校验失败","没有收到确认","OTA 分区回读失败"};
    static String hex(byte[] bytes){
        StringBuilder text=new StringBuilder();
        for(byte x:bytes)text.append(Character.forDigit((x>>4)&15,16)).append(Character.forDigit(x&15,16));
        return text.toString();
    }
    static final class Image {
        final int version;
        final byte[] data,sha;
        Image(String target,String file,int version,int size,String checksum,byte[] b)throws Exception{
            this.version=version;
            require(TARGET.equals(target)&&"app_pack.rbl".equals(file)&&version>>>16==4&&size==b.length&&size>96&&
                size<=MAX&&"RBL".equals(string(b,0,3))&&b[3]==0&&b[4]==2&&b[5]==1&&"app".equals(string(b,12,4))&&b[15]==0,
                "请选择山岚 4.x 显示版的清单和 app_pack.rbl");
            sha=hash(b);require(hex(sha).equalsIgnoreCase(checksum),"固件与清单的 SHA-256 不符");
            int raw=get(b,84);
            require(raw>1280*1024&&raw<=4160*1024&&get(b,88)==size-96&&get(b,92)==crc(b,0,92)&&
                get(b,76)==crc(b,96,size-96),"固件头或内容 CRC 不符");
            data=b;
        }
    }
    static final class Result {
        final int version;
        final boolean external;
        Result(Channel.Session s,int phase,int length)throws Exception{
            byte[] raw=s.wire.read(48,phase==2?240000:20000);
            byte[] a=crypt(s.aes,false,'R',phase,0,raw);
            require(a.length==32&&"IKU1".equals(string(a,0,4))&&a[4]==phase,"OTA 应答不匹配");
            checkError(u(a,5),ERRORS);
            require(a[7]!=0&&big(a,16)==MAX&&big(a,12)==length,"设备分区或长度不匹配");
            version=big(a,8);external=a[6]!=0;
        }
        String info(){return ver(version)+"   /   "+(external?"USB 供电":"电池供电");}
    }
    static Result run(Channel link,Image image,boolean install,Progress progress)throws Exception{
        return run(link,image,install,progress,false);
    }
    static Result run(Channel link,Image image,boolean install,Progress progress,boolean direct)throws Exception{
        boolean ble=link.radio instanceof BleWire;
        require(link.dial!=null||ble,"请通过蓝牙或 Wi-Fi 连接设备");
        require(!install||image!=null,"请先选择升级包");
        link.endStream();
        if(ble){
            Air state=new Card(link).air();
            require(state.firmware>=0x40003,"蓝牙升级需要 4.0.3 或更新固件");
            if(image!=null)require(state.page==0&&state.view==0&&state.power&&(state.flags&192)==0,
                "请接入 USB 电源，回到空气主页，等采集结束");
        }
        byte[] data=image==null?new byte[0]:image.data,sha=hash(data);
        require(image==null||Arrays.equals(image.sha,sha),"文件内容发生变化");
        try(Channel.Session s=link.new Session(null)){
            byte[] q=new byte[192];q[0]='U';q[1]=(byte)(install?2:image==null?0:1);be(q,4,data.length);
            if(image!=null)be(q,8,image.version);
            copy(q,12,utf(TARGET));copy(q,40,sha);
            s.wire.write(crypt(s.aes,true,'C',0,0,q),false);
            Result start=new Result(s,0,data.length);
            if(image==null)return start;
            require(!install||start.external&&start.version<image.version,"请接入 USB，只能安装更高版本");
            for(int i=0;i<data.length;i+=4096){
                int end=Math.min(data.length,i+4096);
                byte[] block=crypt(s.aes,true,'D',0,i,Arrays.copyOfRange(data,i,end));
                if(ble){
                    if(((BleWire)s.wire).block(i/4096,block)){
                        if(end!=data.length){
                            new Result(s,1,data.length);
                            throw new IOException("设备提前结束传输");
                        }
                    }
                }else s.wire.write(block,false);
                progress.tick(end,data.length);
            }
            Result ready=new Result(s,1,data.length);
            if(!install)return ready;
            require(ready.external&&ready.version<image.version,"提交前供电或版本检查未通过");
            try{
                s.wire.write(crypt(s.aes,true,'A',0,0,sha),false);
                Result received=new Result(s,2,data.length);
                // The AP terminates on reboot. Only a new connection can
                // confirm the running version. Never retry a submitted image.
                if(direct||ble)return received;
            }catch(Exception e){throw new IOException("未收到安装回执。请保持供电并查询版本，勿重复提交",e);}
        }
        // Never repeat the update during reboot. Only the signed-in status
        // request is repeated and the next running version must match.
        for(int attempt=0;attempt<17;attempt++){
            Thread.sleep(5000);
            try{
                Result current=run(link,null,false,progress);
                if(current.version==image.version)return current;
            }catch(InterruptedException e){throw e;}catch(Exception ignored){}
        }
        throw new IOException("设备已收包，未确认新版本启动。请保持供电并重新连接查询版本");
    }
}
