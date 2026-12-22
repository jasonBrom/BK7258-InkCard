#include "tag.h"
#include "ink_wrap.h"
#include <string.h>
/* The gate contains only the public UID, static lock bytes, capability
 * container and mode guards from PCB1 bring-up. Never write these bytes. */
static bool gate(uint8_t g[21])
{
    return tag_read_bytes(0,g,16) && tag_read_bytes(0x390,g+16,4) &&
        tag_read_bytes(0x3bf,g+20,1);
}
static bool writable(const uint8_t *g)
{
    static const uint8_t expected[]={0,0,0xe1,0x10,0x6d,0};
    return !memcmp(g+10,expected,sizeof expected) && !(g[16]&1) &&
        (g[16]^g[17]^g[18]^g[19])==255 && !g[20];
}
/* Check only static lock bytes, CC and the same mode guards used for
 * writing. Do not read UID, user pages, secrets or the tag content. */
uint32_t tag_header_check(void)
{
    uint8_t g[21]={0};
    uint32_t epoch=nfc_field_epoch(),flags=0;
    if(tag_read_bytes(10,g+10,6)){
        flags|=1;
        if(g[12]==0xe1 && (g[13]&240u)==16 && g[14]==0x6d && !(g[15]&240u))flags|=2;
    }
    if(tag_read_bytes(0x390,g+16,4))flags|=4;
    if(tag_read_bytes(0x3bf,g+20,1))flags|=8;
    if(flags==15 && writable(g) && epoch==nfc_field_epoch())flags|=16;
    return flags;
}
static bool text_ok(const uint8_t *p,unsigned n,bool multiline)
{
    unsigned i=0;
    while(i<n){
        unsigned c=p[i++];
        if(c<128){
            if((c<32 && !(multiline&&(c=='\r'||c=='\n'||c=='\t'))) || c==127)return false;
            continue;
        }
        if(c<194||c>244)return false;
        unsigned rest=c<224?1:c<240?2:3;
        if(n-i<rest)return false;
        uint8_t b=p[i];
        if((c==224&&b<160)||(c==237&&b>=160)||(c==240&&b<144)||(c==244&&b>=144))return false;
        if(c==194 && b<160)return false;
        if(c==226 && (b==128 || b==129) && ((b==128 && p[i+1]>=139 && p[i+1]<=143) ||
           (b==128 && p[i+1]>=170 && p[i+1]<=174) || (b==129 && p[i+1]>=166 && p[i+1]<=169)))return false;
        if(!multiline){
            /* Match phone exports. A line break or invisible format mark
             * must not change how an on-device write is reviewed. */
            if(rest==3)return false;
            unsigned cp=rest==1?((c&31u)<<6)|(b&63u):
                ((c&15u)<<12)|((b&63u)<<6)|(p[i+1]&63u);
            if(cp==0xadu || (cp>=0x600 && cp<=0x605) || cp==0x61c || cp==0x6dd ||
               cp==0x70f || cp==0x890 || cp==0x891 || cp==0x8e2 || cp==0x180e ||
               (cp>=0x2028 && cp<=0x202e) || (cp>=0x2060 && cp<=0x206f) ||
               cp==0xfeff || (cp>=0xfff9 && cp<=0xfffb))return false;
        }
        while(rest--)if((p[i++]&192)!=128)return false;
    }
    return n!=0;
}
static bool url_ok(const char *s)
{
    if(strncmp(s,"https://",8))return false;
    const char *host=s+8;
    size_t n=strcspn(host,"/?#");
    if(!n || host[0]=='.' || host[n-1]=='.' || host[0]=='-' || host[n-1]=='-')return false;
    if(strspn(host,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-.")!=n)return false;
    for(size_t i=1;i<n;i++)
        if((host[i]=='.' && (host[i-1]=='.' || host[i-1]=='-')) ||
           (host[i]=='-' && host[i-1]=='.'))return false;
    for(const char *p=host;*p;p++)if((uint8_t)*p<=32 || (uint8_t)*p>=127 || *p=='\\')return false;
    return true;
}
bool tag_encode(uint8_t out[TAG_WRITE_MAX],unsigned kind,const char *s)
{
    if(!out || !s)return false;
    size_t n=strlen(s);
    if(n>TAG_URL_MAX)return false;
    memset(out,0,TAG_WRITE_MAX);
    out[0]=3;out[2]=0xd1;out[3]=1;
    if(kind==TAG_BLANK){out[2]=0xfe;out[3]=0;return !n;}
    if(!text_ok((const uint8_t *)s,(unsigned)n,false))return false;
    if(kind==TAG_TEXT){
        if(n>TAG_TEXT_MAX)return false;
        out[5]='T';out[6]=2;out[7]='z';out[8]='h';
        out[4]=(uint8_t)(n+3);memcpy(out+9,s,n);
    }else if(kind==TAG_URI){
        bool link=!strcmp(s,TAG_CONNECT);
        if(!link && !url_ok(s))return false;
        out[5]='U';out[6]=link?0:4;
        size_t drop=link?0:8;
        out[4]=(uint8_t)(n+1-drop);memcpy(out+7,s+drop,n-drop);
    }else return false;
    out[1]=(uint8_t)(4+out[4]);
    if(out[1]+2u<TAG_WRITE_MAX)out[2+out[1]]=0xfe;
    return true;
}
static unsigned code16(const uint8_t *p,bool le)
{
    return le?p[1]*256u+p[0]:p[0]*256u+p[1];
}
/* NFC Forum Text RTD 1.0. With no BOM the UTF-16 default is big endian.
 * Read-only display, even if the original fits in the short write area. */
static bool utf16_text(char *dst,unsigned size,const uint8_t *p,unsigned n)
{
    if(!n || (n&1u))return false;
    unsigned h=code16(p,false);
    bool le=h==0xfffe;
    unsigned used=0;
    for(unsigned i=(le || h==0xfeff)?2u:0u;i<n;i+=2){
        unsigned u=code16(p+i,le);
        if(u>=0xd800 && u<=0xdbff){
            if(n-i<4)return false;
            i+=2;
            unsigned v=code16(p+i,le);
            if(v<0xdc00 || v>0xdfff)return false;
            u=0x10000u+(u-0xd800u)*1024u+v-0xdc00u;
        }else if(u>=0xdc00 && u<=0xdfff)return false;
        unsigned k=u<128?1:u<2048?2:u<65536?3:4;
        if(used+k>=size)return false;
        unsigned end=used+k;
        for(unsigned j=k-1;j>0;j--){
            dst[used+j]=(char)(128u|(u&63u));u>>=6;
        }
        dst[used]=(char)(k==1?u:k==2?192u|u:k==3?224u|u:240u|u);
        used=end;
    }
    dst[used]=0;
    return text_ok((const uint8_t *)dst,used,true);
}
/* Strict NDEF message boundaries. Display only complete, unchunked
 * well-known Text and URI records. Skip an optional ID without retaining
 * it or ever treating it as an action. Unknown layouts stay read-only. */
static unsigned public_value(char *dst,unsigned cap,uint8_t type,const uint8_t *p,unsigned n,bool *simple)
{
    if(!cap || !n)return TAG_UNKNOWN;
    unsigned prefix=0,k=1,flag=p[0];
    if(type=='T'){
        unsigned lang=flag&63u;
        if((flag&64u) || lang>n-1)return TAG_UNKNOWN;
        for(unsigned j=0;j<lang;j++){
            unsigned c=p[k+j];
            if(!(c=='-' || (c>='A' && c<='Z') || (c>='a' && c<='z') || (c>='0' && c<='9')))return TAG_UNKNOWN;
        }
        k+=lang;
        if(flag&128u){
            *simple=false;
            return utf16_text(dst,cap,p+k,n-k)?TAG_TEXT:TAG_UNKNOWN;
        }
        if(n-k>=3 && !memcmp(p+k,"\xef\xbb\xbf",3))k+=3;
    }else if(type=='U' && flag<=4){
        static const char *const uri[]={"","http://www.","https://www.","http://","https://"};
        prefix=(unsigned)strlen(uri[flag]);
        if(prefix>=cap)return TAG_UNKNOWN;
        memcpy(dst,uri[flag],prefix);
    }else return TAG_UNKNOWN;
    if(!text_ok(p+k,n-k,true) || n-k+prefix>=cap)return TAG_UNKNOWN;
    memcpy(dst+prefix,p+k,n-k);dst[prefix+n-k]=0;
    return type=='T'?TAG_TEXT:TAG_URI;
}
bool tag_decode(tag_record_t *r,const uint8_t *m,unsigned n)
{
    if(!r || !m || n>TAG_READ_MAX || n<2)return false;
    r->kind=TAG_UNKNOWN;r->value[0]=0;r->writable=false;r->bytes=0;r->records=0;
    unsigned i=0;
    while(i<n && m[i]!=3){
        if(!m[i]){++i;continue;}
        if((m[i]!=1 && m[i]!=2) || n-i<5 || m[i+1]!=3)return false;
        i+=5;
    }
    if(n-i<2)return false;
    bool simple=i==0;
    unsigned len=m[i+1];i+=2;
    if(len==255){
        if(n-i<2)return false;
        len=m[i]*256u+m[i+1];i+=2;simple=false;
    }
    if(len>n-i)return false;
    unsigned end=i+len;
    r->bytes=len;
    bool terminal=end<n && m[end]==0xfe;
    if(end<n && !terminal && m[end]!=0)return false;
    simple=simple && n>=TAG_WRITE_MAX && end<TAG_WRITE_MAX && terminal;
    if(simple)for(unsigned j=end+1;j<TAG_WRITE_MAX;j++)if(m[j])simple=false;
    if(!len){
        r->kind=TAG_BLANK;r->writable=simple && writable(r->guard);return true;
    }
    unsigned used=0,count=0;
    while(i<end){
        if(end-i<4 || count>=TAG_RECORDS)goto unknown;
        uint8_t flags=m[i++];
        bool short_record=(flags&16u)!=0,id=(flags&8u)!=0;
        bool last=(flags&64u)!=0;
        if((flags&39u)!=1u || !!(flags&128u)!=(count==0) || m[i++]!=1u)goto unknown;
        unsigned payload=m[i++];
        if(!short_record){
            if(end-i<3 || payload || m[i])goto unknown;
            payload=m[i+1]*256u+m[i+2];i+=3;
        }
        if(id && i==end)goto unknown;
        unsigned id_bytes=id?m[i++]:0;
        if(i==end)goto unknown;
        uint8_t type=m[i++];
        if(id_bytes>end-i)goto unknown;
        i+=id_bytes;
        if(!payload || payload>end-i || last!=(i+payload==end))goto unknown;
        simple=simple && short_record && !id && !count && last;
        char *dst=r->value+used;
        unsigned kind=public_value(dst,sizeof r->value-used,type,m+i,payload,&simple);
        if(kind==TAG_UNKNOWN)goto unknown;
        r->item[count].offset=(uint16_t)used;
        r->item[count].kind=(uint8_t)kind;
        r->item[count].pages=(uint8_t)tag_text_pages(dst);
        ++count;used+=(unsigned)strlen(dst)+1u;i+=payload;
    }
    if(!count)goto unknown;
    r->records=count;
    r->kind=count==1?r->item[0].kind:TAG_BUNDLE;
    r->writable=simple && writable(r->guard);
    return true;
unknown:
    memset(r->value,0,sizeof r->value);
    return false;
}

unsigned tag_pages(const tag_record_t *r)
{
    unsigned total=0;
    for(unsigned j=0;j<r->records && j<TAG_RECORDS;j++)total+=r->item[j].pages;
    return total?total:1u;
}
unsigned tag_item_at(const tag_record_t *r,unsigned *page)
{
    for(unsigned j=0;j<r->records && j<TAG_RECORDS;j++){
        if(*page<r->item[j].pages)return j;
        *page-=r->item[j].pages;
    }
    *page=0;return 0;
}
/* Additional I2C reads are bounded by both CC and the first declared
 * message. Include the following terminator if present. A short message
 * needs only the ordinary static snapshot, including any TLV prefix. */
static unsigned tag_extent(const uint8_t *p,unsigned have)
{
    unsigned i=0,more=have+16u<TAG_READ_MAX?have+16u:TAG_READ_MAX;
    while(i<have && p[i]!=3u){
        if(!p[i]){i++;continue;}
        if(p[i]!=1u && p[i]!=2u)return have;
        if(have-i<5)return more;
        if(p[i+1]!=3u)return have;
        i+=5;
    }
    if(have-i<2)return more;
    unsigned n=p[i+1];i+=2;
    if(n==255u){
        if(have-i<2)return more;
        n=p[i]*256u+p[i+1];i+=2;
    }
    if(n>TAG_READ_MAX-i)return have;
    return i+n+(i+n<TAG_READ_MAX);
}
static bool snapshot(uint8_t *g,uint8_t *d)
{
    if(!gate(g))return false;
    for(unsigned i=0;i<TAG_WRITE_MAX;i+=16)
        if(!tag_read_bytes(16+i,d+i,16))return false;
    return true;
}
bool tag_read(tag_record_t *r)
{
    if(!r)return false;
    memset(r,0,sizeof *r);
    uint32_t epoch=nfc_field_epoch();
    uint8_t data[TAG_READ_MAX];
    if(!snapshot(r->guard,data))return false;
    if(r->guard[12]!=0xe1 || (r->guard[13]&240u)!=16 || r->guard[14]!=0x6d || (r->guard[15]&240u))return false;
    unsigned size=TAG_WRITE_MAX;
    while(size<TAG_READ_MAX){
        unsigned goal=tag_extent(data,size);
        if(goal<=size)break;
        while(size<goal){
            unsigned left=goal-size,length=left<16?left:16;
            if(epoch!=nfc_field_epoch() || !tag_read_bytes(16+size,data+size,length))return false;
            size+=length;
        }
    }
    if(size>TAG_WRITE_MAX){
        uint8_t check[16];
        if(!tag_read_bytes(16,check,sizeof check) || memcmp(check,data,sizeof check))return false;
    }
    if(epoch!=nfc_field_epoch())return false;
    /* Bind the approval to the epoch which guarded the actual read,
     * even if another edge occurs before the caller regains control. */
    r->epoch=epoch;r->online=true;
    memcpy(r->raw,data,sizeof r->raw);
    (void)tag_decode(r,data,size);
    return true;
}
static bool same_snapshot(const uint8_t *g,const uint8_t *d,uint32_t epoch)
{
    uint8_t check[21],raw[TAG_WRITE_MAX];
    return epoch==nfc_field_epoch() && snapshot(check,raw) && epoch==nfc_field_epoch() &&
        !memcmp(g,check,sizeof check) && !memcmp(d,raw,sizeof raw);
}
static const uint8_t blank[4]={3,0,0xfe,0};
static bool write_changes(const uint8_t *g,uint8_t *now,const uint8_t *after,uint32_t epoch)
{
    /* Stage a valid empty record, change individual four-byte pages, then
     * publish the final length. Never let readers see a half-written URI. */
    if(memcmp(now,blank,4)){
        if(epoch!=nfc_field_epoch() || !tag_write_page(16,blank,epoch))return false;
        memcpy(now,blank,4);
    }
    for(unsigned i=4;i<TAG_WRITE_MAX;i+=4)if(memcmp(now+i,after+i,4)){
        if(epoch!=nfc_field_epoch() || !tag_write_page(16+i,after+i,epoch))return false;
        memcpy(now+i,after+i,4);
    }
    if(!same_snapshot(g,now,epoch))return false;
    if(memcmp(after,blank,4) && !tag_write_page(16,after,epoch))return false;
    return same_snapshot(g,after,epoch) && same_snapshot(g,after,epoch);
}
unsigned tag_commit(const tag_record_t *r,const uint8_t after[TAG_WRITE_MAX])
{
    if(!r || !after || !r->online || !r->writable || !writable(r->guard))return TAG_LOCKED;
    tag_record_t staged={0};memcpy(staged.guard,r->guard,sizeof staged.guard);
    if(!tag_decode(&staged,after,TAG_WRITE_MAX) || !staged.writable)return TAG_LOCKED;
    uint8_t canonical[TAG_WRITE_MAX];
    if(!tag_encode(canonical,staged.kind,staged.value) || memcmp(canonical,after,sizeof canonical))return TAG_LOCKED;
    uint32_t epoch=r->epoch;
    if(!same_snapshot(r->guard,r->raw,epoch) || !same_snapshot(r->guard,r->raw,epoch))return TAG_CHANGED;
    if(!memcmp(r->raw,after,TAG_WRITE_MAX))return TAG_SAME;
    uint8_t raw[TAG_WRITE_MAX],g[21];
    memcpy(raw,r->raw,sizeof raw);
    if(write_changes(r->guard,raw,after,epoch))return TAG_OK;
    /* One bounded recovery attempt only when every observed page is ours.
     * Do not compete with a phone or overwrite any third-party changes. */
    if(epoch!=nfc_field_epoch() || !snapshot(g,raw) || memcmp(g,r->guard,sizeof g) ||
        epoch!=nfc_field_epoch())return TAG_UNCERTAIN;
    if(!memcmp(raw,after,sizeof raw) && same_snapshot(g,raw,epoch))return TAG_OK;
    for(unsigned i=0;i<TAG_WRITE_MAX;i+=4)
        if(memcmp(raw+i,r->raw+i,4) && memcmp(raw+i,after+i,4) &&
           (i || memcmp(raw,blank,4)))return TAG_UNCERTAIN;
    if(!memcmp(raw,r->raw,sizeof raw))return TAG_RESTORED;
    return write_changes(g,raw,r->raw,epoch)?TAG_RESTORED:TAG_UNCERTAIN;
}

bool tag_line(const char **text,char *dst)
{
    if(!text || !*text || !**text)return false;
    const uint8_t *p=(const uint8_t *)*text;
    unsigned bytes=0,col=0;
    while(*p){
        uint8_t c=*p;
        if(c=='\n'||c=='\r'){
            ++p;if(c=='\r' && *p=='\n')++p;
            break;
        }
        unsigned n=c<128?1:c<224?2:c<240?3:4;
        for(unsigned i=1;i<n;i++)if((p[i]&192)!=128){n=1;break;}
        unsigned joined=0;
        if((c<128 || n>1) && (p[n]==0xcc || p[n]==0xcd))
            joined=ink_join_marks(p,p+strlen((const char*)p),&n);
        unsigned w=c<128 && !joined?1:2;
        if(col+w>34)break;
        if(joined){
            uint8_t glyph[3];unsigned count=ink_emit_bmp(glyph,joined);
            if(dst)memcpy(dst+bytes,glyph,count);
            p+=n;bytes+=count;col+=w;continue;
        }
        if(dst){
            memcpy(dst+bytes,p,n);
            if(c=='\t')dst[bytes]=' ';
        }
        p+=n;bytes+=n;col+=w;
    }
    if(dst)dst[bytes]=0;
    *text=(const char *)p;return true;
}
unsigned tag_text_pages(const char *p)
{
    unsigned rows=0;
    while(tag_line(&p,NULL))rows++;
    return rows?(rows+TAG_LINES-1)/TAG_LINES:1;
}
