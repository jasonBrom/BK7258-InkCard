/* A native UI weight for titles, compact labels and numeric telemetry.
 * Large print has a separate strike. Rare words retain the full repertoire. */
#include "mi_titles.inc"
#include "field_symbols.inc"
#include "symbol_map.h"
static bool reading_body;
static const uint8_t *pictogram(unsigned cp)
{
    int id=ink_symbol(cp);
    return id>=0?symbols[id]:NULL;
}
static void figure(int x,int y,unsigned glyph,unsigned w,unsigned h,bool black)
{
    const uint8_t *p=figure_runs+figure_pos[glyph];
    const uint8_t *end=figure_runs+figure_pos[glyph+1];
    unsigned y0=0;
    while(p<end){
        unsigned tag=*p++;
        unsigned y1=y0+(tag>>2)+1;
        int top=(int)ink_ceil(y0,h,112),bottom=(int)ink_ceil(y1,h,112);
        for(unsigned n=tag&3;n;n--){
            int l=(int)ink_ceil(*p++,w,72),r=(int)ink_ceil(*p++,w,72);
            badge_rect(fb,x+l,y+top,r-l,bottom-top,black);
        }
        y0=y1;
    }
}
static void latin_ink(int x,int y,const ink_latin_t *face,unsigned i,unsigned sh,int size,bool black)
{
    uint8_t tile[132]; /* largest face 22 x 44 */
    ink_unpack_latin(tile,face,i,sh);
    ink(x,y,tile,(int)sh/2,(int)sh,size/2,size,black);
}
static const uint8_t *headline(unsigned c,int size)
{
    if(size<=32 || size>64 || c>65535)return NULL;
    unsigned key=((unsigned)size<<16)|c;
    unsigned a=0,b=COUNT(title_keys);
    while(a<b){
        unsigned m=(a+b)/2;
        if(title_keys[m]<key)a=m+1;else b=m;
    }
    return a<COUNT(title_keys) && title_keys[a]==key?title_bits+title_offset[a]:NULL;
}
static const uint8_t *large_prose(unsigned c,unsigned size)
{
    unsigned a=0,b=COUNT(prose_chars);
    while(a<b){
        unsigned m=(a+b)/2;
        if(prose_chars[m]<c)a=m+1;else b=m;
    }
    if(a>=COUNT(prose_chars) || prose_chars[a]!=c)return NULL;
    return size==36?face_tile(PROSE36_BASE+a,36):face_tile(PROSE_BASE+a,32);
}
static bool native_letter(int x,int y,unsigned c,int size,bool black)
{
    const uint8_t *p=NULL;
    int w=size,h=size;
    if(!reading_body && size>32 && (p=headline(c,size))!=NULL){
        if(c<128)w/=2;
        ink(x,y,p,w,h,w,h,black);return true;
    }
    if(reading_body && size>=28 && c>=128){
        int native=size>32?36:32;
        p=large_prose(c,(unsigned)native);
        if(p){ink(x,y,p,native,native,w,h,black);return true;}
    }
    if(c>=32 && c<127){
        unsigned i=c-32;
        const ink_latin_t *face;
        switch(size){
        case 16:face=&latin16;break;
        case 20:face=&latin20;break;
        case 22:face=&latin22;break;
        case 28:face=&latin28;break;
        case 24:face=&latin24;break;
        case 26:face=&latin26;break;
        case 30:face=&latin30;break;
        case 32:face=&latin32;break;
        case 34:face=&latin34;break;
        case 36:face=&latin36;break;
        default:
            if(reading_body){
                if(size<28)latin_ink(x,y,&latin24,i,24,size,black);
                else latin_ink(x,y,&latin32,i,32,size,black);
                return true;
            }
            if(size<=32)return false;
            if(size==44 && strchr("0123456789.-+/%",c)){
                const char *digits="0123456789.-+/%";
                latin_ink(x,y,&latin44,(unsigned)(strchr(digits,c)-digits),44,size,black);
            }else if(size>40 && c>='0' && c<='9')figure(x,y,c-'0',size/2,size,black);
            else{
                const char *chars="0123456789.-+/%",*q=strchr(chars,c);
                if(q)latin_ink(x,y,&latin40,(unsigned)(q-chars),40,size,black);
                else latin_ink(x,y,&latin32,i,32,size,black);
            }
            return true;
        }
        latin_ink(x,y,face,i,(unsigned)size,size,black);
        return true;
    }else if(c>=128 && !reading_body && (size==20 || size==22 || size==24 || size==28 || size>=32)){
        unsigned a=0,b=COUNT(label_chars);
        while(a<b){
            unsigned m=(a+b)/2u;
            if(c>label_chars[m])a=m+1;else b=m;
        }
        if(a==COUNT(label_chars) || c!=label_chars[a])return false;
        if(size>=32){
            ink(x,y,face_tile(a,32),32,32,w,h,black);return true;
        }
        p=face_tile(a+(size==24?INK_GLYPH_COUNT:0u),(unsigned)size);
    }else return false;
    ink(x,y,p,w,h,w,h,black);
    return true;
}
static void letter(int x,int y,unsigned c,int size,bool black)
{
    if(!c || c==' ' || ink_separator(c) || ink_break(c) || size<2)return;
    if(native_letter(x,y,c,size,black))return;
    unsigned id=index_for(c);
    const uint8_t *bits=NULL;
    if(c>=128 && id=='?'-32)
        bits=reading_body && c>=0x20000?book_extra_tile(c):pictogram(c);
    if(!bits)bits=face_tile(id,24);
    if(c>=128){
        ink(x,y,bits,24,24,size,size,black);
        return;
    }
    unsigned used=0;
    for(int k=0;k<72;k+=3)used|=((unsigned)bits[k]<<16)|((unsigned)bits[k+1]<<8)|bits[k+2];
    if(!used)return;
    unsigned first=0,last=23;
    while(!(used&(0x800000u>>first)))++first;
    while(!(used&(0x800000u>>last)))--last;
    int sw=(int)(last-first+1),cell=size/2, w=(sw*size+12)/24;
    if(w>=cell)w=cell-1;
    if(w<1)w=1;
    x+=(cell-w)/2;
    /* Preserve thin stems when reducing 14 or 15 source columns. */
    /* Reuse scaled Latin strokes across all rows, including wide
     * uppercase lettering. Chunking keeps the stack bounded. */
    for(int left=0;left<w;left+=32){
        uint32_t masks[32];
        int end=w-left<32?w:left+32;
        for(int i=left;i<end;i++){
            int a=(i*sw+w/2)/w,b=((i+1)*sw+w/2)/w;
            if(a>=sw)a=sw-1;
            if(b<=a)b=a+1;
            masks[i-left]=((1u<<(b-a))-1u)<<(24-first-b);
        }
        for(int j=0;j<size;j++){
            unsigned row=0;
            int a=j*24/size,b=(j+1)*24/size;
            if(b<=a)b=a+1;
            for(int k=a;k<b;k++){
                const uint8_t *p=bits+3*k;
                row|=((unsigned)p[0]<<16)|((unsigned)p[1]<<8)|p[2];
            }
            for(int i=left;i<end;i++)if(row&masks[i-left])badge_pixel(fb,x+i,y+j,black);
        }
    }
}
#ifdef INK_LAYOUT_TEST
void ink_bounds(int x,int y,int w,int h,const char *text);
#define CHECK_BOUNDS(x,y,w,h,str) ink_bounds(x,y,w,h,str)
#else
#define CHECK_BOUNDS(x,y,w,h,str) ((void)0)
#endif
static void text_box(int x,int y,const char *str,int size,int align,bool black,int space)
{
    if(!str || !*str || space<1)return;
    /* Fit to a real strike, including 22px. Do not drop ideograph
     * strokes by thinning a 24px tile to an arbitrary 18 or 19px. */
    if(size<20)size=20;
    if(!reading_body && size>20 && size<32)size=size>=28?28:size>=24?24:22;
    if(!reading_body && size>32 && size<40)size=size>=36?36:32;
    int w=width(str,size);
    while(w>space && size>20){
        size=size>40?40:size>36?36:size>32?32:size==32?28:size==28?24:size>22?22:20;
        w=width(str,size);
    }
    bool cut=w>space;
#ifdef INK_TYPE_REPORT
    fprintf(stderr,"type\t%d\t%d\t%d\t%d\t%d\t%d\t%s\n",size,cut,x,y,w,space,str);
#endif
    if(cut)w=space;
    if(align==1)x-=w/2;
    if(align==2)x-=w;
    CHECK_BOUNDS(x,y-size/2,w,size,str);
    int edge=x+w;
    while(*str){
        unsigned c=rune(&str);
        if(ink_ignorable(c))continue;
        int step=text_advance(c,size);
        if(cut && x+step+size>edge){
            if(x+size<=edge)letter(x,y-size/2,0x2026,size,black);
            else if(x+size/2<=edge)letter(x,y-size/2,'.',size,black);
            break;
        }
        if(x+step>edge)break;
        letter(x-(c==0xb0 || c==0x2082?size/4:0),y-size/2,c,size,black);
        x+=step;
    }
}
static void put(int x,int y,const char *str,int size,int align,bool black)
{
    int w=align==2?x-20:align?2*(x<240?x:480-x):460-x;
    if(align==1 && x==240)w=424;
    text_box(x,y,str,size,align,black,w);
}
static void pair_text(int x,int end,int y,const char *a,int sa,const char *b,int sb,bool black)
{
    int span=end-x-14;
    if(span<2)return;
    int wa=width(a,sa),wb=width(b,sb);
    if(wa+wb>span){
        int max_left=span-(wb<span*2/5?wb:span*2/5);
        if(wa>max_left)wa=max_left;
        if(wb>span-wa)wb=span-wa;
    }
    text_box(x,y,a,sa,0,black,wa);
    text_box(end,y,b,sb,2,black,wb);
}
