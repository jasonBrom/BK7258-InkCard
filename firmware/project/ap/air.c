/* Only scheduled environmental samples enter BSEC. Manual reads and odour
 * sweeps have separate heater profiles and never update Bosch's baseline. */
#include "air.h"
#include <string.h>
#include <stddef.h>
#include "bsec_interface.h"
#include "bsec_selectivity.h"

_Static_assert((int)BSEC_W_SC_CALL_TIMING_VIOLATION == AIR_TIMING_WARNING, "BSEC timing warning changed");

#define N(a) (sizeof(a)/sizeof((a)[0]))
#define NS_PER_MS 1000000LL
#define SAVE_PERIOD_NS (21600000LL * NS_PER_MS)
#define BASELINE_MAGIC 0x33514149u
typedef struct {
    uint32_t magic, cfg, version, generation, length;
    uint8_t data[BSEC_MAX_STATE_BLOB_SIZE];
    uint32_t crc;
} baseline_t;
static _Alignas(8) uint8_t instance[6144], scratch[BSEC_MAX_WORKBUFFER_SIZE];
static bsec_bme_settings_t settings;
/* This timer belongs to the MCU boot, not to a BSEC instance. Changing
 * heater modes reinitializes BSEC without resetting Flash write pacing. */
static int64_t clock_ns, last_save;
static uint32_t saved_cfg;
static bool attempted_save;
static bool save_deferred;
static uint32_t defer_since;
void air_defer_checkpoint(uint32_t now){save_deferred=true;defer_since=now;}
static uint32_t last_tick, next_tick, generation, version, cfg;
static int active_slot;
static bool planned;
static uint32_t calibration_key;
static air_result_t air;
/* Device heating in centidegrees C, in addition to BSEC's own heater.
 * Updated by the single owner between conversions. Zero = factory model. */
static int16_t additional_heat;
void air_heat(int16_t value){additional_heat=value>=-1000 && value<=1000?value:0;}
static bool check(const baseline_t *b)
{
    return b->magic==BASELINE_MAGIC && b->version==version && b->cfg==cfg &&
           b->length>0 && b->length<=sizeof(b->data) && b->crc==badge_crc32(b,offsetof(baseline_t,crc));
}
static bool reset(void)
{
    memset(instance,0,sizeof(instance));
    int e=bsec_init(instance);
    if (!e) e=bsec_set_configuration(instance,bsec_config_selectivity,sizeof bsec_config_selectivity,scratch,sizeof scratch);
    if (e){air.error=e;return false;}
    return true;
}
bool air_init(void)
{
    memset(&air,0,sizeof air);
    next_tick=generation=0;planned=false;active_slot=-1;
    if (bsec_get_instance_size()>sizeof(instance)){air.error=-800;return false;}
    if(!reset())return false;
    bsec_version_t v={0};
    if(bsec_get_version(instance,&v)!=BSEC_OK || v.major!=3 || v.minor!=3 || v.major_bugfix!=0 || v.minor_bugfix!=1){air.error=-801;return false;}
    version=((uint32_t)v.major<<24)|((uint32_t)v.minor<<16)|((uint32_t)v.major_bugfix<<8)|v.minor_bugfix;
    cfg=badge_crc32(bsec_config_selectivity,sizeof bsec_config_selectivity);
    /* Bind the saved algorithm state to this physical sensor and LP profile.
     * A failed identity read disables persistence without disabling fresh IAQ. */
    calibration_key=sensors_identity();
    cfg^=calibration_key;
    baseline_t b[2]={0};
    for (int i=0;i<2;i++) {
        if (!calibration_key || !baseline_load(i,&b[i],sizeof b[i]) || !check(&b[i]))continue;
        if (active_slot<0 || (int32_t)(b[i].generation-generation)>0) {
            active_slot=i;generation=b[i].generation;
        }
    }
    if(active_slot>=0) {
        baseline_t *chosen=&b[active_slot];
        int e=bsec_set_state(instance,chosen->data,chosen->length,scratch,sizeof scratch);
        air.restored=e==BSEC_OK;
        if(!air.restored && !reset())return false;
    }
    air.generation=generation;
    const uint8_t ids[]={BSEC_OUTPUT_IAQ,BSEC_OUTPUT_STATIC_IAQ,BSEC_OUTPUT_TVOC_EQUIVALENT,BSEC_OUTPUT_CO2_EQUIVALENT,
                        BSEC_OUTPUT_COMPENSATED_GAS,
                        BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_TEMPERATURE,
                        BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_HUMIDITY,BSEC_OUTPUT_RAW_TEMPERATURE,BSEC_OUTPUT_RAW_HUMIDITY,
                        BSEC_OUTPUT_RAW_PRESSURE,BSEC_OUTPUT_RAW_GAS,
                        BSEC_OUTPUT_STABILIZATION_STATUS,BSEC_OUTPUT_RUN_IN_STATUS};
    bsec_sensor_configuration_t request[N(ids)],required[BSEC_MAX_PHYSICAL_SENSOR]={0};
    memset(request,0,sizeof request);
    for(unsigned i=0;i<N(ids);i++) {
        request[i].sensor_id=ids[i];
        request[i].sample_rate=BSEC_SAMPLE_RATE_LP;
    }
    uint8_t n=N(required);
    air.error=bsec_update_subscription(instance,request,N(request),required,&n);
    air.enabled=air.error==BSEC_OK;
    return air.enabled;
}
bool air_plan(uint32_t now,air_plan_t *p)
{
    if(!p)return false;
    memset(p,0,sizeof *p);
    planned=false;
    clock_ns+=(int64_t)(uint32_t)(now-last_tick)*NS_PER_MS;
    last_tick=now;
    next_tick=now+3000u;
    air.valid=false;air.accuracy=0;air.iaq10=0;air.time=now;
    air.eco2=false;air.eco2_ppm=0;air.eco2_accuracy=0;
    air.tvoc=false;air.tvoc_ppb=0;air.tvoc_accuracy=0;
    air.has_static=false;air.static_accuracy=0;air.static10=0;
    air.temp_ok=air.hum_ok=air.comp_ok=false;
    air.temp_centi=air.hum_centi=air.gas_log=0;
    air.stabilized=air.run_in=false;
    if(!air.enabled)return false;
    memset(&settings,0,sizeof settings);
    air.error=air.control=bsec_sensor_control(instance,clock_ns,&settings);
    if(air.error<0)return false;
    int64_t dt=(settings.next_call-clock_ns+NS_PER_MS-1)/NS_PER_MS;
    if(dt<1 || dt>9000){air.error=-802;return false;}
    next_tick=now+(uint32_t)dt;
    if(!settings.trigger_measurement || settings.op_mode!=1)return false;
    p->heater=settings.run_gas!=0;
    p->duration=settings.heater_duration;
    p->temperature=settings.heater_temperature;
    p->os_t=settings.temperature_oversampling;p->os_h=settings.humidity_oversampling;
    p->os_p=settings.pressure_oversampling;
    if(!p->heater || p->temperature<150 || p->temperature>400 || !p->duration || p->duration>2850 ||
       p->os_p>5 || p->os_t>5 || p->os_h>5){air.error=-803;return false;}
    planned=true;
    return true;
}
static void checkpoint(void)
{
    /* A checkpoint due just after an HP sweep must not preserve a
     * temporary heater response for the next boot. The normal 6 h
     * limiter and grade requirement still apply. */
    if(save_deferred && (uint32_t)(last_tick-defer_since)<120000u)return;
    save_deferred=false;
    if(!calibration_key || !air.stabilized || !air.run_in || air.accuracy<2 ||
       (air.restored && clock_ns<SAVE_PERIOD_NS) ||
       (attempted_save && saved_cfg==cfg && clock_ns-last_save<SAVE_PERIOD_NS))return;
    baseline_t b={0},checkback={0};
    b.magic=BASELINE_MAGIC;b.cfg=cfg;b.version=version;b.generation=generation+1;
    /* Failures must not turn the 3-second sample stream into write retries. */
    last_save=clock_ns;saved_cfg=cfg;attempted_save=true;
    if(bsec_get_state(instance,0,b.data,sizeof b.data,scratch,sizeof scratch,&b.length)!=BSEC_OK){
        ++air.save_errors;return;
    }
    b.crc=badge_crc32(&b,offsetof(baseline_t,crc));
    unsigned slot=active_slot==0?1:0;
    if(check(&b) && baseline_save(slot,&b,sizeof b) && baseline_load(slot,&checkback,sizeof checkback)
       && !memcmp(&b,&checkback,sizeof b)) {active_slot=(int)slot;air.generation=generation=b.generation;}
    else ++air.save_errors;
}
static bool process_lp(reading_t sample,bool climate_only)
{
    if(!planned)return false;
    planned=false;
    if(!sample.valid || (!climate_only && settings.run_gas && (sample.gas!=GAS_VALID || !sample.gas_ohm || sample.gas_ohm>110000000u)) ||
       sample.temp_centi< -4000 || sample.temp_centi>8500 || sample.rh_centi>10000 ||
       sample.pressure_pa<30000 || sample.pressure_pa>110000)return false;
    bsec_input_t in[6]={0};
    bsec_output_t out[BSEC_NUMBER_OUTPUTS]={0};
    uint8_t used=0,count=N(out);
    const uint8_t ids[]={BSEC_INPUT_HEATSOURCE,BSEC_INPUT_TEMPERATURE,BSEC_INPUT_HUMIDITY,
        BSEC_INPUT_PRESSURE,BSEC_INPUT_GASRESISTOR,BSEC_INPUT_PROFILE_PART};
    const float vals[]={additional_heat/100.0f,sample.temp_centi/100.0f,sample.rh_centi/100.0f,
        (float)sample.pressure_pa,(float)sample.gas_ohm,0.0f};
    for(unsigned i=0;i<N(ids);i++) {
        if(climate_only && (ids[i]==BSEC_INPUT_GASRESISTOR || ids[i]==BSEC_INPUT_PROFILE_PART))continue;
        if(!(settings.process_data & (1u<<(ids[i]-1))))continue;
        in[used].sensor_id=ids[i];in[used].signal=vals[i];in[used].time_stamp=clock_ns;
        used++;
    }
    if(!used)return false;
    air.error=bsec_do_steps(instance,in,used,out,&count);
    if(air.error<0)return false;
    for(unsigned i=0;i<count;i++) {
        if(climate_only && out[i].sensor_id!=BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_TEMPERATURE &&
           out[i].sensor_id!=BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_HUMIDITY)continue;
        float x=out[i].signal;
        switch(out[i].sensor_id){
        case BSEC_OUTPUT_STABILIZATION_STATUS: air.stabilized=x>0.5f;break;
        case BSEC_OUTPUT_RUN_IN_STATUS: air.run_in=x>0.5f;break;
        case BSEC_OUTPUT_CO2_EQUIVALENT:
            /* Equivalent estimate from BSEC, never derive CO2 from displayed IAQ. */
            if(x>=1.f && x<=1000000.f && out[i].accuracy<=3){
                air.eco2_ppm=(uint32_t)(x+.5f);air.eco2_accuracy=out[i].accuracy;air.eco2=true;
            }
            break;
        case BSEC_OUTPUT_TVOC_EQUIVALENT:
            if(x>=0 && x<=10000000.0f && out[i].accuracy<=3){
                air.tvoc_ppb=(uint32_t)(x+.5f);air.tvoc_accuracy=out[i].accuracy;air.tvoc=true;
            }
            break;
        case BSEC_OUTPUT_COMPENSATED_GAS:
            if(x>=1 && x<12){air.gas_log=(int16_t)(x*1000+.5f);air.comp_ok=true;}
            break;
        case BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_TEMPERATURE:
            if(x>=-45 && x<=85){air.temp_centi=(int16_t)(x*100+(x<0?-.5f:.5f));air.temp_ok=true;}
            break;
        case BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_HUMIDITY:
            if(x>=0 && x<=100){air.hum_centi=(uint16_t)(x*100+.5f);air.hum_ok=true;}
            break;
        case BSEC_OUTPUT_STATIC_IAQ:
            /* This stationary estimate has its own scale. Never clamp
             * it to the mobile IAQ scale or borrow the IAQ band labels. */
            if(x>=0 && x<=1000000.0f && out[i].accuracy<=3){
                air.static10=(uint32_t)(x*10.0f+.5f);
                air.static_accuracy=out[i].accuracy;air.has_static=true;
            }
            break;
        case BSEC_OUTPUT_IAQ:
            if(x>=0 && x<=500 && out[i].accuracy<=3){
                air.iaq10=(uint16_t)(x*10+0.5f);
                air.accuracy=out[i].accuracy;air.valid=true;
            }
            break;
        default:break;
        }
    }
    if(climate_only)return air.temp_ok && air.hum_ok;
    if(air.valid)checkpoint();
    return air.valid;
}
bool air_process(reading_t sample){return process_lp(sample,false);}
bool air_process_climate(reading_t sample){return process_lp(sample,true);}
air_result_t air_result(void){return air;}
uint32_t air_next(void){return next_tick;}
