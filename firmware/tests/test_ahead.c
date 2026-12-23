/* Drive the reader through the public render path. At each target,
 * compare the speculative body and fresh header against a direct raster. */
#define storage_size fake_size
#define storage_read fake_read
#define storage_write fake_write
#include "ui_fixtures.h"
#undef storage_size
#undef storage_read
#undef storage_write

static unsigned io_calls;
int storage_size(const char *file){io_calls++;return fake_size(file);}
bool storage_read(const char *f,void *p,unsigned n){io_calls++;return fake_read(f,p,n);}
bool storage_write(const char *f,const void *p,unsigned n){io_calls++;return fake_write(f,p,n);}
#include "../project/ap/ui.c"
static uint8_t f[BADGE_FB_SIZE],other[BADGE_FB_SIZE],copy[BADGE_FB_SIZE];
static char data[60000];
static model_t state={.status=3,.page=BOOK_PAGE,.view=READING,.mv=3910};
static unsigned pairs,partial,cold;
static void compare_body(void)
{
    ui_render(f,&state);
    uint8_t *cache=ahead.page;
    bool kept=ahead.ready;
    ahead.ready=false;ahead.failed=true;
    unsigned calls=io_calls;
    ui_render(other,&state);
    assert(!memcmp(other,f,sizeof f) && io_calls==calls && ahead.page==cache);
    ahead.failed=false;ahead.ready=kept;
    pairs++;
}
static void prepare(unsigned limit)
{
    assert(ahead.page && ahead.building);
    unsigned page=book_page(),total=book_total(),i=0,calls=io_calls;
    bool pending=book_pending();
    memcpy(copy,f,sizeof f);
    while(i<limit && ahead.building){
        assert(i<24);i++;
        bool more=ui_ahead_step();assert(more==ahead.building);
        assert(!memcmp(copy,f,sizeof f));
        assert(book_page()==page && book_total()==total && pending==book_pending());
    }
    assert(io_calls==calls && !reading_body && fb==other);
    if(ahead.building)partial++;
}
static void make_book(unsigned seed)
{
    const char *chunks[]={"林间露水。","湿度 42.6% RH。","风\u200b声，归来。\u2028第二段","《夜色》\n\n",
        "远山…\t三月，﨑。","路\u00ad边\u00A0小溪","😄江畔，下一行。\r\n","墨水测试 19°C！"};
    unsigned used=0;
    for(unsigned i=0;i<1010;i++){
        seed=seed*1103515245u+12345;
        const char *p=chunks[(seed>>20)%COUNT(chunks)];
        size_t n=strlen(p);assert(used+n<sizeof data);
        memcpy(data+used,p,n);used+=n;
    }
    data[used]=0;book_text=data;book_open();
    assert(!book_error() && book_external() && book_total()>12);
}
static uint32_t now_us,clock_step;
static uint32_t fake_clock(void){return now_us+=clock_step;}
int main(void)
{
    uint32_t values[7];now_us=UINT32_MAX-120u;clock_step=31;
    memset(f,0x69,sizeof f);memcpy(copy,f,sizeof f);
    ui_reader_measure(f,fake_clock,values);
    assert(values[0]==1 && values[5]==values[6] && !memcmp(f,copy,sizeof f));
    assert(values[1]>values[3] && values[4]==31 && !io_calls);
    printf("PASS in-memory timing fixture CRC %08X, restored original frame\n",(unsigned)values[5]);
    clock_step=45000;
    ui_reader_measure(f,fake_clock,values);
    assert(values[0]==3 && !memcmp(f,copy,sizeof f) && !io_calls);
    assert(index_for(0xfa11)!='?'-32 && index_for(0xfe11)!='?'-32);
    assert(width("卡\u200b片\u2060",24)==48 && width("\u2003",24)==24);
    reply_text_t reply={0};
    reply_append(&reply,"夏日\u200c清晨\u2028微\u00ad风\u2069");
    assert(reply.lines==2 && !strcmp(reply.row[0],"夏日清晨") && !strcmp(reply.row[1],"微风"));
    book_open();assert(!book_total() && book_error() && !book_external());
    make_book(18);compare_body();
    for(unsigned i=0;i<2;i++){
        prepare(20);assert(ahead.ready);book_turn_deferred(i?-1:1);compare_body();
    }
    make_book(1);
    compare_body();
    for(unsigned font=0;font<2;font++){
        for(unsigned rep=0;rep<4;rep++){
            int dir=(rep&1)?-1:1;
            for(unsigned step=0;step<10;step++){
                unsigned target=book_page()+dir;
                bool same=ahead.next.target==target;
                prepare(step==2?3:16);
                if(step==4 && same && ahead.ready)ahead.page[AHEAD_FIRST+1443]^=16;
                if(same && step!=4 && ahead.ready)cold++;
                book_turn_deferred(dir);
                state.status^=2;state.mv+=1;
                compare_body();
            }
        }
        prepare(4);book_resize();
        assert(!ui_ahead_step() && !ahead.page);compare_body();
    }
    prepare(16);assert(ahead.ready);
    make_book(25);book_turn_deferred(1);compare_body();
    prepare(6);book_detach();
    assert(!ui_ahead_step() && !ahead.page);
    compare_body();assert(!ahead.page);
    make_book(131);
    ahead.failed=true;ui_render(f,&state);assert(!ahead.page && !ui_ahead_step());
    ui_ahead_stop();compare_body();prepare(16);assert(ahead.ready);
    state.view=BOOK_MENU;ui_render(f,&state);
    assert(!ahead.page && !ahead.building && !ahead.ready);
    book_close();
    assert(cold>=55 && partial>=9);
    state.view=READING;make_book(327);
    for(unsigned size=20;size<=36;size+=2)
    for(unsigned gap=8;gap<=16;gap+=4)
    for(unsigned margin=16;margin<=48;margin+=16){
        book_style_t s={size,gap,margin};
        assert(book_apply_style(s));
        compare_body();prepare(24);assert(ahead.ready);
        book_turn_deferred(1);compare_body();
        book_turn_deferred(-1);ui_ahead_stop();
    }
    book_close();
    puts("PASS 81 layouts with byte-identical direct and speculative raster");
    printf("PASS %u identical full frames, %u pre-rendered pages, %u interrupted, fresh header, "
           "both sizes, reverse, CRC, reopen, detach, low memory and no speculative writes\n",pairs,cold,partial);
}
