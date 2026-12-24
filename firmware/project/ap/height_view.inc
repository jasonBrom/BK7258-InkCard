static void height_string(char *buf,size_t n,int32_t value,bool sign)
{
    unsigned x=value<0?0u-(unsigned)value:(unsigned)value;
    snprintf(buf,n,"%s%u.%u",value<0?"-":sign&&value?"+":"",x/10,x%10);
}
static void pressure_string(char *buf,size_t n,unsigned p)
{
    snprintf(buf,n,"%u.%02u hPa",p/100,p%100);
}
static void height_trail(const elevation_t *z)
{
    corners(28,335,422,218,14);
    if(!z->count){
        center(446,"等待更多气压样本",24);return;
    }
    trend_extent_t scale={0};
    unsigned first=(z->cursor+HEIGHT_HISTORY-z->count)%HEIGHT_HISTORY;
    for(unsigned i=0;i<z->count;i++)
        trend_include(&scale,z->count-1-i,z->history[(first+i)%HEIGHT_HISTORY]);
    trend_grid(362,41);
    int px=0,py=0;
    for(unsigned i=0;i<z->count;i++){
        int32_t v=z->history[(first+i)%HEIGHT_HISTORY];
        int x=trend_x(&scale,z->count-1-i,40,440);
        int y=trend_y(&scale,v,10,444,82);
        if(i)line(px,py,x,y);
        if(!i || z->count<=24)trend_dot(x,y,false);
        px=x;py=y;
    }
    trend_dot(px,py,z->count<=24);
    char a[32],b[32],low[40],high[40];
    height_string(a,sizeof a,scale.low,true);
    height_string(b,sizeof b,scale.high,true);
    if(z->count==1){center(584,a,24);return;}
    snprintf(low,sizeof low,"最低 %s",a);snprintf(high,sizeof high,"最高 %s",b);
    pair_text(28,452,584,low,24,high,24,true);
}
static void height_view(void)
{
    const elevation_t *z=&s->height;
    bool fresh=height_fresh(z,s->now);
    const char *motion=z->imu_mode==IMU_STILL?(z->offset_still?"六轴 · 偏置待核":"六轴 · 平稳"):z->imu_mode==IMU_MOVING?"六轴 · 移动":
        z->imu_mode==IMU_LOST?"仅气压":"六轴就绪中";
    char a[48],b[48];
    header("海拔与高度");
    if(s->view==ALT_MENU){
        eyebrow(123,"高度工具","本次开机有效");
        choice(200,0,"相对高度归零","设为起点");
        choice(282,1,"输入已知海拔","就地校准");
        choice(364,2,"输入海平面气压","当地 QNH");
        choice(446,3,"还原标准参考","1013.25 hPa");
        choice(528,4,"查看读数","返回");
        center(639,s->note?s->note:"天气变化后请重新校准",24);
        hints("上下选择  中键确认","长按返回");return;
    }
    if(s->view==ALT_EDIT){
        bool qnh=s->focus==2;
        eyebrow(124,qnh?"海平面气压":"已知海拔",qnh?"QNH":"就地校准");
        if(qnh){
            unsigned p=(unsigned)z->edit_value;
            snprintf(a,sizeof a,"%u.%02u",p/100,p%100);
        }else height_string(a,sizeof a,z->edit_value,false);
        number(24,214,a,qnh?75:88);
        put(450,229,qnh?"hPa":"m",32,2,true);
        rule(296);
        eyebrow(343,"短拨步长",qnh?"单位  hPa":"单位  m");
        static const char *const steps[HEIGHT_STEPS+1]={"0.01","0.1","1","10","100","1000"};
        for(unsigned j=0;j<HEIGHT_STEPS;j++){
            int x=68+(int)j*86;
            bool focus=j==z->step_index;
            if(focus)tab(x-40,381,80,62,12);
            else box(x-37,441,74,2);
            put(x,411,steps[j+!qnh],24,1,!focus);
        }
        pair_text(28,452,482,"向上长拨调大",24,"向下长拨调小",24,true);
        rule(521);
        center(575,qnh?"参考当地气象站最新 QNH":"确认后静置，等待校准",24);
        center(633,s->note?s->note:qnh?"请勿填入本机实测气压":"请使用所在位置的已知海拔",24);
        center(684,"短拨上加  /  短拨下减",24);
        hints("中键应用","长按取消");return;
    }
    const height_fix_t *f=&z->fix;
    if(f->kind){
        bool local=f->kind==FIX_LOCAL;
        eyebrow(128,local?"已知海拔校准":"相对高度归零",motion);
        if(local){height_string(a,sizeof a,f->target10,false);strcat(a," m");}
        else strcpy(a,"0.0 m");
        row(219,local?"目标海拔":"目标高度",a);
        snprintf(a,sizeof a,"%u / %u",f->count,f->goal);
        center(329,a,56);
        unsigned gap=8u,w=(424u-gap*(f->goal-1u))/f->goal;
        for(unsigned i=0;i<f->goal;i++){
            int x=28+(int)(i*(gap+w));
            box(x,388,(int)w,17);
            if(i>=f->count)white(x+2,390,(int)w-4,13);
        }
        center(459,f->status==FIX_UNSTEADY?"检测到波动，重新计数":"请把卡片静置在参考位置",24);
        center(508,"每 3 秒一次  /  最长等待 45 秒",24);
        if(f->count>1)snprintf(a,sizeof a,"%u Pa",f->spread);
        else strcpy(a,"--");
        row(596,"气压极差",a);
        center(669,"采样未完成时保留原参考",24);
        hints("中键取消","保持静止");return;
    }
    bool chart=z->chart;
    const char *ref=!z->reference_type?"标准气压 · 未校准":
        z->reference_old?"上次校准":z->reference_type==HEIGHT_LOCAL?"已知海拔校准":"海平面气压校准";
    eyebrow(124,chart?"相对高度":z->reference_type?"估算海拔":"气压高度",motion);
    if(fresh){
        int32_t dm=chart?z->delta10:z->height10;
        height_string(a,sizeof a,dm,false);
        size_t len=strlen(a);
        int sz=len>=8?65:len==7?75:len==6?88:100;
        number(24,218,a,sz);
        put(449,232,"m",32,2,true);
    }else center(211,"等待稳定气压",32);
    if(chart){
        snprintf(a,sizeof a,"%u 个样本 / m",(unsigned)z->count);
        eyebrow(297,"相对高度变化",a);
        height_trail(z);
    }else{
        box(28,298,424,2);
        if(fresh){height_string(a,sizeof a,z->delta10,true);strcat(a," m");}
        else strcpy(a,"--");
        row(351,"相对起点",a);
        if(fresh)pressure_string(a,sizeof a,(unsigned)(z->pressure+.5f));else strcpy(a,"--");
        row(433,"气压",a);
        pressure_string(b,sizeof b,(unsigned)(z->reference+.5f));
        row(515,z->reference_type==HEIGHT_LOCAL?"等效海平面气压":"海平面参考",b);
    }
    if(f->status==FIX_SUCCESS)snprintf(b,sizeof b,"%u 次 · 极差 %u Pa",f->count,f->spread);
    else if(fresh && !z->suspect && height_spread(z)!=UINT32_MAX)
        snprintf(b,sizeof b,"近 7 次极差 %u Pa",height_spread(z));
    else strcpy(b,fresh?"BME690":"等待样本");
    pair_text(28,452,618,z->suspect?"等待复测":ref,24,b,24,true);
    const char *hint=s->height_write_failed?"校准仅本次有效，保存失败":f->status==FIX_SUCCESS?"静置采样完成，参考已更新":
        f->status==FIX_REJECTED?"参考值与气压不符，未应用":
        f->status==FIX_TIMEOUT?"未等到稳定气压，原参考已保留":
        f->status==FIX_CANCELLED?"采样已取消，原参考已保留":
        !z->reference_type?"中键可用已知海拔校准":z->reference_old?"请重新校准高度参考":"气压随天气变化，请定期校准";
    if(!s->height_write_failed && f->status==FIX_READY && z->reference_type && !z->reference_old){
        unsigned mins=(s->now-z->reference_at)/60000u;
        snprintf(a,sizeof a,"参考 %u 分钟前 · 留意气压变化",mins);
        hint=a;
    }
    center(674,hint,24);
    hints(chart?"上下切回读数":"上下看趋势","中键工具  长按返回");
}
