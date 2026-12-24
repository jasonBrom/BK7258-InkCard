/* Single owner for BSEC LP. Never wait for a heater while holding its mutex.
 * No SD/UI access in this worker. Explicit scans take exclusive ownership. */
#include "air_stable.h"
#include "scan_heat.h"
#include "nose.h"
#include "gas_quality.h"
#include "inkcard_adapter.h"
#include "board_io.h"
#include "bk_ef.h"
#include <os/os.h>
#include <stdio.h>
#include <string.h>

static beken_thread_t sampler;
static beken_mutex_t guard;
static beken_semaphore_t changed;
static env_report_t latest;
static odor_watch_t watch;
static ink_odor_t od_study;
static uint32_t od_fast_count,od_slow_count;
/* Keep the legacy channel and its packet entirely independent. */
static od_panel_t od_snapshot(ink_trace_t z)
{
    if(z.fast.edge==1)++od_fast_count;
    if(z.slow.edge==1)++od_slow_count;
    od_panel_t p={
        .fast=od_scale(z.fast,od_study.fast.n,OD_LEARN_FRAMES),
        .slow=od_scale(z.slow,od_study.slow.have*5+od_study.slow.used,200),
        .shifted=(uint8_t)z.fast.shifted,.present=1,
        .fast_events=od_fast_count,.slow_events=od_slow_count};
    return p;
}
static recovery_t settling;
static lp_heat_t lp_heat;
static scan_heat_t scan_heat;
static air_filter_t smoother;
static uint32_t stable_ohms;
static uint32_t pause_time, stable_time;
static air_plan_t plan;
static uint32_t due, serial, started, target;
static bool enabled, suspended, converting, reset_pending, paper_idle;
static unsigned failures;
static bool track_due;
static monitor_timing_t timing;

static void count_deadline(int control)
{
    uint32_t late=started-target;
    timing.samples++;
    if(control==AIR_TIMING_WARNING)timing.warnings++;
    if(late>timing.max_late_ms)timing.max_late_ms=late;
    if(board_level(PIN_USB_PRESENT_N)){
        timing.battery_samples++;
        if(control==AIR_TIMING_WARNING)timing.battery_warnings++;
        if(late>timing.battery_max_late_ms)timing.battery_max_late_ms=late;
    }
}

bool baseline_load(unsigned slot,void *data,unsigned size)
{
    return bk_get_env_enhance(slot?"ink.lp1":"ink.lp0",data,(int)size)==(int)size;
}
bool baseline_save(unsigned slot,const void *data,unsigned size)
{
    return bk_set_env_enhance(slot?"ink.lp1":"ink.lp0",data,(int)size)==EF_NO_ERR;
}

#include "trim_store.inc"

static void report(reading_t r,bool attempted)
{
    bool was_recovering=settling.active;
    bool recovering=air_recovering(&settling,started,r);
    int setting=0,heat=0,pcb=0;
    bool tracking=scan_heat.active;
    int ctrl=air_result().control;
    if(tracking && (!attempted || (ctrl && (ctrl!=AIR_TIMING_WARNING || scan_heat.step))))
        scan_heat_stop(&scan_heat,SH_CONTROL);
    if(scan_heat.active && ctrl==AIR_TIMING_WARNING){
        /* The first measurement after the pause can carry the timing
         * warning. Its temperature establishes a starting point only. */
        setting=climate_heat(&climate,!board_level(PIN_USB_PRESENT_N),started);
        heat=setting;
        (void)scan_heat_extra(&scan_heat,&settling,&climate,plan,setting,heat,r,started);
    }
    if(attempted && !air_result().control){
        setting=climate_heat(&climate,!board_level(PIN_USB_PRESENT_N),started);
        heat=was_recovering?lp_heat_input(&settling,&lp_heat,&climate,plan,setting):setting;
        pcb=scan_heat_extra(&scan_heat,&settling,&climate,plan,setting,heat,r,started);
        heat+=pcb;
        air_heat((int16_t)heat);
        if(was_recovering)air_defer_checkpoint(started);
        if(recovering || r.gas!=GAS_VALID || !r.gas_ohm || r.gas_ohm>110000000u)
            (void)air_process_climate(r);
        else (void)air_process(r);
    }
    air_result_t q=air_result();
    settling.pcb_correcting=pcb>0;
    if(recovering)lp_heat_check(&settling,r,&q,heat);
    else if(pcb)lp_heat=(lp_heat_t){0};
    else if(!was_recovering)lp_heat_observe(&lp_heat,&climate,r,&q,plan,setting,started);
    if(was_recovering && !recovering && watch.started && (uint32_t)(started-watch.last)<240000u){
        /* Never learn a block spanning a heater change. Keep the prior
         * environmental background through this known short interruption. */
        watch.filled=watch.agree=watch.release=0;
        watch.last=started-3000u;
    }
    odor_view_t odor=recovering?(odor_view_t){.state=ODOR_WAIT,.events=watch.view.events}:odor_feed(&watch,&q);
    unsigned adc=attempted?sensors_adc():1024u,flags=attempted?sensors_flags():0u;
    ink_trace_t z=ink_odor_both(&od_study,started,&plan,&r,&q,attempted,recovering,adc,flags,14);
    od_panel_t study=od_snapshot(z);
    uint32_t end=rtos_get_time();
    latest=(env_report_t){.env=r,.raw_temp_centi=r.temp_centi,.q=q,.odor=odor,.study=study,.serial=++serial,.published=end,.recovering=recovering,
        .resumed_reference=was_recovering && !recovering && settling.before,
        .mature_return=was_recovering && !recovering && settling.before &&
            (uint32_t)(started-settling.start)>=78000u};
    if(!recovering && r.valid && r.gas==GAS_VALID && iaq_ready(&q)){
        stable_ohms=r.gas_ohm;stable_time=started;
    }
    air_filter(&smoother,&latest);
#ifndef BSEC_LINUX_TEST
    /* Separate extension preserves existing AQ2/TF readers and their CRC. */
    if(!recovering && attempted && r.valid && r.gas==GAS_VALID && eco2_ready(&q)){
        char eq[48];
        int used=snprintf(eq,sizeof eq,"%u,%u,%u",(unsigned)serial,(unsigned)q.eco2_ppm,q.eco2_accuracy);
        if(used>0 && (unsigned)used<sizeof eq)
            BK_LOGI("ink","AQE=%s,%u\r\n",eq,(unsigned)badge_crc32(eq,(size_t)used));
    }
    if(static_iaq_ready(&q))
        BK_LOGI("ink","AQS=%u,%u,%u\r\n",(unsigned)serial,(unsigned)q.static10,q.static_accuracy);
    if(was_recovering!=recovering || recovering || latest.filtered)
        BK_LOGI("ink","AQV=%u,%u,%u,%u,%u,%u\r\n",(unsigned)serial,recovering,
            latest.filtered,latest.index10,(unsigned)latest.ppb,(unsigned)settling.samples);
#endif
    /* Never present reconditioning gas as live. Keep unmodified LP
     * resistance in the numeric AQ2 trace for diagnosis. */
    bool pair=attempted && (!recovering || (settling.heat_checked && settling.expected_heat &&
        air_climate_open(&settling,&climate,r,&q,started)));
    if(recovering){latest.env.gas=GAS_COOLING;latest.env.gas_ohm=0;}
    latest.climate=pair?climate_observe(&climate,&latest.env,&q,started,
        latest.resumed_reference && !settling.climate_open):CLIMATE_WAIT;
    latest.adjusting=climate.ramping;
    latest.thermal_tail=latest.climate==CLIMATE_OK && (climate.tail || pcb>0);
    unsigned why=recovering || latest.resumed_reference || latest.post_scan || latest.thermal_tail?
        REF_RECOVERY:latest.adjusting || climate.switched?REF_POWER:
        latest.climate==CLIMATE_OK && latest.env.valid?REF_READY:REF_WAIT;
    reference_add(&ref_log,end,climate.usb,why,latest.env.temp_centi,
        latest.env.rh_centi,latest.env.pressure_pa);
#ifndef BSEC_LINUX_TEST
    if(tracking)
        BK_LOGI("ink","AQR=%u,%u,%u,%u,%u\r\n",(unsigned)serial,(unsigned)scan_heat.step,
            (unsigned)pcb,(unsigned)scan_heat.reason,scan_heat.active);
    if(was_recovering)
        BK_LOGI("ink","AQT=%u,%u,%u,%u,%u,%u\r\n",(unsigned)serial,
            settling.expected_heat,(unsigned)(heat-setting-pcb),settling.heat_checked,
            settling.climate_pairs,settling.climate_open);
    if(was_recovering || latest.post_scan)
        BK_LOGI("ink","AQL=%u,%u,%u,%u,%u,%u,%u,%u\r\n",(unsigned)serial,
            (unsigned)(started-settling.start),(unsigned)settling.before,settling.quiet,
            settling.returned,recovering,latest.climate==CLIMATE_OK,iaq_ready(&q));
    /* Separate trace leaves the archived 37-field AQ2 wire format intact.
     * A waiting row is unusable, even if it still contains raw integers. */
    BK_LOGI("ink","AQK=%u,%u,%u,%d,%u,%u,%u\r\n",(unsigned)serial,latest.climate,
        latest.adjusting,(int)latest.env.temp_centi,(unsigned)latest.env.rh_centi,
        (unsigned)latest.env.pressure_pa,(q.temp_ok?1u:0u)|(q.hum_ok?2u:0u)|
        (latest.resumed_reference?4u:0u)|(recovering?8u:0u)|(latest.post_scan?16u:0u)|(latest.thermal_tail?32u:0u));
#endif
    if(!r.valid || !attempted || q.error<0){
        if(++failures>=5){reset_pending=true;failures=0;}
    }else failures=0;
    /* No identity or network fields in the telemetry. A packet CRC also
     * catches a truncated/mixed UART line independently of the flash CRC. */
    char buf[224];
    int n=snprintf(buf,sizeof buf,
        "%u,%u,%u,%d,%u,%u,%d,%u,%u,%u,%u,%u,%u,%u,%d,%u,%u,%u,%u,%u,%u,%u,%u,%d,%u,%d,%u,%d,%d,%d,%u,%u,%u,%u,%u,%d,%d",
        (unsigned)serial,(unsigned)started,(unsigned)(end-started),(int)(int32_t)(started-target),
        plan.temperature,plan.duration,(int)r.temp_centi,(unsigned)r.rh_centi,(unsigned)r.pressure_pa,
        (unsigned)r.gas_ohm,adc,attempted?sensors_range():0u,flags,
        (unsigned)r.gas,(int)q.temp_centi,q.hum_centi,q.iaq10,q.accuracy,q.stabilized,q.run_in,
        (unsigned)q.tvoc_ppb,q.tvoc_accuracy,q.tvoc,(int)q.gas_log,q.comp_ok,q.valid,
        odor.state,(int)odor.delta,(int)odor.limit,(int)odor.reference,(unsigned)odor.events,
        (unsigned)odor.duration_s,(unsigned)q.generation,q.restored,q.save_errors,q.control,q.error);
    if(n>0 && n<(int)sizeof buf)
        BK_LOGI("ink","AQ2=%s,%u\r\n",buf,(unsigned)badge_crc32(buf,(size_t)n));
    else BK_LOGW("ink","AQ packet overflow\r\n");
#if !defined(BSEC_LINUX_TEST) || defined(OD_TELEMETRY_TEST)
    /* OD2 schema 1, 23 data fields then the same decimal CRC32 as AQ2.
     * Key on (serial,started) even if unrelated UART messages interleave. */
    n=snprintf(buf,sizeof buf,
        "1,%u,%u,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%u,%u,%u,%u,%u,%u",
        (unsigned)serial,(unsigned)started,z.fast.state!=OD_WAIT,
        z.fast.state,z.fast.drop,z.fast.limit,z.fast.dh,z.fast.dt,z.fast.edge,z.fast.shifted,
        z.slow.state,z.slow.drop,z.slow.limit,z.slow.dh,z.slow.dt,z.slow.edge,
        (unsigned)od_fast_count,(unsigned)od_slow_count,(unsigned)study.fast.learn,
        (unsigned)study.slow.learn,(unsigned)recovering,(unsigned)od_notice(&study));
    if(n>0 && n<(int)sizeof buf)
        BK_LOGI("ink","OD2=%s,%u\r\n",buf,(unsigned)badge_crc32(buf,(size_t)n));
    else BK_LOGW("ink","OD2 packet overflow\r\n");
#endif
}
static uint32_t work(uint32_t now)
{
    if(suspended)return BEKEN_NEVER_TIMEOUT;
    if(!badge_due(now,due))return due-now;
    if(converting){
        converting=false;
        report(sensors_lp_finish(),true);
        due=air_next();
    }else{
        if(reset_pending){
            ref_log=(reference_log_t){0};
            odor_reset(&watch);
            memset(&od_study,0,sizeof od_study);
            smoother=(air_filter_t){0};stable_ohms=0;
            lp_heat=(lp_heat_t){0};scan_heat=(scan_heat_t){0};
            track_due=false;
            reset_pending=!air_init();
            now=due=rtos_get_time();
        }
        started=now;target=due;
        uint32_t ms=0;
        bool need=air_plan(now,&plan);
        if(track_due)count_deadline(air_result().control);
        track_due=true;
        if(need && sensors_lp_begin(&plan,&ms)){
            converting=true;
            due=rtos_get_time()+ms;
        }else{
            report((reading_t){0},need);
            due=air_next();
        }
    }
    uint32_t wait=remaining_ms(rtos_get_time(),due);
    return wait?wait:1u;
}
static void worker(void *arg)
{
    (void)arg;
    for(;;){
        rtos_lock_mutex(&guard);
        uint32_t ms=work(rtos_get_time());
        rtos_unlock_mutex(&guard);
        rtos_get_semaphore(&changed,ms);
    }
}

bool monitor_start(void)
{
    if(enabled)return true;
    if(rtos_init_mutex(&guard) || rtos_init_semaphore(&changed,1) || !air_init())return false;
    trim_load();
    climate.startup=true;
    due=rtos_get_time();
    if(rtos_create_thread(&sampler,5,"ink_air",worker,12288,NULL)!=BK_OK)return false;
    enabled=true;
    return true;
}
bool monitor_enabled(void){return enabled;}

/* An explicitly selected battery reading interval is not an HP scan.
 * Cancel any conversion under the sampler mutex, discard the old snapshot
 * and wake directly on exit. Do not fabricate a heater cooldown. */
bool monitor_paper(bool enter)
{
    if(!enabled)return false;
    rtos_lock_mutex(&guard);
    if(enter && !suspended){
        suspended=paper_idle=true;
        track_due=false;
        pause_time=rtos_get_time();
        if(converting)nose_sensor_cancel();
        converting=false;
        latest=(env_report_t){0};
        ref_log=(reference_log_t){0};
        scan_heat=(scan_heat_t){0};
        settling=(recovery_t){0};
        smoother=(air_filter_t){0};
        stable_ohms=0;
        odor_reset(&watch);
        memset(&od_study,0,sizeof od_study);
        rtos_set_semaphore(&changed);
    }else if(!enter && paper_idle){
        paper_idle=suspended=false;
        due=rtos_get_time();
        if(due-pause_time>95000u)reset_pending=true;
        failures=0;
        rtos_set_semaphore(&changed);
    }
    bool result=paper_idle;
    rtos_unlock_mutex(&guard);
    return result;
}

void monitor_pause(void)
{
    if(!enabled)return;
    rtos_lock_mutex(&guard);
    if(paper_idle){
        /* A scan took ownership before the display came back to air. */
        paper_idle=false;reset_pending=true;suspended=false;
    }
    if(!suspended){
        scan_heat=(scan_heat_t){0};
        ref_log=(reference_log_t){0};
        track_due=false;
        pause_time=rtos_get_time();
        suspended=true;
        memset(&od_study,0,sizeof od_study);
        if(converting)nose_sensor_cancel();
        converting=false;
        latest=(env_report_t){0};
    }
    rtos_unlock_mutex(&guard);
}
static void resume_air(bool keep_session)
{
    if(!enabled)return;
    rtos_lock_mutex(&guard);
    if(suspended){
        suspended=false;
        /* LP and HP own distinct BSEC instances. HP recognition stops at
         * 90 s. Bound retention even if a call is delayed or a much longer
         * data capture requests resume. Never invent missed LP cycles. */
        uint32_t now=rtos_get_time();
        keep_session=keep_session && !reset_pending && (uint32_t)(now-pause_time)<=95000u;
        if(!keep_session)reset_pending=true;
        failures=0;
        due=now+GAS_COOLDOWN_MS;
        bool recent=keep_session && stable_ohms && (uint32_t)(pause_time-stable_time)<=7500u;
        settling=(recovery_t){.active=true,.start=due,.before=recent?stable_ohms:0,
            .expected_heat=recent?lp_heat_before(&lp_heat,pause_time):0};
        scan_heat_begin(&scan_heat,&lp_heat,&settling,now-pause_time);
        rtos_set_semaphore(&changed);
    }
    rtos_unlock_mutex(&guard);
}
void monitor_resume(void){resume_air(false);}
void monitor_resume_reference(void){resume_air(true);}
void monitor_reference(reference_t *out)
{
    if(!out)return;
    *out=(reference_t){0};
    if(!enabled)return;
    rtos_lock_mutex(&guard);
    reference_log_t log=ref_log;
    if(suspended)log=(reference_log_t){.why=REF_RECOVERY,.last=rtos_get_time()};
    rtos_unlock_mutex(&guard);
    reference_snapshot(&log,rtos_get_time(),out);
}
bool monitor_get(env_report_t *out)
{
    if(!enabled || !out)return false;
    rtos_lock_mutex(&guard);
    *out=latest;
    uint32_t now=rtos_get_time();
    bool ok=!suspended && out->serial && (uint32_t)(now-out->published)<=7500u;
    rtos_unlock_mutex(&guard);
    if(!ok)*out=(env_report_t){0};
    return ok;
}

monitor_timing_t monitor_timing(void)
{
    if(!enabled)return (monitor_timing_t){0};
    rtos_lock_mutex(&guard);
    monitor_timing_t snapshot=timing;
    rtos_unlock_mutex(&guard);
    return snapshot;
}
