#include "iaq_band.h"
/* XiaoZhi MCP over the existing authenticated JSON channel. Only metadata
 * can be prefetched. Reading a sample additionally requires the assistant
 * page and an active, submitted turn. No write actions or subscriptions. */
#include "voice_panel.h"
#define MCP_TOOL "self.environment.get_current"
#define MCP_NS "io.modelcontextprotocol/"
#define MCP_VERSION "2026-07-28"
#define MCP_COMPAT "2024-11-05"
#define MCP_INFO "{\"name\":\"InkCard\",\"version\":\"" XZ_VERSION "\"}"
static voice_environment_t xenvironment;
static voice_receipt_t xsent;
static voice_turn_t xsummary;
static uint32_t xrevision;
static unsigned xactivity;
uint32_t voice_revision(void){return __atomic_load_n(&xrevision,__ATOMIC_ACQUIRE);}
unsigned voice_progress(void){return __atomic_load_n(&xactivity,__ATOMIC_ACQUIRE);}
static void xrevision_bump(void){__atomic_add_fetch(&xrevision,1u,__ATOMIC_RELEASE);}
static void xnote_tool(unsigned st)
{
    if(st!=CHAT_WEATHER && st!=CHAT_SEARCH && st!=CHAT_ENV && st!=CHAT_TOOLS)return;
    unsigned f=rtos_enter_critical();
    xsummary.tools|=1u<<st;
    rtos_exit_critical(f);
}
static void xprogress(unsigned st)
{
    xnote_tool(st);
    if(__atomic_exchange_n(&xactivity,st,__ATOMIC_ACQ_REL)!=st)xrevision_bump();
}
void voice_offer_environment(const voice_environment_t *data)
{
    unsigned f=rtos_enter_critical();
    xenvironment=data?*data:(voice_environment_t){0};
    rtos_exit_critical(f);
}
static bool xsame(const char *a,const char *b){return a && b && !strcmp(a,b);}
static bool xsample_text(char *text,size_t cap,bool window,voice_receipt_t *receipt)
{
    unsigned f=rtos_enter_critical();
    voice_environment_t a=xenvironment;
    rtos_exit_critical(f);
    uint32_t t=rtos_get_time(),age=t-a.sampled;
    unsigned options=voice_options();
    if(options&ASSIST_PRIVATE){
        snprintf(text,cap,"本机已关闭数据共享，请勿猜测读数。");return false;
    }
    bool extra=(options&ASSIST_EXTRA)!=0;
    if(!window || !a.allow || !a.valid || age>(a.held?210000u:10000u) ||
       a.temp100< -4000 || a.temp100>8500 || a.rh100>10000u || (extra && (a.pa<30000 || a.pa>110000))){
        snprintf(text,cap,"当前无有效本机样本，请勿猜测读数。");return false;
    }
    unsigned c=(unsigned)(a.temp100<0?-a.temp100:a.temp100);
    unsigned used=0;
#define X_ADD(...) do{int n=snprintf(text+used,cap-used,__VA_ARGS__); \
    if(n<0 || (unsigned)n>=cap-used){text[0]=0;return false;}used+=(unsigned)n;}while(0)
    X_ADD("本机室内环境，%s%u 秒前采样。温度 %s%u.%u °C，相对湿度 %u.%u %%。",
        a.held?"散热或扫描前的读数，":"",(unsigned)(age/1000),a.temp100<0 && c>=5?"-":"",
        (c+5)/100,(c+5)/10%10,(a.rh100+5)/100,(a.rh100+5)/10%10);
    if(extra)X_ADD("气压 %u.%u hPa。",(a.pa+5)/100,(a.pa+5)/10%10);
    if(a.thermal_tail)X_ADD("扫描恢复期，温湿度为平滑值。");
    bool qualified=a.iaq && a.confidence>0 && a.confidence<=3 && a.index10<=5000;
    if(qualified){
        X_ADD("室内气体 IAQ %u.%u，等级%s（0–500，越低越好，校准 %u/3）。相对指数，区别于室外 AQI，无法判定有害物超标。",
            a.index10/10,a.index10%10,air_label((a.index10+5u)/10u),a.confidence);
        if(a.post_scan)X_ADD("%s",extra && a.tvoc?"扫描恢复期，IAQ 与 TVOC 为平滑显示值。":"扫描恢复期，IAQ 为平滑显示值。");
        if(extra && a.stationary)X_ADD("固定场景 sIAQ %u.%u，独立尺度。",a.static10/10,a.static10%10);
        if(extra && a.tvoc)X_ADD("TVOC 等效 %u ppb。",a.ppb);
    }else X_ADD("IAQ 暂不可用。");
    if(extra && a.match && a.sulfur10<=1000 && t-a.match_time<900000u)
        X_ADD("%u 秒前硫化氢参考匹配分数 %u.%u%%，仅为模型分数，不代表浓度或安全性。",
              (unsigned)((t-a.match_time)/1000),a.sulfur10/10,a.sulfur10%10);
    if(extra && !a.held && a.altitude && t-a.altitude_reference<10800000u &&
       a.height10>=-15000 && a.height10<=120000){
        unsigned h=(unsigned)(a.height10<0?-a.height10:a.height10);
        X_ADD("按校准气压参考估算海拔 %s%u.%u 米，随天气变化。",a.height10<0?"-":"",h/10,h%10);
    }
#undef X_ADD
    int rounded=(int)((c+5)/10);
    *receipt=(voice_receipt_t){.valid=true,.held=a.held,.smoothed=qualified && a.post_scan,
        .temp10=(int16_t)(a.temp100<0?-rounded:rounded),.rh10=(uint16_t)((a.rh100+5)/10),
        .index10=qualified?(uint16_t)a.index10:UINT16_MAX,.age_s=(uint16_t)(age/1000)};
    return true;
}
/* cJSON owns all incoming strings. Only the validated request id is copied
 * to the envelope, with JSON encoding. No remote text enters the UI. */
static bool xmcp(xclient_t *c,cJSON *root)
{
    cJSON *payload=xget(root,"payload"),*id=xget(payload,"id"),*p=xget(payload,"params");
    const char *sid=xstr(root,"session_id");
    if(sid && !xsame(sid,c->sid))return true;
    const char *method=xstr(payload,"method");
    if(!id || !method || !xsame(xstr(payload,"jsonrpc"),"2.0"))return true;
    char identifier[288]={0};
    if(cJSON_IsNumber(id)){
        double n=id->valuedouble;
        if(!(n>=-9007199254740991. && n<=9007199254740991.) || (double)(int64_t)n!=n)return true;
    }else if(!cJSON_IsString(id) || !id->valuestring || strlen(id->valuestring)>128u)return true;
    if(!cJSON_PrintPreallocated(id,identifier,(int)sizeof identifier,false))return true;
    cJSON *meta=xget(p,"_meta"),*info=xget(meta,MCP_NS "clientInfo");
    const char *version=xstr(meta,MCP_NS "protocolVersion");
    bool discover=xsame(method,"server/discover");
    bool modern=discover||xget(meta,MCP_NS "protocolVersion")||info||xget(meta,MCP_NS "clientCapabilities");
    int error=0;
    const char *body=NULL;
    char result[1280];
    voice_receipt_t receipt={0};
    if((p&&!cJSON_IsObject(p)) || (meta&&!cJSON_IsObject(meta)))error=-32602;
    else if(modern && version && !xsame(version,MCP_VERSION))error=-32022;
    else if(modern && (!version || !cJSON_IsObject(xget(meta,MCP_NS "clientCapabilities")) ||
        (info&&(!xstr(info,"name") || !xstr(info,"version")))))error=-32602;
    else if(discover)body="\"supportedVersions\":[\"" MCP_VERSION "\",\"" MCP_COMPAT "\"],"
        "\"capabilities\":{\"tools\":{}},\"ttlMs\":60000,\"cacheScope\":\"private\"";
    else if(!modern && xsame(method,"initialize"))body="\"protocolVersion\":\"" MCP_COMPAT "\","
        "\"capabilities\":{\"tools\":{}},\"serverInfo\":" MCP_INFO;
    else if(xsame(method,"ping"))body="";
    else if(xsame(method,"tools/list")){
        cJSON *cursor=xget(p,"cursor");
        if(cursor && (!cJSON_IsString(cursor) || xstr(p,"cursor")))error=-32602;
        else if(voice_options()&ASSIST_PRIVATE)body="\"tools\":[]";
        else if(!(voice_options()&ASSIST_EXTRA))body="\"tools\":[{\"name\":\"" MCP_TOOL "\","
            "\"description\":\"仅在用户询问本机、身边或房间的温度、湿度或室内空气质量 IAQ 时调用。设备只提供上述数据和采样时间，非天气预报。\","
            "\"inputSchema\":{\"type\":\"object\",\"properties\":{},\"additionalProperties\":false},"
            "\"annotations\":{\"readOnlyHint\":true,\"openWorldHint\":false}}]";
        else body="\"tools\":[{\"name\":\"" MCP_TOOL "\","
            "\"description\":\"用户询问本机、身边或房间的温度、湿度、气压、室内空气质量 IAQ、TVOC 等效值、硫类参考分数或已校准海拔时调用。"
            "仅返回设备最近的有效测量和时间，非天气预报，非危险气体报警。\","
            "\"inputSchema\":{\"type\":\"object\",\"properties\":{},\"additionalProperties\":false},"
            "\"annotations\":{\"readOnlyHint\":true,\"openWorldHint\":false}}]";
    }else if(xsame(method,"tools/call")){
        cJSON *args=xget(p,"arguments");
        if(!xsame(xstr(p,"name"),MCP_TOOL) || (args && (!cJSON_IsObject(args)||args->child)))error=-32602;
        else{
            char sentence[960];
            if(c->answer_window)xprogress(CHAT_ENV);
            bool available=xsample_text(sentence,sizeof sentence,c->answer_window,&receipt);
            /* Fixed format, bounded numbers, no externally supplied strings. */
            int n=snprintf(result,sizeof result,"\"content\":[{\"type\":\"text\",\"text\":\"%s\"}],\"isError\":%s",
                sentence,available?"false":"true");
            if(n<1 || (size_t)n>=sizeof result)return false;
            body=result;
        }
    }else error=-32601;
    char value[1580],wire[2290];
    int n;
    if(error)n=snprintf(value,sizeof value,"\"error\":{\"code\":%d,\"message\":\"%s\"}",error,
        error==-32022?"Unsupported protocol version":error==-32601?"Method not found":"Invalid params");
    else if(modern)n=snprintf(value,sizeof value,"\"result\":{\"resultType\":\"complete\","
        "\"_meta\":{\"" MCP_NS "serverInfo\":" MCP_INFO "}%s%s}",body[0]?",":"",body);
    else n=snprintf(value,sizeof value,"\"result\":{%s}",body);
    if(n<1 || (size_t)n>=sizeof value)return false;
    n=snprintf(wire,sizeof wire,"{%s%s%s\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":%s,%s}}",
        c->sid[0]?"\"session_id\":\"":"",c->sid,c->sid[0]?"\",":"",identifier,value);
    bool sent=n>0 && (size_t)n<sizeof wire && xtext(c,wire);
    mbedtls_platform_zeroize(wire,sizeof wire);
    if(sent && receipt.valid){
        unsigned f=rtos_enter_critical();
        xsent=receipt;
        rtos_exit_critical(f);
        xrevision_bump();
    }
    return sent;
}
