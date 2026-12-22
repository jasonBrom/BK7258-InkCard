package dev.inkcard.link;

import java.io.IOException;
import static dev.inkcard.link.Card.*;

/** J017 remains on TF. The downloaded CSV has the same thirteen integer
 * columns as the desktop importer, including the original sample CRCs. */
final class Capture {
    static final String[] STATES={"空闲","已排队","采集中","批次间恢复","已完成","已停止","已中止"};
    static final String[] WHY={"","计划参数不支持","请回到空气主页，等传感器恢复","请插入 TF 卡","电量不足或电压未知",
        "TF 写入失败","任务校验失败","已停止","有效周期不足","读取超时","未找到任务","编号已存在","批次间恢复超时"};
    static final String[] HP={"未选择","HP-354","HP-501","两条曲线轮换"};
    private static final int[][] TICKS={{},{5,2,10,30,5,5,5,5,5,5},{24,2,22,2,22,24,24,24,24,24}};
    final Card card;
    Capture(Card c){card=c;}
    static String id(int value){return value==0?"—":fmt("J%07X",value);}
    static boolean valid(int id,int hp,int cycles,int repeat,int tag){
        return id>0&&id<0x10000000&&hp>=1&&hp<=3&&(cycles==200||cycles>=1&&cycles<=60)
            &&repeat>=1&&repeat<=48&&tag>=0&&tag<=2;
    }
    static byte[] request(int op,int id) {
        byte[] b=packet(op,0,0);b[0]='J';put(b,4,id);copy(b,176,utf("INKJOB01"));return b;
    }
    static final class State {
        final int phase,id,hp,cycles,repeat,tag,batch,count,reason,completed,rejected;
        final boolean tf,ready;
        State(byte[] a)throws IOException {
            phase=u(a,3);id=get(a,4);hp=u(a,8);cycles=u(a,9);repeat=u(a,10);tag=u(a,11);
            batch=u(a,12);count=u(a,13);reason=u(a,14);ready=a[15]!=0;
            completed=word(a,20);rejected=word(a,22);tf=a[27]!=0;
            require(phase<STATES.length&&hp<=3,"任务状态不匹配");
        }
        boolean running(){return phase>=1&&phase<=3;}
        String info(){return STATES[phase]+"    "+Capture.id(id)+(id==0?"":"    "+HP[hp]+"\n第 "+batch+" 批    "
            +completed+" 轮有效    "+rejected+" 轮剔除")+(reason>0&&reason<WHY.length?"\n"+WHY[reason]:"");}
    }
    State status()throws Exception{return new State(card.send(request(0,0)));}
    State stop(int id)throws Exception{
        require(id>0&&id<0x10000000,"请输入有效的任务号");
        State s=new State(card.send(request(2,id)));require(s.id==id,"任务号不一致");return s;
    }
    State start(int id,int hp,int cycles,int repeat,int tag)throws Exception{
        require(valid(id,hp,cycles,repeat,tag),"任务参数越界");
        byte[] q=request(1,id);q[8]=(byte)hp;q[9]=(byte)cycles;q[10]=(byte)repeat;q[11]=(byte)tag;
        put(q,16,(int)(System.currentTimeMillis()/1000));
        State s=new State(card.send(q));require(s.id==id,"任务号不一致");return s;
    }
    private byte[] read(int id,int segment,int row,int part)throws Exception{
        byte[] q=request(3,id);q[12]=(byte)segment;q[13]=(byte)row;q[14]=(byte)part;
        byte[] a=card.send(q);
        require(get(a,4)==id&&u(a,32)==segment&&u(a,33)==row&&u(a,34)==part,"采集数据应答错位");
        return a;
    }
    static final class Batch {
        final byte[] csv;
        final int hp,count;
        final boolean partial;
        Batch(StringBuilder lines,int hp,int count,boolean partial){
            csv=utf(lines.toString());this.hp=hp;this.count=count;this.partial=partial;
        }
    }
    Batch fetch(int id,int segment,Progress progress)throws Exception{
        require(id>0&&id<0x10000000&&segment>=1&&segment<=96,"任务或批次编号有误");
        byte[] header=read(id,0,0,0);
        require("J017".equals(string(header,40,4))&&get(header,44)==id&&get(header,48)!=0
            &&crc(header,40,16)==get(header,56),"采集任务清单损坏");
        int hp=u(header,52),goal=u(header,53),repeat=u(header,54),tag=u(header,55);
        require(valid(id,hp,goal,repeat,tag)&&segment<=repeat*(hp==3?2:1),"批次超出任务范围");
        if(hp==3)hp=segment%2!=0?1:2;
        byte[] meta=read(id,segment,0,0);int count=u(meta,35);
        require(count>0&&count<=goal&&u(meta,36)==hp&&u(meta,37)==tag,"批次信息不符");
        progress.tick(0,count);
        StringBuilder lines=new StringBuilder();byte[] raw=new byte[200];
        int prevSeq=0,prevMs=0,prevIdx=0;
        for(int i=1;i<=count;i++){
            byte[] a=read(id,segment,i,0),b=read(id,segment,i,1);
            int crc=get(a,36);
            require(u(a,35)==count&&u(b,35)==count&&crc==get(b,36),"读取时批次发生变化，请稍后重试");
            System.arraycopy(a,40,raw,0,100);System.arraycopy(b,40,raw,100,100);
            require(crc(raw)==crc,"采样 CRC 校验失败");
            int seq=word(raw,0);
            for(int j=0;j<10;j++){
                int p=j*20,ms=get(raw,p+2),temp=(short)word(raw,p+6),rh=word(raw,p+8),pa=get(raw,p+10)&0xffffff,
                    gas=get(raw,p+13),index=u(raw,p+18);
                require(seq>0&&seq==word(raw,p)&&u(raw,p+17)==j&&u(raw,p+19)==tag,"采样编号、步骤或标签不符");
                require(temp>=-4000&&temp<=8500&&rh<=10000&&pa>=30000&&pa<=110000&&gas>0&&gas<=110000000,"采样值越界");
                if(i!=1||j!=0){
                    int ticks=TICKS[hp][j],missed=j==0?seq-prevSeq-1:0,skipped=missed*(hp==1?77:192);
                    long elapsed=unsigned(ms-prevMs);
                    require(missed>=0&&((index-prevIdx)&255)==((ticks+skipped)&255)&&elapsed>0&&
                        Math.abs(elapsed-(ticks+skipped)*140L)<=115+ticks*140/8+(int)(skipped*4.2),"加热步骤或采样时间不连续");
                }
                lines.append("1,1,").append(id).append(',').append(seq).append(',').append(j).append(',').append(index)
                    .append(',').append(unsigned(ms)).append(',').append(temp).append(',').append(rh).append(',').append(pa)
                    .append(',').append(gas).append(',').append(tag).append(',').append(unsigned(crc)).append('\n');
                prevSeq=seq;prevMs=ms;prevIdx=index;
            }
            progress.tick(i,count);
        }
        return new Batch(lines,hp,count,meta[38]!=0||goal!=200&&count<goal);
    }
}
