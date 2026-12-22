package dev.inkcard.link;

import android.hardware.usb.*;
import android.os.SystemClock;
import java.io.*;
import java.util.*;
import java.util.regex.*;
import static dev.inkcard.link.Card.*;

/** GATT and CDC-ACM share the session framing used by the LAN service. */
final class Radio {
    static final class Bluetooth implements Channel.Wire {
        final GattPort port;
        int tx;
        Bluetooth(GattPort port){this.port=port;}
        public void write(byte[] b,boolean hello)throws Exception {
            if(hello)tx=tx%255+1;
            for(int p=0;p<b.length;p+=18){
                int n=Math.min(18,b.length-p);
                byte[] part=new byte[n+2];part[0]=(byte)tx;part[1]=(byte)(p/18);
                System.arraycopy(b,p,part,2,n);port.writeField(8,part);
            }
        }
        public byte[] read(int count,int timeout)throws Exception{
            long due=port.now()+timeout;byte[] a=new byte[count];
            for(int p=0;p<count;){
                require(port.now()<due,"等待蓝牙应答超时，请重新打开设备管理");
                byte[] fragment=port.read(8);
                if(fragment.length==0||fragment[0]==0){port.pause(38);continue;}
                int n=Math.min(18,count-p);
                require(fragment.length==n+2&&u(fragment,0)==tx&&u(fragment,1)*18==p,"蓝牙分片顺序不连续");
                System.arraycopy(fragment,2,a,p,n);p+=n;
            }
            return a;
        }
        public void close(){port.close();}
    }
    static boolean matches(UsbDevice d){return d!=null&&d.getVendorId()==0x1a86&&d.getProductId()==0x55d3;}
    static final class Cable implements Channel.Wire {
        private final UsbDeviceConnection connection;
        private UsbInterface data,control;
        private UsbEndpoint in,out;
        private volatile boolean stopped;
        private static final Pattern RECORD=Pattern.compile("IK([HR])([0-6])=([a-fA-F0-9]+)");
        Cable(UsbManager mgr,UsbDevice dev)throws Exception{
            require(matches(dev)&&mgr.hasPermission(dev),"请先授权卡片的 USB 接口");
            connection=mgr.openDevice(dev);require(connection!=null,"USB 接口已被占用");
            try{
                // CH343 on this board exposes a CDC communications interface
                // followed by a bulk data pair. Never touch DTR, RTS or reset.
                for(int i=0;i<dev.getInterfaceCount();i++){
                    UsbInterface iface=dev.getInterface(i);
                    if(iface.getInterfaceClass()==UsbConstants.USB_CLASS_COMM)control=iface;
                    if(iface.getInterfaceClass()!=UsbConstants.USB_CLASS_CDC_DATA)continue;
                    UsbEndpoint input=null,output=null;
                    for(int j=0;j<iface.getEndpointCount();j++){
                        UsbEndpoint ep=iface.getEndpoint(j);
                        if(ep.getType()!=UsbConstants.USB_ENDPOINT_XFER_BULK)continue;
                        if(ep.getDirection()==UsbConstants.USB_DIR_IN)input=ep;else output=ep;
                    }
                    if(input!=null&&output!=null){in=input;out=output;data=iface;break;}
                }
                require(control!=null&&data!=null,"未检测到 CDC 串口，请改用蓝牙或 Wi-Fi");
                require(connection.claimInterface(control,true)&&connection.claimInterface(data,true),"获取 USB 串口失败");
                byte[] rate={0,(byte)0xc2,1,0,0,0,8};
                require(connection.controlTransfer(0x21,0x20,0,control.getId(),rate,7,1500)==7,"设置 115200 串口失败");
            }catch(Exception e){close();throw e;}
        }
        private void line(String s)throws Exception{
            byte[] b=utf(s+"\r\n");int p=0;
            while(p<b.length){
                require(!stopped,"已断开 USB");
                int n=connection.bulkTransfer(out,b,p,b.length-p,2000);
                require(n>0,"USB 串口写入失败");p+=n;
            }
            Thread.sleep(46);
        }
        public void write(byte[] b,boolean hello)throws Exception{
            if(hello){
                // Discard only bytes already buffered on this interface.
                byte[] previous=new byte[512];
                for(int i=0;i<12&&connection.bulkTransfer(in,previous,previous.length,8)>0;i++){}
                line("");
                if(b[3]=='P')for(int p=4;p<b.length;p+=32)
                    line("ap_cmd inkmu.p"+(p-4)/32+Upgrade.hex(Arrays.copyOfRange(b,p,Math.min(b.length,p+32))));
                line("ap_cmd inkmu.h"+Character.toLowerCase((char)b[3]));
            }else for(int p=0;p<b.length;p+=32)
                line("ap_cmd inkmu."+p/32+Upgrade.hex(Arrays.copyOfRange(b,p,Math.min(b.length,p+32))));
        }
        public byte[] read(int count,int timeout)throws Exception{
            byte[] a=new byte[count],buf=new byte[1024];int have=0;
            long due=SystemClock.elapsedRealtime()+timeout;String carry="";
            String wanted=count==69?"H":"R";
            while(SystemClock.elapsedRealtime()<due){
                require(!stopped,"USB 已断开");
                int n=connection.bulkTransfer(in,buf,buf.length,220);
                if(n<=0)continue;
                carry+=new String(buf,0,n,java.nio.charset.StandardCharsets.US_ASCII);
                int end=carry.lastIndexOf('\n');
                if(end<0){if(carry.length()>8192)carry="";continue;}
                Matcher m=RECORD.matcher(carry.substring(0,end));carry=carry.substring(end+1);
                while(m.find()){
                    if(!wanted.equals(m.group(1)))continue;
                    int j=Integer.parseInt(m.group(2)),p=j*32;
                    String body=m.group(3);
                    if(p>=count||body.length()!=Math.min(32,count-p)*2)continue;
                    for(int i=0;i<body.length();i+=2){
                        byte value=(byte)Integer.parseInt(body.substring(i,i+2),16);
                        require((have&(1<<j))==0||a[p+i/2]==value,"USB 分片冲突");a[p+i/2]=value;
                    }
                    have|=1<<j;
                    if(have==(1<<((count+31)/32))-1)return a;
                }
            }
            throw new Card.ShortUsbFrame();
        }
        public synchronized void close(){
            if(stopped)return;stopped=true;
            if(data!=null)connection.releaseInterface(data);
            if(control!=null)connection.releaseInterface(control);
            connection.close();
        }
    }
}
