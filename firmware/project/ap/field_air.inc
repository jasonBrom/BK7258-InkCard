#include "air_readout.h"
/* A seven-band IAQ scale is deliberately ordinal. The static index uses
 * a different scale and has its own history. Never map either to AQI. */
static void iaq_scale(bool valid,unsigned index)
{
    int level=(int)air_grade(index);
    for(int i=0;i<7;i++){
        int x=28+61*i;
        box(x,272,56,2);
        if(valid && i<level)hatch(x,263,56,8);
        if(valid && i==level){
            box(x,263,56,11);
            for(int j=0;j<7;j++)box(x+22+j,278+j,13-2*j,1);
        }
    }
}
static void reading_cell(int x,int y,unsigned id,const char *label,const char *unit,const char *value)
{
    symbol(x,y,id,true);
    pair_text(x+30,x+188,y,label,24,unit,24,true);
    text_box(x,y+46,value,44,0,true,188);
}
/* A retained sample is a snapshot, never relabel it as a live sample.
 * Compact age buckets avoid implying a ticking clock on a static panel. */
static const char *retained(char *out,unsigned cap)
{
    const char *phase=s->sulfur_auto?"扫描中":held_reading()?"散热中":"气体";
    unsigned mins=(uint32_t)(s->now-s->previous_air.published)/60000u;
    if(mins)snprintf(out,cap,"%s · %u 分钟前",phase,mins);
    else snprintf(out,cap,"%s · 上次读数",phase);
    return out;
}
static void air(void)
{
    header(titles[0]);
    const env_report_t *a=visible_air();
    const env_report_t *g=visible_gas();
    const air_result_t *q=&g->q;
    const reading_t e=visible_env();
    bool held=held_reading(), prior=held || app_gas_held(s), usable=iaq_ready(q);
    char v[48];
    const char *status=prior?retained(v,sizeof v):
        s->sulfur_auto?"扫描中":e.gas==GAS_COOLING || s->hold_air?"等待恢复":"BME690";
    if(!prior && !s->sulfur_auto && e.valid && !s->hold_air){
        if(a->climate==CLIMATE_WAIT)status="温湿度稳定中";
        else if(a->climate==CLIMATE_HELD)status="温湿度沿用上次";
        else if(a->adjusting)status="供电切换中";
        else if((a->post_scan && usable) || a->thermal_tail)status="扫描后平滑";
        else if(usable && q->accuracy<3)status="基线学习中";
    }
    unsigned index=usable?(display_iaq(g)+5)/10:0;
    int gap=air_grade_gap(usable && g->filtered && !prior && !s->hold_air && !s->sulfur_auto &&
        e.valid && e.gas==GAS_VALID,display_iaq(g),q->iaq10);
    if(gap){
        snprintf(v,sizeof v,"本次 BSEC  %u.%u",q->iaq10/10,q->iaq10%10);
        status=v;
    }
    eyebrow(115,gap?"平滑值  /  IAQ":"室内气体  /  IAQ",status);
    if(usable){
        snprintf(v,sizeof v,"%u",index);
        number(22,192,v,index>=1000?84:112);
    }else{
        const char *msg=s->sulfur_auto?"扫描中":e.gas==GAS_COOLING?"散热中":!e.valid?(s->air.serial?"传感异常":"采集中"):
            !q->enabled?"原始读数":!q->valid?"待稳定":"校准中";
        text_box(26,190,msg,40,0,true,212);
    }
    /* Always rate the number on the left. A raw BSEC sample can cross
     * a band before the smoothed display does, and is kept separate. */
    tab(257,145,196,60,13);
    if(usable && index<=500){
        put(300,174,air_label(index),32,1,false);
        white(341,159,2,30);
        text_box(396,174,air_range(index),24,1,false,100);
    }else text_box(355,174,q->enabled?"等待样本":"环境监测",32,1,false,166);
    if(usable){
        if(prior)strcpy(v,"扫描前读数");
        else snprintf(v,sizeof v,"%s校准 %u/3",gap?(gap>0?"本次高 ":"本次低 "):"",(unsigned)q->accuracy);
        text_box(355,229,v,24,1,true,196);
    }
    iaq_scale(usable,index);
    box(239,304,2,201);
    box(28,404,424,2);
    strcpy(v,"--");
    if(e.valid && a->climate!=CLIMATE_WAIT)temp(v,sizeof v,e.temp_centi);
    reading_cell(28,322,SYMBOL_TEMP,"温度","°C",v);
    if(e.valid && a->climate!=CLIMATE_WAIT)snprintf(v,sizeof v,"%u.%u",((unsigned)e.rh_centi+5)/100,((unsigned)e.rh_centi+5)/10%10);
    reading_cell(264,322,SYMBOL_HUM,"湿度","% RH",v);
    if(e.valid)snprintf(v,sizeof v,"%u.%u",((unsigned)e.pressure_pa+5)/100,((unsigned)e.pressure_pa+5)/10%10);
    reading_cell(28,434,SYMBOL_PRESS,"气压","hPa",v);
    if(tvoc_ready(q))snprintf(v,sizeof v,"%u",(unsigned)display_tvoc(g));
    else strcpy(v,"--");
    bool outside=tvoc_ready(q) && (tvoc_outside(display_tvoc(g)) || tvoc_outside(q->tvoc_ppb));
    reading_cell(264,434,SYMBOL_MOLECULE,prior?"TVOC 上次":outside?"TVOC 参考":"TVOC 等效","ppb",v);
    box(28,524,424,2);
    const air_height_t h=air_height(&s->height,e,a->climate==CLIMATE_OK,s->now);
    box(239,539,2,86);
    reading_cell(28,554,9,h.expired?"海拔 参考":"估算海拔","m",
        h.ready?(snprintf(v,sizeof v,"%ld",(long)h.metres),v):"--");
    if(eco2_ready(q))snprintf(v,sizeof v,"%u",(unsigned)q->eco2_ppm);
    else strcpy(v,"--");
    reading_cell(264,554,SYMBOL_MOLECULE,prior?"eCO₂ 上次":"eCO₂ 估算","ppm",v);
    box(28,641,424,2);
    const char *label=a->odor.state==ODOR_BACKGROUND?"近期气阻平稳":
        a->odor.state==ODOR_LEARN?"气阻背景学习中":odor_name(a->odor.state);
    if(!held && a->study.present)label=od_notice_label(&a->study);
    if(held && a->study.present)label="上次读数";
    if(!held){
        if(e.gas==GAS_COOLING || s->hold_air)label="等待气阻稳定";
        else if(e.gas!=GAS_VALID)label=e.gas==GAS_HEATING?"气阻预热":e.valid?"气阻无效":"等待传感器";
        else if(!q->enabled)label="气体电阻";
    }
    if(e.gas==GAS_VALID)ohm(v,sizeof v,e.gas_ohm);
    else strcpy(v,"-- kΩ");
    pair_text(28,452,683,label,28,v,28,true);
    footer(s->air_tflog_failed?"检查 TF 卡":actions[0]);
}
