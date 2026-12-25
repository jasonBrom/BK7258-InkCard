#include "bk_private/bk_init.h"
#include <components/system.h>
#include <os/os.h>
#include "ui.h"
#include "control.h"
#include "home_push.h"
#include "book.h"
#include "storage.h"
#include "voice.h"
#include "connectivity.h"
#include "nose.h"
#include "gas_quality.h"
#include "air_usb.h"
#include "offline.h"
#include "air_readout.h"
#include "bk_ef.h"
#include "odor_choice.inc"
#include <stdio.h>
#if BADGE_EPD_ENABLE && !defined(BOOK_HOST_TEST)
#include <modules/pm.h>
#endif

/* The PM vote belongs to the display. Never change audio or radio votes.
 * Keep it between adjacent motion frames, drop it before idle or sleep. */
static bool clock_held;
static void render_clock(bool run)
{
#if BADGE_EPD_ENABLE && !defined(BOOK_HOST_TEST)
    if(run!=clock_held && bk_pm_module_vote_cpu_freq(PM_DEV_ID_DISP,
            run?PM_CPU_FRQ_480M:PM_CPU_FRQ_DEFAULT)==BK_OK)clock_held=run;
#else
    clock_held=run;
#endif
}

/* The foreground remains the only owner of both FatFs and the shelf.
 * Limit speculation to one selected cover per directory revision. Never
 * throw away a partially decoded foreground image just to paint a timer. */
enum { JACKET_IDLE_MS=2400 };
typedef struct {uint32_t start;bool prime,expired,usb;} jacket_guard_t;
static bool jacket_stop(void *context)
{
    jacket_guard_t *g=context;
    if(controls_pending() || g->usb!=!board_level(PIN_USB_PRESENT_N))return true;
    if(g->prime){
        if(control_pending())return true;
        if((uint32_t)(rtos_get_time()-g->start)>=JACKET_IDLE_MS)g->expired=true;
    }
    return g->expired;
}
static bool jacket_power(bool usb,uint16_t mv,bool reserve,bool quiet)
{
    /* No extra background work on a low, indeterminate or rested pack. */
    return usb || (!reserve && !quiet && mv>=3700u && mv<=4800u);
}
static void prime_jacket(unsigned *tried,bool usb)
{
    unsigned revision=book_revision();
    if(!revision || *tried==revision || !book_jacket_pending(book_choice(),1) ||
       controls_pending() || !control_media_idle() || usb!=!board_level(PIN_USB_PRESENT_N))return;
    *tried=revision;
    jacket_guard_t g={.start=rtos_get_time(),.prime=true,.usb=usb};
    render_clock(true);
    unsigned ret=book_jacket_prime(jacket_stop,&g);
    render_clock(false);
    (void)ret;
    BK_LOGI("ink","JPRIME=%u,%u,%u\r\n",ret,(unsigned)(rtos_get_time()-g.start),(unsigned)g.expired);
}

static uint8_t frame[BADGE_FB_SIZE];
static model_t app;
#include "timed_tf.inc"
#include "chat_panel.inc"
#include "height_service.inc"
#include "profile_store.inc"
#include "energy_store.inc"
#include "panel_store.inc"
#include "panel_cycle.h"
#include "aux_test.inc"

/* After the final SPI completion and a confirmed BUSY edge the panel
 * scans independently. Return the display's frequency vote now. Do not
 * release it on a reset wait, at LUT load, or between motion frames.
 * The PM service arbitrates other clients. EPQ times the request only. */
static struct {uint32_t released;bool tried;} render_wait;
static void panel_idle(uint32_t now,bool driving)
{
    if(driving && clock_held && !render_wait.tried){
        render_wait.tried=true;
        render_clock(false);
        now=rtos_get_time();
        render_wait.released=now;
    }
    height_busy(now);
    if(driving && app.view==READING && !app.music)(void)ui_ahead_step();
}
static unsigned status_bits(void)
{
    bool usb=!board_level(PIN_USB_PRESENT_N);
    return (unsigned)usb | ((usb && !board_level(PIN_CHARGE_N))<<1) |
        (board_level(PIN_POWER_GOOD)<<2) | (card_present()<<3);
}

typedef struct {unsigned raw;uint32_t since;} charge_filter_t;
static unsigned charge_filter(charge_filter_t *f,unsigned pins,unsigned old,uint32_t now,bool *settling)
{
    unsigned raw=(pins&1u)?(pins&2u):0;
    if(raw!=f->raw){f->raw=raw;f->since=now;}
    *settling=(pins&1u) && (old&2u)!=raw && (uint32_t)(now-f->since)<BADGE_CHARGE_SETTLE_MS;
    return (pins&~2u)|(*settling?(old&2u):raw);
}

typedef struct {
    gas_batch_t gas;
    uint32_t stamp,next,expiry;
    bool active,periodic,manual;
} observation_t;

/* Air and trend pages get fresh readings between five-minute log entries.
 * Do not start another batch just before a scheduled history entry. */
static uint32_t air_difference(uint32_t x,uint32_t y){return x>y?x-y:y-x;}
static bool air_changed(const env_report_t *a,const env_report_t *b,bool usb)
{
    if(!b->serial || a->serial==b->serial)return false;
    if(od_notice(&a->study)!=od_notice(&b->study))return true;
    if(a->recovering!=b->recovering || a->climate!=b->climate ||
       a->env.valid!=b->env.valid || a->env.gas!=b->env.gas ||
       (a->q.control==AIR_TIMING_WARNING)!=(b->q.control==AIR_TIMING_WARNING) ||
       iaq_ready(&a->q)!=iaq_ready(&b->q) || eco2_ready(&a->q)!=eco2_ready(&b->q) ||
       tvoc_ready(&a->q)!=tvoc_ready(&b->q))return true;
    unsigned k=usb?1u:2u;
    if(b->env.valid && b->climate==CLIMATE_OK &&
       (abs((int)b->env.temp_centi-a->env.temp_centi)>=(int)(10u*k) ||
        air_difference(b->env.rh_centi,a->env.rh_centi)>=35u*k ||
        air_difference(b->env.pressure_pa,a->env.pressure_pa)>=30u*k))return true;
    if(!iaq_ready(&b->q))return false;
    unsigned x=display_iaq(a),y=display_iaq(b);
    return air_difference(x,y)>=15u*k || air_grade((x+5u)/10u)!=air_grade((y+5u)/10u) ||
        air_difference(a->q.iaq10,b->q.iaq10)>=30u*k ||
        (tvoc_ready(&b->q) && air_difference(display_tvoc(a),display_tvoc(b))>=
            (20u+display_tvoc(a)/40u)*k) ||
        (eco2_ready(&b->q) && air_difference(a->q.eco2_ppm,b->q.eco2_ppm)>=50u*k);
}
static uint32_t live_period(bool usb)
{
    if(usb)return BADGE_USB_LIVE_MS;
    return app.energy_quiet?energy_live_ms(app.energy_rate):BADGE_BAT_LIVE_MS;
}
static uint32_t probe_period(bool usb)
{
    return usb?3000u:app.energy_quiet?energy_probe_ms(app.energy_rate):6000u;
}
static void air_rephase(uint32_t now,bool usb)
{
    app.probe_usb=usb;
    uint32_t first=app.air.published+probe_period(usb)+65u;
    uint32_t earliest=now+(usb?2200u:4700u);
    app.probe_time=badge_due(first,earliest)?first:earliest;
    app.phase_time=app.air.published+live_period(usb)+65u;
    app.probe_active=true;
}
static void air_energy(uint32_t now,bool quiet,bool usb)
{
    bool toggled=app.energy_quiet!=quiet;
    if(toggled)energy_observe(&app.demand,now,quiet,false,false);
    unsigned rate=energy_rate(&app.demand,now,quiet);
    if(app.energy_rate!=rate || toggled || (app.air_phased && app.probe_usb!=usb)){
        app.energy_rate=(uint8_t)rate;
        app.energy_quiet=quiet;
        /* A longer heartbeat must not lose the first change probe.
         * Reuse the original sample timestamp, even on a power edge. */
        if(app.air_phased)air_rephase(now,usb);
    }
}
/* Align paints with real LP publication rather than another drifting
 * UI timer. Wake early for a material change. No read starts a heater. */
static uint32_t air_wait(uint32_t now,uint32_t schedule)
{
    uint32_t wait=remaining_ms(now,schedule);
    bool visible=(app.page==ENV_PAGE && (app.view==ROOT || app.view==TREND)) || (app.page==NOSE_PAGE && app.view==ROOT);
    if(!app.used || !visible)return wait;
    bool lp=monitor_enabled();
    if(!lp && wait<=GAS_AIR_TIMEOUT_MS)return wait;
    unsigned interval=live_period((app.status&1)!=0);
    if(!lp)interval=(app.status&1)?30000u:60000u;
    uint32_t live=remaining_ms(now,app.last_air+interval);
    /* LP already has a snapshot, no forced-measurement window needed. */
    if(lp){
        bool usb=(app.status&1)!=0;
        if(app.air_phased && app.probe_usb==usb && wait){
            live=remaining_ms(now,app.phase_time);
            if(live && app.probe_active){
                uint32_t probe=remaining_ms(now,app.probe_time);
                if(!probe){
                    env_report_t b;
                    if(monitor_get(&b) && air_changed(&app.air,&b,usb))return 0;
                    if(usb)app.probe_active=false;
                    else{
                        uint32_t period=probe_period(false);
                        /* A slow paint, a long scan or time in a different
                         * view can skip probes. Do not replay old deadlines. */
                        app.probe_time=now+period-(uint32_t)(now-app.probe_time)%period;
                    }
                    probe=remaining_ms(now,app.probe_time);
                }
                if(app.probe_active && probe<live)live=probe;
            }
        }
        return live<wait?live:wait;
    }
    return live+GAS_AIR_TIMEOUT_MS<wait?live:wait;
}

static void publish_sample(reading_t env,bool periodic,bool manual,uint32_t now)
{
    app.last_air=now;
    app.air_phased=monitor_enabled() && app.air.serial && env.valid &&
        (uint32_t)(now-app.air.published)<=3250u;
    if(app.air_phased)air_rephase(now,(app.status&1)!=0);
    if(monitor_enabled() && (!app.air.recovering || app.air.climate==CLIMATE_OK))app.hold_air=false;
    app_sample(&app,now,env,periodic);
    if(app.air.climate==CLIMATE_OK)net_publish(&env,app.mv);
    if(!periodic && !manual){
        BK_LOGI("ink","live t=%u env=%u gas=%u\r\n",(unsigned)now,env.valid,env.gas==GAS_VALID);
        return;
    }
    /* BADGE.CSV and AIR2.CSV predate separate status bits. Their validity
     * column describes a fresh T/RH tuple. Gas and IAQ retain their own
     * flags. Do not mark a held screen value as a fresh observation. */
    unsigned fresh=env.valid && (!monitor_enabled() || app.air.climate==CLIMATE_OK);
    char line[160];
    snprintf(line,sizeof(line),"%lu,%u,%u,%u,%ld,%lu,%lu,%lu\r\n",(unsigned long)now,
        app.mv,fresh,(unsigned)(env.gas==GAS_VALID),(long)env.temp_centi,
        (unsigned long)env.rh_centi,(unsigned long)env.pressure_pa,(unsigned long)env.gas_ohm);
    app.tf=storage_append(line);
    BK_LOGI("ink","AQF=%u,%u,%u,%u,%u,%u,%u,%d\r\n",(unsigned)now,
        (unsigned)rtos_get_total_heap_size(),(unsigned)rtos_get_free_heap_size(),
        (unsigned)rtos_get_minimum_free_heap_size(),(unsigned)rtos_get_psram_total_heap_size(),
        (unsigned)rtos_get_psram_free_heap_size(),(unsigned)rtos_get_psram_minimum_free_heap_size(),app.tf);
    BK_LOGI("ink","sample=%s",line);
    app.air_tflog_failed=monitor_enabled() && app.tf>0;
    if(monitor_enabled() && app.tf==0){
        const air_result_t *q=&app.air.q;
        const odor_view_t *v=&app.air.odor;
        int n=snprintf(line,sizeof line,"%u,%u,%u,%d,%u,%u,%u,%u,%u,%d,%u,%u,%d,%u,%u,%d,%d,%u,%u,%u,%u,%d\r\n",
            (unsigned)now,(unsigned)app.air.serial,fresh,(int)env.temp_centi,(unsigned)env.rh_centi,
            (unsigned)env.pressure_pa,(unsigned)env.gas_ohm,q->stabilized,q->run_in,
            iaq_ready(q)?(int)q->iaq10:-1,q->accuracy,q->tvoc_accuracy,tvoc_ready(q)?(int)q->tvoc_ppb:-1,
            q->comp_ok,v->state,(int)v->delta,(int)v->limit,(unsigned)v->events,(unsigned)v->duration_s,
            (unsigned)q->generation,q->restored,q->error);
        app.air_tflog_failed=n<=0 || n>=(int)sizeof line || storage_air2(line)!=0;
        if(app.air_tflog_failed)BK_LOGW("ink","AIR2.CSV append failed\r\n");
    }
    BK_LOGI("ink","TF_log=%d\r\n",app.tf);
}

/* UI cadence and TF cadence never retrigger Bosch's heater. A manual key
 * publishes the latest fresh conversion, and cannot advance calibration. */
static bool advance_lp(uint32_t now,uint32_t *schedule)
{
    bool manual=app.sample_request;
    if(!manual && air_wait(now,*schedule)){app.air_waiting=false;return false;}
    bool periodic=badge_due(now,*schedule);
    env_report_t sample={0};
    if(!monitor_get(&sample)){
        if(!app.air_waiting){app.air_waiting=true;app.air_wait_since=now;}
        if((uint32_t)(now-app.air_wait_since)<8500u)return false;
    }
    app.air_waiting=false;
    /* Let a qualified fresh climate pair return before the gas channels.
     * The display snapshot is never assigned to app.air or history. */
    bool changed=app.air.serial && air_changed(&app.air,&sample,false);
    if(!app_air_accept(&app,&sample)){app.air_waiting=true;app.air_wait_since=now;return false;}
    app.sample_request=false;
    if(manual)board_beep();
    bool usb=(app.status&1u)!=0;
    if(manual || periodic || !app.mv){
        app.mv=battery_read();
        energy_voltage(&app.demand,rtos_get_time(),usb,app.mv);
    }
    bool valid=sample.serial && sample.env.valid && sample.climate==CLIMATE_OK &&
        (uint32_t)(now-sample.published)<=3250u && !sample.recovering;
    energy_observe(&app.demand,now,app.energy_quiet,valid,changed);
    app.energy_rate=(uint8_t)energy_rate(&app.demand,now,app.energy_quiet);
    if(periodic)*schedule=now+BADGE_SAMPLE_MS;
    publish_sample(sample.env,periodic,manual,now);
    return true;
}

/* Called between UI events. One bounded conversion per visit, with the
 * heater off during flash/display activity and between samples. */
static bool advance_air(observation_t *o, uint32_t *schedule)
{
    uint32_t now=rtos_get_time();
    if(monitor_enabled())return advance_lp(now,schedule);
    bool manual=app.sample_request;
    if (!o->active) {
        bool periodic=badge_due(now,*schedule);
        if (!manual && air_wait(now,*schedule)) return false;
        if (manual) board_beep();
        app.mv=battery_read();
        now=rtos_get_time();
        *o=(observation_t){.active=true,.periodic=periodic,.stamp=now,
                           .expiry=now+GAS_AIR_TIMEOUT_MS,.next=now};
    }
    o->manual|=manual;
    app.sample_request=false;
    /* Coalesce a manual request that overlaps the five-minute deadline. */
    if (badge_due(now,*schedule)) o->periodic=true;
    bool done=badge_due(now,o->expiry);
    if (!done && !badge_due(now,o->next)) return false;
    if (!done) {
        if ((uint32_t)(now-o->next)>1000u) o->gas.run=0;
        reading_t r=sensors_sample();
        bool first=!o->gas.result.valid && r.valid;
        if (first) o->stamp=rtos_get_time();
        done=gas_collect(&o->gas,r);
        if (first && (!app.used || o->manual)) app.env=o->gas.result;
        o->next=rtos_get_time()+GAS_GAP_MS;
        if (!done) return first && (!app.used || o->manual);
    }
    if (o->gas.result.gas!=GAS_VALID) {
        o->gas.result.gas=o->gas.result.valid?GAS_INVALID:GAS_NO_SAMPLE;
        o->gas.result.gas_ohm=0;
    }
    BK_LOGI("ink","air tries=%u edges=%u run=%u valid=%u periodic=%u elapsed=%lu\r\n",
        o->gas.tries,o->gas.edges,o->gas.run,o->gas.result.gas==GAS_VALID,o->periodic,
        (unsigned long)(rtos_get_time()-(o->expiry-GAS_AIR_TIMEOUT_MS)));
    if (o->periodic) *schedule=o->stamp+BADGE_SAMPLE_MS;
    publish_sample(o->gas.result,o->periodic,o->manual,o->stamp);
    o->active=false;
    return true;
}

static void indicators(int v,int n,int b)
{
    /* Active low. The LEDs can update without disturbing DMA or refreshing the panel. */
    board_output(PIN_LED_R, v!=VOICE_ERROR && n!=NOSE_SENSOR_ERROR && n!=NOSE_UNSTABLE && b!=NET_ERROR);
    board_output(PIN_LED_G, v!=VOICE_LISTENING && v!=VOICE_FOLLOW && n!=NOSE_RUNNING && !card_meter_active());
    board_output(PIN_LED_B, v!=VOICE_TEXT && v!=VOICE_PLAYING && v!=VOICE_THINKING && b!=NET_PAIRING && b!=NET_CONFIRM);
}

static uint32_t soonest(uint32_t a,uint32_t b) {return a<b?a:b;}

/* Reference scans take exclusive control of the single BME690. A full
 * HP-354 run plus cooldown must fit before the next history entry. */
#define REFERENCE_INTERVAL 300000u
#define REFERENCE_START 60000u
static bool reference_slot(uint32_t now,uint32_t due,uint32_t next_log)
{
    return !app.air_only && badge_due(now,due) && remaining_ms(now,next_log)>130000u &&
        app.view==ROOT && app.page!=VOICE_PAGE && app.page!=GAME_PAGE && !app.quick_pages && !app.music && !app.hp_pending &&
        !app.sensor_owned && !app.auto_photo && !app.sample_request &&
        scan_power_ok(app.status&1,app.mv);
}
static void remember_reference(void)
{
    inference_t *r=&app.hp;
    if(r->capture_goal || !r->reference || r->state==AI_CANCEL)return;
    app.sulfur_attempt=true;
    app.sulfur_valid=r->state==AI_OK && r->count==2 && r->votes>=2 && r->best<2 &&
        r->score[0]<=1000 && r->score[1]<=1000 && r->score[r->best]>=750;
    app.sulfur_score=app.sulfur_valid?r->score[0]:0;
    app.sulfur_at=rtos_get_time();
    BK_LOGI("ink","SUL=%u,%u,%u,%u,%u,%u\r\n",(unsigned)app.sulfur_at,
       app.sulfur_valid,app.sulfur_score,r->state,r->votes,r->complete);
}
static void cancel_auto(void)
{
    if(!app.sulfur_auto)return;
    if(inference_active())inference_stop(&app.hp,AI_CANCEL);
    /* If running, keep ownership until the normal cleanup below. */
    if(!app.sensor_owned)app.sulfur_auto=false;
}

#include "display_mode.inc"
#include "home_return.h"

static void task(void *arg)
{
    (void)arg;
    board_output(PIN_EPD_EN,false);
    board_output(PIN_TF_EN,false);
    board_output(PIN_AMP_EN,false);
    board_output(PIN_BUZZ_PWM,false);
    board_output(PIN_NFC_CSN,true);
    /* Silent boot. Status LEDs are driven only by explicit operations. */
    if (!controls_start()) {BK_LOGE("ink","GPIO/input failed\r\n"); return;}
    sensors_start();
    BK_LOGI("ink","INKCARD-BK7258 4.1.4 %s\r\n",BADGE_EPD_ENABLE ? "DISPLAY":"DIAGNOSTIC");
    energy_load(&app);
    panel_load(&app);
    if(BADGE_EPD_ENABLE)home_push_load(&app);
    energy_policy_t power={.used_at=rtos_get_time()};
    bool paper_idle=false;
    net_init(!board_level(PIN_USB_PRESENT_N) || app.energy==ENERGY_ONLINE);
    if(!monitor_start())BK_LOGW("ink","BSEC unavailable, raw mode only\r\n");
    air_trim_t settings={.air_only=1u};
    app.air_only=!monitor_trims(&settings) || settings.air_only!=0;
    bool last_air_only=!app.air_only,hp_session=false;
    profile_load(&app,rtos_get_time());
    voice_init();
    if(BADGE_EPD_ENABLE){control_init();music_init();}
    app.status=status_bits()&~2u;
    app.tf=-1;
    uint32_t media_epoch=card_change_count();
    app_media(&app);
    bool pc_opened=false;
    uint32_t sample_at=rtos_get_time(),cool_until=0;
    bool env_cooling=false,mic_shown=false,trial_shown=false;
    bool usb_scan=false,usb_showing=false;
    uint32_t usb_back=0;
    charge_filter_t charge={0};
    chat_paint_t chat={0};
    uint32_t report_at=0,merge_until=0,transition_at=0;
    bool report_due=false,merging=false,transition=false;
    uint32_t battery_due=sample_at;
    unsigned held_bucket=0;
    uint16_t last_battery=0;
    unsigned battery_paints=0,battery_blocked=0;
    uint32_t sulfur_due=sample_at+REFERENCE_START;
    uint32_t last_control=sample_at-20000u;
    uint32_t rest_since=sample_at;
    unsigned rest_scene=UINT32_MAX;
    paper_cycle_t cycle={0};
    observation_t obs={0};
    uint32_t earliest=sample_at, code_shown=1000000;
    bool trim_visible=false,tag_visible=false,assist_visible=false;
    bool forget_visible=false, pending=true, cooling=false, interactive=false, first=true, was_online=false;
    bool air_dirty=false;
    home_return_t returning={0};
    bool splash=BADGE_EPD_ENABLE,link_visible=false,beacon_visible=false,remote_visible=false;
    unsigned owner_shown=0,primed_revision=0;

    for (;;) {
        app.now=rtos_get_time();
        epd_service(app.now,false);
        if(last_air_only!=app.air_only){
            last_air_only=app.air_only;
            BK_LOGI("ink","AQM=%u,%u\r\n",(unsigned)app.now,(unsigned)app.air_only);
        }
        bool settling=false;
        unsigned status=charge_filter(&charge,status_bits(),app.status,app.now,&settling);
        uint32_t observed=card_change_count();
        if(first || status!=app.status || observed!=media_epoch){
            if(((app.status^status)&8) || observed!=media_epoch){
                media_epoch=observed;
                book_detach();app_media(&app);app.tf=-1;pending=true;
                if(app.page==GAME_PAGE && app.view==ROOT)
                    app_open_page(&app,GAME_PAGE);
            }
            if(first || ((app.status^status)&1)){
                cancel_auto();
                epd_service(app.now,true);
                if(!first)pending|=end_trial();
                transition=true;transition_at=app.now;
                merging=(status&1)!=0;merge_until=app.now+BADGE_CHARGE_SETTLE_MS;
                if(!first && (status&1)){
                    report_due=true;report_at=app.now+7500u;
                }
                if(!(status&1))report_due=false;
                app.mv=battery_read();
                uint32_t end=rtos_get_time();
                energy_voltage(&app.demand,end,(status&1u)!=0,app.mv);
                battery_due=end+(app.mv?(job_busy()?10000u:30000u):2000u);
                if(!(status&1)){last_battery=app.mv;battery_paints=battery_blocked=0;}
                unsigned again=status_bits();
                if((again^status)&1u){first=true;continue;}
                status=charge_filter(&charge,(status&~2u)|(again&2u),app.status,end,&settling);
                pending=true;
            }
            if((status^app.status)&2u){
                cancel_auto();
                pending=true;
                if(!transition){transition=true;transition_at=charge.since;}
            }
            app.status=status;
            pending|=app.page==STATUS_PAGE || app.page==ENV_PAGE;
            BK_LOGI("ink","usb=%u charge=%u pg=%u tf=%u\r\n",status&1,(status>>1)&1,(status>>2)&1,(status>>3)&1);
            first=false;
        }
        if(splash && display_power_ok(app.status&1u,app.mv)){
            splash=false;
            bool cable=(app.status&1u)!=0;
            uint32_t start=rtos_get_time();
            (void)start;
            unsigned passes=0;
            for(unsigned i=0;i<2;i++){
                if(!board_level(PIN_LEFT) || !board_level(PIN_RIGHT) || !board_level(PIN_KEY) ||
                   (!board_level(PIN_USB_PRESENT_N))!=cable)break;
                if(i && !scan_power_ok(cable,app.mv))break;
                ui_boot(frame,&app,i!=0 || !scan_power_ok(cable,app.mv));
                if(!epd_present_poll(frame,EPD_BURST,panel_idle))break;
                passes++;
            }
            /* Give the home page a clean base even over the dark symbol. */
            app.clean_request=passes!=0;
            BK_LOGI("ink","SPLASH=%u,%u\r\n",passes,(unsigned)(rtos_get_time()-start));
            pending=true;
            continue;
        }
        if(report_due && (app.status&1) && badge_due(app.now,report_at)){
            report_due=false;
            BK_LOGI("ink","BAT=%u,%u,%u\r\n",last_battery,battery_paints,battery_blocked);
            battery_report();
        }
        (void)last_battery;
        (void)transition_at;
        unsigned previous_music=app.music;
        char old_ip[sizeof app.player_ip];memcpy(old_ip,app.player_ip,sizeof old_ip);
        app.music=music_view(app.now_playing,sizeof(app.now_playing),app.player_ip);
        if(previous_music!=app.music || ((app.view==DEVICE || (app.view==OWNER_REQUEST && !app.owner_code)) &&
            memcmp(old_ip,app.player_ip,sizeof old_ip)!=0)){
            pending=interactive=true;
            if(previous_music && !app.music)controls_flush();
        }
        if(!job_busy() && voice_focus_requested() && app.view==ROOT && !app.music){
            cancel_auto();
            end_trial();
            app.page=VOICE_PAGE;
            app.auto_photo=false;
            app.note=NULL;
            pending=interactive=true;
        }
        button_t k;
        bool pressed=false;
        while ((k=controls_read())!=KEY_NONE) {
            cancel_auto();
            if(cycle.active){cycle.cancel=true;pressed=true;continue;}
            if(job_busy()){
                if(k==KEY_AUTO)net_lab_open();
                if(k==KEY_OK || k==KEY_HOME || k==KEY_BACK)job_cancel();
                continue;
            }
            if(app.music){music_stop();continue;}
            bool confirm=app.view==PAIR && app.net==NET_CONFIRM && code_shown==app.code;
            if(app.view==REMOTE_CONFIRM)confirm=remote_visible;
            remote_visible=false;
            if(app.view==HA_OPTIONS || app.view==ENERGY_OPTIONS)confirm=beacon_visible;
            if(app.view==OWNER_REQUEST)confirm=link_visible && owner_shown==app.owner_code;
            if(app.view==FORGET_CLIENTS)confirm=forget_visible;
            link_visible=beacon_visible=false;
            if(app.view==FORGET) confirm=forget_visible;
            if(app.view==MIC_CHECK)confirm=mic_shown;
            last_control=app.now;
            if(app.view==SPEED_PROMPT || app.view==GRAY_PROMPT || app.view==PURGE_PROMPT)confirm=trial_shown && !app.note;
            if(app.view==TRIM_CONFIRM)confirm=trim_visible;
            if(app.view==TAG_WRITE)confirm=tag_visible;
            if(app.view==ASSIST_PREFS)confirm=assist_visible;
            trial_shown=trim_visible=tag_visible=assist_visible=false;
            /* Opening and resizing paginate before the first draw. Cover
             * that CPU work as well. The standard vote is released on
             * BUSY or at the idle path, including a failed file load. */
            if(k==KEY_OK && app.page==BOOK_PAGE && (app.view==ROOT ||
                app.view==BOOK_LIST || app.view==BOOK_LINKS || app.view==BOOK_SEEK ||
                (app.view==BOOK_STYLE && app.focus==2)) && scan_power_ok(app.status&1u,app.mv))
                render_clock(true);
            app_input(&app,k,confirm);
            if(app.panel_change)(void)panel_store(&app);
            pressed=true;
            mic_shown=false;
            forget_visible=false;
            code_shown=1000000;
            pending=interactive=true;
            BK_LOGI("ink","key=%d page=%u view=%u focus=%u\r\n",k,app.page,app.view,app.focus);
        }
        if(!pressed && book_pending() && badge_due(app.now,app.book_save_at)){
            if(!book_flush())pending=true;
        }
        if(pressed){
            if(usb_scan && app.hp.capture_goal && app.hp.state==AI_WAIT && !app.hp_pending)
                app.hp.state=AI_CANCEL;
            usb_scan=usb_showing=false;
        }
        bool reserved=job_busy();
        if(reserved && !(app.status&1) && badge_due(app.now,battery_due)){
            app.mv=battery_read();battery_due=rtos_get_time()+10000u;
        }
        if(BADGE_EPD_ENABLE){
            bool changed=false;
            bool available=!cycle.active && !app.purge_request && !pressed && !app.music && !reserved && !usb_scan && !aux.running &&
                !app.sensor_owned && !app.sulfur_auto && !app_voice_active(voice_state()) &&
                !net_pair_active() && !mic_active(&app.meter) && !obs.active;
            (void)control_tick(&app,available,&changed);
            if(app.view==PC_VIEW){
                if(!net_lab_window() && !net_pair_active())
                    pc_opened=net_lab_open();
                if(pc_expire(&app.pc,app.now))changed=true;
            }else if(pc_opened){
                if(net_lab_window())net_cancel();
                pc_opened=false;
            }
            if(changed)pending=interactive=true;
        }
        bool idle_home=BADGE_EPD_ENABLE && !app.sulfur_auto && app.page==ENV_PAGE && app.view==ROOT &&
            !app.music && !pressed && !env_cooling && !obs.active &&
            !app.sensor_owned && !app_voice_active(voice_state()) && !net_pair_active();
        unsigned js=job_tick(idle_home && !app.quick_pages && !aux.running &&
            !usb_scan && !usb_showing,app.status&1,app.mv,&app.hp);
        if(js==J_BEGIN){
            app.page=NOSE_PAGE;app.view=HP_RESULT;app.hp_pending=true;
            pending=interactive=true;
            BK_LOGI("ink","JOB_START=%u,%u,%u,%u,%u\r\n",app.hp.batch_no,app.hp.batch_total,
                app.hp.capture_goal,app.hp.profile501,app.mv);
        }
        bool allow_usb=idle_home && (app.status&1) && !reserved && !job_busy();
        if(app.quick_pages)allow_usb=false;
        if(aux_step(allow_usb))allow_usb=false;
        if(air_usb_model_tick(allow_usb,card_present(),card_change_count(),install_odor))
            allow_usb=false;
        if(air_usb_poll(allow_usb,&app.hp)){
            app.page=NOSE_PAGE;
            app_input(&app,KEY_OK,false);
            app_input(&app,KEY_OK,false);
            air_usb_setup(&app.hp);
            usb_scan=true;usb_showing=false;
            pending=interactive=true;
        }
        if(usb_scan && !(app.status&1)){
            if(inference_active())inference_stop(&app.hp,AI_CANCEL);
            if(app.hp_pending)app.hp.state=AI_CANCEL;
            app.hp_pending=false;
            usb_showing=true;usb_back=app.now;
        }
        if(usb_showing && badge_due(app.now,usb_back)){
            usb_scan=usb_showing=false;
            app_input(&app,KEY_HOME,false);
            pending=interactive=true;
        }
        if (app.auto_photo && badge_due(app.now,app.slide_due)) {
            app.photo=(app.photo+1)%app.photo_count;
            app.slide_due=app.now+300000u;
            pending=true;
        }
        unsigned phase=app.meter.phase;
        if(app.mic_request || mic_active(&app.meter)){
            mic_poll(&app.meter,app.mic_request,app.view==MIC_CHECK);
            app.mic_request=false;
        }
        bool metering=mic_active(&app.meter);
        if(phase!=app.meter.phase){
            if(metering){
                board_output(PIN_LED_B,app.meter.phase!=MIC_BASE);
                board_output(PIN_LED_G,app.meter.phase!=MIC_SPEAK);
            }else{
                indicators(voice_state(),nose_state(),net_state());
                pending=true;
            }
        }
        bool hp_before=inference_active();
        uint32_t hp_wait=35;
        if(hp_before){
            unsigned complete=app.hp.complete;
            if(app.hp.capture_goal && (app.hp.offline?job_cancelled():(!(app.status&1) || !air_usb_lease())))
                inference_stop(&app.hp,AI_CANCEL);
            else if(!scan_power_ok(app.status&1,app.mv))
                inference_stop(&app.hp,AI_POWER);
            else hp_wait=inference_step(&app.hp,rtos_get_time());
            if(app.hp.capture_goal && app.hp.complete!=complete)
            {
                if(app.hp.offline){
                    if(!job_record(&app.hp,inference_record()))inference_stop(&app.hp,AI_INCOMPLETE);
                }else{
                    air_usb_record(&app.hp,inference_record());
                    if(capture_limit(app.hp.capture_goal))timed_append(inference_record());
                }
            }
            if(!inference_active()){
                if(app.hp.offline){
                    job_finish(&app.hp);
                    usb_showing=true;usb_back=rtos_get_time()+8000u;
                    BK_LOGI("ink","JOB_END=%u,%u,%u,%u\r\n",app.hp.batch_no,app.hp.complete,app.hp.job_error,app.mv);
                }else if(capture_limit(app.hp.capture_goal))timed_end(&app.hp);
                remember_reference();
                if(!app.sulfur_auto && app.hp.reference && !app.hp.capture_goal)
                    sulfur_due=rtos_get_time()+REFERENCE_INTERVAL;
                pending=true;
                BK_LOGI("ink","AX2=%u,%u,%u,%u,%u,%u,%d,%d,%u\r\n",
                    (unsigned)rtos_get_time(),app.hp.state,app.hp.complete,app.hp.rejected,app.hp.usable,
                    app.hp.votes,app.hp.state==AI_OK?app.hp.best:-1,app.hp.error,app.hp.reference);
            }
        }
        bool hp=inference_active();
        bool scanning=nose_state()==NOSE_RUNNING;
        music_allow(!cycle.active && !app.purge_request && !job_busy() && app.view!=MODULE_PLAY && app.view!=SPEED_PROMPT && app.view!=GRAY_PROMPT && app.view!=PURGE_PROMPT && !hp && !app.hp_pending && !scanning && !metering && !net_pair_active() && app.view!=PAIR &&
                    app.view!=FORGET_CLIENTS && app.view!=FORGET && app.view!=FORGET_RESULT && app.view!=TRIM_CONFIRM && app.view!=ASSIST_PREFS && app.view!=TAG_WRITE && app.view!=MIC_CHECK);

        if (scanning) {
            nose_step();
            if (nose_state()!=NOSE_RUNNING) {
                app.csv_failed=nose_progress()==100 && !nose_export(rtos_get_time());
                if (app.csv_failed) BK_LOGW("ink","NOSE.CSV append failed\r\n");
            }
        }
        int v=voice_state(), n=nose_state(), b=net_state();
        if(app.sensor_owned && n!=NOSE_RUNNING && !hp){
            app.sensor_owned=false;
            if(app.sulfur_auto){
                monitor_resume_reference();
                if(app.hp.state==AI_CANCEL)sulfur_due=rtos_get_time()+60000u;
                app.sulfur_auto=false;
            }else if(hp_session && app.hp.state!=AI_SENSOR){
                /* Classification uses a separate BSEC instance. The worker
                 * measures the actual pause and rejects long captures. */
                monitor_resume_reference();
            }else monitor_resume();
            timed_discard();
            hp_session=false;
            app.hold_air=true;
            app.env.gas=GAS_COOLING;app.env.gas_ohm=0;
            app.air=(env_report_t){0};app.air_waiting=false;
            env_cooling=true;cool_until=rtos_get_time()+GAS_COOLDOWN_MS;
            app.last_air=rtos_get_time()-BADGE_BAT_LIVE_MS;
            app.air_phased=false;
            indicators(v,n,b);
        }
        static bool tf_light;
        if(tf_light!=card_meter_active()){
            tf_light=card_meter_active();
            if(!metering && !app.music)indicators(v,n,b);
        }
        bool talking=app_voice_active(v) || metering || app.music==8;
        if(previous_music!=app.music)
            indicators(app.music==1?VOICE_THINKING:app.music==2?VOICE_PLAYING:app.music==8?VOICE_LISTENING:v,n,b);
        bool online=net_online();
        pending|=energy_tick(&app);
        bool cable_now=(app.status&1u)!=0;
        bool serving=net_wifi_serving();
        bool request_wifi=app.page==VOICE_PAGE || app.page==STATUS_PAGE ||
            app.view==OWNER_REQUEST || app.view==REMOTE_CONFIRM || app.view==FORGET_CLIENTS ||
            net_pair_active() || serving || app.music || talking;
        power.reserve=app.demand.reserve;
        app.now=rtos_get_time();
        bool wifi=energy_wifi(&power,app.now,app.energy,cable_now,request_wifi,pressed);
        air_energy(app.now,power.quiet,cable_now);
        bool paper=energy_paper(&power,app.now,app.energy,!cable_now && !request_wifi &&
            monitor_enabled() && app.air_only && !app.beacon && !net_lab_window() &&
            !scanning && !hp && !app.hp_pending && !app.sensor_owned && !app.sample_request &&
            !usb_scan && !env_cooling && !job_busy() && !aux.running &&
            (app.page==BOOK_PAGE || app.page==CARD_PAGE));
        if(paper)power.grace=wifi=false;
        bool allow_home=false;
        if(BADGE_EPD_ENABLE && (app.home_enabled || app.home_toggle || app.home_forget)){
            allow_home=!paper && !paper_idle && (cable_now || !power.reserve) &&
                scan_power_ok(cable_now,app.mv) && !request_wifi && !net_lab_window() &&
                monitor_enabled() && !scanning && !hp && !app.hp_pending && !app.sensor_owned &&
                !app.sample_request && !app.sulfur_auto && !usb_scan && !env_cooling &&
                !reserved && !aux.running && !obs.active && net_forget_state()!=1;
            /* Do not let a scheduled push renew the normal 90 s grace. */
            if(home_push_tick(&app,allow_home,online,&pending))wifi=true;
        }
        net_wifi_request(wifi);
        if(paper_idle!=paper){
            bool previous=paper_idle;
            if(paper)app_air_capture(&app);
            app.paper_idle=paper_idle=monitor_paper(paper);
            if(previous!=paper_idle){
                app.air=(env_report_t){0};app.env=(reading_t){0};
                app.air_waiting=app.air_phased=false;
                app.last_air=rtos_get_time()-ENERGY_LIVE_MS;
                air_dirty=false;
                BK_LOGI("ink","paper idle=%u\\r\\n",(unsigned)paper_idle);
            }
        }
        if(!cable_now || app.battery_time.active){
            uint32_t frames=0;
            uint64_t drive=epd_drive_ms(&frames);
            bool dashboard=(app.page==ENV_PAGE && (app.view==ROOT || app.view==TREND)) ||
                           (app.page==NOSE_PAGE && app.view==ROOT);
            energy_measure(&app.battery_time,rtos_get_time(),cable_now,wifi,paper_idle,dashboard,
                           app.energy_rate,frames,drive,energy_stats().voted_ms);
        }
        voice_wake_allow(BADGE_EPD_ENABLE && app.page==VOICE_PAGE && app.view==ROOT &&
                         !app.bridge && !app.music && online && !net_pair_active() && v!=VOICE_BIND);
        bool assistant_visible=app.page==VOICE_PAGE && app.view==ROOT && !app.bridge && !app.music;
        bool showing_chat=assistant_visible && (v==VOICE_TEXT || v==VOICE_PLAYING || (v==VOICE_THINKING && voice_progress()>=CHAT_WAIT));
        offer_sample(BADGE_EPD_ENABLE && assistant_visible && online && !net_pair_active() &&
            (v==VOICE_THINKING || v==VOICE_TEXT || v==VOICE_PLAYING || v==VOICE_LISTENING),rtos_get_time());
        uint32_t chat_delay,revision=voice_revision();
        if(chat_trigger(&chat,v,rtos_get_time(),revision,&chat_delay))pending=interactive=true;
        unsigned code=net_code();
        int forgot=net_forget_state();
        if (app.forgot!=forgot && app.view==FORGET_RESULT) pending=true;
        app.forgot=forgot;
        if (app.voice!=v || app.nose!=n || app.net!=b || app.code!=code || online!=was_online) {
            bool relevant=(app.page==VOICE_PAGE && (app.voice!=v || online!=was_online)) ||
                (app.page==NOSE_PAGE && app.nose!=n) ||
                (app.page==STATUS_PAGE && (app.net!=b || app.code!=code || online!=was_online));
            if (app.net!=b || app.code!=code) code_shown=1000000;
            if (relevant) pending=interactive=true;
            if(!metering && !app.music)indicators(v,n,b);
            app.voice=v; app.nose=n; app.net=b; app.code=code; was_online=online;
            BK_LOGI("ink","voice=%d nose=%d radio=%d wifi=%d\r\n",v,n,b,online);
        }
        if (scanning || hp || hp_before || n==NOSE_RUNNING || metering) {
            if (obs.active) {
                /* Never mix a pre-scan resistance window with a post-scan one. */
                if (obs.manual) app.sample_request=true;
                obs.active=false;
            }
            if(!metering){
                env_cooling=true;
                cool_until=rtos_get_time()+GAS_COOLDOWN_MS;
            }
        }
        app.now=rtos_get_time();
        if (env_cooling && badge_due(app.now,cool_until)) env_cooling=false;
        if (!paper_idle && !talking && n!=NOSE_RUNNING && !hp && !app.hp_pending) {
            bool refresh_air=false;
            bool direct_sample=app.sample_request;
            if (env_cooling) {
                if ((app.sample_request || !air_wait(app.now,sample_at)) && app.env.gas!=GAS_COOLING) {
                    app.env.gas=GAS_COOLING;
                    app.env.gas_ohm=0;
                    refresh_air=true;
                }
            } else {
                if(!pressed || app.sample_request)
                    refresh_air=advance_air(&obs,&sample_at);
            }
            if(refresh_air && passive_sensor_page() && !direct_sample &&
               !env_cooling && !app.quick_pages) air_dirty=true;
            else if (refresh_air && ((app.page==ENV_PAGE && (app.view==ROOT || app.view==TREND)) || app.view==DEVICE ||
                    (app.page==NOSE_PAGE && app.view==ROOT))) pending=true;
        }
        app.now=rtos_get_time();
        if(!talking && !hp && n!=NOSE_RUNNING && badge_due(app.now,battery_due) &&
           (!(app.status&1) || !app.mv || pending || air_dirty || (b==NET_LINKED && app.view==PAIR))){
            app.mv=battery_read();
            energy_voltage(&app.demand,rtos_get_time(),(app.status&1u)!=0,app.mv);
            battery_due=rtos_get_time()+(app.mv?30000u:2000u);
            app.now=rtos_get_time();
        }
        /* A paired phone follows fresh LP observations every ~3 seconds,
         * independent of visible page cadence and five-minute TF writes. */
        if(b==NET_LINKED && app.view==PAIR)net_live(app.mv,(uint8_t)(app.status&3u));
        if(app_compare_tick(&app))pending=true;
        if(app_tag_expire(&app)){tag_visible=false;pending=true;}
        unsigned bucket=app_air_bucket(&app);
        if(app.page==ENV_PAGE && (app.view==ROOT || app.view==TREND)){
            if(bucket!=held_bucket)pending=true;
            held_bucket=bucket;
        }else held_bucket=0;
        if(app.sulfur_attempt && (uint32_t)(app.now-app.sulfur_at)>=900000u){
            app.sulfur_attempt=false;app.sulfur_valid=false;
            if(app.page==NOSE_PAGE && app.view==ROOT)pending=true;
        }
        if(BADGE_EPD_ENABLE && monitor_enabled() && !aux.running && !app.sulfur_auto && !pressed && !transition &&
           !talking && !scanning && !hp && !hp_before && !metering && !env_cooling && !obs.active &&
           !net_pair_active() && !job_busy() && !usb_scan && (uint32_t)(app.now-last_control)>=20000u &&
           reference_slot(app.now,sulfur_due,sample_at)){
            app.sulfur_auto=true;
            pending=true;
        }
        if(app_trial_status(&app)){pending=true;trial_shown=false;}
        bool powered=display_power_ok(app.status&1,app.mv);
        if(height_poll(&app,app.now,powered && !talking && !scanning && !hp && !app.music))
            pending=true;
        pending|=profile_tick(&app);
        bool advertise=powered && !scanning && !hp && !app.sensor_owned && !app.sulfur_auto && !job_busy();
        net_beacon(advertise?app.beacon:BEACON_OFF,app.mv,app.status,&app.height);
        if(app.quick_pages && (badge_due(app.now,app.trial_until) || !app_trial_ok(&app) ||
           app.music || approval_screen() || app.page==GAME_PAGE))pending|=end_trial();
        if(!powered || app.music || (talking && !showing_chat) || scanning || hp || app.hp_pending)epd_service(app.now,true);
        /* Let uninterrupted page turns finish. An accumulated black-to-
         * white burden can request one stock cleanup once input and ink
         * are both idle. Never interrupt a turn, a microphone or a game. */
        bool permit_clean=app.quick_pages && !pressed && powered &&
            !app.music && !talking && !scanning && !hp && !app.hp_pending && !app.sensor_owned &&
            !app.sulfur_auto && !metering && !transition && !settling && app.view!=MODULE_PLAY &&
            !cooling && !merging && !pending;
        if(permit_clean && !epd_clean_wait(app.now)){
            app.clean_request=true;pending=true;
        }
        if(!(app.status&1))last_battery=app.mv;
        if(cooling && badge_due(app.now,earliest))cooling=false;
        if(merging && badge_due(app.now,merge_until)){
            if(settling && (uint32_t)(app.now-transition_at)<2u*BADGE_CHARGE_SETTLE_MS)
                merge_until=transition_at+2u*BADGE_CHARGE_SETTLE_MS;
            else merging=false;
        }
        if(merging && !settling && (app.status&2u))merging=false;
        bool waiting=BADGE_EPD_ENABLE && (cooling || merging);
        /* Avoid blocking the acquisition loop on a full refresh. Green = measuring
         * or recording. Show the completed spectrum/answer once the hardware stops. */
        bool defer=hp || n==NOSE_RUNNING || (talking && !showing_chat && v!=VOICE_FOLLOW && v!=VOICE_TEXT && app.music!=8);
        /* Coalesce only passive live sensor paints. Input, media changes,
         * power/charge, safety notices and scans keep their normal priority.
         * Re-read monitor_get at render time, never queue stale frames. */
        bool home=app.page==ENV_PAGE && app.view==ROOT && !app.music;
        bool eligible=BADGE_EPD_ENABLE && home && powered && !defer && !waiting &&
            !scanning && !hp && !talking &&
            !app.sensor_owned && !app.hp_pending && !app.sulfur_auto && !env_cooling &&
            !job_busy() && !app.quick_pages && !app.hold_air &&
            !aux.running && monitor_enabled();
        bool base_ok=BADGE_EPD_ENABLE && home && powered &&
            scan_power_ok(app.status&1,app.mv) && !app.quick_pages &&
            !defer && !waiting && !talking && !scanning && !hp && !metering &&
            !app.sensor_owned && !app.hp_pending && !app.sulfur_auto && !job_busy() &&
            !aux.running && !net_pair_active();
        if(epd_base_wait(app.now)!=UINT32_MAX){
            bool allow=base_ok && !pending && !pressed && !interactive && !transition &&
                !settling && !app.clean_request &&
                /* Wheel events arrive on release. Do not start another
                 * BUSY cycle while a physical key is already down. */
                board_level(PIN_LEFT) && board_level(PIN_RIGHT) && board_level(PIN_KEY) &&
                ((app.status&1u)!=0)==!board_level(PIN_USB_PRESENT_N);
            if(epd_base_poll(app.now,allow,panel_idle))app.now=rtos_get_time();
        }
        bool early=false;
        if(home_return_due(&returning,eligible && !pressed && !transition && !settling &&
                !pending && !interactive && !app.clean_request,app.now)){
            env_report_t next;
            if(monitor_get(&next) && next.serial!=returning.serial && next.env.valid &&
               !next.recovering && (uint32_t)(app.now-next.published)<3200u){
                pending=true;
                early=true;
                BK_LOGI("ink","EPRET=%u,%u,%u,%u\r\n",(unsigned)app.now,
                    (unsigned)(app.now-returning.completed),(unsigned)returning.serial,(unsigned)next.serial);
            }
        }
        bool maintenance_slot=false;
        if(!passive_sensor_page())air_dirty=false;
        if(air_dirty && !pending && !epd_air_wait(app.now)){
            pending=true;
            maintenance_slot=!defer && !waiting && !pressed && !interactive && !transition && !settling &&
               !scanning && !app.sensor_owned && !app.hp_pending && !app.sulfur_auto &&
               !job_busy() && !app.quick_pages && !app.hold_air &&
               scan_power_ok(app.status&1,app.mv) && app.now-last_control>=12000u && !app.clean_request;
            if(maintenance_slot && epd_air_care(app.now)){
                app.clean_request=true;
                BK_LOGI("ink","EPCARE=%u\r\n",(unsigned)app.now);
            }
        }
        /* First finish the home frame. Do not schedule an extra wake,
         * start a second TF user or read the body to warm a thumbnail. */
        if(idle_home && base_ok && !pending && !air_dirty && !interactive && !transition &&
           !settling && !app.clean_request && !app.sample_request && !returning.armed &&
           !usb_scan && !usb_showing && !card_meter_active() && !book_pending() &&
           (app.status&8u) && app.now-last_control>=2000u &&
           jacket_power(cable_now,app.mv,app.demand.reserve,power.quiet)){
            prime_jacket(&primed_revision,cable_now);
            app.now=rtos_get_time();
        }
        bool shelf=app.page==BOOK_PAGE && !app.music && (app.view==ROOT || app.view==BOOK_LIST);
        bool jackets_more=false;
        if(BADGE_EPD_ENABLE && shelf && powered && !defer && !waiting &&
           !job_busy() && !scanning && !app.sensor_owned && !app.sulfur_auto &&
           scan_power_ok(app.status&1u,app.mv)){
            unsigned focus=app.view==ROOT?book_choice():app.focus;
            unsigned rows=app.view==ROOT?1u:BOOK_TOC_ROWS;
            jackets_more=book_jacket_pending(focus,rows);
            /* A hit is ready for the first paint. On a miss, show the
             * title immediately and decode once if the user stays here. */
            if(jackets_more && !pending && !controls_pending()){
                jacket_guard_t g={.start=rtos_get_time(),.usb=cable_now};
                render_clock(true);
                unsigned ret=book_jacket_try(focus,rows,jacket_stop,&g);
                jackets_more=(ret&BOOK_PREVIEW_MORE)!=0;
                if(ret&BOOK_PREVIEW_DRAW)pending=true;
                if(ret&BOOK_PREVIEW_READ)BK_LOGI("ink","JACKET=%u,%u,%u,%u\r\n",
                    focus,rows,ret,(unsigned)(rtos_get_time()-g.start));
                if(!pending)render_clock(false);
            }
            if(pending && (controls_pending() || ((app.status&1u)!=0)!=!board_level(PIN_USB_PRESENT_N))){
                /* A key can also arrive during unmount. Do not consume
                 * it here, or advance the display's last-painted state. */
                render_clock(false);
                defer=true;
            }
        }
        unsigned scene=((unsigned)app.page<<16)|(unsigned)app.view;
        if(pressed || scene!=rest_scene || transition){
            rest_scene=scene;rest_since=app.now;
        }
        bool clean_ok=BADGE_EPD_ENABLE && powered && !defer && !transition && !settling &&
            !app.music && !scanning && !hp && !job_busy() && !app.quick_pages &&
            !metering && !app.sensor_owned && !app.sulfur_auto && !talking && !app.hp_pending &&
            !aux.running && !app.demand.reserve && !net_pair_active() && !usb_scan &&
            ((app.status&1u)!=0)==cable_now && scan_power_ok(cable_now,app.mv);
        if(app.purge_request){
            if(clean_ok && app.view==DISPLAY_OPTIONS && app.focus==DISPLAY_PURGE)
                paper_begin(&cycle,cable_now);
            else app.note="暂时无法清屏";
            app.purge_request=false;
        }
        /* Take no locks across a hold. Sensor deadlines, HA delivery and
         * cancellation are all handled by this same loop during the wait. */
        paper_step_t step=paper_step(&cycle,rtos_get_time(),
            clean_ok && app.view==DISPLAY_OPTIONS && app.focus==DISPLAY_PURGE,cable_now);
        if(step==PAPER_DRAW && !waiting){
            bool cable=!board_level(PIN_USB_PRESENT_N);
            memset(frame,paper_color(&cycle),BADGE_FB_SIZE);
            render_clock(true);
            render_wait.tried=false;
            bool sent=cable==cycle.usb && !controls_pending() &&
                epd_present_poll(frame,EPD_CLEAN,panel_idle) && epd_last_full();
            render_clock(false);
            uint32_t end=rtos_get_time();
            if(sent){
                paper_ended(&cycle,end);
                BK_LOGI("ink","EPPURGE=%u,%u\r\n",(unsigned)end,(unsigned)cycle.shown);
            }else{
                epd_service(end,true);
                cycle.active=false;step=PAPER_ABORT;
                cooling=true;earliest=end+BADGE_MIN_REFRESH_MS;waiting=true;
            }
        }
        if(cycle.active){
            pending=false;interactive=false;
        }else if(step==PAPER_DONE || step==PAPER_ABORT){
            if(app.view==DISPLAY_OPTIONS)app.note=step==PAPER_DONE?"清屏完成":"已停止清屏";
            pending=app.clean_request=true;
            rest_since=rtos_get_time();controls_flush();
        }
        /* An idle setting concerns the page that stayed on screen. Live
         * air readings do not move the deadline. Key events and successful
         * full paints do. Never replay a one-shot 16-level session. */
        unsigned rest_minutes=panel_idle_minutes(app.prefs.idle);
        bool rest_ok=rest_minutes && clean_ok && !cycle.active && !pressed &&
            !interactive && !app.auto_photo && !app.gc16_shown && !app.gc16_request &&
            !approval_screen() && app.view!=MODULE_PLAY && app.page!=GAME_PAGE &&
            app.view!=PC_VIEW && app.view!=TRIM_EDIT && app.view!=ALT_EDIT &&
            app.view!=TRANSCRIBE && !controls_pending() && !card_meter_active() &&
            !app.height.fix.kind && !app.clean_request;
        if(rest_ok && !waiting && !panel_rest_wait(app.now,rest_since,rest_minutes)){
            pending=app.clean_request=true;
            rest_since=app.now;
            BK_LOGI("ink","EPIDLE=%u,%u\r\n",(unsigned)app.now,rest_minutes);
        }
        if (pending && !defer && (!BADGE_EPD_ENABLE || (powered && !waiting))) {
            air_dirty=false;
            uint32_t started=rtos_get_time();
            app.now=started;
            if(monitor_enabled() && !env_cooling && !app.sensor_owned &&
               ((app.page==ENV_PAGE && (app.view==ROOT || app.view==TREND)) || (app.page==NOSE_PAGE && app.view==ROOT))){
                env_report_t e;
                if(monitor_get(&e)){
                    if(app_air_accept(&app,&e))app.env=e.env;
                }else if(!app.hold_air){app.env=(reading_t){0};app.air=(env_report_t){0};}
            }
            render_clock(true);
            uint8_t *low=ui_render_panel(frame,&app);
            bool quiet_frame=false,restore_wave=false;
            bool ok=true;
            if (BADGE_EPD_ENABLE){
                unsigned mode=paint_mode(interactive);
                bool cable=!board_level(PIN_USB_PRESENT_N);
                if((mode&EPD_RAPID) && ((app.status&1u)!=cable || !app_trial_ok(&app) ||
                   (badge_due(rtos_get_time(),app.trial_until)))){
                    end_trial();mode=0;
                    ui_release_plane(low);
                    low=ui_render_panel(frame,&app);
                }
                if(!cable && app.gc16_request){
                    /* Re-render, never send two bitplanes of a four-plane image. */
                    ui_release_plane(low);
                    app.gc16_request=false;
                    low=ui_render_panel(frame,&app);
                }
                if((mode&EPD_USB_CACHE) && !cable){
                    epd_service(rtos_get_time(),true);
                    mode=0;
                }
                if(!cable && (mode&EPD_BURST))mode|=awake_mode(online);
                mode|=photo_role();
                if(app.prefs.full)mode|=EPD_USER_FULL;
                if(app.page==BOOK_PAGE && app.view==READING && !app.music &&
                   !(mode&(EPD_CLEAN|EPD_RAPID)))mode|=EPD_PROSE;
                if(app.page==ENV_PAGE && app.view==ROOT && !(mode&EPD_RAPID))
                    mode|=EPD_SENSOR;
                if(maintenance_slot && eligible && base_ok && ((app.status&1u)!=0)==cable){
                    mode|=EPD_PASSIVE;
                    /* Permit only the normal short digital cache after a
                     * scheduled clean. Losing USB still revokes it. */
                    if(cable)mode|=EPD_USB_CACHE|EPD_BURST;
                }
                if(early)mode|=EPD_RETURN;
                else if(base_ok && ((app.status&1u)!=0)==cable)mode|=EPD_BASE_PASS;
                if(scan_power_ok(cable,app.mv) && ((app.status&1u)!=0)==cable && !low){
                    if((interactive || maintenance_slot) && !app.music && !scanning &&
                            !(mode&(EPD_RAPID|EPD_PLAY|EPD_PHOTO_INDEX|EPD_PHOTO_FULL)) &&
                            !app.quick_pages && !job_busy() && !app.sensor_owned && !app.hp_pending &&
                            !app.sulfur_auto && app.page!=GAME_PAGE)mode|=EPD_DWELL;
                }
                render_wait.tried=false;
                struct ink_gc16 *extra=ui_gc16_plane(low);
                ok=display_power_ok(cable,app.mv) &&
                    (extra?epd_present_gc16_poll(frame,low,extra,app.gc16_base,panel_idle):
                     low?epd_present_gray_poll(frame,low,app.clean_request,panel_idle):
                         epd_present_poll(frame,mode,panel_idle));
                if(ok && epd_last_full())rest_since=rtos_get_time();
                mode&=~EPD_DWELL;
                if(low && !ok && !epd_gray_available()){
                    app.gray_fault=true;
                    app.frame_gray=GRAY_OFF;
                    app.cover_mode=COVER_SOFT;
                }
                home_return_painted(&returning,ok,home,epd_last_full(),eligible && !early &&
                    epd_base_wait(rtos_get_time())==UINT32_MAX &&
                    !(mode&EPD_RAPID) && !app.air.recovering && (!app.air.serial || app.air.env.valid),
                    rtos_get_time(),app.air.published,app.air.serial);
                if(returning.armed)
                    BK_LOGI("ink","EPARM=%u,%u,%u,%u\r\n",(unsigned)returning.completed,
                        (unsigned)returning.delay,(unsigned)returning.serial,(unsigned)epd_last_full());
                if(!ok){
                    epd_service(rtos_get_time(),true);
                    if(end_trial())app_input(&app,KEY_HOME,false);
                }else{
                    app.clean_request=false;
                    if(app.quick_pages && epd_last_rapid() && --app.quick_pages==0)
                        restore_wave=true;
                }
                quiet_frame=ok && (mode&(EPD_RAPID|EPD_PLAY))==(EPD_RAPID|EPD_PLAY);
                if(!quiet_frame && (app.view==MODULE_PLAY || interactive || app.page==ENV_PAGE)){
                    const env_report_t *z=app_display_gas(&app);
                    BK_LOGI("ink","VIS=%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\r\n",
                        (unsigned)started,app.page,app.view,mode&~EPD_BASE_PASS,(unsigned)(rtos_get_time()-started),
                        0u,0u,app.hold_air || app_gas_held(&app),
                        z?(unsigned)z->serial:0u,z && iaq_ready(&z->q)?display_iaq(z):65535u,0u);
                    if(app.page==ENV_PAGE && app.view==ROOT)
                        BK_LOGI("ink","AQD=%u,%u,%u,%u,%u,%u\r\n",(unsigned)started,
                            (unsigned)app.air.serial,app.hold_air,app_gas_held(&app),
                            z?(unsigned)z->serial:0u,ok);
                    if(ok && render_wait.tried && !clock_held)
                        BK_LOGI("ink","EPQ=%u,%u,%u\r\n",(unsigned)started,
                                (unsigned)(render_wait.released-started),
                                (unsigned)(rtos_get_time()-render_wait.released));
                    (void)z;
                }
            }else {
                BK_LOGI("ink","diagnostic frame CRC=%08lx\r\n",(unsigned long)badge_crc32(frame,sizeof frame));
                if (app.view==TAG || app.page==STATUS_PAGE)
                    BK_LOGI("ink","NFC read=%d\r\n",app.uid_ok);
                if (app.view==AXES)
                    BK_LOGI("ink","IMU read=%d A=%d,%d,%d G=%d,%d,%d\r\n",app.imu_ok,
                        app.imu[0],app.imu[1],app.imu[2],app.imu[3],app.imu[4],app.imu[5]);
            }
            /* A request is consumed even on allocation, cable or BUSY failure.
             * Automatic repaints must never start a second temporal session. */
            app.gc16_request=app.gc16_base=false;
            if(ok){
                app.gray_shown=low!=NULL;
                app.gc16_shown=ui_gc16_plane(low)?
                    (app.page==BOOK_PAGE?GC16_COVER:GC16_PRINT):GC16_NONE;
            }
            ui_release_plane(low);
            if(ok)chat_commit(&chat,revision,started);
            forget_visible=BADGE_EPD_ENABLE && ok &&
                (app.view==FORGET || app.view==FORGET_CLIENTS) && app.focus==1;
            mic_shown=BADGE_EPD_ENABLE && ok && app.view==MIC_CHECK;
            trial_shown=BADGE_EPD_ENABLE && ok && (app.view==SPEED_PROMPT || app.view==GRAY_PROMPT || app.view==PURGE_PROMPT);
            trim_visible=BADGE_EPD_ENABLE && ok && app.view==TRIM_CONFIRM;
            tag_visible=BADGE_EPD_ENABLE && ok && app.view==TAG_WRITE;
            assist_visible=BADGE_EPD_ENABLE && ok && app.view==ASSIST_PREFS;
            remote_visible=BADGE_EPD_ENABLE && ok && app.view==REMOTE_CONFIRM;
            beacon_visible=BADGE_EPD_ENABLE && ok && (app.view==HA_OPTIONS || app.view==ENERGY_OPTIONS);
            link_visible=BADGE_EPD_ENABLE && ok && app.view==OWNER_REQUEST;
            owner_shown=link_visible?app.owner_code:0;
            if(remote_visible || link_visible || beacon_visible || forget_visible || mic_shown || trial_shown || trim_visible || tag_visible || assist_visible)controls_flush();
            if (ok && app.view==PAIR && b==NET_CONFIRM) {
                controls_flush();
                if (BADGE_EPD_ENABLE) code_shown=app.code;
                else BK_LOGW("ink","Pair approval requires display build\r\n");
            }
            if(transition && ok){
                BK_LOGI("ink","PWR=%u,%u,%u,%u,%u\r\n",app.status&1,(app.status>>1)&1,app.mv,
                    (unsigned)(started-transition_at),(unsigned)(rtos_get_time()-transition_at));
                transition=false;
            }
            if(!(app.status&1)&&ok&&BADGE_EPD_ENABLE)battery_paints++;
            (void)battery_paints;(void)battery_blocked;
            cooling=!ok || BADGE_KEY_REFRESH_MS!=0;
            pending=!ok || restore_wave;
            earliest=rtos_get_time()+(ok ? BADGE_KEY_REFRESH_MS : BADGE_MIN_REFRESH_MS);
            interactive=false;
            if(!quiet_frame){
                BK_LOGI("ink","view page=%u id=%u time=%u\r\n",app.page,app.view,(unsigned)(rtos_get_time()-started));
                BK_LOGI("ink","EPD=%s\r\n",!BADGE_EPD_ENABLE?"OFF":ok?"OK":"RETRY");
            }
            if(!quiet_frame)render_clock(false);
            if(app.sulfur_auto && !app.sensor_owned){
                uint32_t at=rtos_get_time();
                sulfur_due=at+REFERENCE_INTERVAL;
                if(ok && scan_power_ok(!board_level(PIN_USB_PRESENT_N),app.mv) &&
                   !app.music && !app_voice_active(voice_state()) && !net_pair_active()){
                    app_air_capture(&app);
                    monitor_pause();
                    app.sensor_owned=true;
                    /* Always use the supplied H2S reference for this specific
                     * slot. Manual nose actions retain TF custom models. */
                    if(!inference_start(&app.hp,at,false)){
                        app.sulfur_valid=false;app.sulfur_attempt=true;app.sulfur_at=at;
                        pending=true;
                    }
                    BK_LOGI("ink","SUS=%u,%u,%u,%u\r\n",(unsigned)at,app.hp.state,app.hp.reference,app.mv);
                }else{
                    app.sulfur_auto=false;pending=true;
                }
            }
            if(app.hp_pending && app.view==HP_RESULT){
                app.hp_pending=false;
                app_air_capture(&app);
                monitor_pause();app.sensor_owned=true;
                bool permit=ok && (!app.hp.usb_trial || (app.status&1)) && (!app.hp.capture_goal ||
                    (app.hp.offline ? (!job_cancelled() && scan_power_ok(app.status&1,app.mv)) : ((app.status&1) && air_usb_lease())));
                /* A dedicated reference request must not be redirected
                 * by BOSCH.BIN. The second menu item retains TF priority. */
                bool prefer_tf=!app.hp.reference;
                if(permit && (app.hp.capture_goal?inference_collect(&app.hp,rtos_get_time()):
                            app.hp.usb_trial?inference_trial(&app.hp,rtos_get_time(),air_usb_trial_data(),AI_OFFSET+AI_LIMIT+4):
                            prefer_tf?inference_custom(&app.hp,rtos_get_time(),card_present(),odor_prior()):
                            inference_start(&app.hp,rtos_get_time(),false))){
                    if(!app.hp.offline && capture_limit(app.hp.capture_goal))timed_begin();
                    hp_session=true;
                    board_output(PIN_LED_G,false);
                }else{
                    if(!permit)app.hp.state=app.hp.offline && !scan_power_ok(app.status&1,app.mv)?AI_POWER:AI_CANCEL;
                    if(app.hp.offline){
                        job_finish(&app.hp);usb_showing=true;usb_back=rtos_get_time()+8000u;
                    }
                    pending=true;
                }
            }
        }
        uint32_t now=rtos_get_time();
        bool radio=app.view==FORGET_CLIENTS || app.view==REMOTE_CONFIRM || app.view==OWNER_REQUEST || serving || net_lab_window() || job_busy() || net_pair_active() || b==NET_JOINING || online || app.page==STATUS_PAGE || app.page==VOICE_PAGE;
        ink_update_poll((online || net_lab_window()) && idle_home && !pressed && !pending && !transition && !settling &&
            !hp && !scanning && !metering && !talking && !app.hp_pending && !app.sensor_owned &&
            !usb_scan && !app.quick_pages && !aux.running && !job_busy() &&
            app.page==ENV_PAGE && app.view==ROOT && !app.music);
        uint32_t timeout=metering?20u:defer?70u:paper_idle?ENERGY_PAPER_WAKE_MS:air_wait(now,sample_at);
        timeout=soonest(timeout,energy_rest_wait(&power,now));
        if(!(app.status&1) && !hp && !talking && !scanning)
            timeout=soonest(timeout,remaining_ms(now,battery_due));
        if(returning.armed)timeout=soonest(timeout,home_return_wait(&returning,now));
        if(air_dirty && !pending && !defer && powered)
            timeout=soonest(timeout,epd_air_wait(now));
        if (!defer && obs.active)
            timeout=soonest(remaining_ms(now,obs.next),remaining_ms(now,obs.expiry));
        else if (!defer && env_cooling && (timeout==0 || app.sample_request))
            timeout=remaining_ms(now,cool_until);
        if(settling)timeout=soonest(timeout,remaining_ms(now,charge.since+BADGE_CHARGE_SETTLE_MS));
        if(BADGE_EPD_ENABLE && monitor_enabled() && !app.air_only && !badge_due(now,sulfur_due))
            timeout=soonest(timeout,remaining_ms(now,sulfur_due));
        if(merging)timeout=soonest(timeout,remaining_ms(now,merge_until));
        if(!waiting){
            if(cycle.active)timeout=soonest(timeout,paper_wait(&cycle,now));
            else if(rest_ok)timeout=soonest(timeout,panel_rest_wait(now,rest_since,rest_minutes));
        }
        if(report_due)timeout=soonest(timeout,remaining_ms(now,report_at));
        if (radio || app.music || app.view==PC_VIEW) timeout=soonest(timeout,150);
        if(aux.running)timeout=soonest(timeout,remaining_ms(now,aux.next));
        if(app.view==SPEED_PROMPT || app.view==GRAY_PROMPT || app.view==PURGE_PROMPT)timeout=soonest(timeout,1200u);
        if(height_page(app.view))timeout=soonest(timeout,height_timeout(&app,now));
        if(showing_chat && powered){
            if(!pending && chat_delay!=UINT32_MAX)timeout=soonest(timeout,chat_delay);
            timeout=soonest(timeout,app.quick_pages?35u:110u);
        }
        if (pending && cooling && powered && !defer && BADGE_EPD_ENABLE) timeout=soonest(timeout,remaining_ms(now,earliest));
        if (app.auto_photo) timeout=soonest(timeout,remaining_ms(now,app.slide_due));
        if(pending && !powered && !defer && BADGE_EPD_ENABLE && !talking){
            if(interactive){
                battery_blocked++;
                interactive=false;
                battery_due=now+150u;
            }
            timeout=soonest(timeout,remaining_ms(now,battery_due));
        }
        if(usb_scan && !usb_showing && !app.hp_pending && !inference_active()){
            usb_showing=true;
            usb_back=rtos_get_time()+8000u;
        }
        if(usb_showing)timeout=soonest(timeout,remaining_ms(now,usb_back));
        if(inference_active())timeout=hp?soonest(timeout,hp_wait):0;
        else if(app.sensor_owned && n!=NOSE_RUNNING)timeout=0;
        else if(monitor_enabled() && app.air_waiting)timeout=timeout?soonest(timeout,110u):110u;
        if(app.view==TRIM_COMPARE || (app.view==TRIM_EDIT && app.compare_edit))
            timeout=soonest(timeout,remaining_ms(now,app.compare_due));
        if(app.view==TAG_WRITE)timeout=soonest(timeout,remaining_ms(now,app.tag.expires));
        if(jackets_more)timeout=soonest(timeout,45u);
        if(book_pending())timeout=soonest(timeout,remaining_ms(now,app.book_save_at));
        if(pending && !defer && powered && !cooling && !merging)timeout=0;

        if(app.quick_pages)
            timeout=soonest(timeout,remaining_ms(now,app.trial_until));
        if(app.quick_pages && (permit_clean || pressed || cooling || pending)){
            uint32_t clean_in=epd_clean_wait(now);
            if(clean_in!=UINT32_MAX)timeout=soonest(timeout,clean_in?clean_in:80u);
        }
        /* One cached row per idle pass. Poll the input queue between
         * rows. A rapid page never waits for speculation to finish. */
        if(app.view!=READING || app.page!=BOOK_PAGE || app.music || !powered)ui_ahead_stop();
        else if(!pending && !defer && timeout>4 && ui_ahead_step())timeout=1;
        /* USB only. Recheck live keys and VBUS immediately before a
         * stripe. Never keep the CPU awake on battery for a mirror. */
        if(timeout>8u && !pending && !pressed && !defer && !settling && !transition &&
           powered && (app.status&1u) && !app.music && !scanning && !hp &&
           !app.hp_pending && !app.sensor_owned && !app.sulfur_auto && !job_busy() &&
           (photo_role() || app.page==BOOK_PAGE) && board_level(PIN_LEFT) &&
           board_level(PIN_RIGHT) && board_level(PIN_KEY) && !board_level(PIN_USB_PRESENT_N)){
            uint32_t start_sync=rtos_get_time();
            uint32_t next_sync=epd_idle_sync(start_sync);
            uint32_t cost=rtos_get_time()-start_sync;
            timeout=soonest(timeout>cost?timeout-cost:0u,next_sync);
        }
        /* Compare the unmodified timeout so an EPD lease cannot itself
         * turn a long event wait into a polling loop. */
        bool allow_awake=timeout<=150u && awake_mode(online)!=0;
        uint32_t sleep_ms=epd_before_wait(rtos_get_time(),allow_awake);
        timeout=soonest(timeout,epd_base_wait(rtos_get_time()));
        if(sleep_ms!=UINT32_MAX)timeout=soonest(timeout,soonest(sleep_ms,150u));
        if(allow_home && app.home_enabled)
            timeout=soonest(timeout,home_push_wait(rtos_get_time(),cable_now));
        render_clock(false);
        wait_for_event(timeout);
    }
}

int main(void)
{
    bk_init();
    beken_thread_t thread=NULL;
    if (rtos_create_thread(&thread,5,"inkcard",task,16384,NULL)!=BK_OK)
        BK_LOGE("ink","application task failed\r\n");
    return 0;
}
