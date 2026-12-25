static const char *const trim_name[]={"USB 温度修正","电池温度修正","相对湿度微调","气压微调"};
static void trim_label(char *v,size_t n,int a,unsigned i)
{
    unsigned u=(unsigned)abs(a);
    const char *sign=a<0?"-":a?"+":"";
    const char *unit=i<=TRIM_BAT?"°C":i==TRIM_RH?"% RH":"hPa";
    if(i==TRIM_PA)snprintf(v,n,"%s%u.%02u %s",sign,u/100,u%100,unit);
    else snprintf(v,n,"%s%u.%u %s",sign,u/100,u/10%10,unit);
}
#include "compare_view.inc"
static void trim_view(void)
{
    header(s->view==TRIM_COMPARE || (s->view==TRIM_EDIT && s->compare_edit)?"仪表比对":"环境校准");
    if(s->view==TRIM_COMPARE){reference_view();return;}
    char v[52];
    unsigned i=s->focus;
    bool air_only=s->trim_draft.air_only!=0;
    const char *mode=air_only?"空气优先":"交替监测";
    if(s->view==TRIM_EDIT && i==ENV_STRATEGY){
        eyebrow(123,"监测方式","修改草稿");
        for(unsigned k=0;k<2;k++){
            bool hi=(unsigned)air_only==k;
            int y=211+106*k;
            if(hi){tab(24,y-43,432,86,16);white(30,y-31,3,62);}
            pair_text(46,434,y,k?"空气优先":"交替监测",28,
                      k?"手动扫描":"约 5 分钟一次",24,!hi);
        }
        if(!air_only)center(513,"扫描和散热时保留上次读数",24);
        hints("中键确认","长按取消");
        return;
    }
    if(s->view==TRIM_EDIT && i<TRIM_COUNT){
        if(s->compare_edit){reference_entry(i);return;}
        eyebrow(139,trim_name[i],"修正值");
        trim_label(v,sizeof v,s->trim_draft.value[i],i);
        center(257,v,48);
        rule(337);
        row(393,"短拨步长",i==TRIM_PA?"1 Pa":i==TRIM_RH?"0.1% RH":"0.1°C");
        row(471,"长拨步长",i==TRIM_PA?"1 hPa":i==TRIM_RH?"1% RH":"1°C");
        if(i==TRIM_PA)center(604,"请输入当地实际气压",24);
        hints("中键确认","长按取消");
        return;
    }
    bool confirm=s->view==TRIM_CONFIRM;
    eyebrow(123,confirm?"恢复零修正":"监测与校准",s->status&1?"USB 供电":"电池供电");
    for(unsigned k=0;k<TRIM_COUNT;k++){
        trim_label(v,sizeof v,s->trim_draft.value[k],k);
        if(confirm)row(182+73*k,trim_name[k],v);
        else field_choice(172+61*k,54,k,trim_name[k],v);
    }
    if(confirm){
        row(474,"监测方式",mode);
        center(552,"清零全部环境修正值？",30);
        center(639,"保留监测方式和气体学习记录",24);
        hints("中键清零","长按取消");return;
    }
    field_choice(416,54,ENV_STRATEGY,"监测方式",mode);
    field_choice(477,54,ENV_COMPARE,"仪表比对","一分钟中位数");
    box(28,524,424,1);
    field_choice(588,54,ENV_RESET,"恢复零修正","");
    if(s->note || !s->trim_ready)center(679,s->note?s->note:"传感器未就绪",24);
}
