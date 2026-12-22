package dev.inkcard.link;

import java.util.*;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/** Decode one status / air pair. Instances are immutable across UI updates. */
final class Reading {
    static final int LIFE=7500, CLIMATE=1, IAQ=2, TVOC=4, STATIC=8, RECOVERY=16, HEAT=32, TAIL=64, RAW=128;
    static final String EMPTY="—";
    final int rev,wifi,mv,error,power,flags,grades;
    final boolean ack,matched;
    final long at;
    final int t,h,pa,gas,iaq,stationary,voc;
    static int phase(byte[] b){
        if(b==null||b.length!=20||b[0]!=1||b[1]<1||b[1]>3||b[18]<0||b[18]>5||(b[18]>=1&&b[18]<=3))
            throw new IllegalArgumentException();
        return b[1];
    }
    static String tenths(int value){
        int v=Math.abs(value);return (value<0?"-":"")+(v/10)+"."+(v%10);
    }
    static String hundredths(int x){return tenths((x<0?-1:1)*((Math.abs(x)+5)/10));}
    private static boolean bit(int mask,int flag){return (mask&flag)!=0;}
    Reading(byte[] base,byte[] detail,Reading prior,long readStart){
        if(phase(base)!=3||detail==null||detail.length!=20||detail[0]!=1)throw new IllegalArgumentException();
        ByteBuffer b=ByteBuffer.wrap(base).order(ByteOrder.LITTLE_ENDIAN);
        ByteBuffer e=ByteBuffer.wrap(detail).order(ByteOrder.LITTLE_ENDIAN);
        rev=base[19]&255;wifi=base[2]&255;error=base[18]&255;
        int f=base[3]&255;
        ack=bit(f,4);mv=b.getShort(16)&65535;
        t=b.getShort(4);h=b.getShort(6)&65535;pa=b.getInt(8);gas=b.getInt(12);
        int m=detail[2]&255,age=e.getShort(4)&65535;
        int supply=detail[16]&255;
        grades=detail[3]&255;iaq=e.getShort(6)&65535;stationary=e.getInt(8);voc=e.getInt(12);
        boolean has=bit(f,1)&&t>=-4000&&t<=8500&&h<=10000&&pa>=30000&&pa<=110000;
        boolean good=(detail[1]&255)==rev && bit(m,CLIMATE)==has && bit(f,1)==has &&
            (f&~7)==0 && (!bit(f,2)||(has&&gas>0&&gas<=110000000)) &&
            (age<=LIFE||(age==65535&&m==0)) && supply<=3 &&
            (!bit(m,RECOVERY)||m==RECOVERY) && (!bit(m,RAW)||!bit(m,14)) &&
            (!bit(m,STATIC|TVOC)||bit(m,IAQ)) &&
            (!bit(m,IAQ)||((grades&3)>0&&iaq<=5000)) &&
            (!bit(m,STATIC)||((grades&48)>0&&stationary>=0&&stationary<=10000000)) &&
            (!bit(m,TVOC)||((grades&12)>0&&voc>=0&&voc<=10000000));
        matched=good;flags=good?m:0;power=good?supply:-1;
        long sample=readStart-age;
        if(prior!=null&&prior.rev==rev&&prior.at!=Long.MIN_VALUE)sample=Math.min(sample,prior.at);
        at=good&&age!=65535?sample:prior!=null&&prior.rev==rev?prior.at:Long.MIN_VALUE;
        unavailable=!good||age==65535;
        gasReady=good&&bit(f,2);
    }
    private final boolean unavailable,gasReady;
    boolean fresh(long now){return !unavailable&&!bit(flags,RECOVERY)&&now>=at&&now-at<=LIFE;}
    String status(long now){
        if(!matched)return "读数正在同步";
        if(bit(flags,RECOVERY))return "传感器恢复中";
        if(unavailable)return "等待有效样本";
        if(!fresh(now))return "数据已过期";
        String how=bit(flags,RAW)?"原始测量":bit(flags,HEAT)?"供电补偿中":bit(flags,TAIL)?"扫描后平滑":"最近测量";
        long age=now-at;
        return how+"  /  "+(age<1000?"刚刚":(age/1000)+" 秒前")+(bit(flags,CLIMATE)?"":"  ·  温湿度暂缓");
    }
    String grade(long now){
        if(!fresh(now))return "等待更新";
        return bit(flags,IAQ)?"校准 "+(grades&3)+"/3":bit(flags,RAW)?"原始模式":"暂未就绪";
    }
    String[] metrics(long now){
        String[] v=new String[7];Arrays.fill(v,EMPTY);
        if(!fresh(now))return v;
        if(bit(flags,IAQ))v[0]=Integer.toString((iaq+5)/10);
        if(bit(flags,CLIMATE)){
            v[1]=hundredths(t);v[2]=hundredths(h);v[3]=hundredths(pa);
            if(gasReady)v[4]=tenths((gas+50)/100);
        }
        if(bit(flags,STATIC))v[5]=tenths(stationary);
        if(bit(flags,TVOC))v[6]=Integer.toString(voc);
        return v;
    }
    String supply(){
        String volts=mv>0&&mv<=6200?String.format(Locale.ROOT,"%d.%03d V",mv/1000,mv%1000):EMPTY;
        return (power<0?"供电":power==3?"充电中":power==1?"USB 供电":"电池供电")+"   "+volts;
    }
    String network(){
        return wifi==4?"连接中":wifi==5?"已连接":wifi==6?"连接失败":"离线";
    }
    String outcome(){
        if(!ack)return "";
        if(error==4)return "已联网，保存失败。重启后需要重新设置。";
        if(error==5||wifi==6)return "新网络连接失败。请检查名称、密码和信号，再重新配对。";
        if(wifi==5)return "卡片已接入新网络并保存设置。";
        if(wifi==4)return "卡片正在连接网络，请等待约 35 秒。";
        return "卡片已接收，正在等待联网。";
    }
}
