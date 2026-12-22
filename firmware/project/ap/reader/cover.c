/* Optional dust jacket. Decode a block at a time and fit in the existing
 * 384 x 400 cover stage, without a full-size RGB framebuffer. */
#include "internal.h"
#include "tjpgd.h"
#include "../photo_files.h"
typedef struct {
    byte *cover;
    unsigned width,height;
    bool luminance;
    unsigned orientation;
} image_target_t;

/* A baseline camera image can be larger than the free PSRAM. Keep
 * one bounded header / refill window and decode straight into the
 * oriented luma plane. Memory-only EPUB images skip the file path. */
enum { PHOTO_WINDOW=96*1024 };
typedef struct {
    image_target_t *d;
    const byte *src;
    unsigned left;
    const doc_source_t *file;
    byte *cache;
    unsigned pos;
    bool failed;
} jpeg_t;

static bool canvas(image_target_t *d,unsigned width,unsigned height)
{
    bool camera=d->luminance && d->orientation!=0;
    unsigned edge=camera?8192u:4096u;
    if(!width || !height || width>edge || height>edge || width*height>(camera?16777216u:4194304u))return false;
    unsigned w=384,h=400;
    if(d->luminance){
        w=width<960u?width:960u;
        h=height<1600u?height:1600u;
    }
    if(width*h>height*w)h=(height*w+width/2)/width;
    else w=(width*h+height/2)/height;
    if(!w || !h || (!d->luminance && (w<32 || h<32)))return false;
    unsigned bytes=d->luminance?w*h:((w+7u)>>3)*h;
    d->cover=doc_malloc(bytes);
    if(!d->cover)return false;
    memset(d->cover,255,bytes);
    d->width=w;
    d->height=h;
    return true;
}
static void dither(image_target_t *d,unsigned x,unsigned y,unsigned gray)
{
    if(d->luminance){d->cover[y*d->width+x]=(byte)gray;return;}
    static const byte bayer[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
    if(gray<8u+16u*bayer[(y&3)*4+(x&3)])
        d->cover[y*((d->width+7u)>>3)+(x>>3)]&=(byte)~(128u>>(x&7));
}
static size_t next_bytes(JDEC *decoder,byte *dst,size_t len)
{
    jpeg_t *s=decoder->device;
    size_t got=0;
    while(got<len && !s->failed){
        if(!s->left){
            if(!s->file || s->pos>=s->file->size)break;
            unsigned n=s->file->size-s->pos;
            if(n>PHOTO_WINDOW)n=PHOTO_WINDOW;
            if(!s->file->read(s->file->file,s->pos,s->cache,n)){s->failed=true;return 0;}
            s->src=s->cache;s->left=n;s->pos+=n;
        }
        size_t take=len-got;
        if(take>s->left)take=s->left;
        if(dst)memcpy(dst+got,s->src,take);
        s->src+=take;s->left-=(unsigned)take;
        got+=take;
    }
    return got;
}
/* Only IFD0, tag 0x0112, in-line SHORT count 1 is needed. No thumbnail,
 * GPS or other directories are read. Bad/missing metadata keeps direction 1. */
static unsigned orientation(const byte *p,unsigned n)
{
    if(n<14 || memcmp(p,"Exif\0\0",6))return 1;
    p+=6;n-=6;
    bool little=p[0]=='I' && p[1]=='I';
    if(!little && !(p[0]=='M' && p[1]=='M'))return 1;
    if((little?le16(p+2):be16(p+2))!=42u)return 1;
    unsigned i=little?le32(p+4):be32(p+4);
    if(i<8u || !fits(i,2,n))return 1;
    unsigned count=little?le16(p+i):be16(p+i);
    i+=2;
    if(count>(n-i)/12u)return 1;
    for(unsigned j=0;j<count;j++,i+=12){
        const byte *tag=p+i;
        if((little?le16(tag):be16(tag))!=0x0112u)continue;
        if((little?le16(tag+2):be16(tag+2))!=3u ||
           (little?le32(tag+4):be32(tag+4))!=1u)return 1;
        unsigned value=little?le16(tag+8):be16(tag+8);
        return value>=1u && value<=8u?value:1u;
    }
    return 1;
}
static int block_pixels(JDEC *decoder,void *rgb,JRECT *rect)
{
    jpeg_t *s=decoder->device;
    image_target_t *d=s->d;
    unsigned flag=d->orientation,rw=decoder->width,rh=decoder->height;
    bool rotate=flag>=5u;
    unsigned w=rotate?d->height:d->width,h=rotate?d->width:d->height;
    if(rect->right>=rw || rect->bottom>=rh || rect->left>rect->right || rect->top>rect->bottom)return 0;
    unsigned first=rect->left*w/rw,last=((rect->right+1u)*w+rw-1)/rw;
    unsigned pitch=rect->right-rect->left+1u;
    unsigned limit=((rect->bottom+1u)*h+rh-1)/rh;
    for(unsigned y=rect->top*h/rh;y<limit;y++){
        unsigned sy=(2*y+1)*rh/(2*h);
        if(sy<rect->top || sy>rect->bottom)continue;
        unsigned row=(sy-rect->top)*pitch;
        for(unsigned x=first;x<last;x++){
            unsigned sx=(2*x+1)*rw/(2*w);
            if(sx<rect->left || sx>rect->right)continue;
            const byte *bgr=(const byte*)rgb+(row+sx-rect->left)*3;
            unsigned i=rotate?y:x,j=rotate?x:y;
            if(flag==2 || flag==3 || flag==6 || flag==7)i=d->width-1-i;
            if(flag==3 || flag==4 || flag==7 || flag==8)j=d->height-1-j;
            dither(d,i,j,(19u*bgr[0]+183u*bgr[1]+54u*bgr[2]+128u)>>8);
        }
    }
    return 1;
}
static bool baseline(const byte *p,unsigned n,unsigned *direction)
{
    *direction=1;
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
        }else if(key==0xe1){
            if(*direction==1)*direction=orientation(p+at+2,span-2);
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
static bool jpeg(image_target_t *d,const byte *bytes,unsigned n,const doc_source_t *file,byte *cache)
{
    if(!baseline(bytes,n,&d->orientation))return false;
    jpeg_t s={d,bytes,n,file,cache,n,false};
    JDEC jd;
    void *pool=doc_malloc(8192);
    if(!pool)return false;
    bool ok=jd_prepare(&jd,next_bytes,pool,8192,&s)==JDR_OK;
    if(ok){
        unsigned w=jd.width,h=jd.height;
        ok=(d->orientation>=5?canvas(d,h,w):canvas(d,w,h)) &&
           jd_decomp(&jd,block_pixels,0)==JDR_OK && !s.failed;
    }
    doc_free(pool);
    return ok;
}
#include "png.inc"
static bool decode_image(image_target_t *target,const byte *bytes,unsigned n)
{
    if(!bytes || n<12)return false;
    bool ok=bytes[0]==255 && bytes[1]==216 ? jpeg(target,bytes,n,NULL,NULL) :
            !memcmp(bytes,"\x89PNG\r\n\x1a\n",8) && png(target,bytes,n);
    if(!ok && target->cover){
        doc_free(target->cover);
        target->cover=NULL;
    }
    return ok;
}
void doc_thumbnail(document_t *d,const byte *bytes,unsigned n)
{
    image_target_t t={0};
    if(d->cover || !decode_image(&t,bytes,n))return;
    d->cover=t.cover;d->width=t.width;d->height=t.height;
}
bool original_decode(const uint8_t *p,unsigned n,photo_light_t *out)
{
    image_target_t t={.luminance=true};
    *out=(photo_light_t){0};
    if(n>PHOTO_ORIGINAL_MAX || !decode_image(&t,p,n))return false;
    out->pixels=t.cover;out->w=t.width;out->h=t.height;
    return true;
}
bool original_read(const doc_source_t *src,photo_light_t *out)
{
    *out=(photo_light_t){0};
    if(!src || !src->read || src->size<12 || src->size>PHOTO_JPEG_MAX)return false;
    byte signature[8];
    if(!src->read(src->file,0,signature,sizeof signature))return false;
    bool is_jpeg=signature[0]==255 && signature[1]==216;
    if(!is_jpeg && (src->size>PHOTO_ORIGINAL_MAX || memcmp(signature,"\x89PNG\r\n\x1a\n",8)))return false;
    unsigned n=is_jpeg && src->size>PHOTO_WINDOW?PHOTO_WINDOW:src->size;
    byte *p=doc_malloc(n);
    if(!p)return false;
    bool ok=src->read(src->file,0,p,n);
    if(ok && is_jpeg){
        image_target_t t={.luminance=true};
        ok=jpeg(&t,p,n,src,p);
        if(ok){
            out->pixels=t.cover;out->w=t.width;out->h=t.height;
        }else if(t.cover)doc_free(t.cover);
    }else if(ok)ok=original_decode(p,n,out);
    doc_free(p);
    return ok;
}
void original_release(photo_light_t *out)
{
    if(out->pixels)doc_free(out->pixels);
    *out=(photo_light_t){0};
}
