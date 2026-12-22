/* Index view keeps the original 3:5 frame; full-screen uses all 480x800
 * pixels. For a user picture, shrink in-place towards the start before
 * expanding the 39-byte stride backwards. Never allocate a second image. */
static void contact_sheet(void)
{
    uint8_t row[39];
    for(unsigned y=0;y<520;y++){
        const uint8_t *src=fb+60*((2*y+1)*10/13);
        memset(row,0,sizeof row);
        for(unsigned x=0;x<312;x++){
            unsigned u=(2*x+1)*10/13;
            if(src[u>>3]&(128u>>(u&7u)))row[x>>3]|=(uint8_t)(128u>>(x&7u));
        }
        memcpy(fb+y*39,row,sizeof row);
    }
    for(int j=519;j>=0;j--)
        memmove(fb+(114+j)*60+4,fb+j*39,39);
    white(0,0,480,114);white(0,634,480,166);
    white(0,114,32,520);white(344,114,136,520);
}
#define PLATE(dst,pitch,rows,art) ink_unpack_strip(dst,pitch,rows,pic_##art,sizeof pic_##art)
static void album(void)
{
    bool valid,index=s->view==ROOT;
    char file[24];
    const char *name=s->photo==0?"月环远望":"雪线中继";
    if(s->photo<2){
        if(index){
            uint8_t *at=fb+114*60+4;
            valid=s->photo?PLATE(at,39,520,uplink_small):PLATE(at,39,520,orbital_small);
        }else valid=s->photo?PLATE(fb,60,800,uplink):PLATE(fb,60,800,orbital);
    }else{
        unsigned id=s->ids[s->photo-2];
        if(id)snprintf(file,sizeof file,"IMG%03u.BIN",id);
        else strcpy(file,"BADGE.BIN");
        name=file;valid=photo_load(file,fb);
        if(valid && index)contact_sheet();
    }
    if(!valid){
        memset(fb,255,BADGE_FB_SIZE);header("我的相框");
        center(325,"照片读取失败",34);center(401,name,24);
        center(460,"请检查 TF 卡与文件校验",24);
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
        put(28,684,name,34,0,true);
        put(452,684,s->auto_photo?"下长拨 停止":"下长拨 轮播",24,2,true);
        footer(actions[1]);
    }
}
