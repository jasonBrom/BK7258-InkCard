/* The two large targets are also stops on the vertical page strip.
 * The selected marker moves, all lettering stays stationary. */
static void launcher(void)
{
    if(s->view==REMOTE_CONFIRM){
        static const char *const action[]={"管理设备","小智设置","Home Assistant","海平面参考","环境校准","重启设备","恢复默认设置","撤销客户端授权"};
        unsigned k=s->remote_action<=7?s->remote_action:0;
        header("设备请求");
        eyebrow(126,"来自已授权客户端","确认");
        center(212,action[k],36);
        unsigned v=s->remote_value;
        if(k==1){
            row(305,"提问方式",v&ASSIST_PRESS?"按键":"助手页语音唤醒");
            row(385,"回答方式",v&ASSIST_MUTE?"仅文字":"语音和文字");
            row(465,"本机数据",v&ASSIST_PRIVATE?"不提供":v&ASSIST_EXTRA?"扩展":"基础");
            row(545,"连续对话",v&ASSIST_SINGLE?"关":"开");
            row(625,"提示音",v&ASSIST_LIGHT?"关":"开");
        }else if(k==2){
            center(373,v==BEACON_INKCARD?"开启 InkCard":v?"开启 BTHome":"关闭广播",32);
            if(v)center(468,"附近设备可直接读取，未加密",24);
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
        }else{
            center(365,k==5?"需要保持 USB 供电":k==6?"重置语音、广播、续航与校准":"移除所有已配对客户端",24);
            center(439,"保留 TF 文件和模型",24);
            if(s->home_ready && k!=5)center(510,"同时移除 Wi-Fi 上报配对",24);
        }
        hints("中键确认  /  45 秒","长按取消");return;
    }
    if(s->view==ENERGY_OPTIONS){
        static const char *const modes[]={"节能监测","持续联网","长时阅读"};
        header("电池与续航");
        eyebrow(117,"电池供电",modes[s->energy<ENERGY_COUNT?s->energy:0]);
        field_choice(195,54,0,modes[0],"推荐");
        field_choice(279,54,1,modes[1],"Wi-Fi");
        field_choice(363,54,2,modes[2],"按需采样");
        if(s->focus==ENERGY_READER){
            center(455,"书页和相框停留 20 秒",24);
            center(502,"暂停监测与记录，退出后恢复",24);
            center(549,"开启广播时保持监测",24);
        }else if(s->focus==ENERGY_ONLINE){
            center(473,"保持 Wi-Fi 和空气监测",24);
            center(526,"方便局域网管理，耗电较多",24);
        }else{
            center(455,"保留每 3 秒采样",24);
            center(502,"读数稳定后降低刷新频率",24);
            center(549,"读数变化时加速刷新",24);
        }
        center(645,s->note?s->note:"接入 USB 后恢复常规运行",24);
        hints("上下选择  中键应用","长按返回");return;
    }
    if(s->view==HA_OPTIONS){
        header("Home Assistant");
        eyebrow(119,"蓝牙广播",s->beacon==BEACON_INKCARD?"InkCard 已开启":
            s->beacon==BEACON_BASIC?"BTHome 已开启":"已关闭");
        field_choice(185,56,0,"InkCard","完整数据");
        field_choice(263,56,1,"BTHome","基础数据");
        field_choice(341,56,2,"关闭广播","");
        field_choice(419,56,3,"Wi-Fi 上报",!s->home_ready?"未配对":
            s->home_enabled?"已开启":"已关闭");
        if(s->focus==3){
            const char *state=!s->home_ready?"请先使用 USB 配对":
                !s->home_enabled?"中键开启 Wi-Fi 上报":
                s->home_status==HOME_ACK?"上报成功":
                s->home_status==HOME_OFFLINE?"请检查 Wi-Fi 连接":
                s->home_status==HOME_PAIR?"请检查地址与配对码":
                s->home_status==HOME_NETWORK?"网络连接失败":
                s->home_status==HOME_REPLY?"未收到回复":
                s->home_status==HOME_LOCAL?"发送失败":
                s->home_status==HOME_PAUSED?"已暂停":"等待上报";
            center(525,s->note?s->note:state,26);
            center(597,"USB  1 分钟   /   电池  10 分钟",22);
            center(656,"阅读休眠时暂停",22);
            hints(!s->home_ready?"上下选择":s->home_enabled?"中键关闭":"中键开启","长按返回");
            return;
        }
        if(!s->focus){
            center(500,"温湿度  气压  电压  海拔",24);
            center(544,"气阻  IAQ  TVOC 与 eCO2 等效",22);
            center(587,"请安装 InkCard 集成",24);
        }else if(s->focus==1){
            center(514,"温湿度  气压  电压",24);
            center(566,"使用内置 BTHome 集成",24);
        }else center(542,"停止向周围发送环境数据",24);
        if(s->beacon_error || s->note)center(650,s->note?s->note:"未能保存设置",24);
        else if(s->focus!=2){
            center(632,"附近设备可直接读取，未加密",22);
            center(673,"配对、传输或扫描时暂停",22);
        }
        hints("上下选择  中键应用","长按返回");return;
    }
    if(s->view==DIRECT_OPTIONS){
        header("临时直连");
        eyebrow(126,"Wi-Fi  /  2.4 GHz","AP");
        center(227,"卡片开启临时热点",36);
        center(343,"只供管理设备使用",28);
        center(402,"暂时断开原网络，保留配网",24);
        center(457,"空闲 10 分钟后关闭",24);
        center(512,"关闭后自动连接原网络",24);
        center(638,s->note?s->note:s->direct==DIRECT_STARTING?"正在开启":
            s->direct==DIRECT_STOPPING?"正在关闭":s->direct==DIRECT_FAILED?"开启失败，可重试":"每次生成新密码",24);
        hints(direct_running(s->direct)?"请稍候":"中键开启","长按返回");
        return;
    }
    if(s->view==OWNER_REQUEST){
        if(s->via_direct && !s->owner_code){
            header("临时直连");
            eyebrow(126,"Wi-Fi  /  仅供管理","2.4 GHz");
            left(35,203,"网络名称");
            center(265,s->hotspot.ssid,36);
            box(32,315,416,2);
            left(35,367,"本次密码");
            center(426,s->hotspot.password,32);
            box(32,481,416,2);
            row(541,"设备地址",!strcmp(s->player_ip,INK_DIRECT_IP)?s->player_ip:"正在连接");
            center(619,s->note?s->note:s->can_join?"可授权新设备":"上下拨动重新开放授权",24);
            center(670,"空闲 10 分钟后自动关闭",24);
            hints("中键保持直连回首页","长按关闭");
            return;
        }
        header("设备管理");
        eyebrow(126,"InkCard Link","USB / BLE / Wi-Fi");
        if(s->owner_code){
            char number[20];snprintf(number,sizeof number,"%06u",s->owner_code-1u);
            center(286,number,64);
            center(422,"仅在两端数字完全一致时授权",24);
            center(476,"允许此客户端管理文件和设备",24);
            center(531,"客户端授权在重启后保留",24);
            hints("中键确认授权","长按拒绝");
        }else{
            center(283,"InkCard",56);
            center(412,s->note?s->note:"在客户端选择连接设备",24);
            center(474,"首次连接需核对六位码",24);
            char count[40];snprintf(count,sizeof count,"已授权 %u / 4",s->owner_count);
            center(538,count,24);
            if(s->player_ip[0])center(610,s->player_ip,24);
            hints("中键重新开放","长按返回");
        }
        return;
    }
    header("控制中心");
    eyebrow(124,"InkCard","4.0   /   SYSTEM");
    for(unsigned i=0;i<2;i++){
        int y=175+251*i;
        bool hi=s->focus==i;
        corners(26,y,425,216,14);
        if(hi){tab(26,y,88,58,14);box(26,y+65,4,151);}
        else box(26,y+17,4,29);
        put(69,y+28,i?"02":"01",28,1,!hi);
        if(!i){
            for(int j=0;j<4;j++){
                int a=354+(j%2)*38,b=y+36+(j/2)*38;
                box(a,b,31,31);if(j!=1)white(a+4,b+4,23,23);
            }
        }else{
            for(int j=0;j<3;j++){
                int a=351+(j?j==1?49:28:11),b=y+43+j*26;
                box(351,b,71,4);white(a-3,b-3,20,10);box(a,b-5,14,14);
            }
        }
        put(57,y+101,i?"设置":"功能",48,0,true);
        left(57,y+167,i?"连接  /  屏幕  /  环境":"气体识别  /  海拔  /  副屏");
        if(hi)for(int j=0;j<11;j++)box(423+j,y+159+j,1,22-2*j);
    }
    hints("上下选择  中键进入","长按回首页");
}
static void directory(void)
{
    static const char *const names[]={"空气质量","我的相框","小智助手","电子书","气体识别","无线与设备",
        "游戏","NFC 标签","环境设置","海拔计","刷新与按键","小智设置","Home Assistant","设备管理","临时直连","电脑副屏","电池与续航"};
    static const char *const help[]={"实时与趋势","照片轮播","语音对话","TF 卡","采集与推理",
        "配网","TF 卡","读写","校准","高度与校准","显示","语音与数据","蓝牙","授权","Wi-Fi","蓝牙","电源"};
    _Static_assert(COUNT(names)==DIRECTORY_COUNT && COUNT(help)==DIRECTORY_COUNT,"directory");
    bool settings=setting_entry(s->focus);
    header(settings?"设置":"功能");
    eyebrow(121,settings?"SYSTEM":"FUNCTIONS",settings?"02":"01");
    for(unsigned j=0;j<menu_size(settings);j++){
        unsigned id=menu_entry(settings,j);
        field_choice((settings?184:182)+(settings?69:61)*j,48,id,names[id],help[id]);
    }
    hints("上下选择  中键打开","长按返回");
}
