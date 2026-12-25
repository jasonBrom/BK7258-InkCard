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
    static final String[] RANGES={"0–50","51–100","101–150","151–200","201–250","251–350","351–500"};
    int metric;
    Overview(ManagerActivity a){app=a;}
    static Air demo(int i){
        byte[] b=packet(0,0,1);put(b,4,0x40103);put(b,8,i+1);put(b,12,650);put(b,16,63|16384);b[134]=1;b[135]=3;put(b,20,1);
        put(b,24,3910);put(b,28,2440+(int)(Math.sin(i/9.0)*14));put(b,32,5035+(int)(Math.sin(i/22.0)*140));
        put(b,36,101256+(int)(Math.cos(i/20.0)*13));put(b,40,147800+(int)(Math.cos(i/9.0)*4700));
        put(b,44,580+(int)(105*Math.sin(i/16.7+.58)+24*Math.sin(i/7.0)+11*Math.sin(i/2.9)));
        put(b,48,143+(int)(12*Math.cos(i/24.0)));put(b,52,713+(int)(60*Math.cos(i/22.0)));
        put(b,140,110+(int)(20*Math.sin(i/50.0)));put(b,56,Math.round(get(b,140)/10f));put(b,60,2400000+3000*i);
        b[67]=3;b[69]=0;b[77]=2;put(b,72,101325);
        try{return new Air(b);}catch(IOException ex){throw new AssertionError(ex);}
    }
    static void previewPanel(Air air,int[] prefs){
        // Keep the offline device model in step with panel_apply() on the card.
        int tone=prefs[6]==0?new int[]{2,5,6,7}[prefs[2]]:prefs[6];
        int gray=tone>=6?tone-5:0,book=Math.max(0,prefs[2]-1);
        air.raw[133]=(byte)prefs[5];
        air.raw[134]=(byte)(tone>=6?1:tone-1);
        air.raw[135]=(byte)(3|(gray<<2)|(book<<4));
    }
    static Air turn(Air current,int key,int value){
        byte[] b=current.raw.clone();
        if(key>=0&&key<8){b[64]=(byte)key;b[65]=(byte)(key==5?10:0);}
        if(key==10){b[64]=0;b[65]=1;}
        if(key==16){b[64]=0;b[65]=25;}
        if(key==11||key==18){b[64]=1;b[65]=2;}
        if(key==21&&current.canPrint()&&current.printPage()&&value>=0&&value<64&&(value&15)<5){
            b[65]=2;b[133]=(byte)(value>>4);b[134]=(byte)(value&15);b[135]&=3;
        }
        if(key==23&&current.canGray()&&current.printPage()&&value>=0&&value<32){
            int level=value&3;
            boolean layout=(value&16)!=0;
            if(level<3&&(layout?level!=0:(value&12)==0)){
                if(layout)b[133]=(byte)((value>>2)&3);
                b[65]=2;b[135]=(byte)(3|(level<<2)|(level==2?128:0));
            }
        }
        if(key==15){b[64]=3;b[65]=0;}
        if(b[64]!=1||b[65]!=2)b[135]&=127;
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
        a.headingPage("设备概览","OVERVIEW");
        float scaleFactor=a.getResources().getConfiguration().fontScale;
        int sw=a.getResources().getConfiguration().screenWidthDp;
        LinearLayout field=a.stack(true);
        field.setBackground(new Ink(a,Ink.Shape.FIELD,FG));
        field.setPadding(a.dp(16),a.dp(14),a.dp(16),a.dp(13));
        a.page.addView(field,a.fill(14));
        LinearLayout headline=a.stack(false);
        TextView name=a.text(METRICS[0]+(sw/scaleFactor<216?"":"   IAQ"),14,WHITE,true);
        name.setMaxLines(1);
        name.setAutoSizeTextTypeUniformWithConfiguration(10,14,1,android.util.TypedValue.COMPLEX_UNIT_SP);
        name.setOnClickListener(v->{metric=0;a.refreshView.run();});name.setFocusable(true);
        headline.addView(name,a.weighted());
        TextView sub=a.text("",12,LIGHT,false);sub.setMaxWidth(a.dp(114));sub.setPadding(a.dp(5),0,0,0);headline.addView(sub);
        field.addView(headline,a.fill(0));
        LinearLayout row=a.stack(false);
        TextView value=a.text("",59,WHITE,true);value.setTypeface(a.number);value.setMaxLines(1);
        value.setAutoSizeTextTypeUniformWithConfiguration(23,59,1,android.util.TypedValue.COMPLEX_UNIT_SP);
        row.addView(value,a.weighted());
        LinearLayout stamp=a.stack(true);stamp.setGravity(Gravity.END);
        TextView grade=a.text("",19,FG,true);
        grade.setPadding(a.dp(12),a.dp(4),a.dp(12),a.dp(4));grade.setGravity(Gravity.CENTER);
        stamp.addView(grade);
        TextView range=a.text("",12,LIGHT,false);
        range.setTypeface(Typeface.MONOSPACE);stamp.addView(range,a.fill(5));
        row.addView(stamp);field.addView(row,a.fill(7));
        TextView[] bands=new TextView[7];View[] bars=new View[7];LinearLayout scale=a.stack(false);
        for(int i=0;i<7;i++){
            LinearLayout cell=a.stack(true);cell.setPadding(a.dp(1),0,a.dp(1),0);bars[i]=new View(a);
            cell.addView(bars[i],new LinearLayout.LayoutParams(-1,a.dp(5)));
            bands[i]=a.text(GRADES[i],12,LIGHT,false);bands[i].setPadding(a.dp(1),0,a.dp(1),0);bands[i].setGravity(Gravity.CENTER);
            bands[i].setMaxLines(1);
            bands[i].setAutoSizeTextTypeUniformWithConfiguration(8,12,1,android.util.TypedValue.COMPLEX_UNIT_SP);
            cell.addView(bands[i],a.fill(5));scale.addView(cell,a.weighted());
        }
        field.addView(scale,a.fill(12));
        TextView note=a.text("",12,LIGHT,false);field.addView(note,a.fill(10));
        LinearLayout top=a.stack(true);top.setBackgroundColor(WHITE);a.page.addView(top,a.fill(0));
        TextView[] readings=new TextView[7];
        LinearLayout[] cells=new LinearLayout[7];
        int columns=sw<370||scaleFactor>1.08f?2:3;
        if(scaleFactor>1.6f&&sw<390)columns=1;
        for(int i=1;i<7;i+=columns){
            LinearLayout metrics=a.stack(false);
            for(int j=i;j<columns+i;j++){
                int k=j;
                if(j>i)metrics.addView(new Space(a),new LinearLayout.LayoutParams(Math.max(1,a.dp(.7f)),-1));
                LinearLayout cell=a.stack(true);cells[j]=cell;cell.setMinimumHeight(a.dp(79));
                cell.setPadding(a.dp(11),a.dp(12),a.dp(6),a.dp(11));
                LinearLayout metricLabel=a.stack(false);
                metricLabel.addView(new Drawing.Probe(a,j),new LinearLayout.LayoutParams(a.dp(15),a.dp(15)));
                TextView caption=a.text(METRICS[j],12,DIM,false);caption.setPadding(a.dp(4),0,0,0);
                metricLabel.addView(caption,a.weighted());cell.addView(metricLabel,a.fill(0));
                readings[j]=a.text("—",23,FG,true);readings[j].setTypeface(a.number);
                readings[j].setAutoSizeTextTypeUniformWithConfiguration(13,23,1,android.util.TypedValue.COMPLEX_UNIT_SP);
                readings[j].setMaxLines(1);
                cell.addView(readings[j],a.fill(5));
                metrics.addView(cell,new LinearLayout.LayoutParams(0,-1,1));
                cell.setOnClickListener(v->{metric=k;a.refreshView.run();});
                cell.setFocusable(true);
            }
            metrics.setBackgroundColor(LIGHT);top.addView(metrics,a.fill(0));a.rule(top,0,LIGHT);
        }
        TextView gas=a.text("",14,DIM,false);gas.setMinHeight(a.dp(44));gas.setFocusable(true);
        gas.setPadding(a.dp(13),a.dp(6),a.dp(13),a.dp(6));top.addView(gas,a.fill(0));
        gas.setOnClickListener(v->{metric=7;a.refreshView.run();});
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
            sub.setText("校准 "+(a.stale?"—":u(data.raw,67))+" / 3");
            value.setText(reading(0));grade.setText(band<0?"—":GRADES[band]);
            grade.setBackground(new Ink(a,Ink.Shape.TAG,band<0?SOFT:SIGNAL));
            range.setText(band<0?"":RANGES[band]);range.setGravity(Gravity.END);
            for(int j=0;j<7;j++){
                if(j<band)bars[j].setBackground(new Ink(a,Ink.Shape.STRIPES,LIGHT));
                else bars[j].setBackgroundColor(j==band?SIGNAL:0xff595f69);
                bands[j].setTextColor(j==band?SIGNAL:LIGHT);bands[j].setTypeface(j==band?a.strong:a.face);
            }
            note.setText(a.simulated?"示例数据  ·  连接后切换为实测":a.stale||!data.fresh()?"读数过期，等待更新":
                data.paused?"气体扫描或散热中":"BME690   /   序号 "+unsigned(data.seq)+"    "+(get(data.raw,12)/1000)+" 秒前采样");
            for(int i=1;i<7;i++){
                String s=reading(i)+" "+UNITS[i];android.text.SpannableString rich=new android.text.SpannableString(s);
                rich.setSpan(new android.text.style.RelativeSizeSpan(.61f),s.length()-UNITS[i].length(),s.length(),0);
                readings[i].setText(rich);cells[i].setSelected(i==metric);
                cells[i].setBackgroundColor(i==metric?0xfffffac5:WHITE);
            }
            gas.setText("气体电阻    "+reading(7)+" kΩ");
            gas.setBackgroundColor(metric==7?0xfffffac5:WHITE);gas.setSelected(metric==7);
            select.setText(METRICS[metric]+"    "+reading(metric)+" "+UNITS[metric]+"    ⌄");
            select.setContentDescription("选择趋势");plot.series=new Trend(a.history,a.received,metric);plot.invalidate();
            plot.setContentDescription(METRICS[metric]+"近 5 分钟趋势");
            trendNote.setText(a.simulated?"模拟曲线，仅供预览":"近 5 分钟  "+plot.series.points.size()+" 个有效点    /    缺测留空");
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
        Drawing.Model model=new Drawing.Model(a);LinearLayout.LayoutParams lp=a.fill(11);lp.height=a.dp(278);p.addView(model,lp);
        a.label(p,"拖动旋转 · 轻点复位    /    页面示意",10).setTextSize(12);
        String[] names={"空气质量","相框","小智助手","电子书","气体识别","设备信息","游戏","控制中心","海拔计","空气趋势"};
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
                choice[i].setBackground(a.solid(current==i?SIGNAL:WHITE,current==i?FG:LINE));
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
