/* Optional dust jacket. Decode a block at a time and fit in the existing
 * 384 x 400 cover stage, without a full-size RGB framebuffer. */
#include "internal.h"
#include "tjpgd.h"
#include "../photo_files.h"
#include "../jacket_tone.h"
/* One JPEG MCU strip is at most 16 rows high. The extra row spans two
 * strips. PNG uses the same accumulator one scanline at a time. */
enum { JPEG_STRIP=16 };
typedef struct {
    byte *cover,*tone;
    uint32_t *area;
    unsigned done,area_rows;
    unsigned width,height;
    bool luminance;
    doc_stop_t *stop;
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
    d->width=w;
    d->height=h;
    if(!d->luminance){
        d->cover=doc_malloc(bytes+(w*h+1u)/2u);
        if(d->cover){
            d->tone=d->cover+bytes;
            memset(d->tone,255,(w*h+1u)/2u);
        }
    }
    /* Low-memory path still produces a readable, binary book cover. */
    if(!d->cover)d->cover=doc_malloc(bytes);
    if(!d->cover)return false;
    memset(d->cover,255,bytes);
    /* Average before the first reduction. Sampling a single camera pixel
     * here would alias fine patterns before the final panel resize.
     * Allocate only the rows touched by one horizontal strip. The decoder
     * can still take the low-memory path if this allocation fails. */
    if((d->tone || d->luminance) && w<=width && h<=height && (w<width || h<height)){
        bool rotated=d->orientation>=5u;
        unsigned span=rotated?h:w,rows=rotated?w:h,source=rotated?width:height;
        unsigned block=d->orientation?JPEG_STRIP:1u;
        d->area_rows=1u+(block*rows+source-1u)/source;
        size_t size=d->area_rows*span*sizeof(uint32_t);
        d->area=doc_malloc(size);
        if(d->area)memset(d->area,0,size);
    }
    return true;
}
static void shade_pixel(image_target_t *d,unsigned x,unsigned y,unsigned gray)
{
    unsigned at=y*d->width+x;
    if(d->luminance)d->cover[at]=(byte)gray;
    else if(d->tone){
        unsigned shift=(at&1)*4;
        byte *v=d->tone+(at>>1);
        unsigned level=(gray*31u+127u)/255u;
        *v=(byte)((*v&~(15u<<shift))|((level>>1)<<shift));
        if(!(level&1u))d->cover[y*((d->width+7u)>>3)+(x>>3)]&=(byte)~(128u>>(x&7));
    }else if(gray<128)
        d->cover[y*((d->width+7u)>>3)+(x>>3)]&=(byte)~(128u>>(x&7));
}
static void oriented_pixel(image_target_t *d,unsigned x,unsigned y,unsigned gray)
{
    unsigned f=d->orientation,i=f>=5?y:x,j=f>=5?x:y;
    if(f==2 || f==3 || f==6 || f==7)i=d->width-1-i;
    if(f==3 || f==4 || f==7 || f==8)j=d->height-1-j;
    shade_pixel(d,i,j,gray);
}
/* In units of 1/(w*h) source pixels. Destination cells have area rw*rh;
 * Even 255 * 16,777,216 + half the area fits in uint32_t. */
static inline unsigned overlap(unsigned a,unsigned b,unsigned c,unsigned d)
{
    return (b<d?b:d)-(a>c?a:c);
}
static void finish_strip(image_target_t *d,unsigned rows,unsigned rw,unsigned rh)
{
    unsigned w=d->orientation>=5?d->height:d->width;
    unsigned h=d->orientation>=5?d->width:d->height;
    unsigned den=rw*rh;
    while(d->done<h && (d->done+1)*rh<=rows*h){
        uint32_t *row=d->area+(d->done%d->area_rows)*w;
        for(unsigned x=0;x<w;x++){
            oriented_pixel(d,x,d->done,(row[x]+den/2)/den);
            row[x]=0;
        }
        d->done++;
    }
}
static void finish_bitmap(image_target_t *d)
{
    if(!d->tone)return;
    jacket_source_t src={NULL,d->tone,d->width,d->height,d->width,d->height};
    jacket_filter_t *filter=doc_malloc(sizeof *filter);
    unsigned pitch=(d->width+7u)/8u;
    for(unsigned y=0;y<d->height;y++){
        if(!(y%4u) && doc_stopped(d->stop))break;
        byte *p=d->cover+y*pitch;
        if(filter){
            memcpy(p,jacket_scan(filter,&src,y,false,d->cover),pitch);
            jacket_retain(d->tone,filter->gray[y%3u],d->width,y);
        }else{
            memset(p,255,pitch);
            for(unsigned x=0;x<d->width;x++)
                if(jacket_light(&src,x,y)<128)p[x>>3]&=(byte)~(128u>>(x&7));
        }
    }
    if(filter)doc_free(filter);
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
    if(!rect->left && doc_stopped(d->stop))return 0;
    unsigned flag=d->orientation,rw=decoder->width,rh=decoder->height;
    bool rotate=flag>=5u;
    unsigned w=rotate?d->height:d->width,h=rotate?d->width:d->height;
    if(rect->right>=rw || rect->bottom>=rh || rect->left>rect->right || rect->top>rect->bottom)return 0;
    unsigned first=rect->left*w/rw,last=((rect->right+1u)*w+rw-1)/rw;
    unsigned pitch=rect->right-rect->left+1u;
    unsigned limit=((rect->bottom+1u)*h+rh-1)/rh;
    if(d->area){
        if(limit>d->done+d->area_rows || rect->top*h/rh<d->done)return 0;
        for(unsigned y=rect->top*h/rh;y<limit;y++){
            uint32_t *sum=d->area+(y%d->area_rows)*w;
            unsigned t=y*rh,b=t+rh;
            for(unsigned j=t/h<rect->top?rect->top:t/h;j<=rect->bottom && j*h<b;j++){
                unsigned dy=overlap(t,b,j*h,(j+1)*h);
                const byte *line=(const byte*)rgb+(j-rect->top)*pitch*3;
                for(unsigned x=first;x<last;x++){
                    unsigned l=x*rw,r=l+rw,total=0;
                    for(unsigned i=l/w<rect->left?rect->left:l/w;i<=rect->right && i*w<r;i++){
                        const byte *p=line+(i-rect->left)*3;
                        unsigned gray=(19u*p[0]+183u*p[1]+54u*p[2]+128u)>>8;
                        total+=overlap(l,r,i*w,(i+1)*w)*gray;
                    }
                    sum[x]+=total*dy;
                }
            }
        }
        if(rect->right+1u==rw)finish_strip(d,rect->bottom+1u,rw,rh);
        return 1;
    }
    for(unsigned y=rect->top*h/rh;y<limit;y++){
        unsigned sy=(2*y+1)*rh/(2*h);
        if(sy<rect->top || sy>rect->bottom)continue;
        unsigned row=(sy-rect->top)*pitch;
        for(unsigned x=first;x<last;x++){
            unsigned sx=(2*x+1)*rw/(2*w);
            if(sx<rect->left || sx>rect->right)continue;
            const byte *bgr=(const byte*)rgb+(row+sx-rect->left)*3;
            oriented_pixel(d,x,y,(19u*bgr[0]+183u*bgr[1]+54u*bgr[2]+128u)>>8);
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
static bool finish_area(image_target_t *target,bool ok)
{
    if(target->area){
        ok=ok && target->done==(target->orientation>=5?target->width:target->height);
        doc_free(target->area);target->area=NULL;
    }
    return ok;
}
static bool decode_image(image_target_t *target,const byte *bytes,unsigned n)
{
    if(!bytes || n<12)return false;
    bool ok=bytes[0]==255 && bytes[1]==216 ? jpeg(target,bytes,n,NULL,NULL) :
            !memcmp(bytes,"\x89PNG\r\n\x1a\n",8) && png(target,bytes,n);
    ok=finish_area(target,ok);
    if(ok)finish_bitmap(target);
    if(target->stop && target->stop->stopped)ok=false;
    if(!ok && target->cover){
        doc_free(target->cover);
        target->cover=NULL;
    }
    return ok;
}
void doc_thumbnail(builder_t *b,const byte *bytes,unsigned n)
{
    if(doc_stopped(b->stop))return;
    document_t *d=b->out;
    image_target_t t={.stop=b->stop};
    if(d->cover || !decode_image(&t,bytes,n))return;
    d->cover=t.cover;d->cover_tone=t.tone;d->width=t.width;d->height=t.height;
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
        ok=finish_area(&t,ok);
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
