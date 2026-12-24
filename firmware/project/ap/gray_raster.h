#pragma once
/* Four-level stills. The high plane is also the normal UI canvas. Only
 * the active picture occupies two planes during layout. All temporary
 * storage is in one short-lived PSRAM allocation on the rendering task. */
#include "photo_raster.h"
#include "jacket_tone.h"
enum { GRAY_WIDTH=480, GRAY_HEIGHT=800, GRAY_PITCH=60 };
typedef struct {
    uint8_t low[GRAY_HEIGHT*GRAY_PITCH]; /* first member, returned to caller */
    int16_t err[2][GRAY_WIDTH+2];
    uint8_t light[3][GRAY_WIDTH],raw[GRAY_WIDTH];
    unsigned left,top,w,h;
    bool painted;
} gray_job_t;

static inline unsigned gray_gap(unsigned a,unsigned b){return a>b?a-b:b-a;}
/* Pixel coverage at a diagonal step. The far sides must agree with
 * the centre. Avoid rounding the tip of a rectangle, isolated pixels,
 * horizontal/vertical stems or either side of a thin parallel line. */
static inline unsigned gray_edge(const uint8_t *u,const uint8_t *m,const uint8_t *d)
{
    unsigned c=*m;
    int dx=gray_gap(m[-1],c)>gray_gap(m[1],c)?-1:1;
    unsigned a=m[dx];
    if(gray_gap(c,a)<96 || gray_gap(c,m[-dx])>38)return c;
    const uint8_t *front=u,*back=d;
    if(gray_gap(*d,c)>gray_gap(*u,c)){front=d;back=u;}
    unsigned b=*front;
    if(gray_gap(c,b)<96 || gray_gap(c,*back)>38 || (a<c)!=(b<c))return c;
    if(gray_gap(front[-dx],c)>64 && gray_gap(back[dx],c)>64)return c;
    return (6*c+a+b+4)>>3;
}
static inline unsigned gray_step(unsigned v){return (v+42)/85;}
/* Smooth mode diffuses only the residual inside ONE of the three
 * adjacent-level intervals. Exact levels are fixed points. Never move
 * error from a line into its blank margin. Mirror the taps on odd rows. */
static inline unsigned gray_mix(unsigned v,int16_t *at,int16_t *below,int dir,uint32_t *random)
{
    unsigned k=v/85,r=v-k*85;
    if(!r)return k;
    return k+!ink_diffuse((int)r*3,at,below,dir,random);
}
/* Pixel-centred bilinear coordinates in Q8, clamped at both ends. */
static inline unsigned gray_coord(unsigned i,unsigned src,unsigned dst)
{
    unsigned t=((2*i+1)*src*128u+dst/2)/dst;
    return t<128?0:photo_min(t-128,(src-1)*256u);
}
static inline unsigned gray_sample(const photo_source_t *p,const jacket_source_t *b,
                                   unsigned x,unsigned y)
{
    return b?jacket_light(b,x,y):photo_luma(*p,x,y);
}
static inline void gray_read(uint8_t *out,const photo_source_t *p,const jacket_source_t *book,
                            unsigned w,unsigned h,unsigned y)
{
    /* Decoder cache is low nibble first, continuous across odd-width
     * rows. BKG4 is high nibble first. Never reinterpret one as the other. */
    if(book && w<=book->sw && h<=book->sh){jacket_sample(out,book,y);return;}
    if(!book && p->w==w && p->h==h){
        if(p->depth==8)memcpy(out,p->bits+y*w,w);
        else for(unsigned x=0;x<w;x++)out[x]=(uint8_t)photo_luma(*p,x,y);
    }else if(!book && p->w==480 && p->h==800 && ((w==432 && h==720)||(w==384 && h==640))){
        print_panel_row(out,*p,y,w==432?9:4);
    }else if(!book && p->w>=w && p->h>=h){
        for(unsigned x=0;x<w;x++)out[x]=(uint8_t)photo_area(*p,x,y,w,h);
    }else{
        unsigned sw=book?book->sw:p->w,sh=book?book->sh:p->h;
        unsigned v=gray_coord(y,sh,h),i=v>>8,j=photo_min(i+1,sh-1),b=v&255;
        for(unsigned x=0;x<w;x++){
            unsigned u=gray_coord(x,sw,w),s=u>>8,t=photo_min(s+1,sw-1),a=u&255;
            unsigned l=gray_sample(p,book,s,i)*(256-a)+gray_sample(p,book,t,i)*a;
            unsigned r=gray_sample(p,book,s,j)*(256-a)+gray_sample(p,book,t,j)*a;
            out[x]=(uint8_t)((l*(256-b)+r*b+32768)>>16);
        }
    }
}
/* Cache writers retain fractional luminance as a carry along each
 * scanline. A full 17 samples cancel that carry for a constant 8-bit
 * input (the nibble step is 17). Include codes 0/5/10/15 in the mean:
 * a 68/85 pattern can encode 74. Preserving every 85 separately would
 * push the whole patch toward 85. Stop at edges. Exact flats stay exact. */
static inline void gray_row(uint8_t *raw,uint8_t *out,const photo_source_t *p,const jacket_source_t *book,
                            unsigned w,unsigned h,unsigned y)
{
    gray_read(out,p,book,w,h,y);
    if(!book && p->depth!=4)return;
    memcpy(raw,out,w);
    for(unsigned x=0;x<w;x++){
        unsigned c=raw[x],sum=c,n=1;

        /* Borrow extra taps from the same side at the end of a run.
         * Truncating the kernel there can leave an unwanted dotted seam. */
        unsigned lo=x,hi=x;
        while(lo && x-lo<8 && gray_gap(c,raw[lo-1])<=17){sum+=raw[--lo];n++;}
        while(hi+1<w && n<17 && gray_gap(c,raw[hi+1])<=17){sum+=raw[++hi];n++;}
        while(lo && n<17 && gray_gap(c,raw[lo-1])<=17){sum+=raw[--lo];n++;}
        out[x]=(uint8_t)((sum+n/2)/n);
    }
}
static inline void gray_bit(uint8_t *bits,unsigned x,unsigned v)
{
    uint8_t mask=(uint8_t)(128u>>(x&7));
    if(v)bits[x>>3]|=mask;
    else bits[x>>3]&=(uint8_t)~mask;
}
static inline bool gray_image(gray_job_t *g,uint8_t *high,unsigned left,unsigned top,
                              unsigned w,unsigned h,const photo_source_t *p,
                              const jacket_source_t *book,bool smooth,bool negative)
{
    if(!g || !high || g->painted || !w || !h || w>GRAY_WIDTH || h>GRAY_HEIGHT ||
       left>GRAY_WIDTH-w || top>GRAY_HEIGHT-h)return false;
    if(book){
        if(!book->tone || !book->sw || !book->sh || book->sw>INK_JACKET_W ||
           book->sh>INK_JACKET_H || w!=book->w || h!=book->h)return false;
    }else if(!p || !p->bits || !p->w || !p->h || p->w>4096 || p->h>4096 ||
             p->w*p->h>4194304 || (p->depth!=4 && p->depth!=8))return false;
    g->left=left;g->top=top;g->w=w;g->h=h;
    memset(g->err,0,sizeof g->err);
    memset(g->low,255,sizeof g->low);
    gray_row(g->raw,g->light[0],p,book,w,h,0);
    for(unsigned y=0;y<h;y++){
        unsigned offset=(top+y)*GRAY_PITCH;
        const uint8_t *m=g->light[y%3],*u=y?g->light[(y+2)%3]:m;
        uint8_t *next=g->light[(y+1)%3];
        if(y+1<h)gray_row(g->raw,next,p,book,w,h,y+1);
        const uint8_t *d=y+1<h?next:m;
        int16_t *row=g->err[y&1]+1,*below=g->err[1-(y&1)]+1;
        memset(below-1,0,sizeof g->err[0]);
        int dir=(y&1)?-1:1;
        uint32_t phase=0x9e3779b9u*(y+1);
        for(unsigned j=0;j<w;j++){
            unsigned x=dir>0?j:w-1-j;
            unsigned v=x && x+1<w && y && y+1<h?gray_edge(u+x,m+x,d+x):m[x];
            unsigned level=smooth && v==m[x]?gray_mix(v,row+x,below+x,dir,&phase):gray_step(v);
            if(negative)level=3-level;
            gray_bit(high+offset,x+left,level&2);
            gray_bit(g->low+offset,x+left,level&1);
        }
    }
    g->painted=true;
    return true;
}
/* Build the low plane of the surrounding UI *after* titles and borders.
 * Use only the high plane as input. No read/modify feedback or crossing
 * into the cover. This also smooths diagonal artwork in mono prints. */
static inline void gray_finish(gray_job_t *g,const uint8_t *high)
{
    unsigned right=g->left+g->w,bottom=g->top+g->h;
    for(unsigned y=0;y<GRAY_HEIGHT;y++){
        unsigned offset=y*GRAY_PITCH;
        const uint8_t *row=high+offset;
        uint8_t *low=g->low+offset;
        bool inside=g->w && y>=g->top && y<bottom;
        if(!inside)memcpy(low,row,GRAY_PITCH);
        else{
            memcpy(low,row,g->left/8);
            unsigned end=(right+7)/8;
            memcpy(low+end,row+end,GRAY_PITCH-end);
            unsigned a=g->left&7,b=right&7;
            if(a){
                unsigned i=g->left/8,mask=255u>>(a);
                low[i]=(uint8_t)((low[i]&mask)|(row[i]&~mask));
            }
            if(b){
                unsigned i=right/8,mask=255u>>b;
                low[i]=(uint8_t)((low[i]&~mask)|(row[i]&mask));
            }
        }
        if(!y || y+1==GRAY_HEIGHT)continue;
        bool edge=g->w && y+1>=g->top && y<=bottom;
        for(unsigned x=1;x+1<GRAY_WIDTH;x++){
            if(edge && x+1>=g->left && x<=right){x=right;continue;}
            unsigned i=x>>3,k=x&7,mask=128u>>k;
            if(!k && row[i]==row[i-1] && row[i]==row[i+1] &&
               (row[i]==0 || row[i]==255)){x+=7;continue;}
            unsigned c=row[i]&mask;
            int dx;
            const uint8_t *u=row-GRAY_PITCH,*d=row+GRAY_PITCH;
            if(((u[i]^d[i])&mask)==0)continue;
            bool w=!!(row[(x-1)>>3]&(128u>>((x-1)&7)));
            bool e=!!(row[(x+1)>>3]&(128u>>((x+1)&7)));
            if(w==e)continue;
            dx=w==!!c?1:-1;
            const uint8_t *f=(u[i]&mask)==c?d:u,*b=f==d?u:d;
            unsigned l=(unsigned)((int)x-dx),r=(unsigned)((int)x+dx);
            if(!!(f[l>>3]&(128u>>(l&7)))!=!!c && !!(b[r>>3]&(128u>>(r&7)))!=!!c)continue;
            low[i]^=(uint8_t)mask;
        }
    }
}
