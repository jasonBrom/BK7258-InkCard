#include "ui_fixtures.h"
#include "trend_plot.h"

static model_t m;
#ifdef INK_LAYOUT_TEST
typedef struct {int x,y,r,b;char label[64];} bounds_t;
static bounds_t boxes[80];static unsigned nb,case_count,totalboxes;
void ink_bounds(int x,int y,int w,int h,const char *label)
{
    if(!w)return;
    if(x<0||y<0||x+w>480||y+h>800){fprintf(stderr,"bounds %s %d %d %d %d\n",label,x,y,w,h);abort();}
    for(unsigned i=0;i<nb;i++){
        bounds_t b=boxes[i];
        if(x<b.r && x+w>b.x && y<b.b && y+h>b.y){
            fprintf(stderr,"conflict p=%u v=%u %s %d,%d,%d,%d and %s %d,%d,%d,%d\n",m.page,m.view,b.label,b.x,b.y,b.r,b.b,label,x,y,x+w,y+h);
            abort();
        }
    }
    assert(nb<80);
    boxes[nb]=(bounds_t){x,y,x+w,y+h,{0}};
    snprintf(boxes[nb++].label,64,"%s",label);
    totalboxes++;
}
#endif
static uint8_t memory[BADGE_FB_SIZE+2];
/* Byte-aligned windows on the real white-is-one framebuffer. */
static unsigned mark_ink(unsigned x,unsigned y,unsigned w,unsigned h)
{
    assert((x|w)%8==0 && x+w<=480 && y+h<=800);
    unsigned dots=0;
    for(unsigned j=y;j<y+h;j++)
        for(unsigned i=x/8;i<(x+w)/8;i++){
            unsigned black=255u^memory[1+60*j+i];
            while(black){black&=black-1;dots++;}
        }
    return dots;
}
static void snap(const char *name)
{
    m.nose=smell;m.voice=voice;m.net=radio;m.code=code;
    memory[0]=memory[BADGE_FB_SIZE+1]=0x57;
#ifdef INK_LAYOUT_TEST
    nb=0;case_count++;
#endif
    if(name && !strncmp(name,"boot_",5))ui_boot(memory+1,&m,!strcmp(name,"boot_right"));
    else ui_render(memory+1,&m);
    assert(memory[0]==0x57 && memory[BADGE_FB_SIZE+1]==0x57);
    unsigned ink=0;
    for (int i=1;i<=BADGE_FB_SIZE;i++) ink+=memory[i]!=255;
    assert(ink>350 && ink<BADGE_FB_SIZE);
    const char *dir=getenv("INK_FRAMES");
    if(dir && name){
        char p[512];snprintf(p,sizeof p,"%s/%s.raw",dir,name);
        FILE *f=fopen(p,"wb");assert(f);assert(fwrite(memory+1,1,BADGE_FB_SIZE,f)==BADGE_FB_SIZE);fclose(f);
    }
}
#include "ink_gc16.h"
static void planes(const char *name,bool gray)
{
#ifdef INK_LAYOUT_TEST
    nb=0;case_count++;
#endif
    memory[0]=memory[BADGE_FB_SIZE+1]=0x5a;
    uint8_t *high=memory+1,*low=ui_render_panel(high,&m);
    assert(memory[0]==0x5a && memory[BADGE_FB_SIZE+1]==0x5a && !!low==gray);
    ink_gc16_t *gc=ui_gc16_plane(low);
    assert(!!gc==(gray && m.gc16_request && (m.status&1u)));
    if(low){
        assert(memcmp(high,low,BADGE_FB_SIZE));
        const char *dir=getenv("INK_FRAMES");
        if(dir && name){
            char p[512];snprintf(p,sizeof p,"%s/%s.%s",dir,name,gc?"g16":"g4");
            FILE *f=fopen(p,"wb");assert(f);
            assert(fwrite(high,1,BADGE_FB_SIZE,f)==BADGE_FB_SIZE);
            assert(fwrite(low,1,BADGE_FB_SIZE,f)==BADGE_FB_SIZE);
            if(gc)assert(fwrite(gc->fine,1,sizeof gc->fine,f)==sizeof gc->fine);
            fclose(f);
            if(gc && m.gc16_base){
                snprintf(p,sizeof p,"%s/%s_msb.raw",dir,name);
                f=fopen(p,"wb");assert(f);
                assert(fwrite(high,1,BADGE_FB_SIZE,f)==BADGE_FB_SIZE);
                fclose(f);
            }
        }
    }
    ui_release_plane(low);
}
static void key(button_t k){app_input(&m,k,false);}
static void le32(uint8_t *p,uint32_t n)
{for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(i*8));}
static void jacket_vectors(void)
{
    uint8_t raw[COVER_LIMIT]={0};
    const char *old=book_text;
    book_text="\xef\xbb\xbf\n  # 来自书中的标题 \r\n第一章\n空旷的山谷。";
    const char *title="山岚与远航者的长篇观测日记：在群山之巅追寻雪线中继站的信号";
    const char *author="山岚  /  冬季记录";
    app_media(&m);assert(!strcmp(book_card()->title,"来自书中的标题"));snap("shelf_auto");
    unsigned n=(unsigned)strlen(book_text),nt=(unsigned)strlen(title),na=(unsigned)strlen(author);
    memcpy(raw,"ICV1",4);le32(raw+8,n);
    le32(raw+12,badge_crc32(book_text,n));le32(raw+16,badge_crc32(book_text,n));
    raw[24]=(uint8_t)nt;raw[25]=(uint8_t)na;
    memcpy(raw+COVER_HEADER,title,nt);
    memcpy(raw+COVER_HEADER+nt,author,na);
    static const unsigned sides[][2]={{384,216},{361,361},{105,400},{1,400},{384,1},{384,400},{0,0}};
    static const char *const name[]={"shelf_wide","shelf_square","shelf_slim",NULL,NULL,NULL,"shelf_title"};
    for(unsigned k=0;k<sizeof sides/sizeof *sides;k++){
        unsigned w=sides[k][0],h=sides[k][1],pitch=(w+7)/8;
        le32(raw+20,w+(h<<16));
        unsigned start=COVER_HEADER+nt+na;
        test_cover=raw;test_cover_len=start+h*pitch;
        memset(raw+start,255,h*pitch);
        for(unsigned j=0;j<h;j++)for(unsigned i=0;i<w;i++){
            int x=(int)i-(int)(w/2),y=(int)j-(int)(h/2);
            int r=(int)(w<h?w:h)*3/8;
            if((x*x+y*y<=r*r && x*x+y*y>r*r/2) || i==0 || i+1==w || j==0 || j+1==h ||
               (i<w/8 && (i+j)%12<5))
                raw[start+j*pitch+i/8]&=~(128u>>(i%8));
        }
        le32(raw+4,badge_crc32(raw+8,test_cover_len-8));
        app_media(&m);
        const book_card_t *b=book_card();
        assert(b->custom && b->width==w && b->height==h && !strcmp(b->title,title) && !strcmp(b->author,author));
        snap(name[k]);
        for(unsigned j=0;j<h;j++)for(unsigned i=0;i<w;i++){
            unsigned dx=(480-w)/2+i,dy=353-h/2+j;
            unsigned got=memory[1+dy*60+dx/8]>>(7-dx%8)&1;
            assert(got==((raw[start+j*pitch+i/8]>>(7-i%8))&1));
        }
        raw[4]^=1;app_media(&m);assert(!b->custom && !b->pixels);
        raw[4]^=1;
    }
    for(unsigned k=0;k<5;k++){
        uint8_t copy[256];assert(test_cover_len<sizeof copy);
        memcpy(copy,raw,test_cover_len);
        unsigned len=test_cover_len;
        if(k==0)raw[8]^=1;
        if(k==1)raw[12]^=1;
        if(k==2)raw[COVER_HEADER]=0xf6;
        if(k==3)le32(raw+20,65535u);
        if(k==4)test_cover_len--;
        le32(raw+4,badge_crc32(raw+8,test_cover_len-8));
        app_media(&m);assert(!book_card()->custom);
        test_cover_len=len;memcpy(raw,copy,len);
    }
    book_text=old;test_cover=NULL;test_cover_len=0;
    app_media(&m);
    puts("PASS ICV1 exact pixels, wide/square/tall, 1px extremes, long title, text-only and malformed fallback");
}
static bool yield_cover(void *ctx)
{
    unsigned *remaining=ctx;
    return !--*remaining;
}
static void read_controls(void)
{
    key(KEY_OK);assert(m.view==BOOK_MENU && book_sections());
    key(KEY_PREV);key(KEY_OK);assert(m.view==BOOK_INFO);
    key(KEY_BACK);assert(m.view==BOOK_MENU && m.focus==6);
    key(KEY_PREV);key(KEY_OK);assert(m.view==ROOT && !book_total());
    static char text[2097153];
    char *p=text;
    for(int i=1;i<=17;i++){
        p+=sprintf(p,i==4?"## 标点与长篇「最特别的地方」，在哪里？%d\n":
                   i==5?"Chapter %d  A story of winter in the woods\n":"第%d章　雪中的脚印\n",i);
        if(i==1)p+=sprintf(p,"\n　　天刚亮，村口的石桥上就有了两行脚印。一行往东，另一行踩着它的边缘，转向河谷。\n"
            "　　我站在桥头往下看。昨夜的雪把两岸铺得很平，只剩水中央露出一块青石。\n"
            "　　风顺着河面吹过来，带着松木的气味。远处有人推开窗子，积雪簌簌地落在屋檐下。\n"
            "　　我把围巾往上拉了拉，循着那行更浅的脚印，沿河向山里走去。\n　　过了第一道弯，树枝间响起几声短促的鸟鸣。一阵风吹来，细小的雪粒落在我的袖口。\n");
        else for(unsigned j=0;j<23;j++)p+=sprintf(p,"一条通往远山的路。%u\n",j);
    }
    book_text=text;key(KEY_OK);assert(book_page()==1 && book_sections()==17);
    snap("prose_default");key(KEY_OK);key(KEY_OK);key(KEY_NEXT);snap("prose_layout");
    key(KEY_BACK);key(KEY_BACK);assert(m.view==READING && book_style().size==24);
    key(KEY_AUTO);assert(book_page()==2 && book_pending());
    key(KEY_SOUND);assert(book_page()==1);
    key(KEY_OK);for(int i=0;i<3;i++)key(KEY_NEXT);snap("book_tools");
    key(KEY_OK);assert(m.view==BOOK_CONTENTS && m.focus==1);
    key(KEY_NEXT);key(KEY_NEXT);key(KEY_NEXT);snap("book_toc");
    key(KEY_AUTO);assert(m.focus==10);snap("book_toc2");
    key(KEY_AUTO);key(KEY_AUTO);assert(m.focus==17);
    key(KEY_OK);assert(m.view==READING && book_page()==book_section(16,NULL));
    key(KEY_OK);for(int i=0;i<4;i++)key(KEY_NEXT);
    key(KEY_OK);assert(m.view==BOOK_SEEK && m.place==10);snap("book_seek");
    key(KEY_BACK);assert(m.view==BOOK_MENU && m.focus==4);
    key(KEY_PREV);key(KEY_OK);assert(m.focus==17 && m.view==BOOK_CONTENTS);
    key(KEY_NEXT);assert(m.focus==0);snap("book_toc0");key(KEY_OK);key(KEY_BACK);
    assert(m.view==BOOK_CONTENTS);key(KEY_OK);
    key(KEY_SOUND);assert(m.page_pick==1 && m.place==1 && book_page()>1);
    key(KEY_NEXT);key(KEY_OK);assert(m.note && m.view==BOOK_SEEK);snap("book_zero");
    key(KEY_SOUND);key(KEY_PREV);key(KEY_OK);assert(book_page()==2 && m.view==READING);
    key(KEY_BACK);
    memset(text,'\n',sizeof(text)-1);text[0]='A';text[sizeof(text)-1]=0;
    key(KEY_OK);assert(!book_sections() && book_total()>100000);
    key(KEY_AUTO);assert(book_page()==11);key(KEY_OK);
    for(int i=0;i<3;i++)key(KEY_NEXT);
    key(KEY_OK);assert(m.view==BOOK_SEEK && m.place==100000u);
    for(unsigned i=0;i<6;i++){key(KEY_NEXT);snap(NULL);if(i!=5)key(KEY_OK);}
    assert(m.place==1 && m.page_pick==999900);snap("book_invalid");
    key(KEY_OK);assert(m.note && m.view==BOOK_SEEK && m.place==100000);
    key(KEY_AUTO);assert(m.page_pick==book_total() && m.place==1);snap("book_6digit");
    key(KEY_OK);assert(book_page()==book_total());snap("book_last");
    key(KEY_BACK);
    p=text;
    for(int j=0;j<4097;j++)p+=sprintf(p,"第%d章　新的一天\n",j+1);
    key(KEY_OK);assert(book_sections()==4096 && book_partial_index());
    key(KEY_OK);for(int i=0;i<3;i++)key(KEY_NEXT);
    key(KEY_OK);key(KEY_PREV);key(KEY_PREV);
    assert(m.view==BOOK_CONTENTS && m.focus==4096);snap("book_max");
    key(KEY_BACK);key(KEY_BACK);key(KEY_BACK);
    assert(!book_total() && m.view==ROOT);book_text=NULL;
    extern unsigned fixture_books;
    fixture_books=8;
    app_media(&m);
    extern unsigned preview_reads;
    assert(book_count()==8 && !preview_reads);snap("books_shelf");
    assert(book_jacket_pending(0,1));
    unsigned after=1;
    assert(book_jacket_try(0,1,yield_cover,&after)==(BOOK_PREVIEW_YIELD|BOOK_PREVIEW_MORE));
    assert(!preview_reads && !book_jacket(0)->pixels && book_jacket_pending(0,1));
    extern bool mock_preview_io;
    mock_preview_io=true;
    assert(book_jacket_prime(NULL,NULL)==(BOOK_PREVIEW_READ|BOOK_PREVIEW_YIELD|BOOK_PREVIEW_MORE));
    assert(preview_reads==1 && !book_jacket(0)->pixels && book_jacket_pending(0,1));
    mock_preview_io=false;
    after=3;
    assert(book_jacket_prime(yield_cover,&after)==(BOOK_PREVIEW_READ|BOOK_PREVIEW_YIELD|BOOK_PREVIEW_MORE));
    assert(preview_reads==2 && !book_jacket(0)->pixels && book_jacket_pending(0,1));
    preview_reads=0;
    assert(book_jacket_prime(NULL,NULL)==(BOOK_PREVIEW_READ|BOOK_PREVIEW_IMAGE));
    assert(!book_jacket_pending(0,1) && !book_jacket_prime(NULL,NULL));
    assert(preview_reads==1 && !book_total() && book_jacket(0)->custom);
    assert(!book_jacket_step(0,1) && preview_reads==1);
    snap("books_front");
    key(KEY_OK);assert(m.view==BOOK_LIST);snap("books_list");
    for(unsigned i=0;i<6;i++){
        unsigned flags=book_jacket_step(m.focus,6);
        assert((flags&BOOK_PREVIEW_READ) && preview_reads==2+i);
        assert((flags&BOOK_PREVIEW_DRAW)==(i==5?BOOK_PREVIEW_DRAW:0u));
    }
    assert(!book_jacket_step(1,6) && !book_total());
    snap("books_thumbs");
    key(KEY_AUTO);assert(m.focus==6);snap("books_last");
    /* Row six shares row zero's cache slot. Simulate a wheel edge in
     * the decoder. Keep the old cover and retry on the next idle pass. */
    const uint8_t *old_pixels=book_jacket(0)->pixels;
    after=3;
    assert(book_jacket_try(6,6,yield_cover,&after)==
           (BOOK_PREVIEW_YIELD|BOOK_PREVIEW_MORE|BOOK_PREVIEW_READ));
    assert(book_jacket_pending(6,6) && !book_jacket(6));
    assert(old_pixels && book_jacket(0)->pixels==old_pixels);
    assert(book_jacket_step(6,6)&BOOK_PREVIEW_MORE);
    assert(book_jacket_step(7,6)&BOOK_PREVIEW_DRAW);
    assert(book_jacket(6) && book_jacket(7) && !book_jacket(1));
    assert(!book_jacket_step(8,6) && !book_jacket_step(0,0) && !book_jacket_step(1,8));
    snap("books_tail");
    extern unsigned skip_requests;
    extern bool mock_body_io;
    const uint8_t *chosen=book_jacket(7)->pixels;
    assert(chosen);
    unsigned saved=skip_requests;
    key(KEY_NEXT);key(KEY_OK);assert(m.view==READING && book_sections()==2);
    assert(skip_requests==saved+1 && book_card()->pixels==chosen);
    snap("books_open");
    key(KEY_BACK);assert(m.view==BOOK_LIST && m.focus==7);
    unsigned recent=0;
    assert(book_recent_page(7,&recent)==1 && recent>=1 && !book_recent_page(0,NULL));
    snap("books_resume");
    extern unsigned fixture_windows,fixture_links;
    fixture_windows=3;fixture_links=1;
    key(KEY_OK);assert(m.view==READING && book_parts()==3 && book_links()==5 && book_sections());
    key(KEY_AUTO);assert(book_part()==1 && book_page()>1);
    unsigned held=book_page();
    key(KEY_OK);for(int i=0;i<3;i++)key(KEY_NEXT);snap("publisher_tools");key(KEY_OK);
    assert(m.view==BOOK_LINKS && m.focus==1);snap("publisher_toc");
    key(KEY_NEXT);key(KEY_OK);assert(m.view==BOOK_LINKS && m.note && book_page()==held && book_part()==1);
    key(KEY_NEXT);key(KEY_OK);assert(m.view==READING && book_part()==2 && book_page()==1);
    key(KEY_AUTO);assert(book_part()==3 && book_page()==1);
    key(KEY_SOUND);assert(book_part()==2 && book_page()==1);
    key(KEY_BACK);assert(m.view==BOOK_LIST);
    fixture_windows=fixture_links=0;
    assert(skip_requests==saved+6 && book_card()->pixels==chosen);
    /* A failed open cannot consume the cached cover. Keep only one
     * owner, even across reassignment of the same direct-mapped slot. */
    assert(book_show_front(6) && book_jacket(7)->pixels==chosen);
    mock_body_io=true;
    assert(!book_select(7) && book_jacket(7)->pixels==chosen && !book_total());
    mock_body_io=false;
    assert(book_select(7) && book_card()->pixels==chosen);
    assert(book_jacket_step(1,1)&BOOK_PREVIEW_IMAGE);
    assert(book_card()->pixels==chosen && book_jacket(1)->pixels!=chosen);
    const uint8_t *neighbour=book_jacket(1)->pixels;
    assert(book_select(1) && book_card()->pixels==neighbour && !book_jacket(7));
    book_close();
    /* A card edge can arrive after the last successful file read.
     * Don't apply either the old preview or a saved position. */
    extern uint32_t *mock_body_swap;
    assert(book_jacket(2) && book_jacket(2)->pixels);
    mock_body_swap=&fixture_epoch;
    assert(!book_select(2) && !book_total() && !book_pending());
    mock_body_swap=NULL;
    assert(!book_jacket(2) && !book_card()->pixels);
    book_close();
    puts("PASS reuse selected cover across open, segment switches, failed open, conflicting slots and card swap");
    key(KEY_BACK);assert(m.view==ROOT);
    fixture_books=0;
    app_media(&m);assert(!book_count());
    puts("PASS multi-book shelf, list, jump, open, return, rescan");

}
/* A stale, warming, cooling, adjusted or missing BME690 must not be
 * polled even as a side effect of the speed dialog. Exercise the same
 * eligibility predicate before a frame and on same-session replay. */
static void independent_speed(void)
{
    const env_report_t saved=mock_report;
    const env_report_t cases[]={
        {.serial=0},{.serial=1,.recovering=true},{.serial=2,.adjusting=true},
        {.serial=3,.climate=CLIMATE_WAIT},{.serial=4,.climate=CLIMATE_HELD,.env={.valid=true,.rh_centi=9999}},
        {.serial=5,.raw_temp_centi=-1020,.env={.valid=true,.temp_centi=-620}},
        {.serial=6,.raw_temp_centi=4350,.env={.valid=true,.temp_centi=4230},.q={.temp_ok=true,.temp_centi=4300}},
        {.serial=7,.env={.valid=false},.q={.temp_ok=false}}
    };
    unsigned queries=test_air_queries,ran=0;
    for(unsigned c=0;c<sizeof cases/sizeof *cases;c++){
        for(unsigned usb=0;usb<2;usb++)for(unsigned i=0;i<3*QUICK_PROFILES;i++){
            mock_report=cases[c];
            model_t h={.now=UINT32_MAX-40,.status=usb,.mv=usb?0:3400,.view=PURGE_PROMPT,
                .page=HUB_PAGE,.prefs={.idle=i%IDLE_COUNT}};
            assert(app_trial_ok(&h) && !app_trial_status(&h));
            app_input(&h,KEY_OK,false);
            assert(h.view==PURGE_PROMPT && !h.purge_request);
            app_input(&h,KEY_OK,true);
            assert(h.purge_request && h.view==DISPLAY_OPTIONS && h.focus==DISPLAY_PURGE);
            assert(!h.note && app_trial_ok(&h));
            h.status=0;h.mv=3399;assert(!app_trial_ok(&h));
            h.mv=4501;assert(!app_trial_ok(&h));ran++;
        }
    }
    assert(test_air_queries==queries && ran==144);
    mock_report=saved;
    puts("PASS 144 deep clean approvals independent of BME690, zero air polls, fresh confirmation and supply limits");
}
static bool trend_ink(unsigned x,unsigned y)
{
    return !(memory[1+y*60+x/8]&(128u>>(x%8)));
}
static void trend_vectors(void)
{
    /* Start near both a ring wrap and the 32-bit millisecond wrap. */
    static model_t saved;
    saved=m;
    m.page=ENV_PAGE;m.view=TREND;m.focus=0;m.next=HISTORY_POINTS-1;
    reading_t v={true,GAS_VALID,2120,5100,101200,128400};
    m.now=UINT32_MAX-225000;
    snap("trend_empty");
    app_sample(&m,m.now,v,true);
    snap("trend_one");
    assert(trend_ink(240,360) && !trend_ink(240,365));
    m.now+=300000;
    app_sample(&m,m.now,v,true);
    snap("trend_pair");
    assert(trend_ink(40,364) && trend_ink(440,360) && trend_ink(215,365));
    v.temp_centi+=15;
    m.now+=300000;app_sample(&m,m.now,v,true);
    snap("trend_three");
    m.now+=300000;app_sample(&m,m.now,(reading_t){0},true);
    m.now+=300000;v.temp_centi+=20;app_sample(&m,m.now,v,true);
    m.now+=300000;v.temp_centi-=8;app_sample(&m,m.now,v,true);
    m.now+=90000;
    snap("trend_sparse");
    /* x=200..360 covers the missing reading, leaving only grid marks. */
    for(unsigned y=232;y<500;y++)if((y-229)%68)assert(!trend_ink(280,y));
    m.now+=900000;app_sample(&m,m.now,v,true);
    m.now+=300000;app_sample(&m,m.now,v,true);
    snap("trend_pause");
    for(unsigned y=232;y<500;y++)if((y-229)%68)assert(!trend_ink(320,y));
    for(unsigned i=0;i<288;i++){
        v.temp_centi=2110+(int)(i%43<=21?i%43:42-i%43)*4;
        v.gas_ohm=130000+i*350;
        m.now+=300000;app_sample(&m,m.now,v,true);
        if(i==11)snap("trend_short");
    }
    snap("trend_day");
    m.focus=2;snap("trend_gas");
    m.now+=86400000u;
    m.focus=0;snap("trend_stale");
    assert(trend_ink(240,360));
    m.now++;snap("trend_expired");
    assert(!trend_ink(240,360));
    m.view=ALT_VIEW;
    m.height=(elevation_t){.chart=true,.sampled=true,.observed=m.now,.count=1,.cursor=0};
    m.height.history[HEIGHT_HISTORY-1]=m.height.delta10=-2;
    snap("height_one");
    assert(trend_ink(240,439));
    m.height.count=3;m.height.cursor=2;m.height.history[0]=2;
    m.height.history[1]=m.height.delta10=1;
    snap("height_short");
    assert(trend_ink(40,477) && trend_ink(240,411) && trend_ink(440,423));
    m=saved;
}
int main(void)
{
#ifdef INK_STORY_FRAMES
    extern unsigned fixture_books;
    fixture_books=6;
    m.page=BOOK_PAGE;m.mv=3910;
    app_media(&m);
    assert(book_count()==6 && book_show_front(0));
    assert(book_jacket_step(0,1)&BOOK_PREVIEW_IMAGE);
    snap("lighthouse");
    assert(m.page==BOOK_PAGE && m.view==ROOT);
    m.status=1;key(KEY_AUTO);
    assert(m.view==GRAY_PROMPT && m.gc16_shelf && !m.gc16_request && m.focus==GOPT_FAST);
    snap("shelf16_prompt");planes(NULL,false);
    for(unsigned y=153;y<553;y++)for(unsigned x=48;x<432;x+=8)
        assert(memory[1+y*60+x/8]==255);
    static uint8_t paper[412*60];
    memcpy(paper,memory+1+150*60,sizeof paper);
    key(KEY_OK);assert(m.view==GRAY_PROMPT && !m.gc16_request);
    app_input(&m,KEY_OK,true);
    assert(m.view==ROOT && !m.gc16_shelf && m.gc16_request && !m.gc16_base && !m.cover_mode);
    planes("lighthouse16",true);
    key(KEY_AUTO);key(KEY_NEXT);snap("shelf16_base");planes(NULL,false);
    assert(!memcmp(paper,memory+1+150*60,sizeof paper));
    assert(!m.gc16_request && !m.gc16_base && m.focus==GOPT_BASE);
    key(KEY_BACK);assert(m.view==ROOT && !m.gc16_request && !m.gc16_base);
    key(KEY_AUTO);key(KEY_NEXT);app_input(&m,KEY_OK,true);
    assert(m.view==ROOT && m.gc16_request && m.gc16_base && !m.cover_mode);
    planes("lighthouse16base",true);
    m.status=0;key(KEY_AUTO);
    assert(!m.gc16_request && !m.gc16_base && m.focus==GOPT_FAST && m.note);
    key(KEY_PREV);assert(m.note && m.focus==GOPT_BASE);
    app_input(&m,KEY_OK,true);assert(m.view==GRAY_PROMPT && !m.gc16_request);
    key(KEY_NEXT);assert(m.note);key(KEY_BACK);assert(m.view==ROOT);
    m.prefs.image=COVER_SMOOTH;panel_apply(&m);
    planes("lighthouse_soft4",true);
    m.status=1;m.prefs.image=COVER_PURE;panel_apply(&m);
    planes("lighthouse_pure4",true);
    m.prefs.image=COVER_INK;panel_apply(&m);planes(NULL,false);
    m.prefs.image=COVER_SOFT;panel_apply(&m);
    assert(m.view==ROOT && m.cover_mode==COVER_SOFT);
    planes(NULL,false);
    key(KEY_OK);
    assert(m.view==BOOK_LIST);
    for(unsigned i=0;i<6;i++)book_jacket_step(0,6);
    snap("lighthouse_list");
    key(KEY_OK);
    assert(m.view==READING && book_sections()==3);
    snap("lighthouse_first");
    key(KEY_OK);key(KEY_PREV);key(KEY_OK);
    assert(m.view==BOOK_INFO && m.cover_mode==COVER_SOFT && book_card()->tone);
    m.status=1;key(KEY_AUTO);assert(m.view==GRAY_PROMPT && !m.gc16_request);
    key(KEY_OK);assert(m.view==GRAY_PROMPT && !m.gc16_request);
    snap("info16_prompt");
    for(unsigned y=157;y<417;y++)for(unsigned x=99;x<381;x++)
        assert(memory[1+y*60+x/8]&(128u>>(x&7)));
    app_input(&m,KEY_OK,true);assert(m.view==BOOK_INFO && m.gc16_request);
    planes("info16",true);m.gc16_request=false;
    snap("lighthouse_info");
    unsigned soft=badge_crc32(memory+1,BADGE_FB_SIZE);
    key(KEY_NEXT);assert(m.view==BOOK_INFO && m.cover_mode==COVER_SOFT);
    m.prefs.image=COVER_INK;panel_apply(&m);
    snap("lighthouse_ink");
    assert(soft!=badge_crc32(memory+1,BADGE_FB_SIZE));
    m.prefs.image=COVER_PURE;panel_apply(&m);planes("info_pure4",true);
    m.prefs.image=COVER_SMOOTH;panel_apply(&m);planes("info_soft4",true);
    m.prefs.image=COVER_SOFT;panel_apply(&m);snap(NULL);
    assert(m.cover_mode==COVER_SOFT && soft==badge_crc32(memory+1,BADGE_FB_SIZE));
    key(KEY_OK);assert(m.view==READING && book_page()==1);
    key(KEY_NEXT);snap("lighthouse_next");
    assert(book_total()==3);
    key(KEY_NEXT);snap("lighthouse_end");
    key(KEY_BACK);snap("lighthouse_return");
    key(KEY_BACK);snap("lighthouse_front");
    return 0;
#endif
    snap("boot_left");snap("boot_right");
    independent_speed();
    app_media(&m);assert(m.photo_count==3);m.mv=3910;
    reading_t v={true,GAS_VALID,2360,5100,101200,128400};
    trend_vectors();
    for(int i=0;i<288;i++){m.now+=300000;v.temp_centi=2350+(i%30)-15;app_sample(&m,m.now,v,true);}
    v.temp_centi=2360;app_sample(&m,m.now,v,false);snap("01air");
    m.air.q=(air_result_t){.enabled=true,.valid=true,.tvoc=true,.iaq10=500,.tvoc_ppb=50};
    m.air.odor=(odor_view_t){.state=ODOR_LEARN,.learning=63};
    snap("air_calibrate");assert(!iaq_ready(&m.air.q)&&!tvoc_ready(&m.air.q));
    m.air.q.control=AIR_TIMING_WARNING;m.air.q.valid=false;
    snap("air_delayed");assert(!iaq_ready(&m.air.q));
    m.air.q.control=0;m.air.q.valid=true;
    m.air.q.stabilized=m.air.q.run_in=true;m.air.q.accuracy=3;m.air.q.tvoc_accuracy=2;
    m.air.q.iaq10=786;m.air.q.tvoc_ppb=174;
    m.air.q.eco2=true;m.air.q.eco2_accuracy=2;m.air.q.eco2_ppm=824;
    m.air.odor=(odor_view_t){.state=ODOR_BACKGROUND,.delta=12,.limit=60,.events=2};
    m.status=3;
    m.sulfur_attempt=m.sulfur_valid=true;m.sulfur_score=84;m.sulfur_at=m.now-123000;
    {
        model_t prev=m;
        m.air.study=(od_panel_t){.present=1,.fast={24,14,OD_EVENT,100},.slow={6,16,OD_QUIET,100},.fast_events=1};
        snap("OD_home_fast");
        m.page=NOSE_PAGE;snap("OD_fast");
        m.air.study.fast=(od_scale_t){4,14,OD_QUIET,100};
        m.air.study.slow=(od_scale_t){22,16,OD_EVENT,100};m.air.study.slow_events=1;
        snap("OD_slow");
        m.air.study.fast.state=OD_CLIMATE;snap("OD_climate");
        m.air.study.fast.state=OD_LEARN;m.air.study.fast.learn=54;
        m.air.study.slow.state=OD_LEARN;m.air.study.slow.learn=27;
        snap("OD_learn");
        m.air.study.fast.state=OD_QUIET;m.air.study.shifted=1;
        m.air.study.slow.state=OD_WATCH;snap("OD_shift");
        m.air.study.shifted=0;
        assert(od_notice(&m.air.study)==OP_WATCH);
        snap("OD_watch");
        m=prev;
    }
    snap("air_usb210");m.status=1;snap("air_idle210");m.status=0;snap("air_bat210");
    m.sulfur_auto=true;snap("air_scan210");m.sulfur_auto=false;
    m.previous_air=m.air;m.previous_air.env=m.env;m.previous_air.published=m.now-47000;
    m.hold_air=true;m.env.gas=GAS_COOLING;m.air=(env_report_t){0};
    snap("air_hold");m.view=TREND;m.focus=4;snap("trend_hold");m.view=ROOT;
    m.now+=140000;snap("air_hold_three");m.now-=140000;
    m.now+=210000;snap("air_expired");
    m.now-=210000;m.air=m.previous_air;m.env=m.air.env;m.hold_air=false;
    {
        model_t original=m;
        m.hold_gas=true;
        m.previous_air.published=m.now-543000;
        m.previous_air.q.tvoc_ppb=3874;
        m.air=(env_report_t){.serial=81,.climate=CLIMATE_OK,.recovering=true,
           .env={true,GAS_COOLING,1991,4408,102481,0}};
        m.env=m.air.env;
        assert(app_gas_held(&m) && !app_full_held(&m));
        snap("air_climate_live");m.view=TREND;m.focus=5;snap("air_tvoc_prior");m.view=ROOT;
        m.now+=58000;assert(!app_gas_held(&m) && !app_air_bucket(&m));
        snap("air_gas_expired");
        m=original;
        m.air.q.tvoc_ppb=3874;m.air.q.eco2_ppm=3491;m.air.q.iaq10=2013;
        snap("air_outside");m.view=TREND;m.focus=5;snap("air_tvoc_outside");
        m=original;
    }
    {
        model_t keep=m;
        m.status=3;m.air.odor.state=ODOR_LEARN;
        m.air.q.iaq10=2345;m.air.q.accuracy=2;m.air.q.tvoc_ppb=2311;
        m.air.filtered=true;m.air.index10=2307;m.air.ppb=2260;
        m.env=(reading_t){true,GAS_VALID,2500,5156,101745,34482};
        m.air.env=m.env;
        snap("air_index");m.focus=4;m.view=TREND;snap("air_index_raw");m.view=ROOT;
        m.height.reference=102345.f;m.height.reference_at=m.now;m.height.reference_type=HEIGHT_QNH;
        snap("air_qnh");
        m.now+=10800000;snap("air_ref_expired");
        m.height.reference_type=HEIGHT_LOCAL;m.height.local_pa=m.env.pressure_pa;
        m.height.reference_at=m.now;m.height.local_height10=3658;
        snap("air_local");
        m.env.pressure_pa=0;snap("air_pressure_bad");
        m.env.valid=false;snap("air_pressure_none");
        m=keep;m.status=3;m.air.q.iaq10=1774;m.air.q.accuracy=2;m.air.q.tvoc_ppb=1785;
        m.air.filtered=true;m.air.index10=2104;m.air.ppb=2133;m.air.odor.state=ODOR_LEARN;
        m.env=(reading_t){true,GAS_VALID,2359,5555,101753,41898};m.air.env=m.env;
        snap("air_gap_down");
        m.air.index10=1999;m.air.q.iaq10=2005;snap("air_gap_up");
        m=keep;m.page=NOSE_PAGE;snap("nose_recent");
        m.now+=900000u;snap("nose_expired");m.air_only=true;snap("nose_manual");
        m=keep;
    }
    /* Replay the field report. A two-character grade becomes a single
     * glyph and the right cell moves by one RH tick on the next frame. */
    {
        model_t keep=m;
        m.status=1;m.mv=4270;
        m.air.odor.state=ODOR_BACKGROUND;
        m.air.filtered=false;m.air.q.accuracy=3;m.air.q.eco2_ppm=1625;
        m.air.q.tvoc_ppb=671;
        m.env=(reading_t){true,GAS_VALID,2190,4790,101720,50500};
        m.air.env=m.env;
        m.air.q.iaq10=m.air.index10=1510;snap("desk_151");
        m.air.q.iaq10=m.air.index10=1380;snap("desk_138");
        m.env.rh_centi=4800;m.air.env=m.env;
        m.air.q.tvoc_ppb=674;m.air.q.eco2_ppm=1658;snap("desk_138_next");
        m=keep;
    }
    snap("air_ready");assert(iaq_ready(&m.air.q)&&tvoc_ready(&m.air.q));
    {
        model_t keep=m;
        const unsigned edges[]={0,504,505,1004,1005,1504,1505,2004,2005,2504,2505,3504,3505,5000};
        for(unsigned i=0;i<sizeof edges/sizeof *edges;i++){
            m.air.q.iaq10=m.air.index10=edges[i];
            char label[40];snprintf(label,sizeof label,"iaq_%04u",edges[i]);
            snap(label);
        }
        m=keep;
    }
    m.air.post_scan=true;m.air.filtered=true;m.air.index10=858;m.air.ppb=208;
    snap("air_taper");m.view=TREND;m.focus=4;snap("trend_taper");
    m.focus=5;m.air.q.tvoc_ppb=10000000;snap("trend_taper_tvoc");m.view=ROOT;
    m.air.post_scan=false;m.air.filtered=false;
    m.air.q.iaq10=3880;m.air.q.tvoc_ppb=123456;
    m.env.temp_centi=-4000;m.env.rh_centi=10000;m.env.gas_ohm=110000000;
    snap("air_max");m.env=v;
    for(int i=0;i<288;i++){
        m.now+=300000;
        m.air.q.iaq10=560+(i%27)*7+(i>125&&i<155?390:0);
        m.air.q.has_static=true;m.air.q.static_accuracy=2;
        m.air.q.static10=781+(i%53)*7+(i>130 && i<160?250:0);
        m.air.q.eco2_ppm=560u+(i%35)*12u+(i>123 && i<155?300u:0u);
        m.air.q.tvoc_ppb=90+(i%27)*2+(i>125&&i<155?320:0);
        m.air.q.valid=i<89||i>99;
        app_sample(&m,m.now,v,true);
    }
    key(KEY_OK);assert(m.focus==4);snap("air_iaq_trend");
    key(KEY_NEXT);assert(m.focus==5);snap("air_tvoc_trend");
    key(KEY_NEXT);assert(m.focus==6);snap("air_static_trend");
    m.air.q.static10=10000000;snap(NULL);
    m.air.q.static_accuracy=0;snap(NULL);
    key(KEY_NEXT);assert(m.focus==7);snap("air_eco2_trend");
    m.air.q.eco2_ppm=1000000u;snap(NULL);
    m.air.q.eco2_accuracy=0;assert(!eco2_ready(&m.air.q));snap("air_eco2_pending");
    m.air.q.eco2_accuracy=2;m.air.q.eco2_ppm=824;
    key(KEY_NEXT);assert(m.focus==0);key(KEY_BACK);
    m.air=(env_report_t){0};
    m.env.gas=GAS_HEATING;snap(NULL);
    m.env.gas=GAS_COOLING;snap(NULL);
    m.env.gas=GAS_INVALID;snap(NULL);
    m.env=v;
    strcpy(m.now_playing,"The truth that you leave\nPianoboy高至豪");
    m.music=1;snap("32buffer");
    m.music=2;snap("33playing");m.music=8;snap("34scope");
    m.music=0;
    key(KEY_OK);snap("07history");
    for(int j=0;j<4;j++){key(KEY_NEXT);snap(NULL);}
    key(KEY_OK);assert(m.sample_request);key(KEY_BACK);key(KEY_NEXT);
    /* Stock screens used by the clients show only the two built-in pictures. */
    m.photo_count=2;snap("02photo");key(KEY_OK);snap("gallery_orbit");
    const char *const orbit[]={"gallery_orbit","orbit_matte","orbit_print","orbit_reverse"};
    for(unsigned j=1;j<4;j++){m.frame_style=j;snap(orbit[j]);}
    m.frame_style=0;
    key(KEY_NEXT);snap("08album");
    m.frame_gray=GRAY_PURE;planes(NULL,false);
    m.frame_gray=GRAY_SMOOTH;planes("relay_aa",true);
    m.frame_gray=GRAY_OFF;
    key(KEY_SOUND);assert(m.view==FRAME_OPTIONS && !m.auto_photo);snap("frame_options");
    const char *const names[]={"frame_full","frame_matte","frame_print","frame_reverse"};
    for(unsigned j=1;j<=4;j++){
        key(KEY_OK);assert(m.frame_style==j%4);snap(NULL);key(KEY_BACK);assert(m.view==ALBUM);snap(names[j%4]);
        if(j<4)key(KEY_SOUND);
    }
    key(KEY_BACK);snap("gallery_relay");m.photo_count=3;key(KEY_OK);key(KEY_NEXT);snap("09bad");
    static uint8_t gray[PHOTO_PACKED]="BKG4\xe0\x01\x20\x03";
    gray[12]=PRINT_ATKINSON;
    for(unsigned y=0;y<800;y++)for(unsigned x=0;x<480;x+=2){
        int dx=(int)x-210,dy=(int)y-310;
        unsigned t=dx*dx+dy*dy<169*169?(x*15)/480:y*15/799;
        if(y>610)t=(x/30);
        gray[16+(y*480+x)/2]=(uint8_t)(17*t);
    }
    le32(gray+8,badge_crc32(gray+12,PHOTO_PACKED-12));
    fixture_photo=gray;m.ids[0]=1;
    const char *const methods[]={"gray_default","gray_diffuse","gray_bayer","gray_atkinson","gray_ink"};
    snap(methods[0]);
    for(unsigned j=1;j<=PRINT_COUNT;j++){
        key(KEY_SOUND);key(KEY_NEXT);key(KEY_OK);assert(m.frame_tone==j-1);
        snap(j==3?"frame_bayer":NULL);key(KEY_NEXT);key(KEY_OK);assert(m.view==ALBUM);
        snap(methods[j-1]);
    }
    key(KEY_SOUND);key(KEY_NEXT);key(KEY_OK);
    assert(m.view==FRAME_OPTIONS && m.frame_gray==GRAY_PURE);
    snap("frame_four");planes(NULL,false);
    {
        unsigned saved=m.status;
        m.status=0;key(KEY_AUTO);assert(m.view==GRAY_PROMPT && m.note);
        snap("gray16_power");planes(NULL,false);
        app_input(&m,KEY_OK,true);assert(m.view==GRAY_PROMPT && !m.gc16_request);
        key(KEY_BACK);assert(m.view==FRAME_OPTIONS && m.focus==1);
        m.status=1;key(KEY_AUTO);assert(m.view==GRAY_PROMPT && !m.note);
        key(KEY_OK);assert(m.view==GRAY_PROMPT && !m.gc16_request);
        snap("gray16_prompt");
        /* The local camera check may use the lettering on the chooser
         * even with a binary undercoat between that page and the ramp. */
        uint8_t strip[53*60];
        memcpy(strip,memory+1+442*60,sizeof strip);
        key(KEY_NEXT);assert(m.view==GRAY_PROMPT && m.focus==GOPT_BASE);
        snap("gray16_base");
        assert(!memcmp(strip,memory+1+442*60,sizeof strip));
        key(KEY_PREV);assert(m.view==GRAY_PROMPT && m.focus==GOPT_FAST);
        app_input(&m,KEY_OK,true);assert(m.view==ALBUM && m.gc16_request && m.frame_gray==GRAY_PURE);
        planes("gray16",true);
        key(KEY_SOUND);assert(!m.gc16_request && m.view==FRAME_OPTIONS);
        m.status=saved;
    }
    key(KEY_BACK);
    planes("gray_pure4",true);
    key(KEY_SOUND);key(KEY_NEXT);key(KEY_OK);key(KEY_NEXT);key(KEY_OK);
    assert(m.view==ALBUM && m.frame_gray==GRAY_SMOOTH);
    planes("gray_soft4",true);
    for(unsigned k=1;k<FRAME_COUNT;k++){m.frame_style=k;planes(NULL,true);}
    m.frame_style=0;
    m.gray_fault=true;planes(NULL,false);m.gray_fault=false;
    m.quick_pages=3;planes(NULL,false);m.quick_pages=0;
    key(KEY_AUTO);assert(m.auto_photo);planes(NULL,false);
    key(KEY_AUTO);assert(!m.auto_photo);planes(NULL,true);
    key(KEY_BACK);snap("gray_shelf");planes(NULL,false);key(KEY_OK);
    gray[16]^=1;snap("gray_corrupt");planes(NULL,false);
    fixture_photo=NULL;
    for(unsigned i=0;i<3;i++){
        m.ids[0]=(uint8_t)(100+i);snap(i?i==1?"tf_portrait":"tf_line":"tf_landscape");
        planes(i?NULL:"local_soft4",true);
        key(KEY_BACK);snap(i?NULL:"tf_preview");key(KEY_OK);
    }
    m.ids[0]=1;m.frame_gray=GRAY_OFF;
    puts("PASS BKG4, CRC rejection, four print methods, full, matte, caption and negative");
    key(KEY_AUTO);assert(m.auto_photo);key(KEY_BACK);key(KEY_NEXT);
    key(KEY_AUTO);assert(m.view==TRANSCRIBE && !m.focus);snap("28words");
    key(KEY_OK);assert(voice==VOICE_LISTENING && !used_pc);
    key(KEY_NEXT);assert(!m.focus);voice=VOICE_MISS;snap("29miss");
    key(KEY_NEXT);key(KEY_OK);assert(voice==VOICE_IDLE && m.note && m.focus==1);
    reply_append(&fixture,"u");reply_append(&fixture,"\xcc\x88");reply_append(&fixture,"\xcc\x8c");
    assert(fixture.cols==2 && fixture.used==2 && !strcmp(fixture.row[0],"ǚ"));
    memset(&fixture,0,sizeof fixture);
    reply_append(&fixture,"甲乙丙丁戊己庚辛壬癸一二三四五六Xa");reply_append(&fixture,"\xcc\x84");
    assert(fixture.cols==3 && fixture.lines==2 && !strcmp(fixture.row[1],"Xā"));
    memset(&fixture,0,sizeof fixture);
    reply_append(&fixture,"一二三四五六七八九十一二三四五六七");
    reply_append(&fixture,"，八。");
    assert(fixture.lines==2 && !strcmp(fixture.row[1],"七，八。"));
    memset(&fixture,0,sizeof fixture);
    reply_append(&fixture,"🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿🌿");
    assert(fixture.lines==2 && strlen(fixture.row[0])==68 && strlen(fixture.row[1])==4);
    memset(&fixture,0,sizeof fixture);
    wifi=m.bridge=true;m.note=NULL;snap("30pc");key(KEY_OK);assert(used_pc && voice==VOICE_LISTENING);
    voice=VOICE_DONE;snap("31text");key(KEY_BACK);assert(voice==VOICE_IDLE && m.view==ROOT);
    wifi=m.bridge=false;
    snap("10offline");key(KEY_OK);assert(m.view==PAIR && m.pair_from_voice);
    key(KEY_BACK);assert(m.page==VOICE_PAGE && m.view==ROOT && !m.manage_open && !m.pair_from_voice);
    key(KEY_OK);assert(m.view==PAIR);key(KEY_HOME);
    assert(m.page==ENV_PAGE && !m.pair_from_voice && !m.manage_open);
    key(KEY_NEXT);key(KEY_NEXT);wifi=true;assert(!m.bridge);
    voice=VOICE_BIND;snap("35bind");
    voice=VOICE_READY;snap("36ready");
    assert(voice_options_save(ASSIST_PRESS));snap("wake_button");
    test_speaker=false;snap("wake_key_silent");test_speaker=true;
    assert(voice_options_save(0u));m.bridge=true;snap("wake_bridge");m.bridge=false;
    voice=VOICE_STARTING;snap("wake_start");voice=VOICE_READY;
    assert(test_speaker);key(KEY_SOUND);assert(!test_speaker && m.page==VOICE_PAGE);
    key(KEY_SOUND);assert(test_speaker && m.page==VOICE_PAGE);
    voice=VOICE_ERROR;snap("37failed");
    voice=VOICE_IDLE;snap("38direct");
    static uint8_t landing[BADGE_FB_SIZE];
    memcpy(landing,memory+1,sizeof landing);
    test_speaker=false;snap("chat_silent");
    /* Toggling audio should not redraw the face, caption or Wi-Fi mark. */
    assert(!memcmp(landing,memory+1,720*60));
    assert(memcmp(landing+720*60,memory+1+720*60,80*60));
    for(unsigned y=720;y<800;y++)assert(!memcmp(landing+60*y,memory+1+60*y,40));
    voice=VOICE_LISTENING;snap("chat_listen");test_speaker=true;
    /* A change from standby to listening can change the face, but not
     * the outer circle of the emoji. */
    assert(mark_ink(120,144,240,236)>9000u);
    assert(!memcmp(landing+144*60,memory+1+144*60,46*60));
    for(unsigned y=144;y<380;y++){
        unsigned at=y*60+15;
        assert(!memcmp(landing+at,memory+1+at,5));
        assert(!memcmp(landing+at+25,memory+1+at+25,5));
    }
    assert(memcmp(landing+190*60,memory+1+190*60,144*60));
    voice=VOICE_THINKING;fixture_progress=CHAT_WAIT;snap("chat_wait");
    reply_append(&question,"今天下午出门，需要带伞吗？");
    fixture_progress=CHAT_REASON;snap("chat_think");
    voice=VOICE_ERROR;snap("chat_interrupted");voice=VOICE_THINKING;
    fixture_progress=CHAT_WEATHER;snap("chat_weather");
    reply_append(&fixture,"预报显示下午有雨，");
    voice=VOICE_TEXT;fixture_progress=CHAT_REPLY;snap("chat_stream");
    reply_append(&fixture,"记得带伞。☔️\n☀️ 上午 22 °C\n🌧 下午 18 °C\n🌡 室内温度 23.6 °C\n💧 相对湿度 51.0%\n⚠️ 傍晚会有雷雨。\n\n👍🏻 好的。");
    assert(!strstr(fixture.row[0],"\xef\xb8\x8f"));
    fixture_turn=(voice_turn_t){.first=true,.first_ms=2912,.tools=1u<<CHAT_WEATHER};
    voice=VOICE_DONE;snap("chat_symbols");
    fixture_turn.tools|=(1u<<CHAT_SEARCH)|(1u<<CHAT_ENV)|(1u<<CHAT_TOOLS);snap("chat_trace");
    fixture_turn=(voice_turn_t){0};
    memset(&question,0,sizeof question);memset(&fixture,0,sizeof fixture);
    reply_append(&question,"房间的温湿度和空气质量怎么样？");
    fixture_turn=(voice_turn_t){.tools=1u<<CHAT_ENV,.first=true,.first_ms=1814};
    voice=VOICE_THINKING;fixture_progress=CHAT_ENV;snap("chat_env");
    reply_append(&fixture,"最近一组读数来自 3 秒前。\n室温 23.6°C，相对湿度 51.0%。\n室内空气质量指数为 79，等级良。");
    sent_receipt=(voice_receipt_t){true,false,false,236,510,786,3};
    voice=VOICE_DONE;snap("chat_answer");
    memset(&fixture,0,sizeof fixture);
    reply_append(&fixture,"正在恢复空气监测。\n上一次读数是 90 秒前，\n室温 23.6°C，湿度 51.0%。\n当时还没有可用的 IAQ。");
    sent_receipt=(voice_receipt_t){true,true,false,236,510,UINT16_MAX,90};
    voice=VOICE_DONE;fixture_progress=CHAT_REPLY;snap("chat_held");
    memset(&fixture,0,sizeof fixture);
    reply_append(&fixture,"显示边界检查用例。\n温度设为 -40°C，湿度 100%。\n室内空气指数设为 500。");
    sent_receipt=(voice_receipt_t){true,false,true,-400,1000,5000,10};
    for(unsigned i=0;fixture.lines<12 && i<12;i++)reply_append(&fixture,"\n补充信息。");
    voice=VOICE_DONE;snap("chat_dense");
    fixture_turn=(voice_turn_t){0};
    memset(&fixture,0,sizeof fixture);
    sent_receipt=(voice_receipt_t){0};voice=VOICE_PLAYING;fixture_progress=CHAT_AUDIO;snap("chat_audio");
    sent_receipt=(voice_receipt_t){0};voice=VOICE_DONE;snap("chat_empty");
    memset(&question,0,sizeof question);memset(&fixture,0,sizeof fixture);
    fixture_progress=CHAT_REPLY;
    reply_append(&fixture,"一加一等于二。");
    assert(fixture.lines==1 && !strcmp(fixture.row[0],"一加一等于二。"));
    voice=VOICE_TEXT;snap("39preview");
    reply_append(&question,"一加一等于几？");
    assert(voice_heard_rows()==1);
    assert(reply_start_row(1)==2 && reply_start_row(13)==14 && reply_start_row(14)==14);
    assert(reply_combined_pages(1,12)==1 && reply_combined_pages(1,13)==2);
    assert(reply_combined_pages(14,1)==2);
    assert(reply_combined_pages(0,0)==0);
    reply_append(&fixture,"两颗苹果放在一起，就是两个。");
    assert(fixture.lines==2);
    voice=VOICE_DONE;snap("40answer");
    for(unsigned i=0;i<18;i++)reply_append(&fixture,"\n这是下一句。");
    assert(voice_pages()==2);
    key(KEY_NEXT);assert(m.reply_page==1 && m.page==VOICE_PAGE);snap("41page");
    fixture_turn=(voice_turn_t){.first=true,.first_ms=0xffffffffu};
    key(KEY_AUTO);assert(!m.reply_page && m.reply_pinned);snap("chat_head");
    key(KEY_AUTO);assert(m.reply_page==1 && !m.reply_pinned);snap("chat_tail");
    fixture_turn=(voice_turn_t){0};
    key(KEY_NEXT);assert(m.reply_page==1);
    key(KEY_PREV);assert(m.reply_page==0 && m.page==VOICE_PAGE);
    key(KEY_BACK);assert(m.reply_page==0 && voice==VOICE_IDLE);
    memset(&fixture,0,sizeof fixture);
    for(unsigned i=0;i<REPLY_PAGES*REPLY_LINES+1;i++)
        reply_append(&fixture,"汉字 ABC。\r\n");
    assert(fixture.clipped&&voice_pages()==REPLY_PAGES+1);
    memset(&question,0,sizeof question);
    memset(&fixture,0,sizeof fixture);
    reply_append(&fixture,"012345678901234567890123456789012中");
    assert(fixture.lines==2 && !strcmp(fixture.row[1],"中"));
    memset(&fixture,0,sizeof fixture);
    wifi=m.bridge=true;
    key(KEY_SOUND);assert(m.page!=VOICE_PAGE && test_speaker);
    key(KEY_NEXT);assert(m.page==VOICE_PAGE);
    m.bridge=false;snap("03voice");m.bridge=true;key(KEY_OK);assert(voice==VOICE_LISTENING);
    voice=VOICE_DONE;snap("11reply");key(KEY_NEXT);
    snap("04shelf");
    unsigned supply=m.status;m.status|=8;fixture_tf_timeout=true;
    key(KEY_OK);assert(m.view==ROOT && !book_count() && !book_total());
    snap("tf_no_reply");
    fixture_tf_timeout=false;m.status=supply;
    key(KEY_OK);assert(m.view==ROOT && book_error());snap("book_absent");
    book_text="第一章 天光\n\n山岚\n";book_close();app_media(&m);
    jacket_vectors();key(KEY_OK);snap("12book");
    key(KEY_NEXT);snap("book_second");key(KEY_PREV);key(KEY_OK);snap("13tool");key(KEY_OK);
    assert(m.view==BOOK_STYLE && m.type_size==24);
    key(KEY_NEXT);snap("book_style");key(KEY_BACK);assert(m.view==BOOK_MENU && book_style().size==24);
    key(KEY_PREV);key(KEY_OK);assert(m.view==BOOK_INFO);snap("book_info");key(KEY_OK);
    key(KEY_OK);key(KEY_OK);key(KEY_AUTO);key(KEY_AUTO);
    assert(m.type_size==32 && !book_large());key(KEY_OK);key(KEY_OK);key(KEY_OK);
    assert(m.view==READING && book_large());snap("14large");
    key(KEY_NEXT);snap("large_second");key(KEY_NEXT);snap("large_last");
    read_controls();key(KEY_NEXT);assert(m.page==HUB_PAGE);key(KEY_OK);key(KEY_OK);assert(m.page==NOSE_PAGE);m.air.odor=(odor_view_t){.state=ODOR_DROP,.delta=-91,.limit=71,.events=2};
    {bool saved=m.air_only;m.air_only=true;snap("05nose");m.air_only=saved;}key(KEY_OK);snap("15menu");assert(m.focus==4);key(KEY_OK);
    assert(m.view==HP_RESULT && m.hp_pending && m.hp.reference);snap("hp_wait");
    m.hp_pending=false;m.hp.state=AI_OK;m.hp.reference=true;m.hp.count=2;m.hp.best=1;
    strcpy(m.hp.name[1],"未匹配硫类参考特征");m.hp.complete=m.hp.usable=2;m.hp.rejected=1;
    const uint32_t r[10]={90363,7459139,6707881,5698782,518218,500366,485768,83004,90488,95978};
    memcpy(m.hp.resistance,r,sizeof r);snap("hp_result");
    m.hp.reference=false;m.hp.embedded=true;m.hp.id=0x1234ABCD;
    strcpy(m.hp.name[0],"空气");strcpy(m.hp.name[1],"香薰");snap("hp_embedded");
    m.hp.embedded=false;snap("hp_card");
    m.hp.reference=true;m.hp.id=0;
    m.hp.capture_goal=50;m.hp.capture_tag=0;m.hp.state=AI_WAIT;snap("hp_collect");
    m.hp.state=AI_CAPTURED;m.hp.complete=50;m.hp.rejected=19;snap("hp_saved");
    m.hp.capture_goal=0;m.hp.state=AI_OK;
    for(int i=AI_WAIT;i<=AI_CANCEL;i++){m.hp.state=i;snap(NULL);}
    running_hp=true;key(KEY_BACK);assert(!running_hp && m.view==SMELL_MENU);
    key(KEY_NEXT);assert(m.focus==5);snap(NULL);key(KEY_OK);
    assert(m.view==HP_RESULT && m.hp_pending && !m.hp.reference);
    key(KEY_BACK);assert(!m.hp_pending && m.view==SMELL_MENU && m.focus==5);
    key(KEY_NEXT);assert(m.focus==0);key(KEY_OK);assert(smell==NOSE_RUNNING && pauses==1);
    smell=NOSE_MATCH;snap("16match");
    for(int i=0;i<=NOSE_UNSTABLE;i++){smell=i;snap(NULL);}
    key(KEY_BACK);key(KEY_BACK);app_open_page(&m,STATUS_PAGE);snap("06link");key(KEY_OK);
    assert(m.view==OWNER_REQUEST && m.manage_open);snap("17settings");key(KEY_NEXT);key(KEY_OK);
    assert(m.view==PAIR && !m.pair_from_voice && !m.manage_open);
    code=123456;radio=NET_CONFIRM;snap("18confirm");key(KEY_OK);assert(!confirms);
    code=234567;app_input(&m,KEY_OK,true);assert(!confirms);
    snap(NULL);app_input(&m,KEY_OK,true);assert(confirms==1);snap("19linked");
    key(KEY_BACK);
    assert(m.focus==LINK_WIFI && m.view==OWNER_REQUEST && m.manage_open);key(KEY_BACK);
    m.focus=DIR_NFC;key(KEY_OK);snap("20tag");
    key(KEY_BACK);m.focus=DIR_INFO;key(KEY_OK);snap("21status");key(KEY_OK);snap("22imu");
    key(KEY_BACK);key(KEY_NEXT);assert(m.view==MIC_CHECK);snap("26mic");
    key(KEY_OK);assert(!m.mic_request);
    app_input(&m,KEY_OK,true);assert(m.mic_request);
    m.meter=(mic_meter_t){.phase=MIC_DONE,.floor=14,.peak=642,.strong=200,.count=300};snap("27level");
    key(KEY_BACK);assert(!m.mic_request && m.view==DEVICE);
    key(KEY_BACK);m.focus=STATUS_PAGE;key(KEY_OK);key(KEY_PREV);key(KEY_OK);
    assert(m.view==FORGET && m.focus==0);
    key(KEY_NEXT);key(KEY_OK);assert(!forgot);snap("24forget");
    app_input(&m,KEY_OK,true);assert(forgot==2 && m.view==FORGET_RESULT);
    m.forgot=forgot;snap("25cleared");
    key(KEY_HOME);assert(m.page==ENV_PAGE && m.view==ROOT);
    m.env=(reading_t){0};snap("23failed");key(KEY_OK);assert(m.sample_request);
    key(KEY_PREV);assert(m.page==HUB_PAGE && m.focus==1);snap("hub_settings");
    memcpy(landing,memory+1,sizeof landing);
    key(KEY_PREV);assert(m.page==HUB_PAGE && !m.focus);snap("hub_functions");
    /* No flashing either large illustration or the three preview names.
     * The selected indices and pointers must change in both panels. */
    for(unsigned i=0;i<2;i++){
        unsigned top=117+343*i;
        assert(memcmp(landing+top*60,memory+1+top*60,54*60));
        unsigned ink=mark_ink(256,top+36,168,160);
        assert(ink>9000u && ink<16000u);
        for(unsigned j=0;j<300;j++){
            size_t at=(top+j)*60+28;
            assert(!memcmp(landing+at,memory+1+at,32));
            if(j>=225)assert(!memcmp(landing+at-24,memory+1+at-24,24));
        }
    }
    key(KEY_OK);assert(m.view==DIRECTORY && m.focus==NOSE_PAGE);snap("directory");
    for(unsigned i=0;i<menu_size(false);i++){
        assert(m.focus==menu_entry(false,i));snap(NULL);key(KEY_NEXT);
    }
    m.focus=DIR_PC;key(KEY_OK);assert(m.view==PC_VIEW && !m.pc.live);snap("pc_wait");
    m.pc=(pc_panel_t){.live=true,.data={{312,687,998,592,720,241},{11256,16384,110000,19620,6453,24}}};
    for(unsigned i=0;i<PC_HISTORY;i++){
        pc_metrics_t sample=m.pc.data;
        sample.value[PC_RX]=(i*673u+i*i*103u)%7200u;
        pc_record(&m.pc,&sample);
    }
    snap("pc_live");m.pc.count=0;
    /* Optional offline preview from the Windows integration test. */
    const char *pcfile=getenv("INKMETER_TEST_FRAME");
    if(pcfile && *pcfile){
        uint8_t buf[192];FILE *input=fopen(pcfile,"rb");
        assert(input && fread(buf,1,sizeof buf,input)==sizeof buf && fgetc(input)==EOF);
        fclose(input);
        assert(buf[0]=='D' && buf[1]==15 && pc_decode(buf,&m.pc.data));
        pc_record(&m.pc,&m.pc.data);snap("pc_host");
    }
    m.pc.data=(pc_metrics_t){{1000,1000,65535,65535,65535,65535},{67108864,67108864,1048575,0,0xffffffff,0xfffffffe}};
    snap("pc_missing");key(KEY_OK);assert(m.view==DIRECTORY && m.focus==DIR_PC && !m.pc.live);
    m.focus=GAME_PAGE;key(KEY_OK);assert(m.page==GAME_PAGE && !m.quick_pages);snap("game_empty");
    key(KEY_OK);assert(m.view==ROOT && !m.games.count);
    {
        uint8_t igp[IGP_BYTES];FILE *f=fopen("../examples/lights/G00.IGP","rb");assert(f);
        assert(fread(igp,1,sizeof igp,f)==IGP_BYTES && fgetc(f)==EOF);fclose(f);
        for(unsigned i=0;i<8*IGP_BYTES;i++){
            igp[i/8]^=(uint8_t)(1u<<(i%8));
            assert(!igp_check(igp,sizeof igp));
            igp[i/8]^=(uint8_t)(1u<<(i%8));
        }
        game_test_blob=igp;
        key(KEY_OK);assert(m.games.count==1 && m.view==ROOT);snap("game_list");
        key(KEY_OK);assert(m.view==MODULE_PLAY && m.games.vm.cursor==5);snap("game_play");
        key(KEY_OK);assert(m.games.vm.solved);snap("game_solved");
        key(KEY_OK);assert(m.games.vm.level==1);
        key(KEY_PREV);key(KEY_NEXT);key(KEY_OK);key(KEY_AUTO);assert(m.games.vm.moves==0);
        key(KEY_BACK);assert(m.page==GAME_PAGE && m.view==ROOT);
        uint8_t summit[IGP_BYTES];
        f=fopen("../examples/summit/G01.IGP","rb");assert(f);
        assert(fread(summit,1,sizeof summit,f)==IGP_BYTES && fgetc(f)==EOF);fclose(f);
        summit_test_blob=summit;
        key(KEY_BACK);assert(m.view==DIRECTORY && m.focus==GAME_PAGE);
        key(KEY_OK);assert(m.view==ROOT && m.games.count==2 && m.games.slot[1]==1);
        key(KEY_NEXT);assert(m.focus==1);snap("ridge_library");
        key(KEY_OK);assert(m.view==MODULE_PLAY && m.games.vm.ridge.state==RIDGE_PICK);
        game_vm_t *v=&m.games.vm;ridge_board_t *b=&v->ridge;
        snap("ridge_menu");key(KEY_OK);snap("ridge_start");
        assert(!v->undo && !b->moves && b->state==RIDGE_PLAY);
        key(KEY_AUTO);assert(v->undo && b->moves==1 && b->score==4);
        ridge_board_t moved=*b;
        key(KEY_OK);assert(!b->moves && !b->score && !v->undo);
        key(KEY_OK);assert(!b->moves && !v->undo);
        key(KEY_AUTO);assert(b->seed==moved.seed && !memcmp(b->tile,moved.tile,16));
        key(KEY_NEXT);assert(b->moves==2);snap("ridge_play");
        key(KEY_BACK);assert(m.page==GAME_PAGE && m.view==ROOT && m.focus==1);
        key(KEY_OK);key(KEY_PREV);assert(v->level==1 && b->state==RIDGE_PICK);
        key(KEY_NEXT);assert(v->level==0);
        key(KEY_NEXT);snap("ridge_challenge");key(KEY_OK);snap("ridge_sprint");
        key(KEY_SOUND);snap("ridge_merge");key(KEY_PREV);key(KEY_PREV);
        assert(b->state==RIDGE_WON && b->moves==3 && b->score==1792);
        assert(b->tile[0]==10);snap("ridge_won");
        key(KEY_OK);assert(b->state==RIDGE_PICK && v->level==1);
        key(KEY_OK);assert(b->state==RIDGE_PLAY);
        for(int i=0;i<16;i++)b->tile[i]=(uint8_t)(1+((i/4+i)%2));
        b->tile[0]=0;b->tile[1]=1;b->tile[2]=2;b->tile[3]=1;b->seed=5;
        key(KEY_SOUND);assert(b->state==RIDGE_BLOCKED && v->undo);
        snap("ridge_blocked");key(KEY_OK);assert(b->state==RIDGE_PLAY && !b->tile[0]);
        key(KEY_SOUND);key(KEY_NEXT);assert(b->state==RIDGE_PICK);
        key(KEY_BACK);assert(m.page==GAME_PAGE && m.view==ROOT);
        summit[255]^=1;
        key(KEY_OK);assert(m.view==ROOT && m.games.count==1 && m.games.invalid==1);
        key(KEY_OK);assert(m.view==MODULE_PLAY && m.games.vm.image[3]=='1');
        key(KEY_BACK);game_test_blob=summit_test_blob=NULL;
    }
    key(KEY_BACK);assert(m.page==HUB_PAGE && m.focus==GAME_PAGE && m.view==DIRECTORY);
    key(KEY_BACK);key(KEY_NEXT);key(KEY_OK);assert(m.view==DIRECTORY && m.focus==STATUS_PAGE);snap("settings");
    for(unsigned i=0;i<menu_size(true);i++){
        assert(m.focus==menu_entry(true,i));snap(NULL);key(KEY_NEXT);
    }
    assert(menu_size(false)==5 && menu_size(true)==8);
    for(unsigned a=0;a<menu_size(false);a++)
        for(unsigned b=0;b<menu_size(true);b++)assert(menu_entry(false,a)!=menu_entry(true,b));
    key(KEY_OK);assert(m.view==OWNER_REQUEST && m.manage_open && !m.focus);
    key(KEY_NEXT);key(KEY_NEXT);key(KEY_OK);
    assert(m.view==FORGET_CLIENTS && !m.focus && !m.forget_clients);snap("forget_clients");
    key(KEY_OK);assert(m.view==OWNER_REQUEST && !m.forget_clients);
    key(KEY_OK);key(KEY_NEXT);key(KEY_OK);assert(!m.forget_clients);
    app_input(&m,KEY_OK,true);assert(m.forget_clients);
    key(KEY_BACK);key(KEY_BACK);assert(m.focus==STATUS_PAGE && !m.forget_clients);
    m.manage_open=m.owner_deny=m.clean_request=false;
    m.focus=DIR_ENERGY;key(KEY_OK);assert(m.view==ENERGY_OPTIONS && !m.focus);snap("energy");
    key(KEY_PREV);assert(m.focus==ENERGY_READER);snap("energy_read");
    app_input(&m,KEY_OK,false);assert(!m.energy_change);
    app_input(&m,KEY_OK,true);assert(m.energy_change && m.energy_target==ENERGY_READER);
    m.energy_change=false;key(KEY_PREV);assert(m.focus==ENERGY_ONLINE);snap("energy_lan");
    key(KEY_BACK);assert(m.view==DIRECTORY && m.focus==DIR_ENERGY);
    m.focus=DIR_HA;key(KEY_OK);assert(m.view==HA_OPTIONS && !m.focus);
    snap("home_assistant");key(KEY_NEXT);key(KEY_PREV);assert(!m.focus && !m.beacon_change);
    snap("ha_wifi_setup");app_input(&m,KEY_OK,true);assert(!m.home_toggle);
    m.home_ready=true;m.note=NULL;m.status=3;key(KEY_OK);assert(!m.home_toggle);
    app_input(&m,KEY_OK,true);assert(m.home_toggle);m.home_toggle=false;
    m.home_enabled=true;m.home_status=HOME_ACK;snap("ha_wifi");
    for(unsigned i=0;i<=HOME_PAUSED;i++){m.home_status=i;snap(NULL);}
    app_input(&m,KEY_OK,true);assert(m.home_toggle);
    m.home_ready=m.home_toggle=m.home_enabled=false;
    key(KEY_NEXT);assert(!m.focus);
    key(KEY_OK);assert(!m.beacon_change);
    app_input(&m,KEY_OK,true);assert(!m.home_toggle && !m.beacon_change && m.note);
    key(KEY_BACK);m.focus=STATUS_PAGE;key(KEY_OK);m.can_join=true;snap("link");assert(m.manage_open);
    m.owner_code=123456;snap("authorize");key(KEY_OK);assert(!m.owner_accept);
    app_input(&m,KEY_OK,true);assert(m.owner_accept);
    key(KEY_BACK);m.focus=DIR_ASSISTANT;key(KEY_OK);
    assert(m.view==ASSIST_PREFS && !voice_options() && test_speaker);
    snap("voice_settings");
    key(KEY_OK);assert(!voice_options()); /* no unseen consent */
    for(unsigned i=0;i<PREF_COUNT;i++){
        if(i)key(KEY_NEXT);
        app_input(&m,KEY_OK,true);assert(voice_options()==m.voice_draft);
    }
    assert(voice_options()==(15u|ASSIST_EXTRA));snap("voice_extra");
    app_input(&m,KEY_OK,true);assert(voice_options()==ASSIST_RESTRICTED);snap("voice_private");
    unsigned pst=m.status,pmv=m.mv;m.status=0;m.mv=2660;
    app_input(&m,KEY_OK,true);assert(voice_options()==ASSIST_RESTRICTED && !test_speaker && m.note);
    m.status=pst;m.mv=pmv;
    key(KEY_BACK);assert(m.view==DIRECTORY && m.focus==DIR_ASSISTANT);key(KEY_OK);
    assert(m.voice_draft==ASSIST_RESTRICTED);snap("voice_saved");
    key(KEY_PREV);test_options_error=true;app_input(&m,KEY_OK,true);snap("voice_save_fail");
    test_options_error=false;key(KEY_BACK);assert(voice_options_save(0u));
    m.focus=DIR_DISPLAY;key(KEY_OK);snap("refresh_options");
    assert(!m.focus && DISPLAY_COUNT==4);
    key(KEY_OK);assert(m.prefs.full && m.panel_change);
    key(KEY_OK);assert(!m.prefs.full);
    key(KEY_NEXT);key(KEY_OK);assert(m.prefs.idle==IDLE_5);
    key(KEY_NEXT);m.prefs.photo=PHOTO_SYSTEM;key(KEY_OK);
    assert(m.cover_mode==COVER_INK && m.frame_tone==PRINT_INK);
    m.prefs.photo=PHOTO_GRID;key(KEY_OK);
    assert(m.cover_mode==COVER_PURE && !m.frame_gray && m.frame_tone==PRINT_BAYER);
    m.prefs.photo=PHOTO_SYSTEM;key(KEY_OK);
    assert(m.cover_mode==COVER_SMOOTH && m.frame_gray==GRAY_SMOOTH);
    snap("refresh_smooth");key(KEY_NEXT);
    assert(m.view==DISPLAY_OPTIONS && m.focus==DISPLAY_PURGE);
    snap("purge_options");
    m.quick_pages=3;key(KEY_OK);assert(m.view==PURGE_PROMPT && !m.quick_pages && !m.purge_request);
    snap("purge_confirm");
    key(KEY_OK);assert(m.view==PURGE_PROMPT && !m.purge_request);
    key(KEY_BACK);assert(m.view==DISPLAY_OPTIONS && !m.purge_request && m.focus==DISPLAY_PURGE);
    m.status=0;m.mv=3399;
    key(KEY_OK);assert(m.note && m.view==PURGE_PROMPT);snap("purge_low");
    app_input(&m,KEY_OK,true);assert(!m.purge_request && m.view==PURGE_PROMPT);
    m.mv=3800;assert(app_trial_status(&m) && !m.purge_request && !m.note);
    app_input(&m,KEY_OK,true);
    assert(m.view==DISPLAY_OPTIONS && m.focus==DISPLAY_PURGE && m.purge_request && !m.clean_request);
    snap("purge_done");
    key(KEY_BACK);assert(m.view==DIRECTORY && m.focus==DIR_DISPLAY);
    key(KEY_NEXT);key(KEY_OK);assert(m.view==KEY_OPTIONS);snap("guide");
    key(KEY_OK);assert(m.prefs.reverse);key(KEY_NEXT);key(KEY_OK);
    assert(m.prefs.hold==HOLD_SHORT && m.panel_change);
    key(KEY_BACK);assert(m.view==DIRECTORY && m.focus==DIR_KEYS);key(KEY_HOME);
    m.status=3;key(KEY_BACK);key(KEY_OK);m.focus=DIR_TRIM;key(KEY_OK);snap("trim_list");
    assert(m.view==TRIM_LIST&&!m.focus);
    key(KEY_OK);key(KEY_AUTO);key(KEY_NEXT);snap("trim_edit");assert(m.trim_draft.value[0]==-110);
    key(KEY_BACK);assert(!m.trim_draft.value[0]);key(KEY_OK);key(KEY_AUTO);key(KEY_OK);
    m.focus=ENV_STRATEGY;key(KEY_OK);snap("strategy_mixed");
    key(KEY_NEXT);snap("strategy_air");key(KEY_BACK);
    assert(m.view==TRIM_LIST && !m.trim_draft.air_only && !m.air_only);
    assert(trim_saves==1 && fake_trim.value[0]==-100);
    m.height.reference_type=HEIGHT_QNH;
    m.focus=ENV_STRATEGY;key(KEY_OK);key(KEY_PREV);key(KEY_OK);
    assert(m.view==TRIM_LIST && m.focus==ENV_STRATEGY && m.trim_draft.air_only && m.air_only);
    assert(m.air_only && fake_trim.air_only && trim_saves==2 && m.height.reference_type==HEIGHT_QNH);
    m.focus=ENV_RESET;key(KEY_OK);assert(m.view==TRIM_CONFIRM && m.trim_draft.value[0]==-100);
    snap("trim_save");key(KEY_OK);assert(trim_saves==2);key(KEY_BACK);
    model_t save_compare=m;
    m.status=3;m.now=UINT32_MAX-12000u;
    key(KEY_HOME);key(KEY_BACK);key(KEY_OK);m.focus=DIR_TRIM;key(KEY_OK);m.focus=ENV_COMPARE;key(KEY_OK);
    assert(m.view==TRIM_COMPARE && !m.focus);key(KEY_OK);assert(m.note);
    mock_reference=(reference_t){.usb=true,.why=REF_FILL,.count=9};
    m.now+=6000u;assert(app_compare_tick(&m));snap("ref_pending");
    mock_reference=(reference_t){.usb=true,.why=REF_READY,.count=21,.ready=7,
        .median={2364,5156,101208},.spread={8,19,4}};
    m.now+=6000u;assert(app_compare_tick(&m));snap("ref_summary");
    key(KEY_OK);assert(m.compare_edit && m.view==TRIM_EDIT && m.focus==TRIM_USB);
    key(KEY_AUTO);assert(m.trim_draft.value[0]==-200);snap("ref_temp");
    m.status=0;assert(app_compare_tick(&m) && m.view==TRIM_COMPARE && m.trim_draft.value[0]==-100);
    assert(!m.compare_edit && m.comparison.why==REF_POWER);snap("ref_power");
    m.status=1;mock_reference.ready=5;key(KEY_NEXT);key(KEY_OK);
    assert(m.note && m.view==TRIM_COMPARE && m.focus==REF_RH);
    mock_reference.ready=7;m.trim_draft.value[TRIM_USB]=-90;
    key(KEY_OK);assert(m.note && m.view==TRIM_COMPARE);snap("ref_first");
    m.trim_draft.value[TRIM_USB]=-100;key(KEY_OK);assert(m.compare_edit && m.focus==TRIM_RH);
    key(KEY_PREV);assert(m.trim_draft.value[2]==10);snap("ref_rh");
    m.now+=180000;key(KEY_OK);assert(m.view==TRIM_COMPARE && !m.trim_draft.value[2]);
    key(KEY_NEXT);key(KEY_OK);assert(m.compare_edit && m.focus==TRIM_PA);
    key(KEY_NEXT);key(KEY_SOUND);assert(m.trim_draft.value[3]==99);snap("ref_pa");
    key(KEY_BACK);assert(m.view==TRIM_COMPARE && m.focus==REF_PA && !m.trim_draft.value[3]);
    m.status=0;mock_reference.usb=false;mock_reference.median[0]=-154;
    key(KEY_NEXT);key(KEY_OK);assert(m.focus==TRIM_BAT && m.compare_edit);key(KEY_PREV);
    assert(m.trim_draft.value[1]==10);snap("ref_negative");
    key(KEY_OK);assert(m.view==TRIM_LIST && m.focus==ENV_COMPARE && trim_saves==3);
    assert(fake_trim.value[TRIM_BAT]==10);
    key(KEY_BACK);key(KEY_HOME);m=save_compare;mock_reference=(reference_t){0};
    model_t backup_m=m;
    m=(model_t){.status=3,.mv=3910,.page=ENV_PAGE,.air_only=true,.env=v};
    m.air.q=(air_result_t){.enabled=true,.stabilized=true,.run_in=true,.valid=true,.accuracy=3,.iaq10=763};
    snap("air_priority");m=backup_m;
    key(KEY_HOME);assert(fake_trim.value[0]==-100);m.env=v;
    key(KEY_BACK);key(KEY_OK);m.focus=DIR_HEIGHT;key(KEY_OK);snap("alt_start");assert(m.view==ALT_VIEW);
    for(unsigned i=0;i<40;i++){
        m.now+=3000u;
        v.pressure_pa=101223u-i*3u+(i>27?(i-27)*6:0);
        int16_t a[6]={400,0,4096,0,0,100};height_axes(&m.height,a,m.now);
        assert(height_sample(&m.height,v,m.now,i+1));
    }
    snap("altitude");
    key(KEY_NEXT);snap("alt_chart");key(KEY_OK);snap("alt_menu");
    key(KEY_NEXT);key(KEY_OK);assert(m.view==ALT_EDIT && m.height.step_index==1);
    int initial_height=m.height.edit_value;
    key(KEY_SOUND);assert(m.height.step_index==2 && m.height.edit_value==initial_height);
    key(KEY_PREV);assert(m.height.edit_value==initial_height+100);snap("alt_known");
    key(KEY_SOUND);key(KEY_SOUND);key(KEY_SOUND);assert(m.height.step_index==4);
    m.height.edit_value=81555;key(KEY_PREV);assert(m.height.edit_value==90000);snap("alt_high");
    key(KEY_PREV);assert(m.height.edit_value==90000);
    m.height.edit_value=0;key(KEY_NEXT);assert(m.height.edit_value==-5000);snap("alt_low");
    for(unsigned i=0;i<6;i++)key(KEY_AUTO);
    assert(!m.height.step_index);key(KEY_PREV);assert(m.height.edit_value==-4999);
    key(KEY_NEXT);assert(m.height.edit_value==-5000);
    m.height.edit_value=470;key(KEY_OK);assert(m.view==ALT_VIEW && m.height.fix.kind==FIX_LOCAL);
    snap("alt_settle");key(KEY_BACK);assert(!m.height.fix.kind&&!m.height.reference_type);
    key(KEY_OK);key(KEY_NEXT);key(KEY_OK);m.height.edit_value=470;key(KEY_OK);
    /* The prior turn is within the 3250 ms motion latch for the first sample. */
    for(unsigned j=0;j<6;j++){
        m.now+=3000;int16_t still[6]={0,0,4096,3,2,4};
        for(int i=0;i<71;i++)height_axes(&m.height,still,m.now-42u*(70u-i));
        v.pressure_pa=101180u+j%3u;
        assert(height_sample(&m.height,v,m.now,41u+j));
        if(!j)assert(m.height.fix.count==0 && m.height.fix.status==FIX_UNSTEADY);
        if(j==3)snap("alt_progress");
    }
    assert(!m.height.fix.kind && m.height.fix.status==FIX_SUCCESS && m.height.height10==470);
    snap("alt_calibrated");
    key(KEY_OK);key(KEY_PREV);key(KEY_PREV);key(KEY_PREV);key(KEY_OK);snap("alt_qnh");
    assert(m.view==ALT_EDIT && m.height.step_index==1);
    m.height.edit_value=101325;
    key(KEY_AUTO);assert(!m.height.step_index && m.height.edit_value==101325);
    for(unsigned j=0;j<5;j++)key(KEY_NEXT);
    assert(m.height.edit_value==101320);snap("alt_pa");
    key(KEY_OK);assert(m.view==ALT_VIEW && m.height.reference_type==HEIGHT_QNH &&
                     m.height.reference==101320.f);
    key(KEY_OK);key(KEY_NEXT);key(KEY_NEXT);key(KEY_OK);
    assert(m.height.edit_value==101320 && m.height.step_index==1);
    key(KEY_SOUND);key(KEY_SOUND);key(KEY_SOUND);
    key(KEY_PREV);assert(m.height.edit_value==110000);snap("alt_qnh_max");
    for(unsigned j=0;j<5;j++)key(KEY_NEXT);
    assert(m.height.edit_value==80000 && m.height.reference==101320.f);
    puts("PASS five edit increments, all-digit pressure, exact known height, limits and discarded QNH draft");
    key(KEY_BACK);key(KEY_BACK);key(KEY_BACK);assert(m.view==DIRECTORY);
    key(KEY_HOME);v.pressure_pa=101200;
    key(KEY_BACK);key(KEY_OK);m.focus=DIR_NFC;key(KEY_OK);
    assert(m.page==STATUS_PAGE&&m.view==TAG&&m.tag.current.writable);
    key(KEY_PREV);assert(m.view==TAG && m.focus==4 && m.tag_from_index);
    key(KEY_NEXT);assert(!m.focus);snap("tag_menu");
    key(KEY_BACK);assert(m.view==DIRECTORY && m.focus==DIR_NFC && !m.tag_from_index);
    key(KEY_OK);assert(m.view==TAG && !m.focus);
    key(KEY_BACK);assert(m.view==DIRECTORY && m.focus==DIR_NFC);key(KEY_OK);
    assert(m.view==TAG && m.tag_from_index);
    mock_report=(env_report_t){.serial=1,.env=v,.raw_temp_centi=v.temp_centi,
        .q={.temp_centi=v.temp_centi,.temp_ok=true}};m.status=1;
    uint32_t now=m.now;m.now=UINT32_MAX-100u;
    key(KEY_NEXT);key(KEY_OK);snap("tag_snapshot");assert(m.view==TAG_WRITE);
    m.now+=29999u;assert(!app_tag_expire(&m));
    m.now++;app_input(&m,KEY_OK,true);assert(m.view==TAG && m.note && !nfc_writes && !m.tag.preview[0]);
    m.now=now;key(KEY_OK);assert(m.view==TAG_WRITE);
    key(KEY_OK);assert(nfc_writes==0);key(KEY_BACK);assert(m.view==TAG);
    nfc_text="https://example.com/InkCard\n";
    key(KEY_NEXT);key(KEY_OK);snap("tag_preview");assert(m.view==TAG_WRITE&&!nfc_writes);
    key(KEY_BACK);key(KEY_NEXT);key(KEY_OK);assert(m.view==TAG_WRITE && !strcmp(m.tag.preview,TAG_CONNECT));snap("tag_connect");
    nfc_epoch++;app_input(&m,KEY_OK,true);assert(m.view==TAG_RESULT&&!nfc_writes);
    key(KEY_OK);key(KEY_NEXT);key(KEY_NEXT);key(KEY_OK);app_input(&m,KEY_OK,true);
    assert(m.view==TAG_RESULT&&m.tag.outcome==TAG_OK&&nfc_writes);snap("tag_success");
    key(KEY_OK);key(KEY_OK);assert(m.view==TAG_DETAIL&&m.tag.current.kind==TAG_URI);
    snap("tag_detail");
    unsigned saved_writes=nfc_writes;
    const uint8_t note[]={3,29,0x91,1,9,'T',2,'z','h',0xe5,0xb1,0xb1,0xe5,0xb2,0x9a,
        0x51,1,12,'U',4,'e','x','a','m','p','l','e','.','c','o','m',254};
    memset(nfc_memory+16,0,TAG_WRITE_MAX);memcpy(nfc_memory+16,note,sizeof note);nfc_epoch++;
    assert(app_tag_expire(&m)&&m.tag.stale && !app_tag_expire(&m));snap("tag_changed");
    key(KEY_OK);assert(m.view==TAG_DETAIL && !m.tag.stale && m.tag.pages==2 && !m.tag.current.writable);
    snap("tag_multi");key(KEY_NEXT);assert(m.tag.page==1);snap("tag_second");
    key(KEY_SOUND);assert(!m.tag.page);key(KEY_AUTO);assert(m.tag.page==1);
    assert(nfc_writes==saved_writes);assert(tag_encode(nfc_memory+16,TAG_URI,TAG_CONNECT));
    nfc_epoch++;key(KEY_OK);assert(m.view==TAG_DETAIL && m.tag.current.writable && !m.tag.page);
    key(KEY_BACK);key(KEY_PREV);key(KEY_OK);snap("tag_erase");
    assert(m.view==TAG_WRITE);key(KEY_HOME);assert(!m.tag.current.online);
    nfc_text=NULL;
    for(unsigned i=0;i<2200;i++){
        key((button_t)(1+rand()%6));snap(NULL);
        assert(m.page<PAGE_COUNT && m.photo<m.photo_count);
    }
    key(KEY_HOME);
#ifdef INK_LAYOUT_TEST
    printf("PASS visual bounds %u frames, %u text/number boxes\n",case_count,totalboxes);
#endif
    puts("PASS UI: 7 apps, pairing consent, air and voice frame fixtures and 2200 randomized key transitions");
}
