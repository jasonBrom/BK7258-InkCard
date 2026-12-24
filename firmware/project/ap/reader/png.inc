/* Stream non-interlaced PNG book covers. Retain only two reconstructed
 * rows plus a bounded destination. Never inflate an entire raster in RAM. */
#include "zreader.h"
typedef struct {
    unsigned width,height,bits,color,stride,pitch,row,y,colors;
    const byte *palette,*alpha;
    unsigned keys;
    byte *prev,*curr;
    z_stream stream;
    image_target_t *d;
} png_t;

static int png_abs(int v){return v<0?-v:v;}
static byte paeth(byte a,byte b,byte c)
{
    int da=png_abs(b-c),db=png_abs(a-c),dc=png_abs(a+b-c-c);
    return da<=db && da<=dc?a:db<=dc?b:c;
}
static unsigned gray_value(unsigned r,unsigned g,unsigned b)
{
    return (54u*r+183u*g+19u*b+128u)>>8;
}
static bool shade(png_t *p,unsigned x,unsigned *gray)
{
    unsigned v=0,alpha=255;
    const byte *s=p->curr+1;
    if(p->bits<8){
        unsigned at=x*p->bits;
        v=(s[at/8]>>(8-p->bits-at%8))&((1u<<p->bits)-1);
    }else{
        s+=x*p->stride;
        v=p->bits==8?s[0]:be16(s);
    }
    unsigned value;
    if(p->color==3){
        if(v>=p->colors)return false;
        s=p->palette+v*3;
        value=gray_value(s[0],s[1],s[2]);
        if(v<p->keys)alpha=p->alpha[v];
    }else if(p->color==0 || p->color==4){
        value=p->bits==16?v>>8:v*255u/((1u<<p->bits)-1);
        if(p->color==4)alpha=s[p->bits/8];
        else if(p->keys && v==be16(p->alpha))alpha=0;
    }else{
        unsigned step=p->bits/8;
        value=gray_value(s[0],s[step],s[2*step]);
        if(p->color==6)alpha=s[3*step];
        else if(p->keys){
            alpha=0;
            for(unsigned i=0;i<3;i++)
                if((step==1?s[i]:be16(s+2*i))!=be16(p->alpha+2*i))alpha=255;
        }
    }
    *gray=255-((255-value)*alpha+127)/255;
    return true;
}
static bool png_row(png_t *p)
{
    if(!(p->row%4u) && doc_stopped(p->d->stop))return false;
    if(p->row>=p->height || p->curr[0]>4)return false;
    for(unsigned i=1;i<p->pitch;i++){
        byte a=i>p->stride?p->curr[i-p->stride]:0;
        byte b=p->prev[i],c=i>p->stride?p->prev[i-p->stride]:0;
        switch(p->curr[0]){
        case 1:p->curr[i]+=a;break;
        case 2:p->curr[i]+=b;break;
        case 3:p->curr[i]+=(a+b)/2;break;
        case 4:p->curr[i]+=paeth(a,b,c);break;
        }
    }
    image_target_t *d=p->d;
    if(d->area){
        unsigned w=d->width,h=d->height,t=p->row*h,b=t+h;
        for(unsigned x=0;x<w;x++){
            unsigned l=x*p->width,r=l+p->width,total=0;
            for(unsigned i=l/w;i*w<r;i++){
                unsigned gray;
                if(!shade(p,i,&gray))return false;
                total+=gray*overlap(l,r,i*w,(i+1)*w);
            }
            for(unsigned j=t/p->height;j*p->height<b;j++){
                unsigned dy=overlap(t,b,j*p->height,(j+1)*p->height);
                d->area[(j%d->area_rows)*w+x]+=total*dy;
            }
        }
        finish_strip(d,p->row+1,p->width,p->height);
        p->y=d->done;
    }else while(p->y<d->height && p->y*p->height/d->height==p->row){
        for(unsigned x=0;x<d->width;x++){
            unsigned gray;
            if(!shade(p,x*p->width/d->width,&gray))return false;
            shade_pixel(d,x,p->y,gray);
        }
        p->y++;
    }
    byte *t=p->prev;p->prev=p->curr;p->curr=t;
    p->row++;
    return true;
}
static bool png_info(png_t *p,const byte *b)
{
    p->width=be32(b);p->height=be32(b+4);p->bits=b[8];p->color=b[9];
    if(b[10] || b[11] || b[12])return false;
    unsigned planes;
    switch(p->color){
    case 0:case 3:planes=1;break;
    case 2:planes=3;break;
    case 4:planes=2;break;
    case 6:planes=4;break;
    default:return false;
    }
    if(!(p->bits==1 || p->bits==2 || p->bits==4 || p->bits==8 || p->bits==16) ||
        (planes>1 && p->bits<8) || (p->color==3 && p->bits>8))return false;
    if(!canvas(p->d,p->width,p->height))return false;
    p->stride=(p->bits*planes+7)/8;
    p->pitch=1+(p->width*p->bits*planes+7)/8;
    if(p->pitch*p->height>16u*1024*1024)return false;
    p->curr=doc_malloc(p->pitch);
    p->prev=doc_malloc(p->pitch);
    if(!p->prev || !p->curr)return false;
    memset(p->prev,0,p->pitch);
    p->stream.next_out=p->curr;
    p->stream.avail_out=p->pitch;
    return true;
}
static bool png_chunks(png_t *p,const byte *src,unsigned size)
{
    z_stream *z=&p->stream;
    bool started=false,finished=false,gap=false;
    unsigned chunks=0;
    for(unsigned at=8;fits(at,12,size);){
        unsigned n=be32(src+at);
        const byte *type=src+at+4,*data=type+4;
        if(++chunks>4096 || !fits(at+12,n,size) || (uint32_t)crc32(0,type,n+4)!=be32(data+n))
            return false;
        if(at==8){
            if(n!=13 || memcmp(type,"IHDR",4) || !png_info(p,data))return false;
        }else if(!memcmp(type,"PLTE",4)){
            if(started || p->palette || !n || n>768 || n%3)return false;
            p->colors=n/3;p->palette=data;
        }else if(!memcmp(type,"tRNS",4)){
            if(started || p->alpha || !n ||
               !((p->color==3 && n<=p->colors) || (p->color==0 && n==2) ||
                 (p->color==2 && n==6)))return false;
            p->alpha=data;p->keys=n;
        }else if(!memcmp(type,"IDAT",4)){
            if(gap || (finished && n) || (p->color==3 && !p->palette))return false;
            started=true;
            z->next_in=(Bytef*)data;z->avail_in=n;
            while(z->avail_in){
                int status=inflate(z,Z_NO_FLUSH);
                if(!z->avail_out){
                    if(!png_row(p))return false;
                    z->next_out=p->curr;z->avail_out=p->pitch;
                }
                if(status==Z_STREAM_END){
                    finished=true;
                    if(z->avail_in)return false;
                }else if(status!=Z_OK)return false;
            }
        }else if(!memcmp(type,"IEND",4)){
            return n==0 && at+12==size && finished && p->row==p->height &&
                p->y==p->d->height && z->total_out==p->pitch*p->height;
        }else{
            if(!(type[0]&32))return false;
            if(started)gap=true;
        }
        at+=n+12;
    }
    return false;
}
static bool png(image_target_t *d,const byte *src,unsigned size)
{
    png_t p={.stream={.zalloc=znew,.zfree=zdelete},.d=d};
    if(inflateInit(&p.stream)!=Z_OK)return false;
    bool ok=png_chunks(&p,src,size);
    inflateEnd(&p.stream);
    if(p.prev)doc_free(p.prev);
    if(p.curr)doc_free(p.curr);
    return ok;
}
