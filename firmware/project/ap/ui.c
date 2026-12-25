/* One frame, 60 bytes per row. Static glyphs and artwork are read from XIP.
 * One task owns drawing. No SD, socket or sensor calls in the text renderer. */
#include "ui.h"
#include "board_pins.h"
#include "trend_plot.h"
#include "book.h"
#include "storage.h"
#include "connectivity.h"
#include "nose.h"
#include "voice.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ink_assets.inc"
#include "ink_unpack.h"
#include "ink_wrap.h"
#include "ink_stem.h"

#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
static uint8_t *fb;
static const model_t *s;
static const char *titles[]={"空气质量","我的相框","小智助手","电子书","气体识别","连接与设备"};
static const char *labels[]={"环境背景","咖啡","茶叶","运行模型"};
static const char *actions[]={"查看趋势","全屏欣赏","开始对话","进入阅读","采集与识别","管理连接"};
static void box(int x,int y,int w,int h){badge_rect(fb,x,y,w,h,true);}
static void white(int x,int y,int w,int h){badge_rect(fb,x,y,w,h,false);}
static void rule(int y){box(28,y,424,2);}
static void line(int x,int y,int a,int b)
{
    int dx=abs(a-x), dy=-abs(b-y), ix=x<a?1:-1, iy=y<b?1:-1, e=dx+dy;
    for (;;) {
        box(x,y,2,2);
        if (x==a && y==b) break;
        int d=e+e;
        if(d>=dy){e+=dy;x+=ix;}
        if(d<=dx){e+=dx;y+=iy;}
    }
}
static unsigned rune(const char **ptr)
{
    const unsigned char *p=(const unsigned char *)*ptr;
    unsigned a=*p++, count=0;
    if (a>=0xf0 && a<=0xf4){a&=7;count=3;}
    else if(a>=0xe0 && a<0xf0){a&=15;count=2;}
    else if(a>=0xc2 && a<0xe0){a&=31;count=1;}
    else if(a>=128)a='?';
    while(count--){
        if ((*p&0xc0)!=0x80) {a='?';break;}
        a=(a<<6)|(*p++&63);
    }
    *ptr=(const char *)p;
    return a;
}
#include "ink_alias.inc"
static unsigned index_for(unsigned c)
{
    if (c>=32 && c<=126) return c-32;
    if(c>=0xf900 || (c>=0x2f00 && c<0x2fd6)){
        unsigned equivalent=ink_equivalent(c);
        if(equivalent)c=equivalent;
    }
    if(c>=0x4e00 && c<0x9ff0)return 95+COUNT(extra_chars)+c-0x4e00;
    if(c>=0x3400 && c<0x4db6)return 95+COUNT(extra_chars)+(0x9ff0-0x4e00)+c-0x3400;
    unsigned a=0,b=COUNT(extra_chars);
    while(a<b){
        unsigned m=(a+b)>>1;
        if(extra_chars[m]==c)return 95+m;
        if(extra_chars[m]<c)a=m+1;else b=m;
    }
    return '?'-32;
}
#include "ink_cache.inc"
/* Keep narrow SI marks attached to their digits in UI text. Prose
 * wrapping and the reader continue to use their own fixed-width grid. */
static int text_advance(unsigned u,int size)
{return u<128 || u==0xb0 || u==0x2082 ? size/2:size;}
static int width(const char *str,int size)
{
    int w=0;
    while (*str){unsigned u=rune(&str);if(!ink_ignorable(u))w+=text_advance(u,size);}
    return w;
}
/* Most labels use native 24-pixel ideograms. Shift one row directly
 * onto the 1-bit framebuffer. Clip exceptional placements separately. */
static void ink(int x,int y,const uint8_t *bits,int sw,int sh,int w,int h,bool black)
{
    if(w<=0 || h<=0)return;
    /* Source data and output pixels are monochrome. Fit before clipping
     * so a glyph at the page edge has exactly the same stem weights. */
    static uint8_t fitted[64*8];
    if(sw!=w && sw==sh && w==h && sw>=20 && sw<=36 && w>=20 && w<=64){
        ink_stem_fit(fitted,bits,(unsigned)sw,(unsigned)w);
        sw=sh=w;bits=fitted;
    }
    if(x<0 || y<0 || w>80 || x>BADGE_W-w || y>BADGE_H-h){
        for(int j=0;j<h;j++){
            const uint8_t *p=bits+(j*sh/h)*((sw+7)/8);
            for(int i=0;i<w;i++){
                int u=i*sw/w;
                if(p[u>>3]&(128>>(u&7)))badge_pixel(fb,x+i,y+j,black);
            }
        }
        return;
    }
    unsigned offset=x&7;
    uint8_t value=black?0u:255u;
    if(sw==24 && w==24){
        for(int j=0;j<h;j++){
            const uint8_t *p=bits+3*(j*sh/h);
            unsigned v=(((unsigned)p[0]<<16)|((unsigned)p[1]<<8)|p[2])<<(8-offset);
            uint8_t *d=fb+(y+j)*60+x/8;
            d[0]^=(d[0]^value)&(v>>24);
            d[1]^=(d[1]^value)&(v>>16);
            d[2]^=(d[2]^value)&(v>>8);
            if(offset)d[3]^=(d[3]^value)&v;
        }
        return;
    }
    if(sw==w && sh==h && w<=64){
        unsigned n=(w+7)/8,mask=255u<<((0u-w)&7u);
        bool tail=offset+(unsigned)w>n*8u;
        for(int j=0;j<h;j++){
            uint8_t *d=fb+(y+j)*60+x/8;
            unsigned carry=0;
            for(unsigned b=0;b<n;b++){
                unsigned v=*bits++;
                if(b+1==n)v&=mask;
                unsigned pixels=carry|(v>>offset);
                d[b]^=(d[b]^value)&pixels;
                carry=v<<(8-offset);
            }
            if(tail)d[n]^=(d[n]^value)&carry;
        }
        return;
    }
    uint8_t source[80];
    for(int i=0;i<w;i++)source[i]=(uint8_t)(i*sw/w);
    for(int j=0;j<h;j++){
        const uint8_t *p=bits+(j*sh/h)*((sw+7)/8);
        uint8_t *d=fb+(y+j)*60+x/8;
        for(int i=0;i<w;i++){
            unsigned u=source[i],v=i+offset;
            if(p[u>>3]&(128u>>(u&7)))
                d[v>>3]^=(d[v>>3]^value)&(128u>>(v&7));
        }
    }
}
#include "typeset.inc"
static void left(int x,int y,const char *t){put(x,y,t,24,0,true);}
static void right(int y,const char *t){put(452,y,t,24,2,true);}
static void center(int y,const char *t,int px){put(240,y,t,px,1,true);}
static void number(int x,int y,const char *str,int h)
{
    int w=h*72/112;
    const char *dot=strchr(str,'.');
    int px=(int)strlen(str)*w-(dot?(w-w/2):0);
    CHECK_BOUNDS(x,y-h/2,px,h,str);(void)px;
    while(*str) {
        int i=*str=='.'?10:*str=='-'?11:*str-'0';
        if(i>=0 && i<=11) figure(i==10?x-w/4:x,y-h/2,(unsigned)i,w,h,true);
        x+=i==10?w/2:w;
        str++;
    }
}
#include "field_ui.inc"
static void temp(char *t,int n,int value)
{
    int tenth=(abs(value)+5)/10;
    snprintf(t,n,"%s%d.%d",value<0 && tenth?"-":"",tenth/10,tenth%10);
}
static void ohm(char *t,int n,unsigned v)
{
    unsigned d=(v+50)/100;
    snprintf(t,n,"%u.%u kΩ",d/10,d%10);
}
static const char *odor_name(unsigned state)
{
    static const char *names[]={"等待读数","学习背景","接近背景","变化待确认","气阻下降",
        "气阻上升","温湿度波动","回到背景"};
    return state<COUNT(names)?names[state]:names[0];
}
static bool held_reading(void)
{
    return app_full_held(s);
}
static const env_report_t *visible_air(void)
{
    static const env_report_t empty={.env.gas=GAS_COOLING,.climate=CLIMATE_WAIT};
    if(!s->hold_air)return &s->air;
    return held_reading()?&s->previous_air:&empty;
}
static reading_t visible_env(void)
{return s->hold_air?visible_air()->env:s->env;}
static const env_report_t *visible_gas(void)
{
    const env_report_t *g=app_display_gas(s);
    return g?g:visible_air();
}

static void height_string(char *buf,size_t n,int32_t value,bool sign);
#include "field_air.inc"

static bool metric(const reading_t *r,int32_t *val,int point)
{
    if(s->focus==7){
        if(point<0){
            const air_result_t *q=&visible_gas()->q;
            if(!eco2_ready(q))return false;
            *val=(int32_t)q->eco2_ppm;
        }else{
            if(!(s->history[point].valid&16u))return false;
            *val=(int32_t)s->history[point].eco2;
        }
        return true;
    }
    if(s->focus==6){
        if(point<0){
            const air_result_t *q=&visible_gas()->q;
            if(!static_iaq_ready(q))return false;
            *val=(int32_t)q->static10;
        }else{
            if(!(s->history[point].valid&4u))return false;
            *val=(int32_t)s->history[point].static10;
        }
        return true;
    }
    if(s->focus==4 || s->focus==5){
        bool tvoc=s->focus==5;
        if(point<0){
            const env_report_t *e=visible_gas();
            if(tvoc?!tvoc_ready(&e->q):!iaq_ready(&e->q))return false;
            *val=tvoc?(int32_t)display_tvoc(e):(int32_t)display_iaq(e);
        }else{
            if(!(s->history[point].valid&(tvoc?2:1)))return false;
            *val=tvoc?(int32_t)s->history[point].tvoc:(int32_t)s->history[point].iaq10;
        }
        return true;
    }
    if(s->focus<2 && (point<0?visible_air()->climate==CLIMATE_WAIT:(s->history[point].valid&8u)))return false;
    if(!r->valid || (s->focus==2 && r->gas!=GAS_VALID))return false;
    *val=s->focus==0?r->temp_centi:s->focus==1?(int32_t)r->rh_centi:
        s->focus==2?(int32_t)r->gas_ohm:(int32_t)r->pressure_pa;
    return true;
}
static void value(int32_t x,char *v)
{
    if(s->focus==0)temp(v,32,x);
    if(s->focus==1)snprintf(v,32,"%ld.%ld %%",(long)(x+5)/100,(long)(x+5)/10%10);
    if(s->focus==2)ohm(v,32,x);
    if(s->focus==3)snprintf(v,32,"%ld.%ld hPa",(long)(x+5)/100,(long)(x+5)/10%10);
    if(s->focus==4 || s->focus==6)snprintf(v,32,"%ld.%ld",(long)x/10,(long)x%10);
    if(s->focus==5)snprintf(v,32,"%ld ppb",(long)x);
    if(s->focus==7)snprintf(v,32,"%ld ppm",(long)x);
}
static void trend_dot(int x,int y,bool end)
{
    if(end){
        /* A light moat keeps the last observation distinct even on a steep line. */
        white(x-7,y-7,15,15);
        box(x-6,y-3,13,7);box(x-5,y-5,11,11);box(x-3,y-6,7,13);
        white(x-3,y-2,7,5);white(x-2,y-3,5,7);
    }else{
        box(x-3,y-2,7,5);box(x-2,y-3,5,7);
    }
}

static void trend_age(char *buf,size_t cap,uint32_t age)
{
    unsigned min=age/60000u;
    if(min>=60)snprintf(buf,cap,"%u时%02u分前",min/60,min%60);
    else if(min)snprintf(buf,cap,"%u 分钟前",min);
    else if(age>=1000)snprintf(buf,cap,"%u 秒前",(unsigned)age/1000u);
    else snprintf(buf,cap,"现在");
}

static int32_t trend_minimum(unsigned focus,int32_t high)
{
    /* A tiny fraction of a degree must not look like a full-height spike. */
    static const int32_t floor[]={50,100,500,100,50,20,50,50};
    if(focus==2 && high/20>floor[2])return high/20;
    return floor[focus];
}

static void trend_grid(int top,int step)
{
    for(int i=0;i<5;i++)for(int x=40;x<=440;x+=10)box(x,top+i*step,3,1);
}

static void trend(void)
{
    static const char *names[]={"温度 / °C","湿度 / %","气体电阻 / kΩ","气压 / hPa","室内气体 / IAQ","TVOC 等效 / ppb","静态指数 / s-IAQ","eCO₂ 估算 / ppm"};
    header("空气趋势");
    const reading_t cur=visible_env();
    int32_t z;
    char t[32]="--";
    if(metric(&cur,&z,-1))value(z,t);
    else if(s->hold_air && !held_reading())strcpy(t,"等待恢复");
    else if(s->focus>=4 && s->air.q.enabled)strcpy(t,s->air.q.valid?"校准中":"等待样本");
    else if(s->focus==2 && s->env.gas==GAS_HEATING)strcpy(t,"预热中");
    else if(s->focus==2 && s->env.gas==GAS_COOLING)strcpy(t,"散热中");
    else if(s->focus==2 && s->env.valid)strcpy(t,"本次无效");
    if(s->focus==4 && iaq_ready(&visible_gas()->q)){
        unsigned n=(display_iaq(visible_gas())+5u)/10u;
        char rated[56];snprintf(rated,sizeof rated,"%s  %s",t,air_label(n));
        pair_text(28,452,138,names[s->focus],24,rated,28,true);
    }else pair_text(28,452,138,names[s->focus],24,t,28,true);
    if(held_reading() || (s->focus>=4 && app_gas_held(s))){
        char details[48];
        put(452,178,retained(details,sizeof details),24,2,true);
    }else if(s->focus==4 && iaq_ready(&visible_air()->q)){
        const air_result_t *q=&visible_air()->q;
        char raw[48];
        snprintf(raw,sizeof raw,"BSEC  %u.%u",q->iaq10/10,q->iaq10%10);
        snprintf(t,sizeof t,"校准 %u/3",(unsigned)q->accuracy);
        pair_text(28,452,178,raw,22,t,22,true);
        put(246,178,visible_air()->post_scan?"扫描后平滑":"相对指数",22,1,true);
    }else if(s->focus==7){
        const air_result_t *q=&visible_air()->q;
        char grade[32]="--";
        if(eco2_ready(q))snprintf(grade,sizeof grade,"校准 %u/3",(unsigned)q->eco2_accuracy);
        pair_text(28,452,178,"气体响应推算 · 非实测",22,grade,22,true);
    }else if(s->focus==5 && tvoc_ready(&visible_air()->q)){
        const air_result_t *q=&visible_air()->q;
        char raw[40],grade[32];
        snprintf(raw,sizeof raw,"BSEC  %u ppb",(unsigned)q->tvoc_ppb);
        if(tvoc_outside(q->tvoc_ppb))strcpy(grade,"超出参考区间");
        else snprintf(grade,sizeof grade,"校准 %u/3",(unsigned)q->tvoc_accuracy);
        pair_text(28,452,178,raw,22,grade,22,true);
    }else if(s->focus<2 && visible_air()->climate==CLIMATE_HELD)
        put(452,178,"温湿度沿用上次",24,2,true);
    else if(s->focus<2 && visible_air()->thermal_tail)put(452,178,"扫描后平滑",24,2,true);
    else if(s->focus==6)put(452,178,"适合固定摆放 · 独立尺度",22,2,true);
    corners(28,211,422,308,12);
    trend_extent_t tplot={0};
    uint64_t sum=0;
    unsigned first=(s->next+HISTORY_POINTS-s->used)%HISTORY_POINTS;
    for(unsigned i=0;i<s->used;i++){
        unsigned p=(first+i)%HISTORY_POINTS;
        uint32_t age=s->now-s->history[p].time;
        if(age>86400000u || !metric(&s->history[p].r,&z,(int)p))continue;
        trend_include(&tplot,age,z);
        if(s->focus==2)sum+=(uint32_t)z;
    }
    char oldest[32],latest[32],info[48];
    trend_age(oldest,sizeof oldest,tplot.oldest);
    trend_age(latest,sizeof latest,tplot.latest);
    snprintf(info,sizeof info,"%u 个样本",tplot.count);
    if(tplot.count<=1){
        if(tplot.count){
            trend_grid(229,68);
            value(tplot.low,t);
            white(44,282,392,33);
            center(298,t,28);
            trend_dot(240,365,true);
            white(104,416,272,36);
            center(433,latest,24);
        }else center(365,"等待定时样本",28);
        center(556,info,24);
        row(616,"采样间隔","5 分钟");
        if(tplot.count)center(686,"等待更多定时样本",24);
    }else{
        trend_grid(229,68);
        int x0=-1,y0=0,spacing=0;
        uint32_t prev=0;
        bool connected=false;
        int32_t minimum=trend_minimum(s->focus,tplot.high);
        for(unsigned i=0;i<s->used;i++){
            unsigned p=(first+i)%HISTORY_POINTS;
            uint32_t age=s->now-s->history[p].time;
            if(age>86400000u || !metric(&s->history[p].r,&z,(int)p)){connected=false;continue;}
            int x=trend_x(&tplot,age,40,440);
            int y=trend_y(&tplot,z,minimum,365,136);
            bool join=connected && trend_join(prev,age,BADGE_SAMPLE_MS);
            if(join)line(x0,y0,x,y);
            spacing=x-x0;
            if(!join || (tplot.count<=24 && spacing>=11))trend_dot(x,y,false);
            x0=x;y0=y;prev=age;connected=true;
        }
        /* Never clear neighbouring observations in a dense trace. */
        trend_dot(x0,y0,tplot.count<=24 && spacing>=12);
        if(sum && tplot.count>=12 && cur.gas==GAS_VALID){
            long delta=(long)((uint64_t)cur.gas_ohm*tplot.count*100/sum)-100;
            snprintf(info,sizeof info,"较均值 %+ld%%",delta);
        }
        put(28,556,oldest,22,0,true);
        put(452,556,latest,22,2,true);
        int side=width(oldest,22)>width(latest,22)?width(oldest,22):width(latest,22);
        text_box(240,556,info,22,1,true,424-2*(side+10));
        value(tplot.low,t);row(616,"最低",t);
        value(tplot.high,t);row(686,"最高",t);
    }
    hints("上下换项  按下刷新","长按返回");
}
#include "gallery.inc"

static void paragraph(int start,const char *txt)
{
    int x=36,y=start;
    while(*txt && y<=689){
        const char *next=txt;
        unsigned c=rune(&next);
        if(ink_ignorable(c)){txt=next;continue;}
        if(ink_break(c))c='\n';
        int advance=c<128?12:24;
        if(c=='\n'|| x+advance>446){
            CHECK_BOUNDS(36,y-12,x-36,24,"paragraph");
            x=36;y+=34;
        }
        if(y>689)break;
        if(c>31) {
            letter(x,y-12,c,24,true);
            x+=advance;
        }
        txt=next;
    }
    if(x>36)CHECK_BOUNDS(36,y-12,x-36,24,"paragraph");
}

static void transcript(void)
{
    bool pc=s->focus!=0;
    int v=s->voice;
    header(pc?"电脑转写":"板端口令");
    if (v==VOICE_DONE) {
        char reply[512]={0};
        voice_answer(reply,sizeof reply);
        if (pc) {
            left(28,143,"转写结果");rule(185);
            paragraph(231,reply);
        } else {
            signal_badge(247,0);
            center(472,reply,43);
            center(562,"只显示口令，不执行操作",24);
        }
        hints("中键 再说一句","长按返回");
        return;
    }
    choice(159,0,"板端口令","无需联网");
    choice(251,1,"电脑转写","同一局域网");
    rule(323);
    const char *hint="中键 开始";
    if(pc && !net_online()) center(399,"请先在设置中配网",27);
    else if(v==VOICE_QUIET) center(399,"声音太轻或太短",32);
    else if(v==VOICE_MISS) center(399,pc?"没有听清":"没有匹配的口令",32);
    else if(s->note && !s->bridge) center(399,s->note,23);
    else if(pc && !s->bridge) center(399,"需要 TF 卡中的 VOICE.CFG",24);
    else if(v==VOICE_ERROR) center(399,pc?"请检查电脑转写服务":"请检查麦克风和识别器",26);
    else center(399,pc?"自由说一段普通话":"试说 打开灯光",32);
    if(pc) {
        center(473,"启动电脑上的本地转写服务",24);
        center(524,"最长约 20 秒，声音只发到电脑",24);
    } else {
        center(473,"小智小智 / 打开空调 / 回家模式",24);
        center(524,"每次一句，只显示文字",24);
    }
    rule(587);
    center(648,"绿灯亮后说话，再按中键结束",24);
    hints(hint,"上下切换  长按返回");
}

#include "xz_page.inc"

static void assistant(void)
{
    header(titles[2]);
    unsigned options=voice_options();
    const char *start=(options&ASSIST_PRESS)?"按中键，绿灯亮起后说话":"说“小智小智”或按中键";
    bool wifi=net_online();
    int v=s->voice;
    if(v==VOICE_DONE||v==VOICE_FOLLOW||v==VOICE_TEXT||v==VOICE_PLAYING||v==VOICE_THINKING||v==VOICE_ERROR){
        unsigned pages=voice_pages();
        if(pages){text_answer(pages,v);return;}
        if(v==VOICE_THINKING && !s->bridge){
            signal_badge(247,2);center(444,chat_hint(voice_progress()),32);
            center(544,"收到识别原文后在此显示",24);
            hints("长按返回","中键取消");return;
        }
    }
    signal_badge(240,!wifi?1:v==VOICE_THINKING?2:v==VOICE_LISTENING?0:3);
    const char *button=actions[2];
    if(!wifi){
        center(456,"网络未连接",38);center(529,"请通过手机配置 Wi-Fi",24);
        button="前往配网";
    } else if(v==VOICE_BIND) {
        char code[40]={0};voice_answer(code,sizeof code);
        center(442,"在 xiaozhi.me 添加设备",27);
        center(515,code,46);center(589,"绑定后按中键确认",24);
        button="检查绑定";
    } else if(v==VOICE_READY) {
        center(456,voice_speaker_enabled()?"小智已连接  有声":"小智已连接  静音",32);center(529,start,24);center(586,"绿灯时提问  停顿自动发送",24);
    } else if(v==VOICE_QUIET) {
        center(456,"声音太轻或太短",32);button="再说一次";
    } else if(v==VOICE_DONE) {
        char reply[512]={0};
        voice_answer(reply,sizeof reply);reply[sizeof reply-1]=0;
        if(reply[0])paragraph(424,reply);
        else center(468,"回答已播放",36);
        button="再问一句";
    } else if(v==VOICE_ERROR) {
        char reason[96]={0};voice_answer(reason,sizeof reason);center(456,"语音连接失败",36);center(529,reason[0]?reason:"请检查网络和音频设备",24);
        button="重试";
    } else {
        center(456,s->bridge?"小智语音桥":voice_speaker_enabled()?"小智  语音和文字":"小智  文字回答",34);
        center(529,s->bridge?"按下中键，绿灯亮起后说话":start,24);
        center(590,s->bridge?"再按发送，蓝灯亮时可中止":(options&(ASSIST_PRESS|ASSIST_LIGHT))?"绿灯时提问  停顿自动发送":"响一声后提问  停顿自动发送",24);
    }
    if(!s->bridge&&wifi&&(v==VOICE_READY||v==VOICE_IDLE||v==VOICE_QUIET))
        center(638,voice_speaker_enabled()?"向上长拨  关闭播报":"向上长拨  开启播报",24);
    if(!s->bridge && wifi && (v==VOICE_READY || v==VOICE_IDLE))
        center(385,voice_options_fault()?"设置异常，请到小智设置重新保存":
                options&ASSIST_PRIVATE?"本机数据共享已关闭":"可询问本机温湿度和空气质量",24);
    if(v!=VOICE_DONE)center(684,"向下长拨  语音转文字",24);
    footer(button);
}
static void prose_row(int y,const char *line,book_style_t style)
{
    reading_body=true;
    int span=book_columns(style)*style.size/2;
    text_box((480-span)/2,y,line,style.size,0,true,span);
    reading_body=false;
}
static void draw_book_line(unsigned page,unsigned row_no,const char *text)
{
    (void)page;
    book_style_t style=book_style();
    unsigned pitch=book_pitch(style);
    int y=400-(int)((book_rows(style)-1)*pitch)/2+(int)(row_no*pitch);
    prose_row(y,text,style);
}
static void draw_line(unsigned row_no,const char *text)
{
    draw_book_line(book_page(),row_no,text);
}
#include "read_ahead.inc"
#include "book_view.inc"
static void reader(void)
{
    if(s->view==BOOK_LIST){library_view();return;}
    if(s->view==BOOK_STYLE){book_style_view();return;}
    if(s->view==BOOK_LINKS){book_links_view();return;}
    if(s->view==BOOK_INFO){book_info_view();return;}
    if(s->view==BOOK_CONTENTS){book_contents_view();return;}
    if(s->view==BOOK_SEEK){book_seek_view();return;}
    char t[48];
    if(book_parts()>1)snprintf(t,sizeof t,"%u/%u  ·  %u/%u",book_part(),book_parts(),book_page(),book_total());
    else snprintf(t,sizeof t,"%u / %u",book_page(),book_total());
    if(s->view==READING){
        book_running_head();
        if(!ahead_copy())book_lines(draw_line);
        ahead_plan();
        book_running_foot(t);
    }else book_options_view(t);
}
static void spectrum(void)
{
    const char *heat[]={"220°C","260°C","300°C","350°C"};
    unsigned top=0;
    for(unsigned i=0;i<4;i++) if(nose_ohms(i)>top)top=nose_ohms(i);
    for(unsigned i=0;i<4;i++) {
        int x=83+104*i;
        unsigned r=nose_ohms(i);
        int h=top?(int)((uint64_t)r*202/top):0;
        box(x-29,428-h,58,h);box(x-36,428,72,2);
        put(x,462,heat[i],24,1,true);
        if(r){
            char buf[24];snprintf(buf,sizeof buf,"%lu",(unsigned long)((r+500)/1000));
            put(x,403-h,buf,24,1,true);
        }
    }
    if(!top){center(278,"尚无气味指纹",32);center(340,"先采集一份带标签的样本",24);}
}
static void hp_result(void)
{
    const inference_t *r=&s->hp;
    char t[72];
    bool pending=r->state==AI_WAIT || r->state==AI_ACTIVE;
    if(!pending && r->id && !r->reference && !r->capture_goal)
        snprintf(t,sizeof t,"%s %08lX",r->embedded?"ROM":r->usb_trial?"RAM":"TF",(unsigned long)r->id);
    else strcpy(t,r->profile501?"HP-501":"HP-354");
    eyebrow(137,r->reference?"硫化氢参考匹配":"十步气味指纹",t);
    if(pending && r->capture_goal){
        center(260,"正在采集样本",38);
        if(r->offline && r->capture_goal==AI_HALF_HOUR)snprintf(t,sizeof t,"%s    30 min    TF",r->profile501?"HP-501":"HP-354");
        else if(capture_limit(r->capture_goal))snprintf(t,sizeof t,"HP-354   %s   USB + TF",r->capture_goal==AI_HALF_HOUR?"30 min":"45 s");
        else snprintf(t,sizeof t,"%s   %u 轮    标签 %u",r->profile501?"HP-501":"HP-354",r->capture_goal,r->capture_tag);
        center(333,t,24);
        if(r->offline){
            snprintf(t,sizeof t,"TF    %u / %u     按下取消",r->batch_no,r->batch_total);
            center(397,t,24);
        }else center(397,"完整数据通过 USB 传到电脑",24);
        rule(509);
        center(593,"已暂停连续空气监测",24);
        center(649,"采集完成后自动恢复",24);
        hints("按下取消","长按返回");
        return;
    }
    if(pending){
        center(275,"正在扫描",39);
        center(351,r->reference?"至少采集两轮，最长 90 秒":"先稳定再识别，最长 138 秒",23);
        center(397,"结束后自动恢复空气监测",23);
        rule(509);
        center(593,"绿灯亮起时正在采集",24);
        center(649,"请保持周围环境稳定",24);
        hints("按下取消","长按返回");
        return;
    }
    /* Relative log height lets low- and high-resistance steps share a chart. */
    unsigned top=0;
    for(int i=0;i<10;i++)if(r->resistance[i]>top)top=r->resistance[i];
    if(top){
        for(int i=0;i<10;i++){
            unsigned z=r->resistance[i],h=0;
            while(z>1000u){z>>=1;++h;}
            int x=47+i*43;
            box(x-12,407-(int)h*12,24,(int)h*12+1);
            box(x-14,407,28,2);
            snprintf(t,sizeof t,"%d",i+1);put(x,437,t,24,1,true);
        }
        center(482,"加热步骤 / 对数气阻",24);
    }else center(311,"暂无有效指纹",28);
    rule(514);
    const char *msg="未知气味";
    if(r->state==AI_OK && r->best<r->count && r->best<AI_NAMES)msg=r->name[r->best];
    else if(r->state==AI_SENSOR)msg="传感器异常";
    else if(r->state==AI_FORMAT || r->state==AI_CONFIG || r->state==AI_PROFILE)msg="模型不匹配";
    else if(r->state==AI_MISSING)msg="检查 TF 卡";
    else if(r->state==AI_POWER)msg="电量不足";
    else if(r->state==AI_CANCEL)msg="扫描已取消";
    if(r->state==AI_CAPTURED)msg="样本采集完成";
    else if(r->capture_goal && r->state==AI_INCOMPLETE)msg="有效样本不足";
    center(565,msg,32);
    if(r->capture_goal){
        center(624,r->offline?(r->job_error==5?"检查 TF 卡":"TF   完整数据以校验为准"):"完整文件以电脑校验为准",24);
        if(capture_limit(r->capture_goal))snprintf(t,sizeof t,"完整 %u    排除 %u    %s",r->complete,r->rejected,r->capture_goal==AI_HALF_HOUR?"30 min":"45 s");
        else snprintf(t,sizeof t,"完整 %u    排除 %u    目标 %u",r->complete,r->rejected,r->capture_goal);
        center(674,t,24);
        hints("按下返回列表","长按返回");
        return;
    }
    if(r->state==AI_OK){
        center(624,r->reference?"博世参考模型 / 不用于安全判断":
            r->embedded?"内置模型 / HP-354":r->usb_trial?"USB 试用模型":"TF 卡自定义模型",22);
    }else if(r->state==AI_MISSING)center(624,"TF 读取失败，请重试",24);
    else center(624,"未得到两轮一致的有效结果",24);
    snprintf(t,sizeof t,"完整 %u    排除 %u    可用 %u",r->complete,r->rejected,r->usable);
    center(674,t,24);
    hints("按下返回列表","长按返回");
}
static void od_line(int y,const char *name,od_scale_t d,uint32_t events)
{
    char a[52],b[64];
    snprintf(a,sizeof a,"%s · %s",name,od_scale_label(d));
    if(d.state==OD_LEARN)snprintf(b,sizeof b,"%u %%",(unsigned)d.learn);
    else if(d.state==OD_WAIT)strcpy(b,"--");
    else snprintf(b,sizeof b,"%d / %d    %u 次",(int)d.drop,(int)d.limit,(unsigned)events);
    pair_text(28,452,y,a,22,b,22,true);
}
static void enose(void)
{
    header(titles[4]);
    if(s->view==HP_RESULT){hp_result();return;}
    char t[64];
    bool ready=true;
    for(unsigned i=0;i<3;i++)if(nose_count(i)<NOSE_MIN_SAMPLES)ready=false;
    if(s->view==SMELL_MENU){
        field_choice(145,60,4,"硫类参考","手动扫描");
        field_choice(216,60,5,"十步识别","TF 优先");
        eyebrow(291,"四温点学习","每类至少 3 份");
        for(unsigned i=0;i<4;i++){
            if(i<3)snprintf(t,sizeof t,"%d 份",nose_count(i));
            else strcpy(t,ready?"已就绪":"样本不足");
            field_choice(362+i*72,60,i,labels[i],t);
        }
        center(658,"采集会暂停空气监测",24);
        hints("上下选择  按下确认","长按返回");
    }else if(s->view==ROOT){
        const odor_view_t *o=&visible_air()->odor;
        const od_panel_t *detection=&visible_air()->study;
        if(detection->present && !held_reading() && !s->hold_air && s->env.gas!=GAS_COOLING){
            int state=od_notice(detection);
            eyebrow(138,"气味变化","相对背景");
            center(220,od_notice_label(detection),36);
            center(284,state==OP_CLIMATE?"环境变化中，暂缓判断":
                state==OP_FAST||state==OP_SLOW||state==OP_SHIFT?"检测到变化，来源未知":
                state==OP_LEARN||state==OP_WAIT?"等待新的空气样本":"根据温湿度补偿后的气阻判断",22);
            rule(338);
            pair_text(28,452,367,"检测状态",24,"降幅 / 门槛    次数",24,true);
            od_line(415,"快速",detection->fast,detection->fast_events);
            od_line(472,"慢速",detection->slow,detection->slow_events);
        }else{
        eyebrow(138,"气味变化","相对背景");
        const char *name=held_reading()?odor_name(o->state):s->env.gas==GAS_COOLING?"散热中":odor_name(o->state);
        center(238,name,40);
        if(held_reading())strcpy(t,"散热中 · 上次读数");
        else if(o->state==ODOR_LEARN)snprintf(t,sizeof t,"已学习 %u %%",o->learning);
        else if(o->state==ODOR_WAIT)strcpy(t,"等待新的空气样本");
        else if(o->state==ODOR_CLIMATE)strcpy(t,"环境变化中，暂缓判断");
        else if(o->state==ODOR_DROP || o->state==ODOR_UP)strcpy(t,"检测到变化，来源未知");
        else strcpy(t,"根据温湿度补偿后的气阻判断");
        center(313,t,24);
        box(42,407,396,2);
        for(int j=-3;j<=3;j++)box(239+60*j,395,2,j?26:38);
        int d=o->limit?o->delta*92/o->limit:0;
        if(d>188)d=188;
        if(d< -188)d=-188;
        if(o->state>ODOR_LEARN && o->state!=ODOR_CLIMATE)box(234+d,386,12,44);
        left(28,465,"下降");center(465,"背景",24);right(465,"上升");
        }
        rule(515);
        bool recent=s->sulfur_attempt && (uint32_t)(s->now-s->sulfur_at)<900000u;
        if(s->sulfur_auto)strcpy(t,"扫描中");
        else if(recent && s->sulfur_valid)snprintf(t,sizeof t,"%u.%u %%",s->sulfur_score/10,s->sulfur_score%10);
        else strcpy(t,recent?"未判定":s->air_only?"手动扫描":"待扫描");
        pair_text(28,452,558,"硫化氢参考匹配",24,t,28,true);
        if(s->sulfur_auto)strcpy(t,"更新中");
        else if(!recent)strcpy(t,s->air_only?"中键进入识别":"自动轮测");
        else{
            unsigned age=(uint32_t)(s->now-s->sulfur_at)/60000u;
            if(age)snprintf(t,sizeof t,"%u 分钟前",age);
            else strcpy(t,"刚刚");
        }
        pair_text(28,452,598,"模型分数 · 非浓度",24,t,24,true);
        box(28,633,424,1);
        if(detection->present)strcpy(t,"气阻变化参考");
        else snprintf(t,sizeof t,"变化 %u 次",(unsigned)o->events);
        pair_text(28,452,678,t,22,s->nose==NOSE_STORAGE_ERROR?"检查 TF 卡":ready?"四温点可识别":"四温点待训练",22,true);
        footer(actions[4]);
    }else{
        left(28,138,"四温点气味指纹");right(138,"电阻 / kΩ");
        spectrum();rule(519);
        {
            static const char *results[]={"等待采集","正在采集","样本已保存","识别结果","未能识别",
                "样本不足","传感器异常","存储失败","已取消","气阻未稳定"};
            center(577,results[s->nose],34);
            if(s->nose==NOSE_MATCH && nose_result()>=0)center(657,labels[nose_result()],30);
            else if(s->nose==NOSE_SAVED){
                snprintf(t,sizeof t,"%s  共 %d 份",labels[s->focus],nose_count(s->focus));
                center(657,t,24);
            }
            else if(s->nose==NOSE_NEED_DATA)center(657,"背景、咖啡、茶各需三份样本",24);
            else if(s->nose==NOSE_STORAGE_ERROR)center(657,"检查 TF 卡与剩余空间",24);
            else if(s->nose==NOSE_UNKNOWN)center(657,"气味偏离样本或类别接近",24);
            else if(s->nose==NOSE_UNSTABLE)center(657,"未保存，请重新采集",24);
            else if(s->nose==NOSE_SENSOR_ERROR)center(657,"检查传感器与加热状态",24);
            hints(s->csv_failed?"原始记录写入失败":"按下返回列表","长按返回");
        }
    }
}
static const char *wifi_name(void)
{
    if(s->direct==DIRECT_ON)return "临时直连";
    if(net_online())return "已联网";
    if(s->net==NET_JOINING)return "连接中";
    if(s->net==NET_ERROR)return "连接失败";
    return "未联网";
}
#include "field_menu.inc"
#include "trim_view.inc"
#include "height_view.inc"
#include "tag_view.inc"
static void connection(void)
{
    static const char *group[]={"连接手机","Wi-Fi 配网","NFC 标签","设备状态","忘记网络"};
    static const char *steps[]={"未开启配对","等待手机连接","核对配对码","手机已授权","正在连接网络","已连接 Wi-Fi","连接失败"};
    char t[64];
    if(s->view==ROOT){
        hub();
    } else if(s->view==SETTINGS){
        header("管理连接");eyebrow(143,"手机与设备","BLE  /  Wi-Fi");
        for(unsigned i=0;i<5;i++)choice(230+i*91,i,group[i],i==0?"BLE":i==1?wifi_name():i==2?"NDEF":i==3?"电源与自测":"断开并清除");
        hints(s->note?s->note:"上下选择  按下确认","长按返回");
    } else if(s->view==FORGET || s->view==FORGET_RESULT){
        header("忘记网络");
        if(s->view==FORGET) {
            center(211,"清除保存的 Wi-Fi？",32);
            center(302,"断开后需要重新配网",24);
            if(s->home_ready)center(365,"同时移除 Wi-Fi 上报配对",24);
            choice(448,0,"保留网络","返回");
            choice(546,1,"确认忘记","清除");
            hints("上下选择  按下确认","长按返回");
        } else {
            center(349,s->forgot==2?"已忘记网络":s->forgot==3?"设置保存失败":"正在断开",36);
            if(s->forgot==3)center(442,"重启后可能连接原网络",24);
            hints("按下返回列表","长按返回");
        }
    } else if(s->view==PAIR){
        header("手机配网");
        center(170,steps[s->net],36);
        if(s->net==NET_CONFIRM) {
            snprintf(t,sizeof t,"%06u",s->code);
            number(42,307,t,103);rule(427);
            center(496,"请核对手机与设备上的数字",24);
            center(558,"完全一致时按下中键授权",24);
            center(620,"不一致请长按退出",24);
            hints("按下确认","长按拒绝");
        } else {
            center(309,"InkCard",56);rule(421);
            bool linked=net_app_linked();
            center(493,linked?"本次授权仅在连接期间有效":"请在手机页面选择 InkCard",24);
            center(559,linked?"在手机查看数据或提交网络":"按提示核对双方的六位码",24);
            center(633,wifi_name(),24);
            hints(linked?"按下断开":net_pair_active()?"等待手机操作":"按下重新配对","长按返回");
        }
    } else if(s->view==TAG || s->view==TAG_DETAIL || s->view==TAG_WRITE || s->view==TAG_RESULT){
        tag_show();
    } else if(s->view==DEVICE){
        header("设备状态");
        uint8_t mac[6];
        if(net_mac(mac))snprintf(t,sizeof t,"%02X:%02X:%02X:%02X:%02X:%02X",mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
        else strcpy(t,"未读取");
        pair_text(28,452,135,"无线 MAC",24,t,24,true);
        row(205,"USB",s->status&1?"已接入":"未接入");
        row(281,"充电",s->status&2?"充电中":"未充电");
        row(357,"3.3 V 电源",s->status&4?"正常":"未就绪");
        row(433,"TF 卡",!(s->status&8)?"未插卡":card_no_reply()?"卡未响应":s->tf==0?"日志正常":s->tf<0?"待写入":"写入异常");
        row(509,"小智助手",s->bridge?"语音桥":"官网直连");
        row(585,s->player_ip[0]?"点歌地址":"无线网络",s->player_ip[0]?s->player_ip:wifi_name());
        pair_text(28,452,682,"本软件使用 MiSans 字体",24,"v4.0.31",24,true);
        hints("按下查看六轴","下拨测麦克风");
    } else if(s->view==MIC_CHECK){
        const mic_meter_t *m=&s->meter;
        header("麦克风自测");
        const char *label=m->phase==MIC_ERROR?"采样未完成":m->phase==MIC_CANCEL?"已停止":
            m->phase==MIC_DONE?(m->clipped?"声音过大":m->strong>=15?"检测到声音":"信号偏弱"):"准备测试";
        center(143,label,40);
        left(28,224,"蓝灯安静 2 秒");
        left(28,270,"绿灯说话 6 秒，请勿触碰");
        rule(316);
        if(m->phase==MIC_DONE){
            snprintf(t,sizeof t,"%u",m->floor);row(373,"底噪",t);
            snprintf(t,sizeof t,"%u",m->peak);row(456,"最高电平",t);
            snprintf(t,sizeof t,"%u / %u",m->strong,m->count);row(539,"明显信号帧",t);
        }else{
            center(405,"距麦克风约 10 厘米",28);
            center(485,"只测音量，不保存录音",24);
        }
        rule(610);
        center(657,"只在本机分析",24);
        hints("按下开始或停止","长按返回");
    } else {
        header("六轴原始数据");
        for(unsigned i=0;i<6;i++){
            char label[28];snprintf(label,sizeof label,"%s %c",i<3?"加速度":"角速度","XYZ"[i%3]);
            snprintf(t,sizeof t,"%d LSB",s->imu[i]);row(153+i*101,label,s->imu_ok?t:"未读取");
        }
        hints("按下重测","长按返回");
    }
}
#include "speed_dialog.inc"
#include "module_view.inc"
#include "boot.inc"
#include "pc_view.inc"

/* The chooser is drawn in monochrome. Reserve the complete destination
 * of each book jacket, including its offset binding. A moved pointer
 * therefore never leaves menu text behind the book artwork. */
static void gray_chooser(void)
{
    static const char *const names[]={"16 灰快显","16 灰打底","平滑四灰","纯四灰","柔和黑白","纯黑白"};
    bool once=s->focus<GOPT_SMOOTH;
    bool book=s->page==BOOK_PAGE;
    header(book?"封面显示":"实验灰阶");
    if(once){
        center(100,"16 灰非原厂波形，可能残影或伤屏",24);
        center(130,s->note?s->note:s->focus==GOPT_BASE?
               "先显示黑白底图，常温接 USB":"常温短时试用，保持 USB 连接",22);
    }else{
        static const char *const hints4[]={"保留细节，有少量网点","不加网点，层次较少",
                                           "照片与插画","线条和文字"};
        eyebrow(113,"封面留白",s->focus<GOPT_COUNT?hints4[s->focus-GOPT_SMOOTH]:"");
    }
    /* The chooser itself is the last exposure before the still. Avoid
     * leaving a second, high-contrast halftone of the same artwork.
     * Reserve the entire 384x400 / 282x260 destination for paper white. */
    if(s->gc16_shelf){
        corners(24,148,430,415,12);
        shelf_mark(32,213,280);
        box(448,213,1,54);box(448,439,1,54);
    }else if(book){
        corners(86,151,308,272,10);
    }
    if(book){
        const char *const mark[]={"封","面","留","白"};
        for(int i=0;i<4;i++)put(s->gc16_shelf?448:425,(s->gc16_shelf?302:236)+i*34,mark[i],22,1,true);
    }
    int first=s->gc16_shelf?590:book?485:277;
    unsigned n=s->gc16_shelf?GOPT_COUNT:GOPT_SMOOTH;
    for(unsigned j=0;j<n;j++){
        int x=26+220*(int)(j%2),y=first+53*(int)(j/2);
        if(j==s->focus){
            box(x,y-16,4,32);
            for(int k=0;k<9;k++)box(x+10+k,y-9+k,1,18-k*2);
        }
        put(x+30,y,names[j],28,0,true);
    }
    if(!s->gc16_shelf){
        rule(book?532:326);
        center(book?585:399,s->focus==GOPT_BASE?"先显示同一张图的黑白版":"直接显示，不单独清屏",24);
        center(book?646:455,"只显示一次，不改变日常设置",24);
    }
    hints(s->note?"上下选择":once?"中键 同意试一次":"中键 确认","长按取消");
}
void ui_render(uint8_t *frame,const model_t *m)
{
    fb=frame;s=m;
    if(m->view!=READING || m->page!=BOOK_PAGE || m->music)ui_ahead_stop();
    memset(fb,255,BADGE_FB_SIZE);
    if(s->music==8){
        header("麦克风频谱");
        signal_badge(238,2);
        center(434,"正在检测 MIC1",32);
        paragraph(520,"请在网页查看实时频谱\n\n只传输频段强度和电平\n不保存录音");
        hints("按任意键停止","USB 已连接");
        return;
    }
    if(s->music){
        header("网页点歌");
        signal_badge(238,s->music==1?2:0);
        center(440,s->music==1?"正在缓冲":"正在播放",32);
        paragraph(516,s->now_playing);
        hints("按任意键停止","网页可调音量");
        return;
    }
    if(s->view==TRIM_LIST || s->view==TRIM_EDIT || s->view==TRIM_COMPARE || s->view==TRIM_CONFIRM){trim_view();return;}
    if(s->view==ALT_VIEW || s->view==ALT_MENU || s->view==ALT_EDIT){height_view();return;}
    if(s->view==PC_VIEW){pc_view();return;}
    if(s->view==REMOTE_CONFIRM){launcher();return;}
    if(s->view==DIRECTORY){directory();return;}
    if(s->view==ASSIST_PREFS){assistant_options();return;}
    if(s->view==DISPLAY_OPTIONS || s->view==KEY_GUIDE || s->view==PURGE_PROMPT){display_options();return;}
    if(s->view==SPEED_PROMPT){speed_dialog();return;}
    if(s->view==GRAY_PROMPT){gray_chooser();return;}
    switch(s->page){
    case HUB_PAGE: launcher();break;
    case GAME_PAGE:games();break;
    case ENV_PAGE: if(s->view==TREND)trend();else air();break;
    case CARD_PAGE: album();break;
    case VOICE_PAGE: if(s->view==TRANSCRIBE)transcript();else assistant();break;
    case BOOK_PAGE: if(s->view==ROOT)shelf();else reader();break;
    case NOSE_PAGE: enose();break;
    case STATUS_PAGE: connection();break;
    default:break;
    }
}

/* One synchronous renderer, one owner. Clear the borrowed pointer even
 * when decoding falls back to the paper title or an error page. */
uint8_t *ui_render_panel(uint8_t *frame,const model_t *m)
{
    bool deep=m->gc16_request && (m->status&1u);
    bool print=m->page==CARD_PAGE && m->view==ALBUM && !m->auto_photo &&
        (deep?m->photo>=2:m->frame_gray && (m->photo>=2 || m->frame_gray==GRAY_SMOOTH));
    bool jacket=m->page==BOOK_PAGE && (m->view==ROOT || m->view==BOOK_INFO) &&
        (deep || m->cover_mode>=COVER_PURE);
    gray_job_t *job=NULL;
    if((print || jacket) && !m->quick_pages && !m->music && !m->gray_fault){
        if(deep){
            gray16_job_t *full=print_alloc(sizeof *full);
            if(full){job=&full->base;job->extra=&full->extra;}
        }else{
            job=print_alloc(sizeof *job);
            if(job)job->extra=NULL;
        }
        if(job){job->painted=false;job->left=job->top=job->w=job->h=0;}
    }
    gray_target=job;
    ui_render(frame,m);
    gray_target=NULL;
    if(!job)return NULL;
    if(!job->painted){print_free(job);return NULL;}
    gray_finish(job,frame);
    return job->low;
}
struct ink_gc16 *ui_gc16_plane(uint8_t *low)
{
    return gray_extra((gray_job_t *)low);
}
void ui_release_plane(uint8_t *low)
{
    if(low)print_free((gray_job_t *)low);
}
