package dev.inkcard.link;

import android.graphics.*;
import android.view.*;
import android.widget.*;

/** The same dashboard is used for ordinary and demonstration packets. */
final class LinkPanel {
    final Paper host;
    private final TextView title,status,quality,supply,network,badge,notice;
    private final TextView[] values=new TextView[7];
    private final Scale scale;
    private final TextView setup;
    private final boolean demo;
    private static final String[] NAMES={"室内气体 / IAQ","温度 · °C","湿度 · % RH","气压 · hPa",
        "气阻 · kΩ","静态 sIAQ","TVOC 等效 · ppb"};
    private static final String[] BANDS={"指数低","指数较低","指数略高","指数偏高","指数高","指数很高","指数极高"};
    private class Scale extends View {
        final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
        int current=-1;
        Scale(){super(host);host.quiet(this);setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);}
        void mark(int band){if(band!=current){current=band;invalidate();}}
        @Override protected void onDraw(Canvas c){
            float gap=host.dp(3),step=(getWidth()+gap)/7f;
            for(int i=0;i<7;i++){
                p.setColor(i==current?Paper.SIGNAL:0xff545963);
                c.drawRect(i*step,i==current?0:getHeight()*.56f,(i+1)*step-gap,getHeight(),p);
            }
        }
    }
    LinkPanel(Paper h,boolean simulated,Runnable wifi,Runnable stop){
        host=h;demo=simulated;
        h.heading(demo?"离线演示":"蓝牙已连接");
        title=h.put(demo?"环境预览":"卡片环境",27,Paper.FG,17);
        status=h.put("正在核对最新读数",13,Paper.DIM,5);
        LinearLayout box=h.stack(true);int inset=h.dp(16);
        box.setBackgroundColor(Paper.FG);box.setPadding(inset,inset,inset,inset);
        quality=h.text("",13,Paper.LIGHT,false);
        h.pair(box,h.text(NAMES[0],13,Paper.WHITE,true),quality,0);
        values[0]=h.text("—",52,Paper.WHITE,true);
        values[0].setAutoSizeTextTypeUniformWithConfiguration(20,52,1,android.util.TypedValue.COMPLEX_UNIT_SP);
        values[0].setMaxLines(1);
        badge=h.text("",21,Paper.SIGNAL,true);
        h.pair(box,values[0],badge,7);scale=new Scale();
        LinearLayout.LayoutParams line=h.fill(10);line.height=h.dp(8);box.addView(scale,line);
        h.page.addView(box,h.fill(13));
        boolean big=h.getResources().getConfiguration().fontScale>1.25f;
        for(int i=1;i<=6;i+=2){
            LinearLayout row=h.stack(false);
            for(int k=i;k<=i+1;k++){
                LinearLayout col=h.stack(true);
                col.setPadding(0,0,h.dp(4),0);
                TextView label=h.text(NAMES[k],13,Paper.DIM,false);
                label.setMaxLines(1);
                label.setAutoSizeTextTypeUniformWithConfiguration(10,13,1,android.util.TypedValue.COMPLEX_UNIT_SP);
                label.setMinHeight(h.dp(big?28:22));
                col.addView(label,h.fill(0));
                values[k]=h.text("—",big?19:23,Paper.FG,true);
                values[k].setMaxLines(1);
                values[k].setAutoSizeTextTypeUniformWithConfiguration(12,big?19:23,1,android.util.TypedValue.COMPLEX_UNIT_SP);
                values[k].setMinHeight(h.dp(38));
                col.addView(values[k],h.fill(3));row.addView(col,h.weighted());
            }
            h.page.addView(row,h.fill(12));h.rule(h.page,10,Paper.LINE);
        }
        h.put("IAQ 为 0–500 的相对气体指数。校准等级反映学习状态。单项污染物是否超标需另测。",13,Paper.DIM,12);
        supply=h.text("",13,Paper.FG,false);network=h.text("",13,Paper.DIM,false);h.pair(h.page,supply,network,13);
        notice=h.put("",14,Paper.DIM,12);notice.setVisibility(View.GONE);
        setup=h.button(demo?"切换模拟样本":"为卡片配网",true,wifi);
        h.enable(setup,demo);
        h.button(demo?"退出演示":"断开连接",false,stop);
        h.put(demo?"演示值来自固件测试，未连接实物。":"读数只在授权期间显示。切到后台会断开本次连接。",13,Paper.DIM,14);
    }
    static int band(int i){
        return i<=50?0:i<=100?1:i<=150?2:i<=200?3:i<=250?4:i<=350?5:6;
    }
    static void show(TextView field,String s){
        if(!s.contentEquals(field.getText()))field.setText(s);
    }
    void update(Reading r,long now,boolean submitted,String prompt){
        if(r==null)return;
        String[] metrics=r.metrics(now);
        for(int i=0;i<metrics.length;i++)show(values[i],metrics[i]);
        int k=Reading.EMPTY.equals(metrics[0])?-1:band(Integer.parseInt(metrics[0]));
        show(badge,k<0?"":BANDS[k]);scale.mark(k);
        show(status,r.status(now));show(quality,r.grade(now));show(supply,r.supply());
        show(network,"Wi-Fi   "+r.network());
        if(!demo){
            host.enable(setup,!submitted&&!r.ack);
            setup.setVisibility(submitted||r.ack?View.GONE:View.VISIBLE);
            String result=r.ack?r.outcome():prompt;
            notice.setTextColor(r.error!=0?Paper.RUST:Paper.DIM);
            notice.setVisibility(result.isEmpty()?View.GONE:View.VISIBLE);show(notice,result);
        }
    }
    static Reading fixture(int index,long now){
        // Public protocol examples 8, 3, 4 and 7 in tests/phone-wire.txt.
        String[] examples={
            "010305033a09ec13528b010090f50100460f000801080f1bf401120372030000ae00000003000000",
            "01030500000000000000000000000000560f00030103100015000000000000000000000000000000",
            "010305000000000000000000000000003c0f000401046e1b0200300370300000f500000000000000",
            "0103050334210000b0ad010080778e068a10000701070f1b02007503809698008096980001000000"
        };
        byte[][] p={new byte[20],new byte[20]};
        String s=examples[index%examples.length];
        for(int i=0;i<40;i++)p[i/20][i%20]=(byte)Integer.parseInt(s.substring(i*2,i*2+2),16);
        return new Reading(p[0],p[1],null,now);
    }
}
