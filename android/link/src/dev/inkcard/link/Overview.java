package dev.inkcard.link;

import android.graphics.Typeface;
import android.view.*;
import android.widget.*;
import java.io.IOException;
import java.util.*;
import static dev.inkcard.link.Card.*;
import static dev.inkcard.link.ManagerActivity.*;

final class Overview {
    final ManagerActivity app;
    static final String[] METRICS={"室内空气指数","温度","相对湿度","大气压","估算海拔","TVOC 等效","eCO₂ 估算","气体电阻"};
    static final String[] UNITS={"IAQ","°C","%","hPa","m","ppb","ppm","kΩ"};
    static final String[] GRADES={"优","良","中","较差","差","很差","极差"};
    int metric;
    Overview(ManagerActivity a){app=a;}
    static Air demo(int i){
        byte[] b=packet(0,0,1);put(b,4,0x40002);put(b,8,i+1);put(b,12,650);put(b,16,63);put(b,20,1);
        put(b,24,3910);put(b,28,2440+(int)(Math.sin(i/9.0)*14));put(b,32,5035+(int)(Math.sin(i/22.0)*140));
        put(b,36,101256+(int)(Math.cos(i/20.0)*13));put(b,40,147800+(int)(Math.cos(i/9.0)*4700));
        put(b,44,580+(int)(105*Math.sin(i/16.7+.58)+24*Math.sin(i/7.0)+11*Math.sin(i/2.9)));
        put(b,48,143+(int)(12*Math.cos(i/24.0)));put(b,52,713+(int)(60*Math.cos(i/22.0)));
        put(b,56,11+(int)(2*Math.sin(i/50.0)));put(b,60,2400000+3000*i);
        b[67]=3;b[69]=9;b[77]=2;put(b,72,101325);
        try{return new Air(b);}catch(IOException ex){throw new AssertionError(ex);}
    }
    static Air turn(Air current,int key){
        byte[] b=current.raw.clone();
        if(key>=0&&key<8){b[64]=(byte)key;b[65]=0;}
        if(key==10){b[64]=0;b[65]=1;}
        if(key==16){b[64]=0;b[65]=25;}
        if(key==11||key==18){b[64]=1;b[65]=2;}
        if(key==15){b[64]=3;b[65]=0;}
        try{return new Air(b);}catch(IOException ex){throw new AssertionError(ex);}
    }
    static int grade(Air a){
        if(!a.valid(2))return -1;
        int value=Math.round(get(a.raw,44)/10f),j=0;
        for(int top:new int[]{50,100,150,200,250,350,500}){if(value>=0&&value<=top)return j;j++;}
        return -1;
    }
    String reading(int i){return app.stale?"—":app.state.metric(i);}
    void show(){
        ManagerActivity a=app;
        a.headingPage("设备概览",a.simulated?"DEMO  /  01":"BME690  /  01");
        LinearLayout top=a.panel(13);
        LinearLayout row=a.stack(false),left=a.stack(true);
        TextView name=a.text(METRICS[0],16,FG,true);
        left.addView(name);TextView sub=a.text("",12,DIM,false);
        left.addView(sub,a.fill(4));row.addView(left,a.weighted());
        TextView value=a.text("",45,FG,true);value.setTypeface(Typeface.create("sans-serif-condensed",Typeface.BOLD));
        row.addView(value);
        TextView grade=a.text("",17,FG,true);grade.setPadding(a.dp(8),a.dp(4),a.dp(8),a.dp(4));
        LinearLayout.LayoutParams wrap=new LinearLayout.LayoutParams(-2,-2);wrap.leftMargin=a.dp(8);
        row.addView(grade,wrap);top.addView(row);
        TextView[] bands=new TextView[7];View[] bars=new View[7];LinearLayout scale=a.stack(false);
        for(int i=0;i<7;i++){
            LinearLayout cell=a.stack(true);cell.setPadding(a.dp(1),0,a.dp(1),0);bars[i]=new View(a);
            cell.addView(bars[i],new LinearLayout.LayoutParams(-1,a.dp(5)));
            bands[i]=a.text(GRADES[i],11,DIM,false);bands[i].setGravity(Gravity.CENTER);
            cell.addView(bands[i],a.fill(5));scale.addView(cell,a.weighted());
        }
        top.addView(scale,a.fill(15));
        TextView note=a.label(top,"",11);note.setTextSize(12);
        a.rule(top,13,LIGHT);
        TextView[] readings=new TextView[7];
        int columns=a.getResources().getConfiguration().screenWidthDp<358||a.getResources().getConfiguration().fontScale>1.14?2:3;
        for(int i=1;i<7;i+=columns){
            LinearLayout metrics=a.stack(false);
            for(int j=i;j<columns+i;j++){
                int k=j;
                LinearLayout cell=a.stack(true);cell.setMinimumHeight(a.dp(61));
                cell.addView(a.text(METRICS[j],12,DIM,false));
                readings[j]=a.text("—",19,FG,true);readings[j].setTypeface(Typeface.create("sans-serif-condensed",Typeface.BOLD));
                cell.addView(readings[j],a.fill(4));metrics.addView(cell,a.weighted());
                cell.setOnClickListener(v->{metric=k;a.refreshView.run();});
                cell.setFocusable(true);
            }
            top.addView(metrics,a.fill(12));
            if(i+columns<7)a.rule(top,1,SOFT);
        }
        a.rule(top,0,LIGHT);TextView gas=a.label(top,"",10);gas.setTextSize(13);
        LinearLayout trend=a.panel(12);
        a.title(trend,"变化趋势","近 5 分钟");
        TextView select=a.action("",WHITE,FG,()->a.choices("选择趋势",METRICS,i->{metric=i;a.refreshView.run();}));
        select.setTextSize(14);select.setMinHeight(a.dp(45));select.setPadding(a.dp(10),0,a.dp(10),0);
        Drawing.Plot plot=new Drawing.Plot(a);
        trend.addView(select,a.fill(11));
        LinearLayout.LayoutParams chart=a.fill(10);chart.height=a.dp(136);trend.addView(plot,chart);
        TextView trendNote=a.label(trend,"",11);trendNote.setTextSize(12);
        a.both(trend,"读数说明",()->a.alert("读数说明","轻点测量值切换曲线。IAQ 反映室内气体变化，校准等级 0–3。海拔根据气压估算，TVOC 和 eCO₂ 为等效估算。扫描和恢复期间，缺失点不会连线。"),
            "导出 CSV",this::export);
        LinearLayout device=a.panel(12);a.title(device,"卡片状态","DEVICE");
        TextView screen=a.label(device,"",12);
        a.row(device,"遥控与外观预览","进入",()->a.select(REMOTE));
        a.refresh(()->{
            Air data=a.state;int band=a.stale?-1:grade(data);
            sub.setText("IAQ    /    校准 "+(a.stale?"—":u(data.raw,67))+" / 3");
            value.setText(reading(0));grade.setText(band<0?"—":GRADES[band]);grade.setBackgroundColor(band<0?SOFT:LIME);
            grade.setTextSize(band>=5?14:17);
            for(int j=0;j<7;j++){
                bars[j].setBackgroundColor(j==band?FG:SOFT);
                bands[j].setTextColor(j==band?FG:DIM);bands[j].getPaint().setFakeBoldText(j==band);
            }
            note.setText(a.simulated?"示例数据  ·  连接后切换为实测":a.stale||!data.fresh()?"读数过期，等待更新":
                data.paused?"气体扫描或散热中":"BME690   /   序号 "+unsigned(data.seq)+"    "+(get(data.raw,12)/1000)+" 秒前采样");
            for(int i=1;i<7;i++){
                String s=reading(i)+" "+UNITS[i];android.text.SpannableString rich=new android.text.SpannableString(s);
                rich.setSpan(new android.text.style.RelativeSizeSpan(.61f),s.length()-UNITS[i].length(),s.length(),0);
                readings[i].setText(rich);readings[i].setTextColor(i==metric?OLIVE:FG);
            }
            gas.setText("气体电阻    "+reading(7)+" kΩ");gas.setOnClickListener(v->{metric=7;a.refreshView.run();});
            select.setText(METRICS[metric]+"    "+reading(metric)+" "+UNITS[metric]+"    ⌄");
            select.setContentDescription("选择趋势");plot.metric=metric;plot.invalidate();
            plot.setContentDescription(METRICS[metric]+"近 5 分钟趋势");
            trendNote.setText(a.simulated?"模拟曲线，仅供预览":"本次已记录 "+a.history.size()+" 个时点    /    缺测留空");
            screen.setText(data.screen()+"    /    "+data.supply());
        });
    }
    void export(){
        if(app.simulated){app.needDevice();return;}
        StringBuilder rows=new StringBuilder("received_unix_ms,sequence,age_ms,flags,iaq,temp_c,rh_pct,hpa,est_m,tvoc_ppb,eco2_ppm,gas_kohm,battery_mv\n");
        for(int i=0;i<app.history.size();i++){
            Air a=app.history.get(i);
            rows.append(app.received.get(i)).append(',').append(unsigned(a.seq)).append(',').append(unsigned(get(a.raw,12))).append(',').append(a.flags);
            for(int j=0;j<8;j++){String s=a.metric(j);rows.append(',');if(!"—".equals(s))rows.append(s);}
            rows.append(',').append(a.volts).append('\n');
        }
        app.save("inkcard-readings.csv","text/csv",utf(rows.toString()));
    }
    void remote(){
        ManagerActivity a=app;a.headingPage("设备遥控","CONTROL  /  02");
        LinearLayout p=a.panel(13);
        TextView text=a.text("",18,FG,true);p.addView(text);
        Drawing.Model model=new Drawing.Model(a);LinearLayout.LayoutParams lp=a.fill(11);lp.height=a.dp(238);p.addView(model,lp);
        a.label(p,"拖动旋转 · 轻点复位    /    页面示意",10).setTextSize(12);
        String[] names={"空气质量","相框","小智助手","电子书","气体识别","设备状态","游戏","控制中心","海拔计","空气趋势"};
        int[] commands={0,1,2,3,4,5,6,7,16,10};
        TextView[] choice=new TextView[10];
        for(int k=0;k<names.length;k+=2){
            LinearLayout r=a.stack(false);
            for(int i=k;i<k+2;i++){
                int action=commands[i];TextView v=a.action(names[i],WHITE,FG,()->a.command(action,0));choice[i]=v;
                v.setTextSize(14);v.setMinHeight(a.dp(46));r.addView(v,a.weighted());
                if(i==k)r.addView(new Space(a),new LinearLayout.LayoutParams(a.dp(8),0));
            }
            p.addView(r,a.fill(8));
        }
        a.refresh(()->{
            text.setText(a.state.screen()+(a.simulated?"    /    预览":a.stale?"    /    已离线":"    /    当前页面"));
            int current=a.state.view==25?8:a.state.view==1?9:a.state.page;
            for(int i=0;i<choice.length;i++){
                choice[i].setBackground(a.solid(current==i?LIME:WHITE,current==i?FG:LINE));
                choice[i].setSelected(current==i);
            }
            model.invalidate();
        });
        LinearLayout q=a.panel(12);a.title(q,"翻页与显示","EPD");
        a.both(q,"上一页",()->a.command(12,0),"下一页",()->a.command(13,0));
        a.both(q,"打开书籍",()->a.command(15,0),"切换轮播",()->a.command(18,0));
        a.label(q,"翻页用于已打开的相册、书籍或趋势。小智需在按键模式下才能远程打开。",10);
        a.row(q,"原厂清屏","一次全刷",()->a.confirm("清理残影","屏幕会闪动一次。","清屏",()->a.command(14,0)));
    }
}
