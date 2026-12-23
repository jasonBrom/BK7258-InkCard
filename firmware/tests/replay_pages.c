/* Reuse test_ui's actual monochrome frames in a controller simulation.
 * No serial access, optical model or physical timing estimates. */
#define bk_spi_write_bytes_async fixture_spi
#define main fallback_suite
#include "test_display.c"
#undef main
#include "ink_change.h"
#include "ui.h"
#include "voice.h"
#undef bk_spi_write_bytes_async
static model_t app;
#include "display_mode.inc"

static uint64_t hash=UINT64_C(14695981039346656037);
static void note(unsigned value){hash=(hash^value)*UINT64_C(1099511628211);}
int bk_spi_write_bytes_async(spi_id_t id,const void *p,uint32_t n)
{
    note(0x100u+dc);note(0x200u+selected);note(0x300u+n);
    for(unsigned j=0;j<n;j++)note(((const uint8_t *)p)[j]);
    return fixture_spi(id,p,n);
}
enum role { V_HOME, V_INDEX, V_ALBUM, V_SHELF, V_READ, V_TOTAL };
static const char *const roles[]={"air","portrait","slide","shelf","read"};
static const unsigned usb=EPD_BURST|EPD_USB_CACHE;
static void read_frame(const char *name)
{
    char filename[144];snprintf(filename,sizeof(filename),"%s.raw",name);
    FILE *f=fopen(filename,"rb");
    if(!f)fprintf(stderr,"missing %s\n",name);
    assert(f && fread(fb,1,sizeof fb,f)==sizeof fb && fgetc(f)==EOF);
    fclose(f);
}
static unsigned mask,group,turn,steps,case_no;
static void begin(unsigned number,unsigned count,unsigned bits)
{
    epd_service(tick,true);
    assert(!power && !active);
    tick=UINT32_MAX-1450u;simulate_busy=823;
    allow_narrow=true;no_cache=false;
    group=number;turn=0;mask=bits;steps=count;
    swap=mask&1;delayed=mask&2;
    read_frame("desk_138");assert(epd_present(fb,usb|EPD_SENSOR|EPD_CLEAN));
    tick+=400;epd_service(tick,false);
    read_frame("desk_138_next");assert(epd_present(fb,usb|EPD_SENSOR));
    compare();tick+=200;
}
static void step(const char *name,enum role which,unsigned jitter)
{
    swap=(mask^(turn>>1))&1;delayed=((mask>>1)^turn)&1;
    read_frame(name);
    if(jitter)fb[jitter % sizeof fb]^=8;
    app=(model_t){.status=9,.mv=3900,.view=ROOT};
    bool key=true;
    switch(which){
    case V_HOME:app.page=ENV_PAGE;break;
    case V_INDEX:app.page=CARD_PAGE;break;
    case V_ALBUM:app.page=CARD_PAGE;app.view=ALBUM;break;
    case V_SHELF:
        app.page=BOOK_PAGE;
        if(!strcmp(name,"04shelf"))app.status=1; /* no TF */
        if(!strcmp(name,"lighthouse_list") || !strcmp(name,"books_list") ||
           !strcmp(name,"books_thumbs") || !strcmp(name,"books_last") ||
           !strcmp(name,"books_tail") || !strcmp(name,"books_resume"))app.view=BOOK_LIST;
        if(!strcmp(name,"books_thumbs") || !strcmp(name,"books_front") ||
           !strcmp(name,"books_tail"))key=false;
        break;
    case V_READ:
        app.page=BOOK_PAGE;app.view=READING;
        if(!strcmp(name,"13tool") || !strcmp(name,"book_tools"))app.view=BOOK_MENU;
        if(!strncmp(name,"book_toc",8))app.view=BOOK_CONTENTS;
        if(!strcmp(name,"book_seek") || !strcmp(name,"book_zero"))app.view=BOOK_SEEK;
        break;
    default:assert(false);
    }
    assert(!end_trial());
    unsigned flags=paint_mode(key)|photo_role();
    if(which==V_HOME)flags|=EPD_SENSOR|EPD_BASE_PASS;
    epd_service(tick,false);
    bool cold=!power;
    unsigned p=payload,n=activations,sent=packets;
    assert(epd_present(fb,flags));
    assert(!armed&&!busy_bytes&&!wrong_origin&&!no_arm&&!luts&&!epd_last_rapid());
    assert(activations<=n+1);
    if(which==V_INDEX || which==V_ALBUM)assert(!epd_last_full());
    assert(activations==n+1);
    compare();
    unsigned at=tick,fg=payload-p,ncmd=packets-sent,wave=mode;
    unsigned bg0=payload,pc=packets;
    unsigned n1=activations,full=!!epd_last_full();
    if(full){
        tick+=12;
        assert(epd_base_poll(tick,true,NULL));
        assert(payload==bg0 && activations==n1+1);
        compare();
    }
    unsigned stripes=0,limit=0;
    if(steps){
        tick+=210;
        for(unsigned j=0;j<steps;j++){
            unsigned b=payload;
            unsigned next=epd_idle_sync(tick),cost=payload-b;
            if(cost)stripes++;
            assert(cost<=3840 && activations==n1+full && !armed && !busy_bytes);
            if(cost>limit)limit=cost;
            if(next==UINT32_MAX || next!=28)break;
            tick+=next;
        }
    }
    if(steps>=25){
        /* 4 seconds covers a user's wait for a photo or TOC. */
        if(tick-at<4100)tick=at+4100;
    }
    epd_service(tick,false);
    printf("%u,%u,%u,%u,%s,%s,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
        group,steps,mask,turn++,roles[which],name,fg,payload-bg0,ncmd,packets-pc,
        cold,n1-n,full,stripes,limit,badge_crc32(fb,sizeof fb),case_no++,wave);
}
int main(void)
{
    puts("group,settle,pattern,turn,role,frame,front,idle,sends,background,cold,drive,full,stripes,limit,crc,i,wave");
    static const unsigned check[]={0,1,3,6,12,18,25};
    for(unsigned bits=0;bits<4;bits++)for(unsigned i=0;i<sizeof(check)/sizeof(check[0]);i++){
        unsigned count=check[i];
        begin(1,count,bits);
        step("02photo",V_INDEX,0);step("gallery_orbit",V_ALBUM,0);
        for(unsigned j=0;j<4;j++)step(j&1?"gallery_orbit":"08album",V_ALBUM,0);
        step("orbit_print",V_ALBUM,0);step("orbit_matte",V_ALBUM,0);
        step("orbit_reverse",V_ALBUM,0);step("gallery_orbit",V_ALBUM,0);
        step("desk_138",V_HOME,0);
        begin(2,count,bits);
        /* Synthetic direct opening, then a second path via the picker. */
        step("lighthouse",V_SHELF,0);step("lighthouse_first",V_READ,0);
        for(unsigned j=0;j<6;j++)step(j&1?"lighthouse_first":"lighthouse_next",V_READ,0);
        step("desk_138",V_HOME,0);
        begin(3,count,bits);
        step("books_shelf",V_SHELF,0);step("books_front",V_SHELF,0);
        step("books_list",V_SHELF,0);step("books_thumbs",V_SHELF,0);
        step("books_last",V_SHELF,0);step("books_tail",V_SHELF,0);
        step("books_open",V_READ,0);step("books_resume",V_SHELF,0);
        step("desk_138_next",V_HOME,0);
        begin(4,count,bits);
        step("lighthouse_next",V_READ,0);step("13tool",V_READ,0);
        step("book_tools",V_READ,0);step("book_toc",V_READ,0);
        step("book_toc2",V_READ,0);step("book_seek",V_READ,0);
        step("book_zero",V_READ,0);step("book_last",V_READ,0);
        step("desk_138",V_HOME,0);
        /* A tiny status change just after a dense picture and a quick menu hop. */
        begin(5,count,bits);
        for(unsigned k=0;k<3;k++){
            step("tf_landscape",V_ALBUM,0);step("tf_landscape",V_ALBUM,47999);
            step("tf_portrait",V_ALBUM,0);step("tf_portrait",V_ALBUM,1);
            step("tf_line",V_ALBUM,0);step("tf_line",V_ALBUM,12002);
        }
        step("desk_138",V_HOME,0);
        begin(6,count,bits);
        step("04shelf",V_SHELF,0);step("books_front",V_SHELF,0);
        step("02photo",V_INDEX,0);step("08album",V_ALBUM,0);
        step("02photo",V_INDEX,0);step("desk_138_next",V_HOME,0);
        begin(7,count,bits);
        step("lighthouse",V_SHELF,0);step("lighthouse_list",V_SHELF,0);
        step("lighthouse_first",V_READ,0);step("lighthouse_next",V_READ,0);
        step("lighthouse_first",V_READ,0);step("lighthouse_list",V_SHELF,0);
        step("lighthouse",V_SHELF,0);step("desk_138",V_HOME,0);
    }
    epd_service(tick,true);
    assert(!power && !active && !in_flight && !busy_bytes);
    assert(case_no==71u*7u*4u);
    fprintf(stderr,"frames %u, SPI %016llx\n",case_no,(unsigned long long)hash);
}
