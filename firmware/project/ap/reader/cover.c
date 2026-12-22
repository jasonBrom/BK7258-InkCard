/* Optional dust jacket. Decode a block at a time and fit in the existing
 * 384 x 400 cover stage, without a full-size RGB framebuffer. */
#include "internal.h"
#include "tjpgd.h"

typedef struct {document_t *d;const byte *src;unsigned left;} jpeg_t;

static bool canvas(document_t *d,unsigned width,unsigned height)
{
    if(!width || !height || width>4096 || height>4096 || width*height>4194304u)return false;
    unsigned w=384,h=400;
    if(width*h>height*w)h=(height*w+width/2)/width;
    else w=(width*h+height/2)/height;
    if(w<32 || h<32)return false;
    unsigned bytes=((w+7u)>>3)*h;
    d->cover=doc_malloc(bytes);
    if(!d->cover)return false;
    memset(d->cover,255,bytes);
    d->width=w;
    d->height=h;
    return true;
}
static void dither(document_t *d,unsigned x,unsigned y,unsigned gray)
{
    static const byte bayer[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
    if(gray<8u+16u*bayer[(y&3)*4+(x&3)])
        d->cover[y*((d->width+7u)>>3)+(x>>3)]&=(byte)~(128u>>(x&7));
}
static size_t next_bytes(JDEC *decoder,byte *dst,size_t len)
{
    jpeg_t *s=decoder->device;
    if(len>s->left)len=s->left;
    if(dst)memcpy(dst,s->src,len);
    s->src+=len;s->left-=(unsigned)len;
    return len;
}
static int block_pixels(JDEC *decoder,void *rgb,JRECT *rect)
{
    jpeg_t *s=decoder->device;
    document_t *d=s->d;
    unsigned w=d->width,h=d->height,rw=decoder->width,rh=decoder->height;
    if(rect->right>=rw || rect->bottom>=rh || rect->left>rect->right || rect->top>rect->bottom)return 0;
    unsigned first=(rect->left*w+rw-1)/rw,last=((rect->right+1u)*w+rw-1)/rw;
    unsigned pitch=rect->right-rect->left+1u;
    for(unsigned y=(rect->top*h+rh-1)/rh;y<h && y*rh/h<=rect->bottom;y++){
        unsigned row=(y*rh/h-rect->top)*pitch;
        for(unsigned x=first;x<last;x++){
            const byte *bgr=(const byte*)rgb+(row+x*rw/w-rect->left)*3;
            dither(d,x,y,(29u*bgr[0]+150u*bgr[1]+77u*bgr[2])>>8);
        }
    }
    return 1;
}
static bool baseline(const byte *p,unsigned n)
{
    unsigned count=0;
    for(unsigned at=2;fits(at,4,n);){
        if(p[at]!=255)return false;
        unsigned key=p[at+1],span=be16(p+at+2);
        at+=2;
        if(span<=2 || !fits(at,span,n))return false;
        if(key==0xc0){
            if(count || span<11 || p[at+2]!=8)return false;
            count=p[at+7];
            if((count!=1 && count!=3) || span!=8+3*count)return false;
        }else if(key==0xda)return count && span==6+count*2 && p[at+2]==count;
        else if(key==0xc4){
            for(unsigned i=2;i<span;){
                if(span-i<17)return false;
                unsigned total=0,free_codes=1;
                for(unsigned j=1;j<=16;j++){
                    unsigned amount=p[at+i+j];
                    free_codes*=2;
                    if(amount>=free_codes)return false;
                    free_codes-=amount;
                    total+=amount;
                }
                if(!total || total>256 || total>span-i-17)return false;
                i+=17+total;
            }
        }else if(key==0xdb){
            if((span-2)%65)return false;
        }else if(key==0xdd){
            if(span!=4)return false;
        }else if((key<0xe0 || key>0xef) && key!=0xfe)return false;
        at+=span;
    }
    return false;
}
static bool jpeg(document_t *d,const byte *bytes,unsigned n)
{
    if(!baseline(bytes,n))return false;
    jpeg_t s={d,bytes,n};
    JDEC jd;
    void *pool=doc_malloc(8192);
    if(!pool)return false;
    bool ok=jd_prepare(&jd,next_bytes,pool,8192,&s)==JDR_OK &&
            canvas(d,jd.width,jd.height) && jd_decomp(&jd,block_pixels,0)==JDR_OK;
    doc_free(pool);
    return ok;
}
#include "png.inc"
void doc_thumbnail(document_t *d,const byte *bytes,unsigned n)
{
    if(d->cover || n<12)return;
    bool ok=bytes[0]==255 && bytes[1]==216 ? jpeg(d,bytes,n) :
            !memcmp(bytes,"\x89PNG\r\n\x1a\n",8) && png(d,bytes,n);
    if(!ok && d->cover){
        doc_free(d->cover);
        d->cover=NULL;
        d->width=d->height=0;
    }
}
