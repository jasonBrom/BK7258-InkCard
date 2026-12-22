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
    header(s->view==TRIM_COMPARE || (s->view==TRIM_EDIT && s->compare_edit)?"仪表比对":"环境设置");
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
        rule(404);
        if(air_only){
            center(460,"连续测量室内空气",32);
            center(529,"不自动切换加热程序",24);
            center(580,"可在气体识别里手动扫描",24);
        }else{
            center(460,"定时扫描硫化氢特征",32);
            center(529,"共用一颗传感器",24);
            center(580,"扫描和散热时显示上次空气读数",24);
        }
        center(670,"选择后还需保存并应用",24);
        hints("上下切换  中键保留","长按取消");
        return;
    }
    if(s->view==TRIM_EDIT && i<TRIM_COUNT){
        if(s->compare_edit){reference_entry(i);return;}
        eyebrow(139,trim_name[i],"修改草稿");
        trim_label(v,sizeof v,s->trim_draft.value[i],i);
        center(257,v,48);
        rule(337);
        row(393,"短拨步长",i==TRIM_PA?"1 Pa":i==TRIM_RH?"0.1% RH":"0.1°C");
        row(471,"长拨步长",i==TRIM_PA?"1 hPa":i==TRIM_RH?"1% RH":"1°C");
        center(564,"新修正 = 原修正 + 参考值 - 当前读数",24);
        center(617,i==TRIM_RH?"先校温度，待湿度稳定后再调":
            i==TRIM_PA?"使用同一位置的实际气压":"参考仪器应靠近进气口并充分稳定",24);
        center(676,"上拨增加  /  下拨减少",24);
        hints("中键保留草稿","长按取消");
        return;
    }
    bool confirm=s->view==TRIM_CONFIRM;
    eyebrow(123,confirm?"核对设置":"监测与校准",s->status&1?"USB 供电":"电池供电");
    for(unsigned k=0;k<TRIM_COUNT;k++){
        trim_label(v,sizeof v,s->trim_draft.value[k],k);
        if(confirm)row(182+73*k,trim_name[k],v);
        else field_choice(172+61*k,54,k,trim_name[k],v);
    }
    if(confirm){
        row(474,"监测方式",mode);
        center(552,"将保存到本机",32);
        center(611,"下次采样生效，重启后保留",24);
        center(658,"不会清除气体学习记录",24);
        hints("中键确认保存","长按取消");return;
    }
    field_choice(416,54,ENV_STRATEGY,"监测方式",mode);
    field_choice(477,54,ENV_COMPARE,"仪表比对","一分钟中位数");
    box(28,512,424,1);
    field_choice(548,54,ENV_SAVE,"保存并应用","写入本机");
    field_choice(609,54,ENV_RESET,"恢复零修正","保留监测方式");
    center(679,s->note?s->note:!s->trim_ready?"传感器未就绪":
        "先校温度，再参照湿度计微调",24);
    hints("上下选择  中键编辑","长按退出");
}
