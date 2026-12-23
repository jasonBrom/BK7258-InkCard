/* Two instrument dials, 20 steps each. Draw the active sectors across
 * their full depth. The inactive track and ticks stay in place. */
static void pc_dial(int cx,const char *title,uint16_t load,uint16_t t)
{
    static const int16_t dir[20][2]={
        {-935,416},{-1002,213},{-1024,0},{-1002,-213},{-935,-416},
        {-828,-602},{-685,-761},{-512,-887},{-316,-974},{-107,-1018},
        {107,-1018},{316,-974},{512,-887},{685,-761},{828,-602},
        {935,-416},{1002,-213},{1024,0},{1002,213},{935,416}};
    char b[20];
    int cy=237;
    put(cx,112,title,28,1,true);
    unsigned active=load==UINT16_MAX?0:(load+25u)/50u;
    for(unsigned i=0;i<20;i++){
        int dx=dir[i][0],dy=dir[i][1];
        int sx=(84*dx+102400)/1024-100,sy=(84*dy+102400)/1024-100;
        for(int y=sy-12;y<=sy+12;y++)for(int x=sx-12;x<=sx+12;x++){
            int radius=x*dx+y*dy,lateral=abs(y*dx-x*dy);
            if(radius<76*1024 || radius>92*1024 || lateral*11>radius)continue;
            if(i<active || radius>=89*1024 || (radius>=83*1024 && lateral<1400))
                badge_pixel(fb,cx+x,cy+y,true);
        }
    }
    if(load!=UINT16_MAX)snprintf(b,sizeof b,"%u.%u",load/10,load%10);
    else strcpy(b,"--");
    int h=strlen(b)>4?41:50;
    int digits=(int)strlen(b)*(h*72/112)-(strchr(b,'.')?(h*72/112+1)/2:0);
    number(cx-(digits+23)/2,220,b,h);
    put(cx+(digits+23)/2,229,"%",24,2,true);
    if(t==UINT16_MAX)strcpy(b,"-- °C");
    else snprintf(b,sizeof b,"%u.%u °C",t/10,t%10);
    put(cx,275,b,24,1,true);
}
static void pc_memory(uint16_t load,uint32_t used,uint32_t total)
{
    char b[48];
    unsigned a=(used*10u+512)/1024,z=(total*10u+512)/1024;
    put(28,349,"RAM",28,0,true);
    snprintf(b,sizeof b,"%u.%u / %u.%u GiB",a/10,a%10,z/10,z%10);
    text_box(220,349,b,24,1,true,225);
    snprintf(b,sizeof b,"%u.%u%%",load/10,load%10);
    put(452,349,b,28,2,true);
    unsigned n=(load*33u+500)/1000;
    for(unsigned j=0;j<33;j++){
        int x=27+13*j;
        if(j<n)box(x,379,10,22);
        else{box(x,379,10,2);box(x,399,10,2);box(x+4,386,2,8);}
    }
}
/* Arrows and units have fixed anchors, even when a rate crosses a prefix. */
static void pc_speed(int x,int y,const char *label,uint32_t v,bool up)
{
    int dir=up?-1:1;
    box(x+8,y-10,3,22);
    for(int i=0;i<10;i++){
        box(x+i,y+dir*i-1,3,3);
        box(x+17-i,y+dir*i-1,3,3);
    }
    put(x+32,y,label,24,0,true);
    char b[20];
    const char *units[]={"KiB/s","MiB/s","GiB/s","TiB/s"};
    unsigned k=0;
    if(v==UINT32_MAX)strcpy(b,"--");
    else if(v<1024)snprintf(b,sizeof b,"%u",(unsigned)v);
    else{
        k=1;
        while(v>=1024u*1024u){v/=1024;k++;}
        unsigned t=(v*10u+512)/1024;
        if(t>=10240){k++;t=10;}
        snprintf(b,sizeof b,"%u.%u",t/10,t%10);
    }
    text_box(x,y+45,b,36,0,true,124);
    if(v!=UINT32_MAX)put(x+193,y+48,units[k],22,2,true);
}
static void pc_trace(int y,const pc_panel_t *p)
{
    uint32_t peak=1;
    for(unsigned i=0;i<p->count;i++){
        uint32_t n=p->traffic[i];
        if(n!=UINT32_MAX && n>peak)peak=n;
    }
    /* Inbound + outbound, newest at right. A missing point is a gap,
     * a zero is a short dash. Scale the strip to its visible maximum. */
    for(unsigned i=0;i<PC_HISTORY;i++){
        int x=124+11*i;
        if(i+p->count<PC_HISTORY){box(x+3,y+31,2,2);continue;}
        uint32_t n=p->traffic[i+p->count-PC_HISTORY];
        if(n==UINT32_MAX)continue;
        int h=n?4+(int)(21ull*n/peak):2;
        box(x,y+33-h,8,h);
    }
}
static void pc_row(int y,bool net,const pc_metrics_t *data)
{
    rule(y);
    tab(28,y,66,34,8);put(60,y+16,net?"网络":"磁盘",24,1,false);
    const uint32_t *v=data->value;
    pc_speed(28,y+62,net?"下载":"读取",v[net?PC_RX:PC_READ],false);
    pc_speed(259,y+62,net?"上传":"写入",v[net?PC_TX:PC_WRITE],true);
    box(239,y+44,2,80);
    if(net)pc_trace(y,&s->pc);
    else{
        char b[28];unsigned d=data->gauge[PC_DISK];
        if(d!=UINT16_MAX){
            snprintf(b,sizeof b,"活动时间  %u.%u%%",d/10,d%10);
            right(y+21,b);
        }
    }
}
static void pc_bluetooth(int x,int y)
{
    box(x-1,y-15,3,31);
    for(int k=-1;k<=1;k+=2)for(int i=0;i<10;i++){
        box(x+i-1,y+k*(14-i)-1,3,3);
        box(x-9+2*i,y+k*(i-4)-1,4,3);
    }
}
static void pc_wait(bool offline)
{
    corners(28,119,423,242,18);
    hatch(61,119,46,8);
    box(80,178,154,112);white(85,183,144,102);
    box(153,289,8,19);box(125,306,64,5);
    for(int j=0;j<5;j++)box(107+21*j,242-j*11,15,21+j*11);
    box(331,170,80,135);white(336,175,70,125);
    box(343,185,56,31);white(349,192,15,17);white(369,192,22,17);
    for(int j=0;j<3;j++)box(343,224+j*17,56,4);
    box(362,286,18,4);
    for(int j=0;j<2;j++){box(246+j*59,234,12,4);}
    pc_bluetooth(282,236);
    center(429,offline?"连接已中断":"等待电脑连接",36);
    center(493,offline?"请重新运行电脑端程序":"请保持本页开启",24);
    rule(563);
    put(28,607,"01",24,0,true);left(88,607,"首次使用请在设备管理中配对");
    put(28,663,"02",24,0,true);left(88,663,"电脑运行 InkMeter.exe");
}
static void pc_view(void)
{
    const pc_panel_t *p=&s->pc;
    header("电脑副屏");
    if(!p->live && direct_running(s->direct)){
        center(356,"请先退出临时直连",32);
        center(425,"再打开电脑副屏",24);
    }else if(!p->live)pc_wait(p->disconnected);
    else{
        const uint16_t *g=p->data.gauge;
        pc_dial(128,"CPU",g[PC_CPU],g[PC_CPU_TEMP]);
        pc_dial(352,"GPU",g[PC_GPU],g[PC_GPU_TEMP]);
        box(239,107,2,182);
        rule(311);
        pc_memory(g[PC_RAM],p->data.value[PC_USED],p->data.value[PC_TOTAL]);
        pc_row(430,false,&p->data);
        pc_row(574,true,&p->data);
    }
    box(24,728,432,2);
    pc_bluetooth(40,763);
    left(66,763,p->live?"数据同步中":"蓝牙待机");
    right(763,"中键  返回功能");
}