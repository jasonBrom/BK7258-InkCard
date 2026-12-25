#include "launcher.inc"
static void assistant_options(void)
{
    unsigned d=s->voice_draft;
    bool dirty=d!=voice_options() || (voice_speaker_enabled()==!!(d&ASSIST_MUTE));
    header("小智设置");
    eyebrow(122,"小智直连",voice_options_fault()?"请重新保存":dirty?"更改未保存":"当前设置");
    field_choice(186,60,PREF_WAKE,"提问方式",d&ASSIST_PRESS?"仅按中键":"助手页可唤醒");
    field_choice(257,60,PREF_LIGHT,"唤醒提示",d&ASSIST_LIGHT?"仅亮灯":"响一声并亮灯");
    field_choice(328,60,PREF_FOLLOW,"回答之后",d&ASSIST_SINGLE?"结束对话":"可以继续追问");
    field_choice(399,60,PREF_VOICE,"回答方式",d&ASSIST_MUTE?"仅文字":"语音和文字");
    field_choice(470,60,PREF_DATA,"本机数据",d&ASSIST_PRIVATE?"不提供":d&ASSIST_EXTRA?"扩展":"基础");
    field_choice(541,60,PREF_SAVE,"保存并应用","断电保留");
    box(28,590,424,1);
    if(s->note)center(622,s->note,24);
    else if(s->focus==PREF_LIGHT && (d&ASSIST_PRESS))center(622,"按键提问不会响铃",24);
    else center(622,d&ASSIST_PRIVATE?"禁止向小智提供环境数据":
                    d&ASSIST_EXTRA?"扩展含基础、气压、TVOC 等效值":"基础含温度、湿度和 IAQ",22);
    center(672,d&ASSIST_PRIVATE?"提问语音仍会发送给小智":
        d&ASSIST_EXTRA?"另含 sIAQ、硫类分数和校准海拔":"仅在提问后按需提供",22);
    hints(s->focus==PREF_SAVE?"中键保存并应用":"上下选择  中键切换","长按返回");
}
static void display_options(void)
{
    if(s->view==PURGE_PROMPT){
        header("深度清屏");
        eyebrow(122,"原厂全刷","仅执行一次");
        for(int i=0;i<3;i++){
            int x=43+i*146;
            box(x,194,102,138);
            if(i)white(x+3,197,96,132);
            if(i==2){
                box(x+15,213,41,9);
                box(x+15,235,72,3);
                for(int j=0;j<3;j++)box(x+15,254+j*20,64-j*11,5);
            }
            if(i<2){
                box(x+113,262,20,2);
                for(int k=0;k<8;k++)box(x+127+k,254+k,2,18-2*k);
            }
            put(x+51,375,i==0?"黑屏":i==1?"白屏":"返回",26,1,true);
        }
        rule(432);
        center(498,"旧字或旧图仍在时使用",28);
        center(556,"整屏闪动数秒，完成后返回",24);
        center(648,s->note?s->note:"请勿断电或连续使用",24);
        hints(s->note?"电量不足":"中键 执行一次","长按取消");
        return;
    }
    header("刷新与按键");
    if(s->view==KEY_GUIDE){
        eyebrow(124,"按键说明","山岚  /  4.0");
        row(186,"短拨上下","上一项 / 下一项");
        row(264,"短按中键","打开或确认");
        row(342,"长按约 1 秒","返回或打开菜单");
        row(420,"长按 2 秒","回到空气页");
        row(498,"上长拨开启速刷","小智和游戏除外");
        row(576,"空气页向下长拨","清除残影");
        row(654,"游戏中下长拨","重玩本关");
        hints("中键返回","长按返回");
        return;
    }
    eyebrow(122,"屏幕模式",s->quick_pages?"正在速刷":"标准局刷");
    choice(192,DISPLAY_STANDARD,"标准局刷","原厂波形");
    choice(274,DISPLAY_TRIAL,"短时速刷",s->quick_pages?"继续使用":"三档可选");
    choice(356,DISPLAY_CLEAR,"清除残影","完整刷新一次");
    choice(438,DISPLAY_KEYS,"按键说明","查看操作");
    choice(520,DISPLAY_CHAT,"小智速显","前往助手页");
    choice(602,DISPLAY_PURGE,"深度清屏","全黑再全白");
    rule(641);
    if(s->quick_pages){
        char line[60];
        snprintf(line,sizeof line,"%s  /  还可速刷 %u 次",s->quick_profile==QUICK_LIGHT?"轻快":
            s->quick_profile==QUICK_DEEP?"浓墨":"均衡",s->quick_pages);
        left(28,681,line);
    }else if(s->focus==DISPLAY_PURGE && s->purge_request){
        left(28,681,"清屏完成，请勿连续使用");
    }else left(28,681,s->focus==DISPLAY_PURGE?"普通清屏后仍有残影时使用":
                    s->focus==DISPLAY_TRIAL?"速刷仅在本次确认后短时生效":"标准模式按画面变化局部刷新");
    hints("上下选择  中键确认","长按返回");
}
#include "shelf.inc"
static void hub(void)
{
    header(titles[5]);
    eyebrow(127,"山岚  /  InkCard","连接状态");
    corners(28,165,422,236,18);
    static const char *const tag[]={"BLE","WLAN","NFC"};
    bool up[3]={net_app_linked(),net_online() || s->direct==DIRECT_ON,s->uid_ok};
    for(int i=0;i<3;i++){
        int x=101+i*139;
        if(i)for(int j=x-97;j<x-40;j+=8)box(j,265,5,2);
        for(int j=0;j<=39;j++){
            int w=40-j;
            box(x-w,265-j,2*w+1,1);box(x-w,265+j,2*w+1,1);
            if(w>3 && !up[i]){
                white(x-w+3,265-j,2*w-5,1);white(x-w+3,265+j,2*w-5,1);
            }
        }
        if(up[i])white(x-6,259,13,13);else crosshair(x,265);
        put(x,345,tag[i],24,1,true);
    }
    row(474,"手机 App",up[0]?"已授权":"未连接");
    row(566,"Wi-Fi",wifi_name());
    row(658,"NFC 标签",s->uid_ok?"已就绪":"未读取");
    footer(actions[5]);
}
