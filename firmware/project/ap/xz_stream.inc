/* Independently merge TTS sentences and public LLM deltas. */
static unsigned xtool_name(const char *name)
{
    if(name){
        char buf[81];unsigned i=0;
        while(name[i] && i<sizeof buf-1){
            unsigned c=(uint8_t)name[i];
            buf[i++]=(char)(c>='A'&&c<='Z'?c+32:c);
        }
        buf[i]=0;
        if(strstr(buf,"weather") || strstr(buf,"forecast") || strstr(buf,"天气"))return CHAT_WEATHER;
        if(strstr(buf,"search") || strstr(buf,"browse") || strstr(buf,"搜索"))return CHAT_SEARCH;
        if(xsame(buf,MCP_TOOL))return CHAT_ENV;
    }
    return CHAT_TOOLS;
}
static bool xmarker(const char *p,unsigned n,const char *name)
{
    unsigned k=(unsigned)strlen(name);
    return n>=k && !strncasecmp(p,name,k) && (n==k || p[k]==' ' || p[k]=='\t' || p[k]=='\r' || p[k]=='\n' || p[k]=='=' || p[k]=='/' ||
        p[k]==':' || (n-k>=3 && !memcmp(p+k,"：",3)));
}
#include "xz_markup.inc"

static void xstage_content(xstream_t *stream,bool tts,const char *p,bool delta,bool snapshot)
{
    if(!p || !*p)return;
    xsource_t *src=tts?&stream->tts:&stream->llm;
    unsigned len=(unsigned)strlen(p);
    bool safe=xboundary(&src->gate);
    bool cumulative=!delta && safe &&
        ((stream->length && len>=stream->length && !memcmp(p,stream->shown,stream->length)) ||
         (src->bytes && len>=src->bytes && !memcmp(p,src->text,src->bytes)));
    bool reset=snapshot || cumulative;
    if(reset){
        if(src->bytes)mbedtls_platform_zeroize(src->text,src->bytes);
        mbedtls_platform_zeroize(&src->gate,sizeof src->gate);
        src->bytes=0;src->clipped=false;
    }else if(src->clipped)return;
    unsigned before=src->bytes;
    xfeed_public(src,p,len);
    /* A gateway may send cumulative formatted text instead of deltas.
     * Compare only clean, closed fragments, never a hidden body. */
    if(!delta && !reset && before && safe && xboundary(&src->gate) &&
       src->bytes>=before*2u && !memcmp(src->text,src->text+before,before)){
        src->bytes-=before;memmove(src->text,src->text+before,src->bytes+1u);
        reset=true;
    }
    unsigned activity=xstatus_for_markup(&src->gate);
    stream->plain=xboundary(&src->gate);
    if(activity)xprogress(activity);
    unsigned size=src->bytes;
    if(!size || (!stream->length && strspn(src->text," \t\r\n")==size))return;
    bool own=stream->used_tts==tts;
    bool extends=!reset && own && before==stream->length;
    if(!extends && size>=stream->length)extends=!memcmp(stream->shown,src->text,stream->length);
    if(!own && stream->length){
        bool shorter=size<stream->length && !memcmp(stream->shown,src->text,size);
        if(shorter || (!tts && !extends))return;
    }
    bool changed=!extends || size!=stream->length;
    stream->used_tts=tts;
    if(changed){
        unsigned start=extends?stream->length:0;
        xcopy_text(story,src->text+start,!extends);
        memcpy(stream->shown+start,src->text+start,size-start+1u);
        stream->length=size;
    }
    if(src->clipped){
        unsigned f=rtos_enter_critical();
        story->clipped=true;rtos_exit_critical(f);
    }
    if(story->lines){
        if(voice_state()!=VOICE_TEXT){
            uint32_t latency=rtos_get_time()-last_sent;
            unsigned flags=rtos_enter_critical();
            if(!xsummary.first){
                elapsed_first=latency;xsummary.first_ms=latency;xsummary.first=true;
            }
            rtos_exit_critical(flags);
            xphase(X_TEXT);publish(VOICE_TEXT);
        }
        if(changed && !activity && stream->plain)xprogress(CHAT_REPLY);
        if(changed || src->clipped)xrevision_bump();
    }
}
static cJSON *xfirst_tool(cJSON *v)
{
    cJSON *list=xget(v,"tool_calls");
    if(cJSON_IsArray(list))list=cJSON_GetArrayItem(list,0);
    if(cJSON_IsObject(list))return list;
    cJSON *one=xget(v,"function_call");
    if(!cJSON_IsObject(one))one=xget(v,"tool_call");
    return cJSON_IsObject(one)?one:NULL;
}
static const char *xaction_name(cJSON *v)
{
    const char *name=xstr(v,"name");
    if(!name)name=xstr(v,"tool_name");
    if(!name)name=xstr(v,"toolName");
    if(!name)name=xstr(xget(v,"function"),"name");
    if(!name)name=xstr(xget(v,"tool"),"name");
    if(!name)name=xstr(xget(v,"payload"),"name");
    if(!name)name=xstr(xget(v,"data"),"name");
    if(!name)name=xstr(xget(v,"data"),"tool_name");
    return name;
}
/* Some gateways repeat a generic "tool_result" with no tool name. Keep
 * the last concrete activity until the first public text or next stage. */
static void xaction_progress(const char *name)
{
    unsigned p=voice_progress(),kind=xtool_name(name);
    if(!name && (p==CHAT_WEATHER || p==CHAT_SEARCH || p==CHAT_ENV))return;
    xprogress(kind);
}
static bool xprivate_event(cJSON *item)
{
    if(!cJSON_IsObject(item))return false;
    cJSON *tool=xfirst_tool(item);
    if(tool){
        cJSON *calls=xget(item,"tool_calls");
        if(cJSON_IsArray(calls)){
            unsigned n=0;
            for(cJSON *v=tool->next;v && n++<31;v=v->next)
                if(cJSON_IsObject(v))xnote_tool(xtool_name(xaction_name(v)));
        }
        xaction_progress(xaction_name(tool));return true;
    }
    const char *fields[]={xstr(item,"type"),xstr(item,"state"),xstr(item,"role"),xstr(item,"channel")};
    for(unsigned i=0;i<sizeof fields/sizeof *fields;i++){
        const char *tag=fields[i];
        if(!tag)continue;
        int group=xclass(tag,(unsigned)strlen(tag));
        if(group==1 || xsame(tag,"function_call_output") || xsame(tag,"tool_calls_delta") ||
           xsame(tag,"tool_start") || xsame(tag,"tool_end") || xsame(tag,"tool_progress") ||
           xsame(tag,"tool_call_start") || xsame(tag,"tool_call_end") ||
           xsame(tag,"function_call_arguments") || xsame(tag,"tool_result_delta")){
            xaction_progress(xaction_name(item));return true;
        }
        if(group==0 || group==2 || xsame(tag,"reasoning_delta") ||
           xsame(tag,"thinking_delta") || xsame(tag,"analysis_delta")){
            xprogress(CHAT_REASON);return true;
        }
    }
    return xsame(fields[2],"user") || xsame(fields[2],"developer");
}
static void xpublic_blocks(xstream_t *s,cJSON *blocks,bool snapshot)
{
    /* Mixed arrays may contain hidden reasoning and tool output next to
     * public text. Only admit explicitly typed public blocks. */
    unsigned count=0;
    for(cJSON *v=blocks->child;v && count++<96;v=v->next){
        if(xprivate_event(v))continue;
        const char *kind=xstr(v,"type");
        if(!xsame(kind,"text") && !xsame(kind,"output_text") && !xsame(kind,"text_delta"))continue;
        const char *p=xstr(v,"text");
        if(p && *p){
            s->text_ended=false;
            xstage_content(s,false,p,true,snapshot);
            snapshot=false;
        }
    }
}
static bool xprocess_message(xstream_t *s,xclient_t *c,cJSON *root,bool *stop)
{
    const char *kind=xstr(root,"type"),*text=xstr(root,"text"),*state=xstr(root,"state");
    const char *sid=xstr(root,"session_id");
    if(sid && !xsame(sid,c->sid))return true;
    if(xsame(kind,"mcp"))return xmcp(c,root);
    if(xsame(kind,"error"))return false;
    if(xsame(kind,"goodbye")){*stop=true;return true;}
    if(xsame(kind,"stt")){
        const char *part=xstr(root,"delta");
        if(part || text){
            xcopy_text(heard,part?part:text,!part && !xsame(state,"delta"));
            xprogress(CHAT_REASON);xrevision_bump();
        }
        return true;
    }
    if(xsame(kind,"tts")){
        if(xprivate_event(root)){
            if(xsame(state,"stop"))*stop=true;
            return true;
        }
        s->text_ended=false;
        if(xsame(state,"start") || xsame(state,"sentence_start") || text)s->saw_start=true;
        bool end=xsame(state,"sentence_end");
        if(text && (!end || !s->saw_sentence))
            xstage_content(s,true,text,xsame(state,"delta"),false);
        if(xsame(state,"sentence_start") && text)s->saw_sentence=true;
        if(end)s->saw_sentence=false;
        if(xsame(state,"stop"))*stop=true;
        return true;
    }
    bool llm=xsame(kind,"llm") || xsame(kind,"assistant") || xsame(kind,"text");
    if(xprivate_event(root))return true;
    if(!llm)return true;
    if(xsame(xstr(root,"emotion"),"thinking")){xprogress(CHAT_REASON);return true;}
    if(xget(root,"emotion"))return true;
    cJSON *d=xget(root,"delta");
    if(xprivate_event(d))return true;
    bool snapshot=xsame(state,"replace") || xsame(state,"snapshot");
    cJSON *blocks=xget(d,"content");
    if(!cJSON_IsArray(blocks))blocks=xget(root,"content");
    if(cJSON_IsArray(blocks))xpublic_blocks(s,blocks,snapshot);
    else{
        const char *part=xstr(root,"delta");
        if(!part)part=xstr(d,"content");
        if(!part && xsame(xstr(d,"type"),"text_delta"))part=xstr(d,"text");
        bool delta=part || xsame(state,"delta");
        if(!part)part=xstr(root,"content");
        bool private_fields=xstr(root,"reasoning_content") || xstr(d,"reasoning_content") ||
           xstr(root,"reasoning") || xstr(d,"reasoning") || xstr(root,"thinking") || xstr(d,"thinking");
        if(private_fields)xprogress(CHAT_REASON);
        if(!part && !private_fields)part=text;
        if(part && *part)s->text_ended=false;
        xstage_content(s,false,part,delta,snapshot);
    }
    if((xsame(state,"stop") || xsame(state,"done") || xsame(state,"end")) && !s->saw_start){
        if(!xsame(kind,"llm"))*stop=true;
        else if(story->lines){s->text_ended=true;s->ended_at=rtos_get_time();}
    }
    return true;
}
