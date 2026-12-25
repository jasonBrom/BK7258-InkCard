package dev.inkcard.link;

import android.text.InputType;
import android.view.*;
import android.widget.*;
import java.io.IOException;
import org.json.JSONObject;
import static dev.inkcard.link.Card.*;
import static dev.inkcard.link.ManagerActivity.*;

final class Tools {
    final ManagerActivity a;
    private static final String[] VOICE={"语音唤醒","唤醒提示音","连续对话","语音播报"};
    private static final String[] SHARE={"温湿度与 IAQ","扩展环境和气体识别","关闭共享"};
    private static final String[] TRIM={"USB 温度 / °C","电池温度 / °C","相对湿度 / %","气压 / hPa"};
    private static final int[] LIMITS={1000,1000,2000,1500};
    private static final int NUMBER=InputType.TYPE_CLASS_NUMBER|InputType.TYPE_NUMBER_FLAG_SIGNED|InputType.TYPE_NUMBER_FLAG_DECIMAL;
    JSONObject manifest;
    Upgrade.Image image,passed;
    private final int[] previewPrefs=new int[PANEL.length];
    String message="";
    Tools(ManagerActivity app){a=app;}
    private boolean previewHome;
    void clear(){
        manifest=null;image=passed=null;message="";
        java.util.Arrays.fill(previewPrefs,0);previewHome=false;
    }
    void readPanel(Done<int[]> done){
        if(a.simulated){done.accept(previewPrefs.clone());return;}
        Card current=a.device;int tab=a.tab;
        if(current!=null)a.run("读取设置",current::panel,prefs->{
            if(a.tab==tab&&a.device==current)done.accept(prefs);
        });
    }
    void change(int field,int value,int old){
        if(value==old||a.busy)return;
        if(a.simulated){
            previewPrefs[field]=value;
            Overview.previewPanel(a.state,previewPrefs);
            a.reloadSection();return;
        }
        if(!a.requireHome()||a.state.raw[79]==1)return;
        Card c=a.device;
        a.run("发送设置",()->{c.panelChange(field,value,old);return true;},ok->a.settingSent());
    }
    void preference(LinearLayout dest,int i,int[] prefs){
        int old=prefs[i];
        a.row(dest,PANEL[i],VALUES[i][old],()->{
            if(a.busy||!a.front)return;
            new android.app.AlertDialog.Builder(a).setTitle(PANEL[i])
                .setSingleChoiceItems(VALUES[i],old,(dialog,n)->{
                    dialog.dismiss();
                    if(a.front)change(i,n,old);
                }).setNegativeButton("取消",null).show();
        });
    }
    private void preferences(){
        LinearLayout display=a.panel(12);a.title(display,"显示设置","DISPLAY");
        LinearLayout keys=a.panel(12);a.title(keys,"按键设置","CONTROLS");
        readPanel(prefs->{
            for(int i:new int[]{0,1,2})preference(display,i,prefs);
            for(int i:new int[]{3,4})preference(keys,i,prefs);
        });
    }
    void show(){
        a.headingPage("设置","SYSTEM  /  05");
        LinearLayout device=a.panel(14);a.title(device,"我的卡片","BK7258");
        TextView info=a.label(device,"",10);
        a.row(device,"NFC 标签","碰一碰 / 读写",a::openTag);
        a.row(device,"固件升级","蓝牙 / Wi-Fi OTA",()->a.select(UPDATE));
        if(a.state.firmware>=0x40100)preferences();
        LinearLayout voice=a.panel(12);a.title(voice,"小智设置","VOICE");
        final int options=a.state.voice;
        for(int k=0;k<4;k++){
            int mask=1<<k;
            a.row(voice,VOICE[k],(options&mask)==0?"开":"关",()->a.setting(1,"小智设置",options^mask));
        }
        a.row(voice,"本机数据",SHARE[Math.min(2,options>>4)],
            ()->a.choices("本机数据",SHARE,i->{if(i!=(options>>4))a.setting(1,"本机数据",options&15|i<<4);}));
        LinearLayout ha=a.panel(12);a.title(ha,"Home Assistant","WI-FI");
        Switch push=new Switch(a);
        push.setMinHeight(a.dp(48));push.setTextSize(15);push.setTextColor(FG);
        push.setOnClickListener(v->{
            if(a.simulated){previewHome=push.isChecked();return;}
            boolean enabled=(a.state.flags&(1<<29))!=0;
            push.setChecked(enabled);
            if(a.busy||!a.requireHome()||a.state.raw[79]==1)return;
            Card c=a.device;
            a.run("Wi-Fi 上报",()->{c.homeReporting(enabled);return true;},ok->a.settingSent());
        });
        ha.addView(push,a.fill(6));
        LinearLayout energy=a.panel(12);a.title(energy,"电池与续航","POWER");
        TextView battery=a.label(energy,"",10);
        TextView stats=a.btn(energy,"读取电池运行记录",false,()->{
            Card c=a.device;
            if(c==null||a.simulated){a.alert("请先连接","实机连接后可读取电池运行记录。");return;}
            a.run("读取电池运行记录",()->batteryPeriod(c.send(packet(17,0,0))),
                text->a.alert("电池与续航",text));
        });
        LinearLayout alt=a.panel(12);a.title(alt,"海拔基准","ALT");
        TextView now=a.label(alt,"",12);
        a.altitude.layout(alt);
        EditText qnh=a.field(alt,"海平面气压 / hPa",fmt("%.2f",a.state.qnh/100.0),NUMBER,7);
        a.both(alt,"恢复标准",()->a.setting(3,"恢复标准气压",0),"更新基准",()->{
            Integer b=number(qnh,80000,110000);if(b!=null)a.setting(3,"使用 "+fmt("%.2f",b/100.0)+" hPa",b);
        });
        LinearLayout trim=a.panel(12);a.title(trim,"环境读数修正","OFFSET");
        a.label(trim,"在环境稳定时对照参考仪表，填写总修正量。已有修正时，将本次差值加到原值。",10);
        EditText[] fields=new EditText[4];
        for(int i=0;i<4;i++){
            a.label(trim,TRIM[i]+"   ±"+LIMITS[i]/100,11);
            fields[i]=a.field(trim,TRIM[i],fmt("%.2f",get(a.state.raw,96+i*4)/100.0),NUMBER,7);
        }
        a.btn(trim,"更新修正值",true,()->{
            int[] data=new int[4];
            for(int j=0;j<4;j++){Integer v=number(fields[j],-LIMITS[j],LIMITS[j]);if(v==null)return;data[j]=v;}
            a.setting(4,"保存环境读数修正",data);
        });
        LinearLayout reset=a.panel(12);a.title(reset,"设备维护","SERVICE");
        a.row(reset,"重启设备","需 USB 供电",()->{
            if(!a.state.power)a.alert("未接外部电源","请连接 USB 后重试。");else a.setting(5,"申请重启");
        });
        a.row(reset,"恢复默认设置","保留 TF",()->a.setting(6,"恢复设备默认设置"));
        if(a.state.firmware>=0x40100)a.row(reset,"忘记所有配对设备","",()->a.setting(7,"忘记所有配对设备"));
        a.put("山岚随行   /   4.1.4    ·    BK7258 InkCard\n本软件使用 MiSans 字体。",12,DIM,18);
        a.refresh(()->{
            Air s=a.state;byte[] b=s.raw;
            info.setText(a.simulated?"模拟预览":"固件 "+ver(s.firmware)+"    /    "+s.supply()+"\n"+
                (a.stale?"网络状态未知":(s.flags&256)==0?"Wi-Fi 离线":s.ip.isEmpty()?"Wi-Fi 已连接":"Wi-Fi    "+s.ip));
            boolean capable=(s.flags&(1<<17))!=0;
            push.setChecked(a.simulated?previewHome:(s.flags&(1<<29))!=0);
            boolean paired=(s.flags&(1<<28))!=0;
            push.setText(a.simulated||paired?"Wi-Fi 上报":
                (s.flags&(1<<27))==0?"Wi-Fi 上报 · 需升级":"Wi-Fi 上报 · 未配对");
            push.setEnabled(a.simulated||(!a.stale&&paired&&s.firmware>=0x40100&&s.raw[79]!=1));
            battery.setVisibility(capable?View.VISIBLE:View.GONE);
            stats.setVisibility(capable&&!a.simulated?View.VISIBLE:View.GONE);
            int mode=(s.flags>>>19)&3;
            battery.setText("电池偏好    "+new String[]{"节能监测","持续联网","长时阅读","未知"}[mode]+
                ((s.flags&(1<<22))!=0?" · 暂停监测":new String[]{""," · 节能刷新"," · 环境稳定",
                    " · 跟随读数变化"," · 低电量节能","","",""}[(s.flags>>>23)&7]));
            now.setText("已用基准    "+(b[70]==1?fmt("本地 %.1f m",get(b,128)/10.0):b[70]==2?fmt("%.2f hPa",s.qnh/100.0):"标准气压")
                +((s.flags&512)!=0?" · 需要复核":"")+((s.flags&1024)!=0?" · 保存失败":""));
        });
    }
    Integer number(EditText field,int min,int max){
        try{
            int v=new java.math.BigDecimal(field.getText().toString().trim()).movePointRight(2).intValueExact();
            if(v>=min&&v<=max)return v;
        }catch(NumberFormatException|ArithmeticException ignored){}
        field.setError("请输入 "+min/100+" 至 "+max/100+"，最多两位小数");
        field.requestFocus();return null;
    }
    boolean wireless(){
        if(!a.needDevice())return false;
        if(a.connection==null||a.connection.dial==null&&!(a.connection.radio instanceof BleWire)){
            a.alert("需要无线连接","请通过蓝牙或 Wi-Fi 连接，USB 可继续供电。");return false;
        }
        return true;
    }
    void updater(){
        a.headingPage("固件升级","OTA  /  BLE + LAN");
        LinearLayout state=a.panel(14);a.title(state,"检查卡片","01");
        TextView status=a.label(state,"",12);
        a.refresh(()->status.setText(a.simulated?"可先离线校验文件。":
            (a.stale?"上次版本 ":"卡片版本 ")+ver(a.state.firmware)+"   /   "+a.state.supply()));
        a.btn(state,"读取设备版本与供电",false,()->{if(wireless())update(null,false);});
        LinearLayout p=a.panel(12);a.title(p,"匹配固件","02");
        a.label(p,"使用同一次构建生成的 ota.json 和 app_pack.rbl。仅选择可信来源，校验和只能检查文件是否匹配。",11);
        a.btn(p,manifest==null?"选择 ota.json":"重新选择 ota.json",false,()->a.open("*/*",8192,(b,n)->{
            JSONObject m=new JSONObject(strict(b,0,b.length));
            require(Upgrade.TARGET.equals(m.getString("target"))&&m.getInt("version")>>>16==4&&m.getString("file").equals("app_pack.rbl")
                &&m.getInt("bytes")>96&&m.getInt("bytes")<=Upgrade.MAX&&m.getString("sha256").matches("[a-fA-F0-9]{64}"),"清单不适用于 4.x 显示版");
            clear();manifest=m;a.select(UPDATE);
        }));
        if(manifest!=null){
            a.label(p,"目标版本 "+ver(manifest.optInt("version"))+"    /    "+Library.size(manifest.optInt("bytes")),9);
            a.btn(p,"选择 app_pack.rbl",false,()->a.open("*/*",Upgrade.MAX,(b,n)->{
                JSONObject m=manifest;
                image=new Upgrade.Image(m.getString("target"),m.getString("file"),m.getInt("version"),m.getInt("bytes"),m.getString("sha256"),b);
                passed=null;message="本地 SHA-256、长度和 RBL 校验通过";a.select(UPDATE);
            }));
        }
        LinearLayout send=a.panel(12);a.title(send,"预演与安装","03");
        a.label(send,"预演会发送全部固件并在卡片内存中校验，保留现有固件。安装时请接入 USB，停在空气主页，保持手机前台运行。",11);
        if(a.connection!=null&&a.connection.radio instanceof BleWire)a.label(send,"已选蓝牙。请保持应用在前台、手机靠近卡片。重启后重新连接确认版本。",10);
        if(!message.isEmpty())a.label(send,message,10).setTextColor(INFO);
        TextView demo=a.btn(send,"只预演传输",false,()->{if(wireless()&&image!=null)update(image,false);});
        TextView install=a.btn(send,"确认安装新版本",true,()->{
            if(wireless()&&a.requireHome()&&image!=null&&passed==image)
                a.confirm("安装 "+ver(image.version),"卡片会重启，采集短暂停顿。请保持手机前台并确保 USB 供电，期间不要断电。","安装",()->update(image,true));
        });
        a.enable(demo,image!=null);
        a.enable(install,passed!=null&&passed==image&&a.state.firmware<image.version&&a.state.power);
    }
    void update(Upgrade.Image payload,boolean install){
        Channel c=a.connection;
        final boolean direct=(a.state.flags&8192)!=0||c.radio instanceof BleWire;
        if(install)passed=null;
        a.execute(install?"正在安装，保持供电":payload==null?"核对版本":"正在预演传输",true,payload!=null&&!install,()->{
            Upgrade.Result r=Upgrade.run(c,payload,install,(done,total)->{
                a.progress(done,total);
                if(done==total&&install)a.progressCaption(direct?"等待卡片回读…":"等待卡片回读、重启和版本核验…");
            },direct);
            return r;
        },result->{
            if(install){clear();message=direct?"卡片已回读升级包。重启后请重新连接核对版本，勿重复安装。":"新固件已启动    "+result.info();}
            else if(payload!=null){passed=payload;message="实机预演通过    "+result.info();}
            else message="设备在线    "+result.info();
            a.select(UPDATE);a.poll();
        });
    }
}
