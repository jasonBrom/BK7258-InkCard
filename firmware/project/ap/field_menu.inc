#include "launcher.inc"
static void assistant_options(void)
{
    unsigned d=s->voice_draft;
    header("小智设置");
    field_choice(164,64,PREF_WAKE,"唤醒方式",d&ASSIST_PRESS?"按键":"语音");
    field_choice(253,64,PREF_LIGHT,"唤醒提示",d&ASSIST_LIGHT?"灯光":"响铃和灯光");
    field_choice(342,64,PREF_FOLLOW,"连续对话",d&ASSIST_SINGLE?"关":"开");
    field_choice(431,64,PREF_VOICE,"语音播报",d&ASSIST_MUTE?"关":"开");
    field_choice(520,64,PREF_DATA,"本机数据",d&ASSIST_PRIVATE?"关闭":d&ASSIST_EXTRA?"扩展":"基础");
    if(s->note || voice_options_fault())center(655,s->note?s->note:"设置读取失败",24);
    else if(s->focus==PREF_DATA){
        rule(594);
        center(652,d&ASSIST_PRIVATE?"仅发送提问语音":d&ASSIST_EXTRA?"含气压、海拔和气体读数":"温度、湿度和 IAQ",24);
    }
}
static void display_options(void)
{
    if(s->view==PURGE_PROMPT){
        header("深度清屏");
        eyebrow(122,"黑白交替","3 次");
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
            put(x+51,375,i==0?"黑 3 秒":i==1?"白 3 秒":"返回",26,1,true);
        }
        rule(432);
        center(528,"清屏期间整屏闪动",28);
        center(608,s->note?s->note:"保持供电，按任意键停止",24);
        hints("中键开始","长按取消");
        return;
    }
    if(s->view==KEY_OPTIONS){
        char value[24];
        unsigned ms=panel_hold_ms(s->prefs.hold);
        snprintf(value,sizeof value,"%u.%u 秒",ms/1000u,ms/100u%10u);
        header("按键设置");
        field_choice(210,70,KEY_DIRECTION,"拨轮方向",s->prefs.reverse?"反向":"正常");
        field_choice(322,70,KEY_HOLD,"长按时长",value);
        rule(403);
        row(485,"短按中键","确认");
        row(567,"长按中键","返回");
        row(649,"按住 2 秒","回首页");
    }else{
        static const char *const image[]={"柔和黑白","纯黑白","纯四灰","平滑四灰"};
        char value[28]="关闭";
        unsigned minutes=panel_idle_minutes(s->prefs.idle);
        if(minutes)snprintf(value,sizeof value,"%u 分钟",minutes);
        header("显示设置");
        field_choice(183,64,DISPLAY_REFRESH,"刷新方式",s->prefs.full?"全局刷新":"局部刷新");
        field_choice(291,64,DISPLAY_IDLE,"静置清屏",value);
        field_choice(399,64,DISPLAY_IMAGE,"默认图片",image[s->prefs.image%COVER_COUNT]);
        rule(485);
        field_choice(572,64,DISPLAY_PURGE,"深度清屏","黑白 3 次");
    }
    if(s->note)center(721,s->note,24);
}
#include "shelf.inc"
static void hub(void)
{
    header("连接设备");
    center(280,"InkCard",48);
    center(431,s->player_ip[0]?s->player_ip:wifi_name(),28);
    footer("蓝牙配对");
}
