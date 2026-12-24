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
    private static final String[] VOICE={"助手页语音唤醒","唤醒提示音","连续对话","语音播放回复"};
    private static final String[] SHARE={"温湿度与 IAQ","扩展环境和气体识别","关闭共享"};
    private static final String[] TRIM={"USB 温度 / °C","电池温度 / °C","相对湿度 / %","气压 / hPa"};
    private static final int[] LIMITS={1000,1000,2000,1500};
    private static final int NUMBER=InputType.TYPE_CLASS_NUMBER|InputType.TYPE_NUMBER_FLAG_SIGNED|InputType.TYPE_NUMBER_FLAG_DECIMAL;
    JSONObject manifest;
    Upgrade.Image image,passed;
    int options;
    String message="";
    Tools(ManagerActivity app){a=app;}
    void clear(){manifest=null;image=passed=null;message="";}
    void show(){
        a.headingPage("设置","SYSTEM  /  05");
        LinearLayout device=a.panel(14);a.title(device,"我的卡片","BK7258");
        TextView info=a.label(device,"",10);
        a.row(device,"连接与授权",a.simulated?"未连接":a.channel,()->a.select(CONNECT));
        a.row(device,"为卡片配置 Wi-Fi","蓝牙配网",a::provision);
        a.row(device,"NFC 标签","碰一碰 / 读写",a::openTag);
        a.row(device,"固件升级","蓝牙 / Wi-Fi OTA",()->a.select(UPDATE));
        LinearLayout voice=a.panel(12);a.title(voice,"小智助手","VOICE");
        a.label(voice,"语音唤醒只在助手页工作。需远程打开助手时，请使用按键提问。",9);
        options=a.state.voice;
        for(int k=0;k<4;k++){
            int mask=1<<k;CheckBox toggle=new CheckBox(a);a.quiet(toggle);toggle.setText(VOICE[k]);
            toggle.setMinHeight(a.dp(46));toggle.setTextColor(FG);toggle.setTextSize(15);
            toggle.setChecked((options&mask)==0);
            toggle.setOnCheckedChangeListener((button,on)->options=on?options&~mask:options|mask);
            voice.addView(toggle,a.fill(1));
        }
        a.label(voice,"可分享给小智的本机数据",6);
        TextView share=a.btn(voice,SHARE[Math.min(2,options>>4)],false,()->{});
        share.setOnClickListener(v->a.choices("本机数据共享范围",SHARE,i->{
            options=options&15|i<<4;share.setText(SHARE[i]);
        }));
        a.btn(voice,"申请保存小智设置",true,()->a.setting(1,"更改小智设置",options));
        LinearLayout beacon=a.panel(12);a.title(beacon,"Home Assistant","BLE");
        TextView description=a.label(beacon,"",10);
        TextView full=a.btn(beacon,"申请启用 InkCard",true,()->a.setting(2,"开启 InkCard 广播",2));
        TextView basic=a.btn(beacon,"申请启用 BTHome",false,()->a.setting(2,"开启 BTHome 广播",1));
        TextView stop=a.btn(beacon,"申请关闭广播",false,()->a.setting(2,"关闭环境广播",0));
        TextView battery=a.label(device,"",10);
        TextView stats=a.btn(device,"读取电池运行记录",false,()->{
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
        a.btn(trim,"申请更新修正值",true,()->{
            int[] data=new int[4];
            for(int j=0;j<4;j++){Integer v=number(fields[j],-LIMITS[j],LIMITS[j]);if(v==null)return;data[j]=v;}
            a.setting(4,"保存环境读数修正",data);
        });
        LinearLayout reset=a.panel(12);a.title(reset,"设备维护","SERVICE");
        a.label(reset,"操作需要在卡片上确认。恢复默认设置会重置语音、环境校准、海拔基准、续航和 Home Assistant 广播。",9);
        a.row(reset,"重启设备","需 USB 供电",()->{
            if(!a.state.power)a.alert("未接外部电源","请连接 USB 后重试。");else a.setting(5,"申请重启");
        });
        a.row(reset,"恢复默认设置","保留 TF",()->a.setting(6,"恢复设备默认设置"));
        a.row(reset,"撤销全部管理授权","所有客户端",()->a.setting(7,"撤销全部客户端授权并断开"));
        a.put("山岚随行   /   4.0.14    ·    BK7258 InkCard\n本软件使用 MiSans 字体。",12,DIM,18);
        a.refresh(()->{
            Air s=a.state;byte[] b=s.raw;
            info.setText(a.simulated?"当前为模拟预览。所有设备写入操作均需连接。":
                "固件 "+ver(s.firmware)+"     /     "+s.supply()+"\n已有 "+u(b,71)+" / 4 台授权\n"+
                (a.stale?"网络状态未知":(s.flags&8192)!=0?
                    "临时直连    "+(s.ip.isEmpty()?"等待服务就绪":s.ip)+"\n长按卡片直连密码页的中键可关闭":
                    (s.flags&256)==0?"卡片 Wi-Fi 离线":s.ip.isEmpty()?"已接入路由器，等待管理服务就绪":
                    "已接入路由器    "+s.ip+"\n"+(a.channel.startsWith("Wi-Fi")?"无线管理通信正常":"无线管理可达性未验证")));
            boolean capable=(s.flags&(1<<17))!=0,extended=s.beacon&&(s.flags&(1<<18))!=0;
            description.setText((extended?"InkCard 已开启":s.beacon?"BTHome 已开启":"广播已关闭")+"\n"+
                (capable?"安装 InkCard 集成可接收 12 项数据，含 IAQ、气阻、海拔和充电状态。\n":"")+
                "内置 BTHome 接收温湿度、气压和电压。广播未加密，附近设备也能读取，配对、传输或扫描时暂停。");
            full.setVisibility(capable&&!extended?View.VISIBLE:View.GONE);
            basic.setVisibility(!s.beacon||extended?View.VISIBLE:View.GONE);
            stop.setVisibility(s.beacon?View.VISIBLE:View.GONE);
            battery.setVisibility(capable?View.VISIBLE:View.GONE);
            stats.setVisibility(capable&&!a.simulated?View.VISIBLE:View.GONE);
            int mode=(s.flags>>>19)&3;
            battery.setText("电池偏好    "+new String[]{"节能监测","持续联网","长时阅读","未知"}[mode]+
                ((s.flags&(1<<22))!=0?" · 暂停监测":new String[]{""," · 节能刷新"," · 环境稳定",
                    " · 跟随读数变化"," · 低电量节能","","",""}[(s.flags>>>23)&7])+
                "\n可在卡片「设置 → 电池与续航」切换。开启环境广播后，长时阅读仍会保留监测。");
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
        else if((a.state.flags&8192)!=0)a.label(send,"升级重启后热点会关闭。稍后通过 USB 或重新连接，核对运行版本。",10);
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
