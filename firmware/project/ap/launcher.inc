static const char *const directory_titles[]={
    "空气质量","相框","小智","电子书","气体识别","连接设备",
    "游戏","NFC 标签","环境校准","海拔计","显示设置","小智设置","Home Assistant",
    "设备信息","按键设置","电脑副屏","电池与续航"
};
_Static_assert(COUNT(directory_titles)==DIRECTORY_COUNT,"directory");

static void launcher(void)
{
    if(s->view==REMOTE_CONFIRM){
        static const char *const action[]={"管理设备","小智设置","Home Assistant","海平面参考","环境校准","重启设备","恢复默认设置","忘记配对","设备设置"};
        unsigned k=s->remote_action<=8?s->remote_action:0;
        header("设备请求");
        eyebrow(126,"来自已授权客户端","确认");
        center(212,action[k],36);
        unsigned v=s->remote_value;
        if(k==1){
            row(305,"提问方式",v&ASSIST_PRESS?"按键":"助手页语音唤醒");
            row(385,"回答方式",v&ASSIST_MUTE?"仅文字":"语音播报");
            row(465,"本机数据",v&ASSIST_PRIVATE?"不提供":v&ASSIST_EXTRA?"扩展":"基础");
            row(545,"连续对话",v&ASSIST_SINGLE?"关":"开");
            row(625,"提示音",v&ASSIST_LIGHT?"关":"开");
        }else if(k==8){
            unsigned field=v&255u,value=v>>8;
            static const char *const labels[]={"刷新方式","静置清屏","默认图片","拨轮方向","长按时长","相框样式","相框算法"};
            static const char *const choices[][PHOTO_COUNT]={
                {"局部刷新","全局刷新"},{"关闭","5 分钟","15 分钟","30 分钟","60 分钟","120 分钟"},
                {"柔和黑白","纯黑白","纯四灰","平滑四灰"},{"正常","反向"},
                {"0.8 秒","0.6 秒","1.1 秒"},{"满屏","留白","题签","负片"},
                {"跟随系统","按文件","柔和黑白","有序网点","柔和颗粒","纯黑白","纯四灰","平滑四灰"}
            };
            if(field<PANEL_FIELDS && value<PHOTO_COUNT && choices[field][value]){
                center(356,labels[field],28);
                center(446,choices[field][value],38);
            }
        }else if(k==2){
            row(395,"Wi-Fi 上报",v?"开":"关");
        }else if(k==3){
            char a[32];snprintf(a,sizeof a,"%u.%02u hPa",v/100,v%100);
            center(394,v?a:"标准气压",36);
        }else if(k==4){
            static const char *const labels[]={"USB 温度","电池温度","相对湿度","气压"};
            for(unsigned i=0;i<4;i++){
                char a[32];int n=s->remote_trim.value[i];
                snprintf(a,sizeof a,"%s%u.%02u %s",n<0?"-":"+",abs(n)/100,abs(n)%100,
                    i<2?"°C":i==2?"%":"hPa");
                row(321+83*i,labels[i],a);
            }
        }else if(k==6){
            center(333,"还原显示、按键和小智",24);
            center(399,"还原续航和校准",24);
            if(s->home_ready)center(465,"移除 Home Assistant 配对",24);
            center(566,"保留 TF 文件和模型",24);
        }else{
            center(365,k==5?"请保持 USB 供电":"忘记所有配对设备",28);
            center(439,"保留 TF 文件和模型",24);
            if(k==7)center(508,"保留 Wi-Fi 和 Home Assistant",24);
        }
        hints("中键确认  /  45 秒","长按取消");return;
    }
    if(s->view==ENERGY_OPTIONS){
        static const char *const modes[]={"节能监测","持续联网","长时阅读"};
        header("电池与续航");
        eyebrow(126,"电池供电",modes[s->energy<ENERGY_COUNT?s->energy:0]);
        for(unsigned i=0;i<ENERGY_COUNT;i++)
            field_choice(228+105*i,64,i,modes[i],i==s->energy?"已选":"");
        rule(514);
        center(587,s->note?s->note:s->focus==ENERGY_READER?"阅读或看图 20 秒后暂停采样":
               s->focus==ENERGY_ONLINE?"Wi-Fi 保持连接":"每 3 秒采样，按需联网",24);
        return;
    }
    if(s->view==HA_OPTIONS){
        header("Home Assistant");
        /* Fixed outlines keep the connected and idle states quiet. */
        corners(28,139,422,212,18);
        for(int x=-94;x<=94;x++)box(240+x,166+abs(x)*3/4,1,8);
        box(164,231,7,83);box(310,231,7,83);box(164,308,153,7);
        for(int y=0;y<56;y++)for(int x=-49;x<=49;x++){
            int rr=x*x+y*y;
            if(abs(x)<=y*5/4 && ((rr>=45*45 && rr<52*52) ||
                (rr>=26*26 && rr<33*33) || rr<9*9))box(240+x,283-y,1,1);
        }
        box(233,279,15,8);
        field_choice(457,66,0,"Wi-Fi 上报",!s->home_ready?"未配对":s->home_enabled?"开":"关");
        if(s->note)center(578,s->note,24);
        return;
    }
    if(s->view==FORGET_CLIENTS){
        header("忘记配对");
        center(213,"忘记所有配对设备？",36);
        center(293,"下次连接需重新配对",24);
        center(345,"保留 Wi-Fi 和 Home Assistant",24);
        choice(465,0,"取消","");
        choice(559,1,"确认忘记","");
        if(s->note)center(667,s->note,24);
        return;
    }
    if(s->view==OWNER_REQUEST){
        header("连接设备");
        if(s->owner_code){
            char number[20];snprintf(number,sizeof number,"%06u",s->owner_code-1u);
            eyebrow(132,"蓝牙 / USB / Wi-Fi","新设备");
            center(286,number,64);
            center(437,"两端数字一致再确认",28);
            center(510,"允许管理设备与文件",24);
            hints("中键配对","长按拒绝");
        }else{
            center(181,"InkCard",48);
            center(262,s->player_ip[0]?s->player_ip:"蓝牙  /  NFC  /  USB",24);
            rule(317);
            field_choice(380,56,LINK_BLE,"蓝牙配对",s->can_join?"可发现":"重新开启");
            field_choice(462,56,LINK_WIFI,"Wi-Fi 配网",wifi_name());
            field_choice(544,56,LINK_FORGET,"忘记所有配对设备","");
            field_choice(626,56,LINK_RESET_WIFI,"忘记网络","");
            if(s->note)center(705,s->note,24);
        }
        return;
    }
    header("控制中心");
    for(unsigned i=0;i<2;i++){
        int y=117+343*i;
        bool hi=s->focus==i;
        corners(25,y,427,299,19);
        if(hi){
            tab(25,y,88,53,12);
            box(25,y+61,5,239);
            for(int j=0;j<14;j++)box(206+j,y+116+j,1,28-2*j);
        }else box(25,y+15,4,23);
        put(68,y+26,i?"02":"01",28,1,!hi);
        char count[20];snprintf(count,sizeof count,"%u 项",menu_size(i!=0));
        put(138,y+26,count,24,0,true);
        put(59,y+128,i?"设置":"功能",56,0,true);
        /* Keep the two ink-heavy marks unchanged during selection. */
        draw_mark(260,y+36,i?mark_settings:mark_tools,160);
        box(55,y+222,370,2);hatch(55,y+217,43,6);
        for(unsigned j=0;j<3;j++){
            int x=103+137*j;
            if(j)box(x-69,y+250,2,17);
            text_box(x,y+258,directory_titles[menu_entry(i!=0,j)],24,1,true,124);
        }
    }
}
static void directory(void)
{
    bool settings=setting_entry(s->focus);
    header(settings?"设置":"功能");
    for(unsigned j=0;j<menu_size(settings);j++){
        unsigned id=menu_entry(settings,j);
        field_choice((settings?149:182)+(settings?80:116)*j,54,id,directory_titles[id],"");
    }
}
