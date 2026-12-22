/* Production JSON + MCP + text assembly, with no network, user data or DAC. */
#include "voice.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include "cJSON.h"
enum { X_TEXT=6,XIAOZHI=0 };
#define XZ_VERSION "3.0.5"
typedef struct {const char *buf;bool mqtt,answer_window;char sid[160];} xclient_t;
static struct {unsigned out_frames,played;} xstat;
static struct {struct {int sin_port;} address;} bridge;
static int current,route;
static bool muted,send_fail;
static unsigned test_access=ASSIST_EXTRA;
unsigned voice_options(void){return test_access;}
bool voice_speaker_enabled(void){return !muted;}
static unsigned elapsed_first,last_sent;
int voice_state(void){return current;}
static void publish(int st){current=st;}
static void xphase(int s){assert(s==X_TEXT);}
static int rtos_enter_critical(void){return 0;}
static void rtos_exit_critical(unsigned s){(void)s;}
static void mbedtls_platform_zeroize(void*p,size_t n){memset(p,0,n);}
static void *psram_zalloc(size_t n){return calloc(1,n);}
static void xwipe(void *p,size_t n){memset(p,0,n);free(p);}
static size_t utf8_prefix(const char*s,size_t limit){
    size_t n=strnlen(s,limit);
    while(n&&((unsigned char)s[n]&192)==128)--n;
    return n;
}
static uint32_t ticks=10000;
static uint32_t rtos_get_time(void){return ++ticks;}
static bool xalive(void){return true;}
static bool xfail(int stage){(void)stage;return false;}
static cJSON *xget(cJSON *v,const char*k){return v?cJSON_GetObjectItemCaseSensitive(v,k):NULL;}
static const char *xstr(cJSON*v,const char*k){
    cJSON *a=xget(v,k);return cJSON_IsString(a)&&a->valuestring&&a->valuestring[0]?a->valuestring:NULL;
}
static const char **next;
static int xnext(xclient_t*c,unsigned*n){
    if(!*next)return -1;
    if(!strcmp(*next,"idle")){ticks+=600;next++;return 0;}
    c->buf=*next++;*n=1;
    return !strcmp(c->buf,"binary")?2:1;
}
static bool cancelled(void){return false;}
typedef struct {bool open;} xspeaker_t;
static int drained,aborted;
static void xspeaker_feed(xspeaker_t*s,xclient_t*c,unsigned n){
    assert(c->buf && n==1);if(muted)return;s->open=true;xstat.played++;
}
static void xspeaker_close(xspeaker_t*s,bool drain){
    if(s->open){if(drain)drained++;else aborted++;}
}
static char wire[2700];static unsigned writes;
static bool xtext(xclient_t*c,const char *msg){
    (void)c;assert(strlen(msg)<sizeof wire);strcpy(wire,msg);++writes;
    cJSON *doc=cJSON_Parse(msg);assert(doc);cJSON_Delete(doc);return !send_fail;
}
#include "xz_mcp.inc"
static int xtcp_pending(xclient_t *c,unsigned wait) {
    assert(!c->answer_window && (wait==40 || wait==0));
    return *next?1:0;
}
static int xreceive(xclient_t *c,unsigned *n,unsigned timeout) {
    assert(timeout==2500);return xnext(c,n);
}
#include "xz_preflight.inc"
#include "xz_reply.inc"
static void reset(void){
    xclear_story();current=0;xstat.played=0;
}
static void rpc(xclient_t *c,const char *request,int code){
    char msg[4096];unsigned before=writes;
    int n=snprintf(msg,sizeof msg,"{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",%s}}",request);
    assert(n>0&&(size_t)n<sizeof msg);
    cJSON *r=cJSON_Parse(msg);assert(r);assert(xmcp(c,r));
    if(code==1){assert(writes==before);cJSON_Delete(r);return;}
    assert(writes==before+1);
    cJSON *sent=cJSON_Parse(wire),*payload=xget(sent,"payload");
    assert(sent && xsame(xstr(sent,"type"),"mcp") && payload);
    assert(cJSON_Compare(xget(xget(r,"payload"),"id"),xget(payload,"id"),true));
    if(c->sid[0])assert(xsame(xstr(sent,"session_id"),c->sid));
    if(code==0)assert(xget(payload,"result")&&!xget(payload,"error"));
    else{cJSON *err=xget(payload,"error");assert(err&&xget(err,"code")->valueint==code&&!xget(payload,"result"));}
    cJSON_Delete(r);cJSON_Delete(sent);
}
#define STT(X) "{\"type\":\"stt\",\"text\":\"" X "\"}"
#define SA(X) "{\"type\":\"tts\",\"state\":\"sentence_start\",\"text\":\"" X "\"}"
#define DELTA(X) "{\"type\":\"llm\",\"delta\":\"" X "\"}"
#define STOP "{\"type\":\"tts\",\"state\":\"stop\"}"
#define META "\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\",\"io.modelcontextprotocol/clientCapabilities\":{}}"
#define CALL "\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"" MCP_TOOL "\",\"arguments\":{}}"
int main(void){
    static reply_text_t a,b;
    story=&a;heard=&b;
    char buf[REPLY_BYTES];xclient_t c={0};
    const char *test[]={
        STT("初稿"),STT("今天是几号？"),"{\"type\":\"tts\",\"state\":\"start\"}",
        SA("第一句。"),"binary","{\"type\":\"tts\",\"state\":\"sentence_end\",\"text\":\"第一句。\"}",
        SA("第二句。"),STOP,NULL
    };
    next=test;assert(xlisten_reply(&c));
    assert(xstat.out_frames==1&&voice_heard_rows()==1&&voice_pages()==1);
    voice_heard_line(0,buf,sizeof buf);assert(!strcmp(buf,"今天是几号？"));
    voice_text_line(0,buf,sizeof buf);assert(!strcmp(buf,"第一句。第二句。"));
    reset();assert(voice_heard_rows()==0);
    next=test+2;assert(xlisten_reply(&c));assert(voice_heard_rows()==0&&voice_pages()==1);
    voice_heard_line(0,buf,sizeof buf);assert(buf[0]==0);
    reset();assert(drained==2);
    const char *empty[]={STT("只有识别"),STOP,NULL};
    next=empty;assert(!xlisten_reply(&c));assert(!voice_pages());
    const char *bad[]={"binary","{\"type\":\"error\"}",NULL};
    next=bad;assert(!xlisten_reply(&c));assert(aborted==1);
    const char *audio[]={"binary",STOP,NULL};
    next=audio;assert(xlisten_reply(&c));assert(drained==3&&story->lines==1);
    reset();
    muted=true;
    const char *silent[]={STT("只返回语音"),"binary",STOP,NULL};
    next=silent;assert(xlisten_reply(&c));assert(drained==3&&story->lines==1);
    current=VOICE_DONE;assert(voice_pages()==1 && voice_heard_rows()==1);
    voice_text_line(0,buf,sizeof buf);assert(strstr(buf,"静音"));
    memset(story,0,sizeof *story);
    for(unsigned s=0;s<3;s++){
        current=s==0?VOICE_DONE:s==1?VOICE_FOLLOW:VOICE_PLAYING;
        assert(voice_pages()==1 && voice_heard_rows()==1);
    }
    muted=false;
    reset();
    const char *udp[]={SA("回答"),STOP,"binary",NULL};
    c.mqtt=true;next=udp;assert(xlisten_reply(&c));assert(drained==4&&xstat.played==1);
    c.mqtt=false;reset();next=udp;assert(xlisten_reply(&c));assert(drained==4&&!xstat.played);
    puts("PASS STT corrections, segmented TTS, audio-only, text-only, error cleanup, MQTT drain");
    reset();current=VOICE_THINKING;
    xstream_t *ss=psram_zalloc(sizeof *ss);
    const char *mixed[]={
        STT("明天天气怎么样？"),
        "{\"type\":\"llm\",\"emotion\":\"thinking\",\"text\":\"🤔\"}",
        "{\"type\":\"tool_call\",\"name\":\"getWeather\",\"arguments\":{\"city\":\"hidden\"}}",
        "{\"type\":\"reasoning\",\"text\":\"ignored\"}",
        DELTA("<thi"),DELTA("nk>private"),DELTA("</think><tool_call>{\\\"foo\\\":42}"),
        DELTA("</tool_call>**明天**"),DELTA("有雨。"),
        "{\"type\":\"llm\",\"content\":\"明天有雨。\"}",
        SA("明天"),SA("有雨。"),STOP,NULL
    };
    uint32_t rev=voice_revision();
    for(int i=0;mixed[i];i++){
        cJSON *r=cJSON_Parse(mixed[i]);bool stop=false;
        assert(r&&xprocess_message(ss,&c,r,&stop));cJSON_Delete(r);
        if(!i)assert(voice_heard_rows()==1&&voice_pages()==1&&voice_revision()!=rev);
        if(i==2)assert(voice_progress()==CHAT_WEATHER);
        if(i<7)assert(!story->lines);
        if(i>=8)assert(story->lines==1&&!strcmp(story->row[0],"明天有雨。"));
        if(i==12)assert(stop);
    }
    xwipe(ss,sizeof *ss);reset();
    const char *txt[]={DELTA("今天"),DELTA("预报："),DELTA("下雨。"),
        "{\"type\":\"assistant\",\"state\":\"done\"}",NULL};
    next=txt;assert(xlisten_reply(&c));assert(!strcmp(story->row[0],"今天预报：下雨。"));
    reset();
    const char *symbols_case[]={
        "{\"type\":\"tts\",\"role\":\"tool\",\"text\":\"secret\"}",
        "{\"type\":\"llm\",\"state\":\"tool_call_start\",\"text\":\"secret\",\"data\":{\"tool_name\":\"getWeather\"}}",
        DELTA("气温🌡️ 18°C<br/>"),DELTA("有雨🌧️，出门带伞☔。"),STOP,NULL};
    next=symbols_case;assert(xlisten_reply(&c) && story->lines==2);
    assert(!strcmp(story->row[0],"气温🌡 18°C") && !strcmp(story->row[1],"有雨🌧，出门带伞☔。"));
    puts("PASS weather pictograms and line breaks, filtering private tool and TTS metadata");
    reset();const char *ch[]={"<think>secret</think>公开内容","<tool_call>secret</tool_call>公开内容",
        "<reasoning>secret</reasoning>公开内容","[thinking]secret[/thinking]公开内容",
        "{ \"key\":\"secret\" }公开内容","<analysis><think>secret</think></analysis>公开内容",
        "<tool_calls><invoke id='2'><parameter k='z'>secret</parameter></invoke></tool_calls>公开内容",
        "<tool_use><function=weather>secret</function></tool_use>公开内容",
        "[tool_output]secret[/tool_output]公开内容","<thinking\nx='3'>secret</thinking>公开内容",
        "<THINK category='foo'>secret</THINK>公开内容",
        "<|think|>secret<|/think|>公开内容","【思考】secret【/思考】公开内容",
        "＜tool_call＞secret＜/tool_call＞公开内容","<tool_response>secret</tool_response>公开内容",
        "<tool_call>{\"z\":\"</tool_call>secret\"}</tool_call>公开内容",
        "<tool:weather>secret</tool>公开内容","【工具调用：天气】secret【/工具调用】公开内容",
        "[{\"name\":\"weather\",\"v\":[\"secret\", {\"inner\":\"]\"}]}]公开内容",
        "[  {\"text\":\"secret\"},[1,2,3]]公开内容","[[\"secret\"]]公开内容",
        "[\"secret\",{\"k\":[0,1]}]公开内容","[工具调用]secret[/工具调用]公开内容","<think>secret</think>**公开**内容",NULL};
    unsigned splits=0;
    for(int i=0;ch[i];i++)for(size_t j=1;j<strlen(ch[i]);j++){
        xstream_t *e=psram_zalloc(sizeof *e);
        char tmp[144]={0};memcpy(tmp,ch[i],j);reset();
        xstage_content(e,false,tmp,true,false);
        if(story->lines)assert(!strstr(story->row[0],"secret"));
        xstage_content(e,false,ch[i]+j,true,false);
        assert(story->lines==1&&!strcmp(story->row[0],"公开内容"));
        xwipe(e,sizeof *e);++splits;
    }
    printf("PASS %u markup splits, live transcript and activity, first delta, no duplicate answer\n",splits);
    /* The tool may finish within one network packet while BUSY is high.
     * Only the category survives. Never infer it from user parameters. */
    struct { const char *text;unsigned category; } inline_cases[]={
        {"<tool_call>{\"name\":\"query_weather\",\"arguments\":{\"name\":\"search\",\"x\":\"secret\"}}</tool_call>公开",CHAT_WEATHER},
        {"<tool_call>{\"function\":{\"name\":\"web_search\",\"arguments\":\"secret\"}}</tool_call>公开",CHAT_SEARCH},
        {"<tool_calls>[{\"id\":22,\"function\":{\"name\":\"WeatherForecast\",\"arguments\":{\"name\":\"search\"}}}]</tool_calls>公开",CHAT_WEATHER},
        {"<tool_call>{\"args\":[{\"name\":\"weather\"}],\"name\":\"local_search\"}</tool_call>公开",CHAT_SEARCH},
        {"<tool_call>{\"args\":{\"name\":\"weather\"},\"name\":\"other\"}</tool_call>公开",CHAT_TOOLS},
        {"<tool_call>{\"arguments\":\"weather\",\"name\":\"other\"}</tool_call>公开",CHAT_TOOLS},
        {"<tool_call>{\"toolName\":\"天气预报\",\"args\":\"secret\"}</tool_call>公开",CHAT_WEATHER},
        {"<|tool_call_begin|>secret<|tool_call_end|>公开",CHAT_TOOLS},
        {"<｜tool▁calls▁begin｜><｜tool▁call▁begin｜>secret<｜tool▁call▁end｜><｜tool▁calls▁end｜>公开",CHAT_TOOLS},
        {"<｜DSML｜function_calls><｜DSML｜invoke name=\"get_weather\"><｜DSML｜parameter name=\"q\">secret</｜DSML｜parameter></｜DSML｜invoke></｜DSML｜function_calls>公开",CHAT_WEATHER},
        {"<tool_call name=\"search\"/>公开",CHAT_SEARCH},
        {"<think><tool_call>{\"name\":\"weather\"}</tool_call></think>公开",0},
        {"<tool_call>{\"name\":\"tool\\\"weather\"}</tool_call>公开",CHAT_TOOLS},
        {"<tool_call>{\"name\":\"weather\",\"arguments\":\"search\"}</tool_call>公开",CHAT_WEATHER},
        {NULL,0}
    };
    unsigned cases=0;
    for(int i=0;inline_cases[i].text;i++){
        const char *src=inline_cases[i].text;
        unsigned kind=inline_cases[i].category;
        for(unsigned j=0;j<=strlen(src);j++){
            char a[256]={0};assert(j<sizeof a);
            reset();current=VOICE_THINKING;ss=psram_zalloc(sizeof *ss);assert(ss);
            memcpy(a,src,j);
            xstage_content(ss,false,a,true,false);
            xstage_content(ss,false,src+j,true,false);
            assert(story->lines==1 && !strcmp(story->row[0],"公开"));
            unsigned bits=voice_turn_info().tools;
            assert(!(bits & (1u<<CHAT_ENV)) && !xsent.valid);
            assert(!!(bits&(1u<<CHAT_WEATHER))==(kind==CHAT_WEATHER));
            assert(!!(bits&(1u<<CHAT_SEARCH))==(kind==CHAT_SEARCH));
            if(kind)assert(bits&(1u<<kind));
            else assert(!bits);
            assert(!strstr(ss->llm.text,"secret") && xboundary(&ss->llm.gate));
            xwipe(ss,sizeof *ss);cases++;
        }
    }
    for(unsigned with_intro=0;with_intro<=1;with_intro++){
        reset();current=VOICE_THINKING;ss=psram_zalloc(sizeof *ss);
        if(with_intro)xstage_content(ss,false,"先查询一下。",true,false);
        xstage_content(ss,false,"<tool_call>{\"name\":\"get_weather\"}</tool_call>",true,false);
        assert(voice_progress()==CHAT_WEATHER && (voice_turn_info().tools&(1u<<CHAT_WEATHER)));
        xstage_content(ss,false,"多云。",true,false);
        assert(voice_progress()==CHAT_REPLY);
        assert(!strcmp(story->row[0],with_intro?"先查询一下。多云。":"多云。"));
        xwipe(ss,sizeof *ss);
    }
    printf("PASS %u wrapped tool splits and same-packet summaries, arguments ignored, no false sensor receipt\n",cases);
    reset();
    const char *pure[]={DELTA("今日"),DELTA("十五"),DELTA("度"),"{\"type\":\"llm\",\"state\":\"done\"}",
        "idle","idle","idle","idle",DELTA("超时内容"),NULL};
    next=pure;assert(xlisten_reply(&c)&&*next==pure[8]&&!story->clipped);
    assert(!strcmp(story->row[0],"今日十五度"));
    reset();
    const char *late[]={DELTA("现场测试"),"{\"type\":\"llm\",\"state\":\"done\"}","idle",
       SA("现场测试"),"idle","idle","idle",SA("完成。"),STOP,NULL};
    next=late;assert(xlisten_reply(&c)&&!story->clipped&&!strcmp(story->row[0],"现场测试完成。"));
    reset();const char *ev[]={STT("请查天气"),"{\"type\":\"error\"}",NULL};
    next=ev;assert(!xlisten_reply(&c));current=VOICE_ERROR;
    assert(voice_pages()==1&&voice_heard_rows()==1);voice_heard_line(0,buf,sizeof buf);
    assert(!strcmp(buf,"请查天气"));current=VOICE_IDLE;assert(!voice_pages()&&!voice_heard_rows());
    reset();ss=psram_zalloc(sizeof *ss);
    const char *events[]={
       "{\"type\":\"llm\",\"delta\":{\"tool_calls\":[{\"function\":{\"name\":\"query_weather\",\"arguments\":\"secret\"}}]}}",
       "{\"type\":\"llm\",\"delta\":{\"reasoning_content\":\"secret\"}}",
       "{\"type\":\"llm\",\"tool_call\":{\"name\":\"web_search\"}}",
       "{\"type\":\"llm\",\"tool_calls\":[],\"delta\":{\"content\":\"𠀀的字形\"}}",
       "{\"type\":\"llm\",\"state\":\"replace\",\"text\":\"四度\"}",
       DELTA("时"),DELTA("晴。"),DELTA("<thin"),DELTA("k>secret"),DELTA("</think>四"),DELTA("点"),
       DELTA(" a < b"),STOP,NULL};
    for(int j=0;events[j];j++){
        cJSON *r=cJSON_Parse(events[j]);bool stop=false;
        assert(r&&xprocess_message(ss,&c,r,&stop));cJSON_Delete(r);
        if(j<3)assert(!story->lines);
        if(j==0)assert(voice_progress()==CHAT_WEATHER);
        if(j==1)assert(voice_progress()==CHAT_REASON);
        if(j==2)assert(voice_progress()==CHAT_SEARCH);
        if(j==3)assert(!strcmp(story->row[0],"𠀀的字形"));
        if(j==6)assert(ss->plain);
        if(j==8)assert(!strcmp(story->row[0],"四度时晴。"));
    }
    assert(!strcmp(story->row[0],"四度时晴。四点 a < b"));
    xwipe(ss,sizeof *ss);
    reset();ss=psram_zalloc(sizeof *ss);
    reply_text_t *ref=psram_zalloc(sizeof *ref);
    for(unsigned i=0;i<1900;i++){
        const char *part=i%4==0?"正文":i%4==1?"12":i%4==2?"，":"未来";
        xstage_content(ss,false,part,true,false);
        reply_append(ref,part);assert(ss->plain);
    }
    assert(!memcmp(ref,story,sizeof *ref));
    xwipe(ref,sizeof *ref);xwipe(ss,sizeof *ss);
    puts("PASS LLM completion grace, delayed TTS, interrupted STT, nested tools, Ext B, 1900 incremental deltas");
    reset();ss=psram_zalloc(sizeof *ss);
    uint32_t saved_ticks=ticks;
    current=VOICE_THINKING;
    ticks=11;last_sent=UINT32_MAX-39;
    cJSON *multi=cJSON_Parse("{\"tool_calls\":[{\"function\":{\"name\":\"getWeather\"}},"
        "{\"name\":\"news.search\"},{\"tool_name\":\"" MCP_TOOL "\"},{\"name\":\"other\"}]}");
    assert(multi && xprivate_event(multi));cJSON_Delete(multi);
    unsigned calls=(1u<<CHAT_WEATHER)|(1u<<CHAT_SEARCH)|(1u<<CHAT_ENV)|(1u<<CHAT_TOOLS);
    assert(voice_turn_info().tools==calls && !voice_turn_info().first);
    xstage_content(ss,false,"<think>secret</think>",true,false);
    assert(!voice_turn_info().first);
    xstage_content(ss,false,"答",true,false);
    voice_turn_t first=voice_turn_info();
    assert(first.first && first.first_ms==52 && first.tools==calls);
    ticks+=300;current=VOICE_PLAYING;xstage_content(ss,true,"答",true,false);
    current=VOICE_DONE;assert(voice_turn_info().first_ms==52);
    current=VOICE_IDLE;assert(!voice_turn_info().first && !voice_turn_info().tools);
    current=VOICE_ERROR;assert(voice_turn_info().first_ms==52);
    xclear_story();current=VOICE_DONE;assert(!voice_turn_info().tools && !voice_turn_info().first);
    ticks=saved_ticks;last_sent=0;xwipe(ss,sizeof *ss);
    puts("PASS first public text after wrap, retain tool categories, hide on exit, clear at new turn");
    reset();ss=psram_zalloc(sizeof *ss);
    const char *structured[]={
        "{\"type\":\"stt\",\"delta\":\"今天\"}","{\"type\":\"stt\",\"state\":\"delta\",\"text\":\"天气\"}",
        "{\"type\":\"assistant\",\"role\":\"tool\",\"name\":\"get_weather\",\"content\":\"secret\"}",
        "{\"type\":\"llm\",\"delta\":{\"role\":\"tool\",\"content\":\"secret\"}}",
        "{\"type\":\"text\",\"channel\":\"analysis\",\"text\":\"secret\"}",
        "{\"type\":\"llm\",\"content\":[{\"type\":\"thinking\",\"thinking\":\"secret\"},"
            "{\"type\":\"tool_result\",\"content\":\"secret\"},{\"type\":\"text\",\"text\":\"气温\"},"
            "{\"type\":\"output_text\",\"text\":\"十八\"},{\"type\":\"unknown\",\"text\":\"secret\"}]}",
        "{\"type\":\"assistant\",\"delta\":{\"type\":\"text_delta\",\"text\":\"度。\"}}",
        "{\"type\":\"assistant\",\"delta\":{\"type\":\"thinking_delta\",\"text\":\"secret\"}}",
        "{\"type\":\"llm\",\"session_id\":\"other\",\"delta\":\"secret\"}",
        "{\"type\":\"llm\",\"state\":\"replace\",\"text\":\"今天晴。\"}",
        NULL};
    for(int j=0;structured[j];j++){
        cJSON *r=cJSON_Parse(structured[j]);bool stop=false;
        assert(r && xprocess_message(ss,&c,r,&stop));cJSON_Delete(r);
        if(j<5)assert(!story->lines);
        if(j==1)assert(!strcmp(heard->row[0],"今天天气"));
        if(j==2 || j==3)assert(voice_progress()==CHAT_WEATHER);
        if(j==4 || j==7)assert(voice_progress()==CHAT_REASON);
        if(j==5)assert(!strcmp(story->row[0],"气温十八"));
        if(j>=6 && j<=8)assert(!strcmp(story->row[0],"气温十八度。"));
        if(j==9)assert(!strcmp(story->row[0],"今天晴。"));
    }
    xwipe(ss,sizeof *ss);
    reset();ss=psram_zalloc(sizeof *ss);
    xstage_content(ss,false,"前言<think>",false,false);
    xstage_content(ss,false,"前言secret",false,false);
    for(unsigned i=0;i<16384;i++)xstage_content(ss,false,"abcdefgh",true,false);
    assert(!strcmp(story->row[0],"前言") && !ss->llm.clipped && ss->llm.bytes==6);
    assert(voice_progress()==CHAT_REASON);
    xstage_content(ss,false,"</think><tool_call name='weather'>",true,false);
    assert(voice_progress()==CHAT_WEATHER);
    xstage_content(ss,false,"</tool_call>晴朗",true,false);
    assert(!strcmp(story->row[0],"前言晴朗") && ss->plain && !story->clipped);
    assert(!strstr(ss->llm.text,"secret") && !strstr(ss->llm.text,"abc"));
    xwipe(ss,sizeof *ss);
    reset();ss=psram_zalloc(sizeof *ss);
    const char *mixedbytes="【提示】1 < 2，**汉字**𠀀，<think>secret</think>完成";
    for(const char *z=mixedbytes;*z;z++){
        char one[2]={*z,0};
        xstage_content(ss,false,one,true,false);
    }
    assert(!strcmp(ss->shown,"【提示】1 < 2，汉字𠀀，完成"));
    xstage_content(ss,false,"**今天**",false,true);
    xstage_content(ss,false,"**今天**晴",false,false);
    assert(!strcmp(ss->shown,"今天晴"));
    assert(sizeof *ss<72000);
    printf("PASS %u bytes xstream, bytewise UTF-8, 128 KiB hidden, mixed blocks, STT delta, cumulative Markdown\n",(unsigned)sizeof *ss);
    xwipe(ss,sizeof *ss);
    rpc(&c,"\"id\":10000,\"method\":\"server/discover\",\"params\":{" META "}",0);
    assert(strstr(wire,"supportedVersions")&&strstr(wire,"serverInfo")&&!strstr(wire,"vision"));
    rpc(&c,"\"method\":\"notifications/initialized\"",1);
    rpc(&c,"\"id\":true,\"method\":\"ping\"",1);
    rpc(&c,"\"id\":null,\"method\":\"ping\"",1);
    rpc(&c,"\"id\":0.75,\"method\":\"ping\"",1);
    rpc(&c,"\"id\":9007199254740992,\"method\":\"ping\"",1);
    rpc(&c,"\"id\":-9007199254740991,\"method\":\"ping\"",0);
    rpc(&c,"\"id\":10,\"method\":\"initialize\",\"params\":{}",0);
    assert(strstr(wire,"2024-11-05")&&!strstr(wire,"resultType"));
    rpc(&c,"\"id\":\"a\\\"b\",\"method\":\"tools/list\",\"params\":{" META "}",0);
    assert(strstr(wire,MCP_TOOL)&&strstr(wire,"complete"));
    rpc(&c,"\"id\":1,\"method\":\"tools/list\",\"params\":{\"cursor\":\"not-a-page\"}",-32602);
    rpc(&c,"\"id\":1,\"method\":\"server/discover\",\"params\":{}",-32602);
    rpc(&c,"\"id\":1,\"method\":\"tools/list\",\"params\":{\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2030\"}}",-32022);
    rpc(&c,"\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"other\"}",-32602);
    rpc(&c,"\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"" MCP_TOOL "\",\"arguments\":{\"a\":true}}",-32602);
    rpc(&c,"\"id\":\"x\",\"method\":\"resources/list\"",-32601);
    reset();
    current=VOICE_THINKING;
    voice_receipt_t rec={0};
    assert(!voice_receipt(&rec));
    strcpy(c.sid,"current-session");
    voice_environment_t d={.allow=true,.valid=true,.sampled=ticks,.temp100=-156,.rh100=5462,.pa=101235,
        .index10=685,.confidence=2,.iaq=true,.match=true,.match_time=ticks-5000,.sulfur10=125,.ppb=83,.tvoc=true};
    voice_offer_environment(&d);
    rpc(&c,CALL,0);assert(strstr(wire,"isError\":true")&&!strstr(wire,"1012"));
    const char *offer[]={
        "{\"type\":\"mcp\",\"session_id\":\"old\",\"payload\":{\"jsonrpc\":\"2.0\"," CALL "}}",
        "{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"initialize\",\"params\":{}}}",
        "{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"tools/list\"}}",
        "{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\"," CALL "}}",NULL};
    unsigned pre=writes;next=offer;
    assert(xpreflight(&c,40)==1&&pre==writes);
    assert(xpreflight_flush(&c)&&!*next&&writes==pre+3);
    assert(strstr(wire,"isError\":true")&&!strstr(wire,"1012.4"));
    const char *bye[]={"{\"type\":\"goodbye\"}",NULL};next=bye;
    assert(!xpreflight_flush(&c)&&writes==pre+3);
    c.answer_window=true;assert(xpreflight(&c,40)<0);
    assert(!voice_receipt(&rec));
    test_access=ASSIST_PRIVATE;
    rpc(&c,"\"id\":10,\"method\":\"tools/list\"",0);
    assert(!strstr(wire,MCP_TOOL) && strstr(wire,"\"tools\":[]"));
    rpc(&c,CALL,0);assert(!voice_receipt(&rec) && strstr(wire,"已关闭") && !strstr(wire,"54.6"));
    test_access=0;
    rpc(&c,"\"id\":10,\"method\":\"tools/list\"",0);
    assert(strstr(wire,MCP_TOOL) && !strstr(wire,"气压") && !strstr(wire,"海拔"));
    rpc(&c,CALL,0);
    assert(strstr(wire,"等级良") && strstr(wire,"54.6") && strstr(wire,"68.5") && !strstr(wire,"1012") && !strstr(wire,"TVOC") && !strstr(wire,"匹配"));
    test_access=ASSIST_EXTRA;
    xclear_story();current=VOICE_THINKING;
    cJSON *fault=cJSON_Parse(offer[3]);assert(fault);
    send_fail=true;assert(!xmcp(&c,fault));send_fail=false;cJSON_Delete(fault);
    assert(!voice_receipt(&rec));
    unsigned rev_sent=voice_revision();
    rpc(&c,CALL,0);
    assert(strstr(wire,"-1.6")&&strstr(wire,"54.6")&&strstr(wire,"1012.4")&&strstr(wire,"68.5")&&
        strstr(wire,"12.5%")&&strstr(wire,"83 ppb")&&!strstr(wire,"sIAQ"));
    assert(voice_revision()!=rev_sent && voice_receipt(&rec) && !rec.held && !rec.smoothed);
    assert(rec.temp10==-16 && rec.rh10==546 && rec.index10==685);
    d.temp100=-4;d.rh100=9999;voice_offer_environment(&d);
    assert(voice_receipt(&rec) && rec.temp10==-16 && rec.rh10==546);
    bridge.address.sin_port=1;assert(!voice_receipt(&rec));bridge.address.sin_port=0;
    current=VOICE_IDLE;assert(!voice_receipt(&rec));current=VOICE_DONE;
    d.post_scan=true;d.thermal_tail=true;d.stationary=true;d.static10=764;d.altitude=true;d.height10=-130;d.altitude_reference=ticks-2000u;
    voice_offer_environment(&d);rpc(&c,CALL,0);
    assert(strstr(wire,"温湿度为平滑值") && strstr(wire,"平滑显示值")&&strstr(wire,"sIAQ 76.4")&&strstr(wire,"海拔 -13.0"));
    assert(voice_receipt(&rec) && rec.temp10==0 && rec.rh10==1000 && rec.smoothed);
    d.altitude_reference=ticks-10800000u;voice_offer_environment(&d);rpc(&c,CALL,0);
    assert(strstr(wire,"sIAQ") && !strstr(wire,"海拔"));
    d.altitude_reference=ticks-2000u;
    d.held=true;d.iaq=false;d.sampled-=35000;voice_offer_environment(&d);
    rpc(&c,"\"id\":\"call\",\"method\":\"tools/call\",\"params\":{\"name\":\"" MCP_TOOL "\"," META "}",0);
    assert(strstr(wire,"散热")&&strstr(wire,"暂不可用")&&!strstr(wire,"68.5")&&!strstr(wire,"ppb")&&!strstr(wire,"海拔"));
    assert(voice_receipt(&rec) && rec.held && rec.age_s>=35 && rec.index10==UINT16_MAX);
    ticks+=220000;rpc(&c,CALL,0);assert(strstr(wire,"isError\":true"));
    voice_offer_environment(NULL);rpc(&c,CALL,0);assert(!strstr(wire,"1012.4"));
    assert(voice_receipt(&rec) && rec.held);
    xclear_story();assert(!voice_receipt(&rec));current=VOICE_ERROR;assert(!voice_pages());
    puts("PASS muted audio-only STT, successful MCP receipt exact rounding, stale/unsent suppression and clear");
    puts("PASS MCP discovery + legacy + modern, typed ID, tool schema, scope, freshness, stale/held, errors");
}
