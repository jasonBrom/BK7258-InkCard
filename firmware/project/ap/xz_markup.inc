/* Streaming markup gate. Parse each incoming byte once. Retain public
 * UTF-8, a partial code point and at most one small incomplete delimiter.
 * Discard private bodies, JSON values and arguments while they arrive.
 * A long hidden prelude does not consume a single byte of answer capacity.
 * No logging, flash storage or allocation in this decoder. */
#include "symbol_map.h"
enum { X_STREAM_MAX=REPLY_LINES*REPLY_PAGES*REPLY_BYTES };
typedef struct {
    unsigned depth[3],braces,arrays,tool;
    unsigned token_n,delimiter;
    uint8_t have,need,utf[4],member,prop,scanned;
    bool function_object;
    bool quoted,escape,oversized,star,heading;
    char token[129];
} xmarkup_t;
typedef struct {
    char text[X_STREAM_MAX+1];
    unsigned bytes;
    bool clipped;
    xmarkup_t gate;
} xsource_t;
typedef struct {
    xsource_t tts,llm;
    char shown[X_STREAM_MAX+1];
    unsigned length;
    uint32_t ended_at;
    bool used_tts,saw_start,saw_sentence,text_ended,plain;
} xstream_t;

static bool xhidden(const xmarkup_t *g)
{
    return g->depth[0] || g->depth[1] || g->depth[2];
}
static unsigned xstatus_for_markup(const xmarkup_t *g)
{
    if(g->depth[1] && !g->depth[0] && !g->depth[2])return g->tool?g->tool:CHAT_TOOLS;
    if(g->depth[0] || g->depth[2])return CHAT_REASON;
    if(g->braces || g->arrays)return CHAT_TOOLS;
    return 0;
}
static bool xboundary(const xmarkup_t *g)
{
    return !xhidden(g) && !g->braces && !g->arrays && !g->delimiter && !g->have && !g->heading && !g->star;
}
static void xemit(xsource_t *s,const char *p,unsigned n)
{
    if(xhidden(&s->gate) || s->clipped)return;
    if(n>X_STREAM_MAX-s->bytes){s->clipped=true;return;}
    memcpy(s->text+s->bytes,p,n);s->bytes+=n;s->text[s->bytes]=0;
}
static int xclass(const char *tag,unsigned n)
{
    static const char *const reason[]={"think","thinking","analysis","reasoning","reasoning_content",
        "redacted_thinking","思考","思考中","推理"};
    static const char *const tool[]={"tool_call","tool","function_call","function","tool_result",
        "tool_response","tool_use","tool_calls","tool_output","invoke","parameter",
        "function_result","function_response","tool_call_result","工具","工具调用","工具结果"};
    static const char *const other[]={"system","arguments","internal","observation","context",
        "scratchpad","assistant_analysis"};
    for(unsigned i=0;i<sizeof reason/sizeof *reason;i++)if(xmarker(tag,n,reason[i]))return 0;
    for(unsigned i=0;i<sizeof tool/sizeof *tool;i++)if(xmarker(tag,n,tool[i]))return 1;
    for(unsigned i=0;i<sizeof other/sizeof *other;i++)if(xmarker(tag,n,other[i]))return 2;
    return -1;
}
static bool xspace(char c){return c==' ' || c=='\n' || c=='\r' || c=='\t';}
/* A gateway may serialize a tool in the text stream. A single packet
 * can open and close it before any BUSY release. Retain only the same
 * local category as for a structured event. No parameters are rendered. */
static void xinline_tool(xmarkup_t *g,unsigned kind)
{
    if(g->depth[0] || g->depth[2])return;
    if(!g->tool || kind!=CHAT_TOOLS)g->tool=kind;
    xprogress(g->tool);
}
enum { XM_OFF, XM_WAIT, XM_KEY, XM_COLON, XM_VALUE, XM_NAME };
enum { XP_UNKNOWN, XP_NAME, XP_FUNCTION };
static void xclear_member(xmarkup_t *g)
{
    if(g->scanned)mbedtls_platform_zeroize(g->token,g->scanned);
    g->scanned=0;g->member=XM_OFF;g->prop=XP_UNKNOWN;
}
static void xbegin_object(xmarkup_t *g)
{
    xclear_member(g);
    g->function_object=false;
    if(g->depth[1] && !g->depth[0] && !g->depth[2])g->member=XM_WAIT;
}
/* Inspect name or function.name only inside a declared tool envelope.
 * Quoted arguments, nested objects, escaped names and results cannot
 * change a concrete status. Reuse the delimiter buffer while inside JSON. */
static void xscan_member(xmarkup_t *g,const char *p,unsigned n,unsigned c)
{
    if(!g->depth[1] || g->depth[0] || g->depth[2] || g->arrays>1)return;
    if(!g->quoted && c=='{' && !g->braces){xbegin_object(g);return;}
    if(!g->braces || g->braces>(g->function_object?2u:1u))return;
    if(g->quoted){
        if(g->member!=XM_KEY && g->member!=XM_NAME)return;
        if(c=='\\' || g->escape || g->scanned+n>80u){xclear_member(g);return;}
        if(c!='"'){
            memcpy(g->token+g->scanned,p,n);g->scanned+=n;g->token[g->scanned]=0;return;
        }
        if(g->member==XM_NAME){
            if(g->scanned)xinline_tool(g,xtool_name(g->token));
            xclear_member(g);return;
        }
        bool name=xsame(g->token,"name") || xsame(g->token,"tool_name") || xsame(g->token,"toolName");
        bool fn=g->braces==1 && xsame(g->token,"function");
        xclear_member(g);
        g->member=XM_COLON;g->prop=name?XP_NAME:fn?XP_FUNCTION:XP_UNKNOWN;
        return;
    }
    if(c=='}'){
        xclear_member(g);g->function_object=false;return;
    }
    if(c==','){xclear_member(g);g->member=XM_WAIT;return;}
    if(n==1 && xspace(*p))return;
    if(g->member==XM_WAIT && c=='"'){
        g->member=XM_KEY;g->token[0]=0;return;
    }
    if(g->member==XM_COLON && c==':'){g->member=XM_VALUE;return;}
    if(g->member==XM_VALUE){
        if(g->prop==XP_NAME && c=='"'){g->member=XM_NAME;g->token[0]=0;return;}
        if(g->prop==XP_FUNCTION && c=='{'){
            g->function_object=true;xclear_member(g);g->member=XM_WAIT;return;
        }
    }
    xclear_member(g);
}
/* Normalize only separators used by known tool control tags. Never
 * normalize, classify or echo arbitrary text from inside a hidden block. */
static int xcontrol(const char *t,unsigned n,bool *closing)
{
    if(n>80)return -1;
    char key[81];unsigned k=0;
    for(unsigned i=0;i<n;){
        if(i+3<=n && !memcmp(t+i,"｜",3)){i+=3;continue;}
        if(i+3<=n && !memcmp(t+i,"▁",3)){key[k++]='_';i+=3;continue;}
        if(t[i]==' ' || t[i]=='\t' || t[i]=='=' || t[i]==':')break;
        key[k++]=t[i++];
    }
    key[k]=0;
    unsigned op=0;
    if(k>6 && !strcasecmp(key+k-6,"_begin"))op=6;
    if(k>4 && !strcasecmp(key+k-4,"_end")){op=4;*closing=true;}
    if(op){
        key[k-op]=0;
        if(!strcasecmp(key,"tool_calls") || !strcasecmp(key,"tool_call") ||
           !strcasecmp(key,"tool_outputs") || !strcasecmp(key,"tool_output") ||
           !strcasecmp(key,"function_call"))return 1;
    }
    if(!strncasecmp(key,"DSML",4) && (!strcasecmp(key+4,"function_calls") ||
       !strcasecmp(key+4,"invoke") || !strcasecmp(key+4,"parameter")))return 1;
    return -1;
}
static void xtag_done(xsource_t *s)
{
    xmarkup_t *g=&s->gate;
    const char *t=g->token;unsigned n=g->token_n;
    while(n && (xspace(*t) || *t=='|')){++t;--n;}
    bool close=n && *t=='/';
    if(close){++t;--n;}
    while(n && (xspace(t[n-1]) || t[n-1]=='|'))--n;
    int group=xclass(t,n);
    if(group<0 && g->delimiter=='<')group=xcontrol(t,n,&close);
    if(group>=0){
        unsigned *d=&g->depth[group];
        if(close){
            if(*d)--*d;
            if(group==1 && !*d)g->tool=0;
        }else if(!n || t[n-1]!='/' || g->oversized){
            if(*d<65535u)++*d;
            if(group==1)xinline_tool(g,xtool_name(t));
        }else if(group==1 && !g->depth[0] && !g->depth[2])xprogress(xtool_name(t));
    }else if(g->delimiter=='<' && !g->oversized && !xhidden(g) &&
             (xmarker(t,n,"br") || (close && (xmarker(t,n,"p") || xmarker(t,n,"li"))))){
        if(s->bytes && s->text[s->bytes-1]!='\n')xemit(s,"\n",1);
    }else if(!g->oversized && g->delimiter!='<' && !xhidden(g)){
        /* A bracketed noun or citation is ordinary text. */
        const char *a=g->delimiter=='['?"[":"【", *b=g->delimiter=='['?"]":"】";
        unsigned width=g->delimiter=='['?1u:3u;
        xemit(s,a,width);xemit(s,g->token,g->token_n);xemit(s,b,width);
    }
    mbedtls_platform_zeroize(g->token,g->token_n);
    g->delimiter=g->token_n=0;g->oversized=false;
}
static void xmarkup_rune(xsource_t *s,const char *p,unsigned n)
{
    xmarkup_t *g=&s->gate;
    unsigned c=(uint8_t)*p;
    if(n==3){
        if(!memcmp(p,"【",3))c=256;
        else if(!memcmp(p,"】",3))c=257;
        else if(!memcmp(p,"＜",3))c='<';
        else if(!memcmp(p,"＞",3))c='>';
    }
    if(g->braces || g->arrays){
        xscan_member(g,p,n,c);
        if(g->quoted && g->escape){g->escape=false;return;}
        if(g->quoted && c=='\\'){g->escape=true;return;}
        if(c=='"')g->quoted=!g->quoted;
        else if(!g->quoted){
            if(c=='{' && g->braces<65535u)++g->braces;
            if(c=='}' && g->braces)--g->braces;
            if(c=='[' && g->arrays<65535u)++g->arrays;
            if(c==']' && g->arrays)--g->arrays;
        }
        return;
    }
    if(g->delimiter){
        /* Arrays of objects and quoted strings are structured content.
         * Do not copy tool-call parameters as a bracketed citation.
         * Preserve plain [1], [note] and Chinese title brackets. */
        if(g->delimiter=='[' && (c=='{' || c=='"' || c=='[')){
            bool prefix=true;
            for(unsigned i=0;i<g->token_n;i++)if(!xspace(g->token[i])){prefix=false;break;}
            if(prefix || c=='{'){
                mbedtls_platform_zeroize(g->token,g->token_n);
                g->delimiter=g->token_n=0;g->oversized=false;
                g->arrays=c=='['?2u:1u;
                g->braces=c=='{';g->quoted=c=='"';g->escape=false;
                if(c=='{')xbegin_object(g);
                return;
            }
        }
        if(c=='<'  && g->delimiter!='<'){
            /* A tag hidden inside an ordinary bracket is still a tag. */
            mbedtls_platform_zeroize(g->token,g->token_n);
            g->delimiter='<';g->token_n=0;g->oversized=false;
            return;
        }
        if((g->delimiter=='<' && c=='>') || (g->delimiter=='[' && c==']') ||
            (g->delimiter==256 && c==257)){
            xtag_done(s);return;
        }
        if(!g->token_n && ((c==' ' && g->delimiter=='<') || (c>='0' && c<='9')) && g->delimiter!=256){
            char open=(char)g->delimiter;g->delimiter=0;xemit(s,&open,1);
        }else if(c=='<' && g->delimiter=='<'){
            mbedtls_platform_zeroize(g->token,g->token_n);
            g->token_n=0;g->oversized=false;return;
        }else{
            if(n+g->token_n>=sizeof g->token)g->oversized=true;
            else if(!g->oversized){
                memcpy(g->token+g->token_n,p,n);g->token_n+=n;g->token[g->token_n]=0;
            }
            return;
        }
    }
    if(g->star){
        g->star=false;if(c=='*')return;
        xemit(s,"*",1);
    }
    if(g->heading){
        if(c=='#')return;
        g->heading=false;if(c==' ')return;
    }
    if(c=='<' || c=='[' || c==256){g->delimiter=c;return;}
    if(c=='{'){g->braces=1;g->quoted=g->escape=false;xbegin_object(g);return;}
    if(xhidden(g))return;
    if(c=='*'){g->star=true;return;}
    if(c=='#' && (!s->bytes || s->text[s->bytes-1]=='\n')){g->heading=true;return;}
    if(c==96 || c=='\r' || c==127)return;
    if(c=='\t'){xemit(s," ",1);return;}
    if(n==1 && c<32 && c!='\n')return;
    if(n==4){
        unsigned cp=ink_scalar((const uint8_t *)p);
        if(!(cp>=0x20000u && cp<=0x323afu) && ink_symbol(cp)<0)return;
    }
    if(n==3 && (!memcmp(p,"\xef\xb8\x8f",3)||!memcmp(p,"\xef\xbb\xbf",3)||
       (c==0xe2 && (uint8_t)p[1]==0x80 &&
        (((uint8_t)p[2]>=0x8b && (uint8_t)p[2]<=0x8f) || ((uint8_t)p[2]>=0xaa && (uint8_t)p[2]<=0xae))) ||
       (c==0xe2 && (uint8_t)p[1]==0x81 && (uint8_t)p[2]>=0xa6 && (uint8_t)p[2]<=0xa9)))return;
    xemit(s,p,n);
}
/* Complete literal chunks use one copy. A split code point or markup
 * delimiter falls through to the byte-at-a-time state machine. */
static bool xliteral(const uint8_t *p,unsigned len)
{
    while(len){
        unsigned c=p[0];
        if(c<128){
            if((c<32 && c!=10) || c==127 || c=='<' || c=='[' || c=='{' || c=='*' ||
               c==96 || c=='#')return false;
            ++p;--len;continue;
        }
        if(c<194 || c>=240 || len<2 || (p[1]&192)!=128)return false;
        if(c<224){p+=2;len-=2;continue;}
        if(len<3 || (p[2]&192)!=128 || (c==224 && p[1]<160) || (c==237 && p[1]>=160) ||
           c==226 || (c==227 && p[1]==128 && (p[2]==144 || p[2]==145)) ||
           (c==239 && (p[1]==184 || p[1]==187 ||
               (p[1]==188 && (p[2]==156 || p[2]==158)))))return false;
        p+=3;len-=3;
    }
    return true;
}
static void xfeed_public(xsource_t *s,const char *p,unsigned n)
{
    xmarkup_t *g=&s->gate;
    if(xboundary(g) && n<=X_STREAM_MAX-s->bytes && xliteral((const uint8_t *)p,n)){
        memcpy(s->text+s->bytes,p,n);s->bytes+=n;s->text[s->bytes]=0;return;
    }
    for(unsigned i=0;i<n;i++){
        uint8_t c=(uint8_t)p[i];
        if(g->have && (c&192)!=128)g->have=0;
        if(!g->have){
            if(c<128){xmarkup_rune(s,p+i,1);continue;}
            if(c<194 || c>244)continue;
            g->need=c<224?2:c<240?3:4;
        }
        g->utf[g->have++]=c;
        if(g->have==g->need){
            uint8_t a=g->utf[0],b=g->utf[1];
            if(!((a==224 && b<160)||(a==237 && b>=160)||(a==240 && b<144)||(a==244 && b>=144)))
                xmarkup_rune(s,(const char *)g->utf,g->need);
            g->have=0;
        }
    }
}
