/* Drive the actual event loop with a deterministic clock and a slow panel.
 * No hardware, files or real delays. All publication paths are counted. */
#include "ui_fixtures.h"
#include <setjmp.h>
#define main firmware_main
#include "../project/ap/badge_app.c"
#undef main
void control_init(void){}
void home_push_load(model_t *m){assert(!m->home_enabled);}
uint32_t home_push_wait(uint32_t now,bool usb){(void)now;(void)usb;assert(0);return UINT32_MAX;}
bool home_push_tick(model_t *m,bool allowed,bool online,bool *redraw)
{
    (void)m;(void)allowed;(void)online;(void)redraw;
    assert(0); /* never enabled */
    return false;
}
bool card_meter_active(void){return false;}
bool control_tick(model_t *m,bool idle,bool *redraw){(void)m;(void)idle;(void)redraw;return false;}
uint32_t sensors_identity(void){return 7;}
void net_beacon(uint8_t mode,uint16_t mv,uint8_t power,const elevation_t *z){(void)mode;(void)mv;(void)power;(void)z;}
int bk_get_env_enhance(const char *k,void *v,int n){(void)k;(void)v;(void)n;return 0;}
int bk_set_env_enhance(const char *k,const void *v,int n){(void)k;(void)v;(void)n;assert(0);return -1;}
uint32_t inference_builtin_id(void){return 0xE36D2E1A;}
uint32_t inference_disk_id(void){assert(0);return 0;}
bool inference_custom(inference_t *r,uint32_t now,bool card,uint32_t prior){
    assert(!prior);return inference_start(r,now,card);
}
void air_usb_preference(uint32_t old,unsigned status){(void)old;(void)status;assert(0);}
const uint8_t *air_usb_trial_data(void){assert(0);return NULL;}
bool inference_trial(inference_t *r,uint32_t ms,const uint8_t *data,unsigned size){
    (void)r;(void)ms;(void)data;(void)size;assert(0);return false;
}

/* The model transfer is exercised by test_model_slot.c with production code.
 * This test measures the air loop with the model service idle. */
uint8_t storage_install_model(const uint8_t *src,unsigned size,uint32_t id,uint32_t epoch){
    (void)src;(void)size;(void)id;(void)epoch;assert(0);return 6;
}
bool air_usb_model_tick(bool idle,bool present,uint32_t epoch,air_model_writer save){
    (void)idle;(void)present;(void)epoch;assert(save==install_odor);return false;
}
static bool aux_requested;
static aux_result_t aux_finished;
bool air_usb_aux_begin(bool allow){
    bool go=aux_requested&&allow;aux_requested=false;return go;
}
void air_usb_aux_finish(const aux_result_t *r){aux_finished=*r;}
void mic_poll(mic_meter_t *m,bool r,bool v){(void)m;(void)r;(void)v;assert(0);}
static unsigned ticks, measures, packets, lines, beeps, paints, events, stopped;
static bool interrupt_scan, cooled;
static jmp_buf finished;
static unsigned logged[4][8];
static reading_t latest;
unsigned rtos_get_time(void){return ticks;}
void bk_init(void){}
int rtos_create_thread(beken_thread_t *t,unsigned priority,const char *name,
    void(*fn)(void*),unsigned n,void*arg)
{ (void)t;(void)priority;(void)name;(void)fn;(void)n;(void)arg;return BK_OK; }
void net_init(bool enabled){(void)enabled;}
void net_wifi_request(bool on){(void)on;}
bool net_wifi_serving(void){return false;}
bool monitor_paper(bool enter){return enter;}
void net_live(uint16_t mv,uint8_t supply){(void)mv;(void)supply;assert(0);}
void voice_init(void){}
void ink_update_poll(bool idle){(void)idle;}
void voice_wake_allow(bool yes){(void)yes;}
bool voice_focus_requested(void){return false;}
void board_output(unsigned pin,bool high){(void)pin;(void)high;}
bool board_level(unsigned pin){return pin==PIN_POWER_GOOD;}
bool card_present(void){return true;}
void board_light_test(void){}
void board_beep(void){beeps++;}
bool controls_start(void){return true;}
static bool key_waiting,mail_waiting,media_busy;
bool control_pending(void){return mail_waiting;}
bool control_media_idle(void){return !media_busy && !mail_waiting;}
bool controls_pending(void){return key_waiting;}
button_t controls_read(void){return KEY_NONE;}
void controls_flush(void){}
void controls_play(bool active){(void)active;}
uint32_t epd_service(uint32_t now,bool stop){(void)now;(void)stop;return UINT32_MAX;}
uint32_t epd_idle_sync(uint32_t now){
    assert((app.status&1u) && (app.page==BOOK_PAGE || photo_role()));
    assert(!app.hp_pending && !app.sensor_owned && !app.music);
    (void)now;return UINT32_MAX;
}
uint32_t epd_before_wait(uint32_t now,bool allow){(void)now;(void)allow;return UINT32_MAX;}
energy_stats_t energy_stats(void){return (energy_stats_t){0};}
uint64_t epd_drive_ms(uint32_t *activations){*activations=paints;return paints*800u;}
bool epd_last_full(void){return false;}
bool epd_gray_available(void){return true;}
bool epd_present_gc16_poll(const uint8_t *h,const uint8_t *l,struct ink_gc16 *e,bool clean,epd_idle_fn fn)
{(void)h;(void)l;(void)e;(void)clean;(void)fn;assert(!"unexpected GC16 air page");return false;}
bool epd_present_gray_poll(const uint8_t *h,const uint8_t *l,bool force,epd_idle_fn fn)
{(void)h;(void)l;(void)force;(void)fn;assert(!"unexpected gray air page");return false;}
uint32_t epd_base_wait(uint32_t now){(void)now;return UINT32_MAX;}
bool epd_base_poll(uint32_t now,bool allow,epd_idle_fn fn)
{(void)now;(void)allow;(void)fn;return false;}
bool epd_last_rapid(void){return false;}
uint32_t epd_air_wait(uint32_t now){(void)now;return 0;}
bool epd_air_care(uint32_t now){(void)now;return false;}
bool epd_last_continuation(void){return false;}
bool epd_motion_pending(void){return false;}
uint32_t epd_clean_wait(uint32_t now){(void)now;return UINT32_MAX;}
bool epd_present(const uint8_t *p,unsigned mode){(void)mode;return epd_update(p);}
bool epd_present_poll(uint8_t *p,unsigned mode,epd_idle_fn fn){
    if(fn && !(mode&EPD_RAPID)){
        assert(clock_held);
        fn(ticks,false);assert(clock_held);
        fn(ticks,true);assert(!clock_held && render_wait.released==ticks);
        fn(ticks+3,true);assert(!clock_held && render_wait.released==ticks);
    }
    return epd_present(p,mode);
}
void sensors_start(void){}
void battery_report(void){}
void monitor_resume_reference(void){resumes++;}
uint16_t battery_read(void){return 4100;}
void nose_step(void){smell=NOSE_UNSTABLE;stopped=ticks;}
int nose_progress(void){return 0;}
bool nose_export(uint32_t stamp){(void)stamp;assert(0);return false;}
bool epd_update(const uint8_t *pixels)
{
    (void)pixels;
    ++paints;
    if (app.env.gas==GAS_COOLING) cooled=true;
    ticks+=2370;
    return true;
}
reading_t sensors_sample(void)
{
    assert(smell!=NOSE_RUNNING);
    if (stopped) assert(ticks-stopped>=GAS_COOLDOWN_MS);
    ++measures;
    ticks+=125;
    return (reading_t){true,GAS_VALID,2200+(int)measures,5700,101000,60000+measures*10};
}
void net_publish(const reading_t *r,uint16_t mv)
{
    assert(mv==4100);
    latest=*r;
    ++packets;
}
int storage_append(const char *line)
{
    assert(lines<4 && packets>=lines+1);
    unsigned *v=logged[lines++];
    assert(sscanf(line,"%u,%u,%u,%u,%u,%u,%u,%u",v,v+1,v+2,v+3,v+4,v+5,v+6,v+7)==8);
    assert(v[1]==4100 && v[2]==latest.valid && v[3]==(latest.gas==GAS_VALID));
    assert(v[4]==(unsigned)latest.temp_centi && v[7]==latest.gas_ohm);
    return 0;
}
void wait_for_event(uint32_t ms)
{
    assert(++events<90);
    if (interrupt_scan && measures==2 && !stopped) {
        smell=NOSE_RUNNING;
        return;
    }
    if (lines==2) longjmp(finished,1);
    ticks+=ms;
}
static void reset(void)
{
    ticks=UINT32_MAX-3500;
    measures=packets=lines=beeps=paints=events=stopped=0;
    cooled=false;
    smell=NOSE_IDLE;
    memset(&app,0,sizeof app);
}
/* Feed every three-second report through the production scheduler for a
 * day. Compare presentation requests, never claim they are mAh or paints. */
#ifdef INK_ENERGY_TRACE
#include "energy_trace.inc"
#endif
static unsigned desk_day(bool adaptive)
{
    reset();mock_monitor=true;app.page=ENV_PAGE;app.status=0;app.mv=4100;
    mock_report=(env_report_t){.env={true,GAS_VALID,2240,4900,101325,48000},
        .climate=CLIMATE_OK,
        .q={.valid=true,.stabilized=true,.run_in=true,.enabled=true,.accuracy=3,.iaq10=615}};
    uint32_t start=ticks,schedule=start;
    energy_policy_t p={.used_at=ticks};
    unsigned count=0,records=0,edges=0,worst=0;
    bool previous=false,stable_seen=false,burst_seen=false;
    uint32_t change=0;
    air_logs=0;
    for(unsigned i=0;i<28800u;i++){
        unsigned ms=i*3000u;
        ticks=start+ms;app.now=ticks;
        bool focus=ms>=50000000u && ms<50015000u;
        (void)energy_wifi(&p,ticks,ENERGY_ECO,false,false,focus);
        air_energy(ticks,adaptive&&p.quiet,false);
        bool high=i%4800u>=1501u && i%4800u<1541u;
        if(previous!=high){change=ms;previous=high;edges++;}
        mock_report.env.rh_centi=4900u+high*300u+(i%5u);
        mock_report.env.temp_centi=2240u+(i%3u);
        mock_report.published=ticks-65u;mock_report.serial=i+1;
#ifdef INK_ENERGY_TRACE
        if(drifting)desk_variation(i);
#endif
        if(advance_lp(ticks,&schedule)){
            count++;
#ifdef INK_ENERGY_TRACE
            day_frame(ms);
#endif
        }
        if(change && (app.air.env.rh_centi>5100)==high){
            if(ms-change>worst)worst=ms-change;
            change=0;
        }
        if(change)assert(ms-change<=12000u);
        if(focus)assert(!app.energy_quiet && app.energy_rate==E_RATE_LIVE);
        if(app.energy_rate==E_RATE_STILL)stable_seen=true;
        if(app.energy_rate==E_RATE_TRACK)burst_seen=true;
        assert(lines==(unsigned)(i%100u==0));
        records+=lines;lines=0;
    }
    assert(records==288 && air_logs==288 && !measures && edges==12 && !change && worst<=12000);
    assert(adaptive==(stable_seen && burst_seen));
    fprintf(stderr,"PASS daily air schedule adaptive=%u, reports=28800 publications=%u log=%u edges=%u worst_ms=%u\n",
            adaptive,count,records,edges,worst);
    return count;
}
#include "test_timed.inc"
int main(void)
{
    jacket_guard_t g={.start=UINT32_MAX-102,.prime=true,.usb=true};
    ticks=g.start+JACKET_IDLE_MS-1u;assert(!jacket_stop(&g));
    ticks++;assert(jacket_stop(&g) && g.expired);
    ticks=g.start;
    g.expired=false;
    mail_waiting=true;assert(jacket_stop(&g) && !g.expired);
    mail_waiting=false;
    g.prime=false;
    ticks+=JACKET_IDLE_MS+500u;
    assert(!jacket_stop(&g));
    key_waiting=true;assert(jacket_stop(&g) && !g.expired);
    key_waiting=false;g.usb=false;assert(jacket_stop(&g) && !g.expired);
    ticks=0;
    assert(jacket_power(true,0,true,true) && jacket_power(false,3900,false,false));
    assert(!jacket_power(false,3699,false,false) && !jacket_power(false,4000,true,false) &&
           !jacket_power(false,4000,false,true) && !jacket_power(false,5010,false,false));
    puts("PASS idle jacket timer wrap, foreground has no restart deadline, key, request and cable preemption");
#ifdef INK_ENERGY_TRACE
    const char *variant=getenv("INK_DAY");
    if(variant){
        assert(strlen(variant)==2);
        drifting=variant[0]=='1';
        unsigned frames=variant[0]=='2'?supplied_day(variant[1]=='1'):desk_day(variant[1]=='1');
        printf("end %u\n",frames);
        return 0;
    }
#endif
    test_timed();
    chat_paint_t pc={0};uint32_t delay;
    app=(model_t){.page=VOICE_PAGE,.view=ROOT,.voice=VOICE_TEXT,.quick_pages=8};
    voice=VOICE_TEXT;
    for(unsigned j=0;j<20;j++)reply_append(&fixture,"一行\n");
    assert(chat_trigger(&pc,VOICE_TEXT,0,1,&delay)&&app.reply_page==1);
    chat_commit(&pc,1,UINT32_MAX-20u);
    assert(!chat_trigger(&pc,VOICE_TEXT,10,2,&delay)&&delay==104);
    assert(chat_trigger(&pc,VOICE_TEXT,114,2,&delay));
    app_input(&app,KEY_PREV,true);assert(app.reply_pinned&&!app.reply_page);
    assert(chat_trigger(&pc,VOICE_TEXT,154,3,&delay)&&!app.reply_page);
    assert((paint_mode(true)&(EPD_RAPID|EPD_STREAM))==(EPD_RAPID|EPD_STREAM));
    app.quick_profile=QUICK_LIGHT;
    assert(paint_mode(true)==(EPD_BURST|EPD_RAPID|EPD_LIGHT));
    chat_commit(&pc,2,155);assert(!chat_trigger(&pc,VOICE_TEXT,250,3,&delay)&&delay==1);
    assert(chat_trigger(&pc,VOICE_TEXT,251,3,&delay));
    app.quick_profile=QUICK_DEEP;
    assert(paint_mode(true)==(EPD_BURST|EPD_RAPID|EPD_DEPTH));
    chat_commit(&pc,2,155);assert(!chat_trigger(&pc,VOICE_TEXT,334,3,&delay)&&delay==1);
    assert(chat_trigger(&pc,VOICE_TEXT,335,3,&delay));
    app.quick_pages=0;assert(!(paint_mode(true)&(EPD_RAPID|EPD_STREAM)));
    chat_commit(&pc,3,155);
    assert(!chat_trigger(&pc,VOICE_TEXT,900,4,&delay)&&delay==305);
    assert(chat_trigger(&pc,VOICE_DONE,901,4,&delay));
    mock_report=(env_report_t){.serial=3,.env={.valid=true,.temp_centi=2011,.rh_centi=5782,.pressure_pa=101208}};
    offer_sample(true,1200);assert(offered.allow&&offered.valid&&!offered.held&&offered.temp100==2011);
    offer_sample(false,1201);assert(!offered.allow&&!offered.valid);
    height_reset(&app.height);
    assert(height_reference(&app.height,HEIGHT_QNH,101350,1220));
    test_options=ASSIST_EXTRA;
    mock_report.published=1500;
    offer_sample(true,1700);assert(offered.valid && !offered.altitude);
    mock_report.serial++;mock_report.published+=3000;mock_report.env.pressure_pa+=3;
    offer_sample(true,4700);assert(offered.altitude && offered.height10==app.height.height10);
    assert(offered.height10!=height_estimate(&app.height,mock_report.env));
    assert(offered.altitude_reference==1220);
    mock_report.serial++;mock_report.published+=3000;mock_report.env.pressure_pa+=80;
    offer_sample(true,7700);assert(offered.valid && !offered.altitude && app.height.suspect);
    mock_report.serial++;mock_report.published+=3000;mock_report.env.pressure_pa-=80;
    offer_sample(true,10700);assert(!offered.altitude && !app.height.suspect);
    mock_report.serial++;mock_report.published+=3000;
    offer_sample(true,13700);assert(offered.altitude);
    app.previous_air=mock_report;mock_report.recovering=true;
    offer_sample(true,14700);assert(offered.held && !offered.altitude && !offered.valid && !offered.temp100);
    mock_report.env.gas=GAS_COOLING;
    offer_sample(true,16700);assert(offered.valid && !offered.held && !offered.iaq && !offered.tvoc);
    mock_report.recovering=false;mock_report.serial++;mock_report.published+=16000;
    offer_sample(true,29700);assert(!offered.altitude);
    mock_report.serial++;mock_report.published+=3000;
    offer_sample(true,32700);assert(offered.altitude);
    test_options=0;
    offer_sample(true,33700);assert(!offered.altitude && offered.pa==0 && offered.valid);
    offer_sample(false,33701);
    puts("PASS extended altitude requires matching filtered pressure, two fresh samples, no spike, hold or long gap");
    app=(model_t){0};mock_report=(env_report_t){0};memset(&fixture,0,sizeof fixture);voice=0;
    puts("PASS live text, pinned pages, throttle rollover, final flush, page-scoped snapshot");
    for(unsigned list=0;list<2;list++){
        app=(model_t){.view=list?BOOK_LIST:ROOT,.page=BOOK_PAGE,.status=9,.mv=3900};
        assert(paint_mode(true)==(EPD_BURST|EPD_USB_CACHE));
        assert(paint_mode(false)==(EPD_BURST|EPD_USB_CACHE));
        app.status=8; /* TF present, no USB */
        assert(!awake_mode(true) && !paint_mode(false) && paint_mode(true)==EPD_BURST);
        app.status=1; /* USB, no TF */
        assert(!paint_mode(false) && paint_mode(true)==EPD_BURST);
        app.status=9;app.music=true;assert(!paint_mode(true));app.music=false;
        app.hp_pending=true;assert(!paint_mode(true));app.hp_pending=false;
        app.sulfur_auto=true;assert(!paint_mode(true));app.sulfur_auto=false;
        app.sensor_owned=true;assert(!paint_mode(true));app.sensor_owned=false;
        app.clean_request=true;assert(paint_mode(true)==EPD_CLEAN);app.clean_request=false;
        app.quick_pages=2;
        if(list)assert(paint_mode(true)==EPD_BURST);
        else assert(paint_mode(true)==(EPD_USB_CACHE|quick_mode(false)));
    }
    puts("PASS cover and book list use a short USB lease only with TF, no trial change");
    app=(model_t){.view=READING,.page=BOOK_PAGE,.status=1};
    assert(paint_mode(false)==(EPD_BURST|EPD_USB_CACHE|EPD_USB_READ));
    app.quick_pages=2;
    assert(paint_mode(true)==(EPD_BURST|EPD_USB_CACHE|EPD_USB_READ|EPD_RAPID|EPD_STREAM));
    app.mv=3980;
    assert(!awake_mode(true));
    app.status=0;
    assert(paint_mode(true)==(EPD_BURST|EPD_RAPID|EPD_STREAM));
    assert(!awake_mode(false) && awake_mode(true)==EPD_AWAKE_READ);
    app.mv=3399;assert(!awake_mode(true));
    app.mv=4501;assert(!awake_mode(true));
    app.mv=3400;assert(awake_mode(true)==EPD_AWAKE_READ);
    app.hp_pending=true;assert(!awake_mode(true));app.hp_pending=false;
    app.page=VOICE_PAGE;app.view=ROOT;
    app.voice=VOICE_LISTENING;assert(!awake_mode(true));
    app.voice=VOICE_TEXT;assert(awake_mode(true)==EPD_AWAKE_CHAT);
    app.bridge=true;assert(!awake_mode(true));app.bridge=false;
    app.voice=VOICE_BIND;assert(!awake_mode(true));
    app.page=BOOK_PAGE;app.view=BOOK_MENU;assert(awake_mode(true)==EPD_AWAKE_READ);
    puts("PASS extended digital cache requires a linked battery reader or text answer, guarded supply and no competing sensor request");
    for(unsigned i=0;i<=ASSIST_PREFS;i++){
        if(i==PLAY)continue;
        app.status=1;app.view=(view_t)i;
        bool sensitive=i==PAIR || i==FORGET || i==TAG_WRITE || i==TRIM_CONFIRM || i==MIC_CHECK || i==SPEED_PROMPT;
        assert(approval_screen()==sensitive);
        assert(!!(paint_mode(true)&EPD_RAPID)==!sensitive);
        if(!sensitive)assert(paint_mode(true)&EPD_USB_CACHE);
    }
    app.focus=PREF_SAVE;assert(approval_screen() && !(paint_mode(true)&EPD_RAPID));
    app.page=VOICE_PAGE;app.view=ROOT;app.voice=VOICE_BIND;
    assert(approval_screen() && !(paint_mode(true)&EPD_RAPID));
    app=(model_t){.view=READING,.page=BOOK_PAGE};
    app.quick_pages=0;assert(paint_mode(true)==EPD_BURST && !paint_mode(false));
    app=(model_t){.view=ALT_VIEW};
    mock_report=(env_report_t){.serial=5,.published=100,.env={.valid=true,.temp_centi=2011,.rh_centi=5782,.pressure_pa=101208}};
    assert(height_poll(&app,100,true)&&app.height.running&&imu_starts==1);
    assert(height_timeout(&app,100)==300);
    for(int j=410;j<2100;j+=42)assert(!height_poll(&app,j,true));
    assert(imu_steps>=35 && app.height.imu_mode==IMU_STILL);
    assert(height_fix_begin(&app.height,FIX_ZERO,0,2100));
    app.height.fix.count=2;
    unsigned polled=imu_steps;
    for(unsigned j=2100;j<3100;j+=3){
        imu_moving=j>=2400 && j<2500;
        height_busy(j);
    }
    assert(imu_steps-polled==24 && app.height.imu_mode==IMU_MOVING);
    assert(!app.height.fix.count && app.height.fix.status==FIX_UNSTEADY);
    height_fix_cancel(&app.height,3100);
    polled=imu_steps;app.view=ROOT;height_busy(3300);assert(imu_steps==polled);
    puts("PASS factory BUSY polling, 24 IMU observations in 1 s, 100 ms motion rejects a partial fix");
    app.view=ALT_VIEW;
    imu_offline=true;
    for(int j=3380;j<3700;j+=42)(void)height_poll(&app,j,true);
    assert(!app.height.running&&imu_stops==1&&app.height.imu_mode==IMU_LOST);
    app.view=ROOT;assert(!height_poll(&app,3800,true));
    assert(height_timeout(&app,3800)==UINT32_MAX);
    imu_offline=false;
    ticks=UINT32_MAX-180u;aux_requested=true;
    assert(aux_step(true)&&aux.running);ticks+=309;
    assert(aux_step(true)&&!aux.result.samples);ticks++;
    for(unsigned i=0;i<32;i++){assert(aux_step(true)==(i<31));ticks+=42u;}
    assert(aux_finished.state==AUX_DONE && aux_finished.samples==32 && aux_finished.still==15);
    assert(aux_finished.reader[0]==1 && aux_finished.reader[5]==aux_finished.reader[6]);
    assert(aux_finished.flags==127 && aux_finished.mean_mg==1000 && !aux_finished.peak_dps10);
    assert(imu_stops==2 && !nfc_writes && !aux.running);
    aux_requested=true;assert(aux_step(true)&&!aux_step(false)&&aux_finished.state==AUX_CANCEL);
    aux_requested=true;assert(aux_step(true));ticks+=3600u;
    assert(!aux_step(true)&&aux_finished.state==AUX_CANCEL&&imu_stops==4);
    imu_offline=aux_requested=true;assert(!aux_step(true)&&!aux.running&&aux_finished.errors==1);
    assert(aux_finished.flags==31 && !nfc_writes);imu_offline=false;ticks=0;
    puts("PASS silent USB diagnostics, motion classification, no NFC writes, cable veto, wrap + timeout");
    app=(model_t){0};mock_report=(env_report_t){0};
    puts("PASS non-blocking IMU start, data polling and standby on bus errors");
    charge_filter_t cf={0};bool settling;
    unsigned now=UINT32_MAX-79;
    assert(charge_filter(&cf,3,0,now,&settling)==1 && settling);
    assert(charge_filter(&cf,3,1,now+159,&settling)==1 && settling);
    assert(charge_filter(&cf,3,1,now+160,&settling)==3 && !settling);
    assert(charge_filter(&cf,1,3,now+162,&settling)==3 && settling);
    assert(charge_filter(&cf,2,3,now+165,&settling)==0 && !settling);
    assert(charge_filter(&cf,1,0,now+166,&settling)==1 && !settling);
    assert(charge_filter(&cf,3,1,now+168,&settling)==1 && settling);
    assert(charge_filter(&cf,1,1,now+200,&settling)==1 && !settling);
    app.page=ENV_PAGE;app.status=0;app.mv=3300;
    assert(!reference_slot(500,500,250000));
    app.mv=3900;assert(reference_slot(500,500,250000));
    app.air_only=true;assert(!reference_slot(500,500,250000));
    for(unsigned i=0;i<28800;i++){
        uint32_t t=UINT32_MAX-179999u+i*3000u;
        assert(!reference_slot(t,t-1,t+250000u));
    }
    puts("PASS manual sulfur mode, 28800 eligible 3s LP slots across rollover without automatic scans");
    app.air_only=false;
    assert(!reference_slot(500,501,250000) && !reference_slot(500,500,130500));
    app.page=VOICE_PAGE;assert(!reference_slot(500,500,250000));
    app.hp=(inference_t){.reference=true,.count=2,.score={56,944},.best=1,.votes=2,.state=AI_OK};
    remember_reference();assert(app.sulfur_valid && app.sulfur_score==56);
    app.hp.reference=false;app.hp.score[0]=900;remember_reference();assert(app.sulfur_score==56);
    app.hp.reference=true;app.hp.state=AI_NO_RESULT;remember_reference();assert(!app.sulfur_valid);
    puts("PASS charge edge, unplug, bounce, rollover, reference scheduling and score isolation");
    /* Hidden shelf work never adds a paint or opens a volume. Queue and
     * transfer vetoes leave the attempt available. After an I/O failure
     * that same revision should never be polled repeatedly. */
    extern unsigned fixture_books,preview_reads;
    extern bool mock_preview_io;
    fixture_books=2;
    book_scan();
    unsigned tried=0;
    key_waiting=true;prime_jacket(&tried,true);key_waiting=false;
    media_busy=true;prime_jacket(&tried,true);media_busy=false;
    prime_jacket(&tried,false);
    assert(!tried && !preview_reads && !clock_held);
    mock_preview_io=true;prime_jacket(&tried,true);mock_preview_io=false;
    assert(tried==book_revision() && preview_reads==1 && !clock_held);
    prime_jacket(&tried,true);
    assert(preview_reads==1 && book_jacket_pending(0,1));
    preview_reads=0;
    reset();
    if (!setjmp(finished)) task(NULL);
    assert(packets==11 && lines==2 && app.used==2 && measures==34 && paints==12);
    assert(preview_reads==1 && !book_total() && book_jacket(0)->pixels && !book_jacket(1));
    assert(!book_jacket_pending(0,1) && !book_jacket_step(0,1) && preview_reads==1);
    fixture_books=0;
    puts("PASS selected jacket once while idle, no hidden redraw, no speculative retry on bad media");
    assert(logged[0][4]==2201 && logged[0][7]==60030);
    assert(logged[1][4]==2232 && logged[1][7]==60330);
    assert(logged[1][0]-logged[0][0]==BADGE_SAMPLE_MS+125);
    assert(app.history[1].time==logged[1][0]);
    /* Retrying manually during a manual request cannot duplicate the row. */
    observation_t o={0};
    uint32_t next=ticks+120000;
    for(int i=0;i<3;i++){
        app.sample_request=true;
        advance_air(&o,&next);
        ticks+=110;
    }
    assert(!o.active && beeps==1 && lines==3 && app.used==2 && packets==12);
    assert(logged[2][4]==2235 && logged[2][7]==60360);
    /* A stalled visit must close the batch without recycling earlier gas. */
    next=ticks;
    advance_air(&o,&next);
    ticks+=GAS_AIR_TIMEOUT_MS;
    advance_air(&o,&next);
    assert(lines==4 && logged[3][3]==0 && logged[3][7]==0 && app.used==3);
    assert(logged[3][4]==2238 && app.env.gas==GAS_INVALID);
    reset();
    interrupt_scan=true;
    if (!setjmp(finished)) task(NULL);
    assert(stopped && cooled && packets==11 && app.used==2);
    /* Post-scan first TPH comes from #3. The long screen refresh resets the gas window, so the median is #5 of #4..6. */
    assert(logged[0][4]==2203 && logged[0][7]==60050);
    assert(logged[0][0]-stopped==GAS_COOLDOWN_MS+125);
    assert(logged[1][0]-logged[0][0]==BADGE_SAMPLE_MS+125);
    reset();
    o=(observation_t){0};
    next=ticks+150;
    app.sample_request=true;
    for(int i=0;i<3;i++){advance_air(&o,&next);ticks+=110;}
    assert(!o.active && beeps==1 && lines==1 && app.used==1);
    assert(next==logged[0][0]+BADGE_SAMPLE_MS);
    app.status=0;
    assert(air_wait(app.last_air,next)==60000u);
    app.status=1;
    assert(air_wait(app.last_air,next)==30000u);
    app.page=BOOK_PAGE;
    assert(air_wait(app.last_air,next)==BADGE_SAMPLE_MS);
    reset();mock_monitor=true;app.status=1;
    mock_report=(env_report_t){0};
    next=ticks;
    assert(!advance_air(&o,&next) && app.air_waiting && !measures);
    mock_report=(env_report_t){.serial=1,.env={true,GAS_VALID,2200,5600,100100,35000},
        .q={.valid=true,.stabilized=true,.run_in=true,.enabled=true,.accuracy=3,.iaq10=770}};
    ticks+=2600;assert(advance_air(&o,&next));
    assert(app.used==1 && app.history[0].valid==1 && app.history[0].iaq10==770 && !measures && air_logs==1);
    app.sample_request=true;assert(advance_air(&o,&next));assert(beeps==1 && app.used==1 && air_logs==2);
    ticks+=BADGE_USB_LIVE_MS;assert(advance_air(&o,&next));assert(!measures && air_logs==2);
    mock_report=(env_report_t){0};ticks=next;assert(!advance_air(&o,&next));
    ticks+=8600;assert(advance_air(&o,&next) && !app.env.valid && !app.history[1].valid);
    assert(!measures && app.used==2 && air_logs==3);
    app.used=1;app.page=ENV_PAGE;app.status=1;
    assert(air_wait(app.last_air,app.last_air+12000)==6000);
    app.status=0;assert(air_wait(app.last_air,app.last_air+17000)==15000);
    app.energy_quiet=true;
    assert(air_wait(app.last_air,app.last_air+75000u)==60000u);
    assert(air_wait(app.last_air,app.last_air+1500u)==1500u);
    reset();app.page=ENV_PAGE;app.status=0;app.energy_quiet=true;
    mock_report=(env_report_t){.serial=29,.published=ticks,.env={true,GAS_VALID,2100,5400,101100,37500},
        .q={.valid=true,.stabilized=true,.run_in=true,.enabled=true,.accuracy=3,.iaq10=481}};
    next=ticks;assert(advance_air(&o,&next));
    assert(air_wait(ticks,next)==ENERGY_PROBE_MS+65u);
    assert(air_wait(ticks+ENERGY_PROBE_MS+65u,next)==ENERGY_PROBE_MS);
    mock_report.serial++;mock_report.env.rh_centi+=230;
    assert(air_wait(ticks+2u*ENERGY_PROBE_MS+65u,next)==0);
    puts("PASS static battery interval, earlier history deadline and significant-change probe");
    reset();app.page=ENV_PAGE;app.status=1;
    mock_report=(env_report_t){.serial=10,.published=ticks-2900,.env={true,GAS_VALID,2200,5600,100100,35000},
        .q={.valid=true,.stabilized=true,.run_in=true,.enabled=true,.accuracy=3,.iaq10=770}};
    next=ticks;assert(advance_air(&o,&next));
    assert(air_wait(ticks,next)==2200u);
    mock_report.serial++;mock_report.published+=3000u;
    ticks+=2200u;assert(!advance_air(&o,&next) && air_wait(ticks,next)==965u);
    ticks+=965u;mock_report.serial++;mock_report.published+=3000u;
    assert(advance_air(&o,&next) && app.air.serial==12);
    assert(air_wait(ticks,next)==3000u);
    mock_report.serial++;mock_report.published+=3000u;mock_report.q.iaq10=805;
    ticks+=3000u;assert(advance_air(&o,&next) && app.air.serial==13 && !measures);
    app.now=ticks;app_air_capture(&app);assert(app_full_held(&app) && app_gas_held(&app));
    app.now+=123000u;
    mock_report=(env_report_t){.serial=14,.published=app.now,.env={true,GAS_COOLING,2190,5610,100099,0},
        .recovering=true,.climate=CLIMATE_WAIT};
    assert(!app_air_accept(&app,&mock_report));
    mock_report.climate=CLIMATE_OK;assert(app_air_accept(&app,&mock_report));
    assert(!app_full_held(&app) && app_gas_held(&app) && app_display_gas(&app)->serial==13);
    app_sample(&app,app.now,mock_report.env,true);
    assert(!app.history[1].valid && !app.history[1].iaq10 && !app.history[1].tvoc &&
        !app.history[1].eco2 && app.history[1].r.temp_centi==2190);
    app.now+=360000u;assert(app_air_bucket(&app) && app_gas_held(&app));
    app.now+=118000u;assert(!app_air_bucket(&app) && !app_gas_held(&app));
    assert(app_display_gas(&app)==&app.air && !app.previous_air.env.valid);
    assert(tvoc_outside(49) && !tvoc_outside(50) && !tvoc_outside(1200) && tvoc_outside(1201));
    unsigned fixed=desk_day(false),governed=desk_day(true);
    assert(governed*4u<fixed);
    puts("PASS adaptive 3 s update, 6 s heartbeat, wrap, independent climate, UI-only gas, expiry, assistant and TVOC flags");
    puts("PASS BSEC snapshot, 6s USB and 15s battery cadence, log, late start, manual refresh and stale invalidation");
    puts("PASS event loop: USB 30s, battery 60s, 9 live + 2 logged batches, wrap, delayed display, manual overlap, deadline, first TPH,  scan interruption and 30s cooldown");
}

/* No BLE controller in the headless environmental test. */
bool net_lab_open(void){return false;}
bool net_direct_start(void){return false;}
void net_direct_stop(void){}
direct_state_t net_direct_view(direct_label_t *dst){
    if(dst)memset(dst,0,sizeof *dst);
    return DIRECT_OFF;
}
bool net_lab_window(void){return false;}
bool job_busy(void){return false;}
bool job_cancelled(void){return false;}
void job_cancel(void){}
void job_finish(inference_t *r){(void)r;assert(0);}
bool job_record(const inference_t *r,const hp_wire_t *w){(void)r;(void)w;assert(0);return false;}
unsigned job_tick(bool idle,bool usb,unsigned mv,inference_t *r){
    (void)idle;(void)usb;(void)mv;(void)r;return 0;
}
