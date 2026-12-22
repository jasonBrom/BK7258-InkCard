#pragma once
#include <stdbool.h>
#include <stdint.h>
/* The caller has already validated UTF-8 and never passes an empty
 * lookahead. Return only a BMP scalar or a sentinel for non-BMP. */
static inline unsigned ink_token(const uint8_t *p)
{
    if(*p<128)return *p;
    if(*p<224)return ((*p&31u)<<6)|(p[1]&63);
    if(*p<240)return ((*p&15u)<<12)|((p[1]&63u)<<6)|(p[2]&63u);
    return 0x10000;
}
/* Only call on a complete, validated code point. Monochrome cells do
 * not implement emoji shaping or separate glyphs for variation selectors. */
static inline unsigned ink_scalar(const uint8_t *p)
{
    return *p<240?ink_token(p):((*p&7u)<<18)|((p[1]&63u)<<12)|((p[2]&63u)<<6)|(p[3]&63u);
}
/* Only compose Unicode canonical pairs when the result actually exists
 * in the built-in font. No fallback rewriting of unsupported marks. */
unsigned ink_combine(unsigned base,unsigned accent);
static inline unsigned ink_emit_bmp(uint8_t *p,unsigned u)
{
    if(u<0x800u){p[0]=(uint8_t)(192u|(u>>6));p[1]=(uint8_t)(128u|(u&63));return 2;}
    p[0]=(uint8_t)(224u|(u>>12));p[1]=(uint8_t)(128u|((u>>6)&63));p[2]=(uint8_t)(128u|(u&63));
    return 3;
}
/* The source cell is UTF-8, the end pointer need not be terminated.
 * If a mark is consumed, the returned value is an existing BMP cell. */
static inline unsigned ink_join_marks(const uint8_t *p,const uint8_t *end,unsigned *n)
{
    unsigned joined=0;
    while((unsigned)(end-p)>=*n+2u && (p[*n]==0xcc || p[*n]==0xcd)){
        unsigned next=ink_combine(joined?joined:ink_scalar(p),ink_scalar(p+*n));
        if(!next)break;
        joined=next;*n+=2u;
    }
    return joined;
}
static inline bool ink_separator(unsigned u)
{
    return u==0xa0u || u==0x1680u || (u>=0x2000u && u<=0x200au) ||
           u==0x202fu || u==0x205fu || u==0x3000u;
}
static inline bool ink_break(unsigned u)
{
    return u==0x2028u || u==0x2029u;
}
static inline bool ink_ignorable(unsigned u)
{
    return (u>=0xfe00u && u<=0xfe0fu) || u==0xadu || u==0xfeffu ||
           (u>=0x200bu && u<=0x200fu) || (u>=0x202au && u<=0x202eu) ||
           (u>=0x2060u && u<=0x206fu) ||
           (u>=0xe0100u && u<=0xe01efu) || (u>=0x1f3fbu && u<=0x1f3ffu);
}
static inline bool ink_word(unsigned c)
{
    return (c>='A'&&c<='Z') || (c>='a'&&c<='z') || (c>='0'&&c<='9') || c=='_' ||
           (c>=0xc0 && c<=0x24f && c!=0xd7 && c!=0xf7) || (c>=0x1e00 && c<=0x1eff);
}
static inline bool ink_opening(unsigned c)
{
    switch(c){
    case '(':case '[':case '{':case 0xff08:case 0x3010:case 0x3008:
    case 0x300a:case 0x300c:case 0x300e:case 0x2018:case 0x201c:
    case 0xff3b:case 0xff5b:case 0x3014:return true;
    default:return false;
    }
}
static inline bool ink_closing(unsigned c)
{
    switch(c){
    case ')':case ']':case '}':case ',':case '.':case ':':case ';':
    case '!':case '?':case '%':case 0xff09:case 0x3011:case 0x3009:
    case 0x300b:case 0x300d:case 0x300f:case 0x2019:case 0x201d:
    case 0xff3d:case 0xff5d:case 0x3015:case 0x3001:case 0x3002:
    case 0xff0c:case 0xff01:case 0xff1f:case 0xff1b:case 0xff1a:
    case 0xff05:case 0x2026:case 0xb0:case 0x2103:return true;
    default:return false;
    }
}
/* Move a small suffix to the next line to avoid leading punctuation,
 * trailing openers and broken short words. Explicit newlines win. Text
 * is neither deleted nor duplicated. Never backtrack across a tab. */
static inline unsigned ink_wrap_suffix(const uint8_t *line,unsigned n,
                                       const uint8_t *look,unsigned *cols)
{
    unsigned i=n,right=ink_token(look),advance=0,fallback=0,fallback_cols=0;
    bool have_fallback=false;
    while(i && advance<=8){
        unsigned start=i-1;
        while(start && (line[start]&0xc0)==0x80)--start;
        unsigned left=ink_token(line+start);
        if(!ink_opening(left) && !ink_closing(right)){
            if(!ink_word(left) || !ink_word(right)){*cols=advance;return n-i;}
            if(!have_fallback){have_fallback=true;fallback=n-i;fallback_cols=advance;}
        }
        if(!start || left=='\t'||left==' ')break;
        advance+=left<128?1:2;
        i=start;right=left;
    }
    *cols=fallback_cols;
    return fallback;
}
