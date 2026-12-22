/* Deterministic production UI -> both RAM planes -> panel model. The mock
 * clock is not an estimate of physical BUSY time or contrast. */
#define main display_fault_suite
#include "test_display.c"
#undef main
#include "ui_fixtures.h"
static model_t m;
static unsigned bytes_total,slots,large,nframes,nskip,window_total,call_total,largest;
static uint32_t digest;
#if !defined(ORIGINAL_POLICY) && !defined(TRANSFER_SINGLE)
static unsigned tails;
#endif
static void frame_step(unsigned policy,bool measure)
{
    payload=0;
    unsigned before=activations,w=partial_windows,c=packets;
#ifdef INK_REGION_INPUTS
    static unsigned sequence;
    static uint8_t delta[BADGE_FB_SIZE];
    memcpy(delta,fb,sizeof delta);
#endif
    ui_render(fb,&m);
#ifdef INK_REGION_INPUTS
    /* Two adjacent requests in each of eight scenes. Only the first RAM
     * model pass produces inputs. The default replay never writes files. */
    if(measure){
        ++sequence;
        static const unsigned requests[]={6,7,34,35,119,120,179,180,250,251,293,294,307,308,352,353};
        for(unsigned i=0;i<16;i++)if(requests[i]==sequence){
            for(unsigned j=0;j<sizeof delta;j++)delta[j]^=fb[j];
            FILE *f=fopen(getenv("INK_REGION_INPUTS"),"ab");
            assert(f && fwrite(delta,sizeof delta,1,f)==1 && fwrite(fb,sizeof fb,1,f)==1);
            assert(fclose(f)==0);
        }
    }
#endif
    if((policy&EPD_PLAY) && ui_sprite_frame())policy|=EPD_SPRITES;
    assert(epd_present(fb,policy));compare();tick+=(policy&EPD_PLAY)?16:88;
    if(!measure)return;
    digest=digest*1664525u+badge_crc32(fb,sizeof fb);
    ++slots;
    if(activations==before){++nskip;return;}
    assert(activations==before+1);++nframes;
#if !defined(ORIGINAL_POLICY) && !defined(TRANSFER_SINGLE)
    if((policy&EPD_PLAY) && epd_last_continuation())++tails;
#endif
    if(payload==96000)++large;
    bytes_total+=payload;window_total+=partial_windows-w;call_total+=packets-c;
    if(largest<payload)largest=payload;
}
static void end_scene(const char *name)
{
    assert(nframes);
    printf("%s %u %u %u %u %u %u %u %u %08X\n",name,slots,nframes,nskip,
        bytes_total,large,largest,window_total,call_total,digest);
    bytes_total=slots=large=nframes=nskip=window_total=call_total=largest=digest=0;
    (void)epd_service(tick,true);
}
static void scene(unsigned p)
{
    m.mv=3820;
    frame_step(p,false);
    m.mv=3830;frame_step(p,false);
}
static void text_book(void)
{
    static char prose[49000];
    static const char *const lines[]={
        "沿溪走到石桥时，雨已经停了。桥下水声盖过了身后的脚步。",
        "薄云越过山脊，在开阔的谷地投下一条暗带。树梢刚好露在太阳下。",
        "回到窗前，桌上的茶还温着。山径尽头的风把门轻轻带上。",
        "山下有一片梯田。每到四月，水里会长出整齐的一行行天空。",
        "我在地图上描出今天走过的路，又在溪边标了一个小点。",
        "推门时，檐下两只灰雀飞起来，绕过了庭院中央的树。"};
    for(int i=0;i<380;i++){
        strcat(prose,lines[(i*5+i/3+i/7)%6]);
        if(i%4==2)strcat(prose,"\n");
    }
    book_text=prose;
}
int main(void)
{
    no_cache=false;wifi=true;
    unsigned p=EPD_BURST|EPD_RAPID|EPD_STREAM;
#ifdef ORIGINAL_POLICY
    p=EPD_BURST|EPD_RAPID;
#endif
    text_book();
    for(unsigned k=0;k<2;k++){
        swap=k;
        m=(model_t){.status=3,.quick_pages=40,.page=BOOK_PAGE,.view=READING};
        book_open();assert(book_external() && book_total()>24);scene(p);
        for(unsigned j=0;j<24;j++){
            book_turn_deferred(1);frame_step(p,true);
        }
        book_close();end_scene("book");
        m.page=VOICE_PAGE;m.view=ROOT;m.voice=voice=VOICE_TEXT;
        fixture_progress=CHAT_REPLY;memset(&fixture,0,sizeof fixture);memset(&question,0,sizeof question);
        reply_append(&question,"请总结这段旅行。");scene(p);
        static const char *parts[]={"沿着","山路","走到","湖边，","能看见","两列","高大的","水杉。"};
        for(unsigned j=0;j<88;j++){
            reply_append(&fixture,parts[j%8]);frame_step(p,true);
        }
        end_scene("chat");
        m.page=ENV_PAGE;m.view=DIRECTORY;m.focus=0;scene(p);
        for(unsigned j=0;j<4*DIRECTORY_COUNT;j++){
            m.focus=(j+1)%DIRECTORY_COUNT;frame_step(p,true);
        }
        end_scene("menu");
        /* Menu highlight cost without changes of page heading or
         * battery. Mix rows of different heights and label lengths. */
        static const view_t lists[]={BOOK_MENU,TAG,SETTINGS,ALT_MENU,TRIM_LIST,ASSIST_PREFS};
        static const page_t apps[]={BOOK_PAGE,STATUS_PAGE,STATUS_PAGE,ENV_PAGE,ENV_PAGE,ENV_PAGE};
        static const unsigned lengths[]={6,6,5,5,ENV_OPTIONS,PREF_COUNT};
        book_open();
        for(unsigned z=0;z<sizeof lengths/sizeof *lengths;z++){
            m.view=lists[z];m.page=apps[z];m.focus=0;
            scene(EPD_BURST);
            for(unsigned j=0;j<lengths[z]*2u;j++){
                m.focus=(j+1)%lengths[z];frame_step(EPD_BURST,true);
            }
        }
        book_close();end_scene("options");
        m.page=ENV_PAGE;m.view=ROOT;m.focus=0;
        m.env=(reading_t){true,GAS_VALID,2250,5380,101120,45000};
        m.air.q=(air_result_t){.enabled=true,.valid=true,.run_in=true,.stabilized=true,
            .accuracy=2,.iaq10=886,.tvoc=true,.tvoc_accuracy=2,.tvoc_ppb=184};
        scene(EPD_BURST);
        for(unsigned j=0;j<60;j++){
            m.air.q.iaq10+=4;m.air.q.tvoc_ppb++;
            m.env.temp_centi+=2;m.env.rh_centi-=2;m.env.pressure_pa+=1;
            m.env.gas_ohm+=18;frame_step(EPD_BURST,true);
        }
        end_scene("air-burst");
        m.view=ALBUM;m.page=CARD_PAGE;m.photo_count=2;
        scene(EPD_BURST);
        for(unsigned i=0;i<6;i++){m.photo=1-m.photo;frame_step(EPD_BURST,true);}
        end_scene("photos");
        /* Separated changes to the battery header and the bottom status row. */
        m.page=STATUS_PAGE;m.view=DEVICE;scene(p);
        for(unsigned i=0;i<19;i++){
            m.mv+=10;
            snprintf(m.player_ip,sizeof m.player_ip,"192.0.2.%u",i);
            frame_step(p,true);
        }
        end_scene("status");
        m=(model_t){.page=GAME_PAGE,.view=PLAY,.status=1,.mv=3820};
        trail_load(&m.trail,false);trail_begin(&m.trail,0,true);m.trail.gear=3;
        unsigned fast=EPD_BURST|EPD_PLAY|EPD_RAPID|(3u<<EPD_GEAR_SHIFT);
#if !defined(ORIGINAL_POLICY) && !defined(TRANSFER_SINGLE)
        fast|=EPD_PHASE;
        tails=0;
#endif
        scene(fast);
        for(unsigned i=0;i<244;i++){
            m.trail.frames++;
            m.trail.metres=i*5;m.trail.step=i/100;m.trail.score=i/100;
            m.trail.x=462-(i%100)*5;
            m.trail.jump=i%100<52?0:(i%100-51)*17;
            frame_step(fast,true);
        }
        end_scene("motion");
#if !defined(ORIGINAL_POLICY) && !defined(TRANSFER_SINGLE)
        /* Two unchanged target bitmaps still have pending exposure. */
        assert(tails==2);
#endif
        /* Simulate human pacing and the USB reading lease separately from
         * burst paging. Stationary header and 2.1.2 software gating. */
        static const unsigned pauses[]={1000,4000,12000,30000,55000};
        static const char *const names[]={"book-1","book-4","book-12","book-30","book-55"};
        for(unsigned k2=0;k2<sizeof pauses/sizeof pauses[0];k2++){
            m=(model_t){.status=3,.page=BOOK_PAGE,.view=READING};
            unsigned mode_read=EPD_BURST;
#ifndef ORIGINAL_POLICY
            mode_read|=EPD_USB_CACHE|EPD_USB_READ;
#endif
            book_open();assert(book_external() && book_total()>24);scene(mode_read);
            for(unsigned j=0;j<24;j++){
                tick+=pauses[k2]-88;
                (void)epd_service(tick,false);
                book_turn_deferred(1);frame_step(mode_read,true);
            }
            book_close();end_scene(names[k2]);
            /* Repeat on battery with and without an independent Wi-Fi
             * vote. There is no simulated deep sleep when it is online. */
            for(unsigned awake=0;awake<2;awake++){
                char key[48];snprintf(key,sizeof key,"%s-%s",awake?"awake":"battery",names[k2]);
                m=(model_t){.status=0,.page=BOOK_PAGE,.view=READING};
                unsigned policy=EPD_BURST;
#ifndef ORIGINAL_POLICY
                if(awake)policy|=EPD_AWAKE_READ;
#endif
                book_open();assert(book_external() && book_total()>24);scene(policy);
                for(unsigned j=0;j<24;j++){
                    tick+=pauses[k2]-88;
#ifndef ORIGINAL_POLICY
                    (void)epd_before_wait(tick,awake!=0);
#else
                    (void)epd_service(tick,false);
#endif
                    book_turn_deferred(1);frame_step(policy,true);
                }
                book_close();end_scene(key);
            }
        }
    }
    return 0;
}
