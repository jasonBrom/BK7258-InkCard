static void ref_value(char out[42],int raw,unsigned k,bool precise)
{
    const char *unit=k==REF_TEMP?"°C":k==REF_RH?"%":"hPa";
    unsigned u=(unsigned)(raw<0?-raw:raw);
    const char *sgn=raw<0?"-":"";
    if(precise || k==REF_PA)snprintf(out,42,"%s%u.%02u %s",sgn,u/100u,u%100u,unit);
    else snprintf(out,42,"%s%u.%u %s",sgn,u/100u,u/10u%10u,unit);
}
static void reference_view(void)
{
    const reference_t *a=&s->comparison;
    char buffer[56],v[42],d[42];
    snprintf(buffer,sizeof buffer,"%u / %u 次",(unsigned)a->count,REF_N);
    eyebrow(120,s->status&1?"USB 供电":"电池供电",buffer);
    put(54,177,"项目",24,1,true);
    put(221,177,"一分钟中位数",24,1,true);
    put(452,177,"极差",24,2,true);
    box(28,202,424,2);
    const char *const label[]={"温度","湿度","气压"};
    for(unsigned i=0;i<REF_CHANNELS;i++){
        int y=252+(int)i*105;
        bool hi=i==s->focus;
        if(hi){
            tab(24,y-23,68,46,10);
            for(int j=0;j<7;j++)box(95+j,y-7+j,1,14-2*j);
        }
        put(57,y,label[i],24,1,!hi);
        bool have=a->why==REF_READY;
        if(have){
            ref_value(v,a->median[i],i,true);ref_value(d,(int)a->spread[i],i,true);
        }else{strcpy(v,"--");strcpy(d,"--");}
        text_box(221,y,v,32,1,true,205);
        text_box(452,y-8,d,24,2,true,118);
        put(452,y+18,!have?"待测":(a->ready&(1u<<i))?"可比对":"请等待",24,2,true);
        box(28,y+54,424,1);
    }
    bool enabled=s->focus<REF_CHANNELS && (a->ready&(1u<<s->focus));
    const char *tip=a->why==REF_RECOVERY?"扫描恢复中，暂不取样":
        a->why==REF_POWER?"等待供电切换后稳定":
        a->why==REF_FILL?"正在积累连续有效样本":
        a->why!=REF_READY?"等待温湿度数据":!enabled?"读数起伏或到达量程边界":
        s->focus==REF_RH?"请先校准温度，待湿度稳定":
        s->focus==REF_PA?"使用同一高度的实测气压":"让参考表与卡片在同一处稳定";
    center(570,s->note?s->note:tip,24);
    center(628,"极差表示这段时间内的波动",24);
    center(667,"比对期间建议使用空气优先",24);
    hints(enabled?"中键输入参考值":"上下切换项目","长按返回");
}
static void reference_entry(unsigned i)
{
    unsigned k=i==TRIM_PA?REF_PA:i==TRIM_RH?REF_RH:REF_TEMP;
    int measured=s->comparison.median[k];
    int bias=s->trim_draft.value[i],old=s->trim_saved.value[i];
    int target=reference_round(measured,k)+bias-old;
    char v[42];
    eyebrow(125,trim_name[i],"输入参考值");
    ref_value(v,target,k,false);center(219,v,48);
    center(285,"请调至参考仪器上的数值",24);
    rule(335);
    ref_value(v,measured,k,true);row(382,"卡片中位数",v);
    trim_label(v,sizeof v,old,i);row(459,"已保存修正",v);
    trim_label(v,sizeof v,bias,i);row(536,"草稿修正",v);
    center(619,s->note?s->note:i==TRIM_PA?"勿输入海平面气压":
           i==TRIM_RH?"湿度修正由两种供电共用":"保存后请重新核对湿度",22);
    center(671,"上拨增加  下拨减少  长拨大步调节",24);
    hints("中键保留草稿","长按取消");
}
