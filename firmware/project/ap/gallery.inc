/* Two ready-to-print originals, plus optional 4 bpp originals on TF.
 * Previews and slideshows use the standard one-bit pipeline. */
#include "gray_raster.h"
static gray_job_t *gray_target;
#include "photo_files.h"
#include "frame_presets.inc"
#ifdef BOOK_HOST_TEST
#define print_alloc malloc
#define print_free free
#else
#define print_alloc psram_malloc
#define print_free psram_free
#endif
static const char *const photo_frames[]={"满屏","留白","题签","负片"};
static const char *const photo_methods[]={"随文件","细腻扩散","有序网点","柔和颗粒","黑白线稿"};

static bool render_photo(photo_source_t src,unsigned w,unsigned h,unsigned method)
{
    if(gray_target && src.depth==4 &&
       gray_image(gray_target,fb,(480-w)/2,s->frame_style==FRAME_PRINT?32:(800-h)/2,
                  w,h,&src,NULL,s->frame_gray==GRAY_SMOOTH,s->frame_style==FRAME_NEGATIVE))
        return true;
    bool flow=method==PRINT_DIFFUSE || method==PRINT_ATKINSON;
    photo_errors_t *err=flow?print_alloc(sizeof *err):NULL;
    if(flow && !err)return false;
    bool ok=photo_raster(fb,w/8,w,h,src,method,err);
    if(err)print_free(err);
    return ok;
}
/* Expand backwards after packing into the front of the same bitmap. */
static void place_photo(unsigned x,unsigned y,unsigned w,unsigned h)
{
    unsigned n=w/8;
    for(int j=(int)h-1;j>=0;j--)
        memmove(fb+(y+(unsigned)j)*60+x/8,fb+(unsigned)j*n,n);
    if(y)white(0,0,480,(int)y);
    if(y+h<800)white(0,(int)(y+h),480,(int)(800-y-h));
    if(x)white(0,(int)y,(int)x,(int)h);
    if(x+w<480)white((int)(x+w),(int)y,(int)(480-x-w),(int)h);
}
/* Native photos fit the print without cutting or stretching either
 * dimension. Shift the final row by the sub-byte centring remainder. */
static bool local_print(unsigned id,unsigned w,unsigned h,unsigned mode)
{
    photo_light_t img={0};
    storage_read_begin();
    bool ok=original_load(id,&img);
    storage_read_end();
    if(!ok)return false;
    unsigned pw=w,ph=h;
    if(img.w*h>img.h*w)ph=(img.h*w+img.w/2)/img.w;
    else pw=(img.w*h+img.h/2)/img.h;
    if(!pw)pw=1;
    if(!ph)ph=1;
    unsigned x=(w-pw)/2,y=(h-ph)/2;
    if(gray_target){
        photo_source_t src={img.pixels,img.w,img.h,8};
        bool negative=s->frame_style==FRAME_NEGATIVE;
        /* Match the black letterbox of the one-bit negative. */
        if(negative)memset(fb,0,BADGE_FB_SIZE);
        if(gray_image(gray_target,fb,(480-w)/2+x,(s->frame_style==FRAME_PRINT?32:(800-h)/2)+y,
                      pw,ph,&src,NULL,s->frame_gray==GRAY_SMOOTH,negative)){
            original_release(&img);
            return true;
        }
    }
    unsigned pitch=w/8;
    uint8_t *start=fb+y*pitch+x/8;
    unsigned method=mode?mode:PRINT_DIFFUSE;
    bool flow=method==PRINT_DIFFUSE || method==PRINT_ATKINSON;
    photo_errors_t *err=flow?print_alloc(sizeof *err):NULL;
    memset(fb,255,pitch*h);
    ok=photo_raster(start,pitch,pw,ph,(photo_source_t){img.pixels,img.w,img.h,8},method,err);
    original_release(&img);
    if(err)print_free(err);
    if(ok && (x&7)){
        unsigned shift=x&7;
        for(unsigned j=0;j<ph;j++){
            uint8_t carry=255;
            for(unsigned k=0;k<(pw+shift+7)/8;k++){
                uint8_t next=start[k];
                start[k]=(uint8_t)((carry<<(8-shift))|(next>>shift));
                carry=next;
            }
            start+=pitch;
        }
    }
    return ok;
}
static bool load_print(const char *file,unsigned w,unsigned h,unsigned mode,bool *tones)
{
    storage_read_begin();
    int n=storage_size(file);
    bool ok=false;
    if(n==PHOTO_PACKED){
        *tones=true;
        uint8_t *p=print_alloc(PHOTO_PACKED);
        if(p){
            ok=storage_read(file,p,PHOTO_PACKED) && photo_packed_valid(p,PHOTO_PACKED);
            storage_read_end();
            if(ok)ok=render_photo((photo_source_t){p+16,480,800,4},w,h,mode?mode:p[12]);
            print_free(p);
            return ok;
        }
    }else if(n==PHOTO_LEGACY)ok=photo_load(file,fb);
    storage_read_end();
    if(ok && w!=480)ok=render_photo((photo_source_t){fb,480,800,1},w,h,PRINT_DIFFUSE);
    return ok;
}
static void print_options(bool valid,bool tones)
{
    header("相框样式");
    eyebrow(116,"样式预览",tones?"可调影调":"单色源图");
    if(valid){
        box(139,148,202,1);box(139,475,202,1);
        corners(136,145,206,333,10);
    }else center(285,"未能读取照片",28);
    static const char *const labels[]={"画面","黑白处理","屏幕灰阶","返回相册"};
    static const char *const levels[]={"黑白局刷","纯四灰","平滑四灰"};
    const char *values[]={photo_frames[s->frame_style],photo_methods[s->frame_tone],
        s->gray_fault?"暂不可用":levels[s->frame_gray],"确认"};
    for(unsigned i=0;i<4;i++){
        int y=508+48*(int)i;
        if(i==s->focus){box(26,y-16,6,32);box(34,y-4,5,8);}
        put(53,y,labels[i],28,0,true);
        put(450,y,values[i],24,2,true);
        box(50,y+23,400,1);
    }
    center(702,s->gray_fault?"已回到黑白显示":
        tones && valid && s->focus==2?"下长拨试 16 灰 · USB 供电":!s->frame_gray?"样式保留至关机":
        tones?"返回相册后四灰全刷":s->frame_gray==GRAY_SMOOTH?"单色图仅平滑边缘":"单色图保持黑白",22);
    hints("上下选择  中键切换","长按返回");
}
#define PLATE(dst,pitch,rows,art) ink_unpack_strip(dst,pitch,rows,pic_##art,sizeof pic_##art)
static bool bundled_print(unsigned id,unsigned w,unsigned h)
{
    for(unsigned i=0;i<COUNT(prints);i++)
        if(prints[i].id==id && prints[i].w==w && prints[i].h==h)
            return ink_unpack_bitmap(fb,w/8,w/8,h,prints[i].bits,prints[i].bytes);
    return false;
}
static void album(void)
{
    bool valid,index=s->view==ROOT,options=s->view==FRAME_OPTIONS,tones=false;
    char file[24];
    const char *name=s->photo==0?"月环远望":"雪线中继";
    unsigned style=index?FRAME_FULL:s->frame_style;
    unsigned w=index?312:options?192:style==FRAME_MATTE?432:style==FRAME_PRINT?384:480;
    unsigned h=w*5/3;
    unsigned x=index?32:(480-w)/2,y=index?114:options?152:style==FRAME_PRINT?32:(800-h)/2;
    if(options && style==FRAME_MATTE){x=152;y=165;w=176;h=293;}
    if(options && style==FRAME_PRINT){x=160;y=161;w=160;h=267;}
    bool ready=false;
    if(s->photo<2){
        if(index){
            uint8_t *at=fb+114*60+4;
            valid=s->photo?PLATE(at,39,520,uplink_small):PLATE(at,39,520,orbital_small);
            ready=true;
        }else if(w<480)valid=bundled_print(s->photo,w,h);
        else valid=s->photo?PLATE(fb,60,800,uplink):PLATE(fb,60,800,orbital);
    }else{
        unsigned id=s->ids[s->photo-2];
        if(id==255 && s->projection){
            const uint8_t *p=s->projection;
            name="LIVE";
            tones=p[3]=='4';
            if(tones)valid=render_photo((photo_source_t){p+16,480,800,4},w,h,s->frame_tone?s->frame_tone:p[12]);
            else if(w==480){memcpy(fb,p+12,BADGE_FB_SIZE);valid=true;}
            else valid=render_photo((photo_source_t){p+12,480,800,1},w,h,PRINT_DIFFUSE);
        }else if(id>=PHOTO_LOCAL){
            name=original_name(id);
            if(!name)name="PHOTOS";
            tones=true;valid=local_print(id,w,h,s->frame_tone);
        }else{
            if(id)snprintf(file,sizeof file,"IMG%03u.BIN",id);
            else strcpy(file,"BADGE.BIN");
            name=file;valid=load_print(file,w,h,s->frame_tone,&tones);
        }
    }
    if(valid && !ready){
        if(!gray_target || !gray_target->painted){
            if(style==FRAME_NEGATIVE)for(unsigned i=0;i<w*h/8;i++)fb[i]^=255;
            if(w<480)place_photo(x,y,w,h);
            /* A 1-bit source has no tonal data. Only anti-alias existing edges. */
            if(gray_target && !gray_target->extra && !tones && s->frame_gray==GRAY_SMOOTH)gray_target->painted=true;
        }
        if(style==FRAME_PRINT){
            if(options)box(160,445,63,4);
            else{
                box(48,700,384,2);
                char ordinal[20];
                snprintf(ordinal,sizeof ordinal,"%02u / %02u",s->photo+1,s->photo_count);
                pair_text(48,432,745,name,28,ordinal,24,true);
            }
        }
        if(style==FRAME_MATTE && !options)corners(16,32,446,734,12);
    }
    if(options){
        if(!valid)memset(fb,255,BADGE_FB_SIZE);
        print_options(valid,tones);return;
    }
    if(!valid){
        memset(fb,255,BADGE_FB_SIZE);header("我的相框");
        center(325,"照片读取失败",34);text_box(240,401,name,24,1,true,416);
        center(460,tones?"检查图像格式与文件尺寸":"请检查 TF 卡与文件校验",24);
        if(!index)hints("上下换图","按下返回");else footer("进入相册");
    }else if(index){
        header(titles[1]);
        box(31,113,314,1);box(31,634,314,1);
        box(31,114,1,520);box(344,114,1,520);
        corners(24,106,326,534,16);
        char id[20];
        snprintf(id,sizeof id,"%02u",s->photo+1);
        if(s->photo<99)number(372,139,id,62);
        else text_box(413,139,id,40,1,true,80);
        snprintf(id,sizeof id,"/ %02u",s->photo_count);
        put(449,199,id,24,2,true);
        box(375,224,77,1);
        for(int i=0;i<3;i++){
            int dx=376+i*17;
            for(int j=0;j<11;j++)box(dx+10-j,244+j,10,1);
        }
        /* Film advance and current position. */
        unsigned span=s->photo_count>1?s->photo_count-1u:1u;
        int mark=286+(int)(s->photo*236u/span);
        box(449,286,1,237);
        for(int i=0;i<=20;i++)box(i%5?443:433,286+i*236/20,i%5?6:16,1);
        for(int j=-6;j<=6;j++)box(417,mark+j,13-abs(j)*2,1);
        for(int j=0;j<3;j++)box(377,286+j*76,6,7);
        crosshair(382,522);
        tab(375,567,77,63,12);
        put(413,598,s->auto_photo?"轮播":s->photo<2?"内置":"TF",24,1,false);
        pair_text(28,452,684,name,28,s->auto_photo?"下长拨 停止":"全屏后上长拨调样式",22,true);
        footer(actions[1]);
    }
}
