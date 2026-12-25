package dev.inkcard.link;

import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.net.Uri;
import android.text.InputType;
import android.widget.*;
import java.io.IOException;
import java.security.SecureRandom;
import java.util.Locale;
import static dev.inkcard.link.Card.*;
import static dev.inkcard.link.ManagerActivity.*;

/** The device owns each sampling plan. No automatic start, no implicit retry
 * after a missing receipt and no reuse of a validation batch for training. */
final class Laboratory {
    final ManagerActivity a;
    int profile=1,tag=0,repeat=1,goal=200;
    final String[] tags={"未标记","背景空气","目标样品"};
    final String[] states={"尚未运行","识别中","已识别","没有可用模型","文件格式不符","模型配置错误","加热曲线不匹配",
        "传感器异常","有效数据不足","未知气味","电量不足","已取消","采集完成"};
    Laboratory(ManagerActivity activity){a=activity;}
    private void guides(){
        final String base="https://www.bosch-sensortec.com/software/bme/docs/";
        final String[] urls={"https://github.com/jasonBrom/BK7258-InkCard/blob/main/docs/lab.md",
            base+"overview/getting-started.html",base+"process-steps/record-data.html"};
        a.choices("采集与训练",new String[]{"山岚训练教程","博世咖啡实验","博世采集指南"},i->{
            try{a.startActivity(new Intent(Intent.ACTION_VIEW,Uri.parse(urls[i])));}
            catch(ActivityNotFoundException | SecurityException e){a.alert("请用浏览器打开",urls[i]);}
        });
    }
    void show(){
        a.headingPage("气体实验室","LAB  /  04");
        LinearLayout state=a.panel(14);a.title(state,"采集任务","BME690");
        TextView current=a.label(state,"",11);
        TextView stop=a.action("停止任务",WHITE,RUST,this::stop);state.addView(stop,a.fill(10));
        LinearLayout form=a.panel(12);a.title(form,"离线采集","TF");
        a.row(form,"加热曲线",Capture.HP[profile],()->a.choices("选择加热曲线",new String[]{"HP-354","HP-501","两条曲线轮换"},i->{
            profile=i+1;a.select(LAB);
        }));
        a.row(form,"样品标记",tags[tag],()->a.choices("选择标记",tags,i->{tag=i;a.select(LAB);}));
        a.row(form,"每批目标",goal==200?"30 分钟":goal+" 轮",()->a.choices("采集长度",new String[]{"30 分钟","5 轮","10 轮","20 轮","50 轮","自定义轮数"},i->{
            if(i==5)integer("每批轮数",goal==200?10:goal,60,n->goal=n);
            else{goal=new int[]{200,5,10,20,50}[i];a.select(LAB);}
        }));
        a.row(form,"重复次数",repeat+" 次",()->integer("重复次数",repeat,48,n->repeat=n));
        int batches=repeat*(profile==3?2:1);
        a.label(form,batches+" 批    /    "+(goal==200?(30*batches)+" 分钟":goal*batches+" 个有效周期")+"，另计恢复和补采时间。",8);
        TextView start=a.btn(form,"交给卡片采集",true,this::start);
        a.row(form,"采集与训练","山岚 / 博世",this::guides);
        LinearLayout fetch=a.panel(12);a.title(fetch,"导出采集数据","CSV");
        a.label(fetch,"按任务号下载，导出的 CSV 可在电脑端训练。",10);
        EditText id=a.field(fetch,"任务号，如 J0000001",a.job==null||a.job.id==0?"":Capture.id(a.job.id),InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS,8);
        EditText batch=a.field(fetch,"批次，从 1 开始","1",InputType.TYPE_CLASS_NUMBER,2);
        a.btn(fetch,"下载并校验批次",false,()->download(id.getText().toString(),batch.getText().toString()));
        LinearLayout inference=a.panel(12);a.title(inference,"识别与模型","MODEL");
        TextView outcome=a.label(inference,"",11);
        a.btn(inference,"用当前模型识别",true,()->{
            if(!a.requireHome())return;
            a.confirm("开始气体识别","将暂停空气采样，完成后需要散热。此轮不用于训练。","开始",()->a.command(17,0));
        });
        a.both(inference,"导出 TF 模型",()->a.library.download(MODEL,0,false),"导入模型",()->a.library.chooseRaw(MODEL,0));
        a.label(inference,"支持 ICM3 和 ICL1。更换前先导出 TF 卡上的模型。",12);
        a.refresh(()->{
            Capture.State s=a.job;
            current.setText(a.simulated?"连接前可先选采集参数。":a.stale?"连接中断，请重连核对任务":s==null?"正在读取任务…":s.info()
                +(s.tf?"":"\n未检测到 TF 卡")+(s.reason==0&&s.ready&&!s.running()?"\n就绪":""));
            stop.setVisibility(s!=null&&s.running()?android.view.View.VISIBLE:android.view.View.GONE);
            a.enable(start,!a.stale&&(s==null||!s.running()));
            if(!id.hasFocus()&&id.getText().length()==0&&s!=null&&s.id>0)id.setText(Capture.id(s.id));
            byte[] b=a.state.raw;
            int k=u(b,132);String label=string(b,144,32);
            outcome.setText(a.simulated?"等待连接":
                (k<states.length?states[k]:"状态未知")+(k==2&&!label.isEmpty()?"    "+label:"")
                +(get(b,136)==0?"":fmt("\n模型 %08X    记录 %d 轮",get(b,136),u(b,176)))+(a.stale?"    已离线":""));
        });
        a.poll();
    }
    void integer(String title,int value,int max,ManagerActivity.Done<Integer> save){
        LinearLayout p=a.stack(true);p.setPadding(a.dp(24),0,a.dp(24),0);
        EditText t=a.field(p,"范围 1–"+max,""+value,InputType.TYPE_CLASS_NUMBER,2);
        new android.app.AlertDialog.Builder(a).setTitle(title+"  1–"+max).setView(p).setNegativeButton("取消",null)
            .setPositiveButton("确定",(d,i)->{
                int n=t.length()==0?0:Integer.parseInt(t.getText().toString());
                if(n<1||n>max){a.alert("数值超出范围","请输入 1 到 "+max+" 的整数");return;}
                save.accept(n);a.select(LAB);
            }).show();
    }
    void start(){
        if(!a.requireHome())return;
        int id=new SecureRandom().nextInt(0xfffffff)+1;
        Capture c=new Capture(a.device);
        String details=Capture.id(id)+"    "+tags[tag]+" / "+Capture.HP[profile]+"\n"
            +(goal==200?"每批 30 分钟":"每批 "+goal+" 轮")+"，共 "+(profile==3?2*repeat:repeat)+" 批。\n采集时暂停空气监测，结果写入 TF。下发成功后可以断开手机，请保持供电。";
        a.confirm("确认开始采集",details,"开始采集",()->
            a.run("正在下发 "+Capture.id(id),()->c.start(id,profile,goal,repeat,tag),s->{a.job=s;a.select(LAB);}));
    }
    void stop(){
        if(!a.needDevice()||a.job==null||!a.job.running())return;
        int id=a.job.id;Capture c=new Capture(a.device);
        a.confirm("停止 "+Capture.id(id),"保留已完成的周期。未完成的批次需单独核对。","停止",()->
            a.run("请求停止任务",()->c.stop(id),s->{a.job=s;a.tell("已申请停止");a.poll();}));
    }
    void download(String name,String seg){
        if(!a.needDevice())return;
        String value=name.trim().toUpperCase(Locale.ROOT);
        if(!value.matches("J[0-9A-F]{7}")||!seg.matches("[1-9][0-9]?")){a.alert("编号无效","请填写 J 和 7 位十六进制任务号，批次从 1 开始。");return;}
        int id=Integer.parseInt(value.substring(1),16),segment=Integer.parseInt(seg);
        Capture c=new Capture(a.device);
        a.transfer("读取 "+value,()->c.fetch(id,segment,a::progress),b->{
            Runnable write=()->a.save(fmt("%s-B%03d-%s%s.csv",value,segment,Capture.HP[b.hp],b.partial?"-partial":""),"text/csv",b.csv);
            if(b.partial)a.confirm("批次未完整结束","有效 "+b.count+" 轮。文件名将标注 partial，导入前请核对。","导出",write);else write.run();
        });
    }
}
