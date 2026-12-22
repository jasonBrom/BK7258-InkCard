#include "board_io.h"
#include "nose.h"
#include "hp354.h"
#include "air.h"
#include "gas_quality.h"
#include "bme69x.h"
#include <driver/adc.h>
#include <driver/gpio.h>
#include "gpio_driver.h"
#include "board_pins.h"
#include <driver/i2c.h>
#include <os/os.h>
#include <string.h>

static struct bme69x_dev bme;
static struct bme69x_conf config;
static uint8_t address = 0x76;
static bool ready;
static beken_mutex_t bus_guard;
static bool scanning,parallel;
static unsigned raw_adc;
typedef struct {uint8_t step,meas,range; uint16_t adc; bool fresh;} field_adc_t;
static field_adc_t adc_fifo[3];
static uint8_t raw_range,raw_flags,raw_index;
unsigned sensors_adc(void){return raw_adc;}
unsigned sensors_range(void){return raw_range;}
unsigned sensors_flags(void){return raw_flags;}
unsigned sensors_index(void){return raw_index;}
static uint32_t scan_due;

static int transfer(uint8_t addr, uint16_t reg, uint8_t *data, uint32_t size, bool write, bool wide)
{
    i2c_mem_param_t p = {.dev_addr=addr, .mem_addr=reg, .data=data, .data_size=size,
        .mem_addr_size=wide ? I2C_MEM_ADDR_SIZE_16BIT : I2C_MEM_ADDR_SIZE_8BIT, .timeout_ms=100};
    if(bus_guard)rtos_lock_mutex(&bus_guard);
    int rc=write ? bk_i2c_memory_write(I2C_ID_0, &p) : bk_i2c_memory_read(I2C_ID_0, &p);
    if(bus_guard)rtos_unlock_mutex(&bus_guard);
    return rc;
}

static int8_t bme_read(uint8_t reg, uint8_t *p, uint32_t n, void *ctx)
{
    if (transfer(*(uint8_t *)ctx, reg, p, n, false, false)!=BK_OK) return -1;
    /* Mirror the very same field read as the Bosch driver. A second bus read
       could consume another sample or clear NEW_DATA. */
    if (reg==BME69X_REG_FIELD0 && n==BME69X_LEN_FIELD && (p[0]&BME69X_NEW_DATA_MSK))
    {
        raw_adc=((unsigned)p[15]<<2) | (p[16]>>6);
        raw_range=p[16]&15u;raw_index=p[1];
    }
    if(reg==BME69X_REG_FIELD0 && n==3*BME69X_LEN_FIELD){
        for(unsigned i=0;i<3;i++){
            const uint8_t *b=p+i*BME69X_LEN_FIELD;
            adc_fifo[i]=(field_adc_t){.step=b[0]&15u,.meas=b[1],.range=b[16]&15u,
                .adc=((unsigned)b[15]<<2)|(b[16]>>6),.fresh=(b[0]&BME69X_NEW_DATA_MSK)!=0};
        }
    }
    return 0;
}
static int8_t bme_write(uint8_t reg, const uint8_t *p, uint32_t n, void *ctx)
{ return transfer(*(uint8_t *)ctx, reg, (uint8_t *)p, n, true, false) == BK_OK ? 0 : -1; }
static void delay_us(uint32_t us, void *ctx)
{ (void)ctx; rtos_delay_milliseconds((us + 999) / 1000); }

void sensors_start(void)
{
    i2c_config_t cfg = {.baud_rate=100000, .addr_mode=I2C_ADDR_MODE_7BIT};
    if(!bus_guard && rtos_init_mutex(&bus_guard)!=BK_OK)return;
    bk_i2c_driver_init();
    bk_i2c_init(I2C_ID_0, &cfg);
}

static bool bme_setup(void)
{
    bme = (struct bme69x_dev){.intf=BME69X_I2C_INTF, .intf_ptr=&address, .read=bme_read,
        .write=bme_write, .delay_us=delay_us, .amb_temp=25};
    if (bme69x_init(&bme) != BME69X_OK || bme.variant_id!=BME690_VARIANT_GAS_HIGH) return false;
    config = (struct bme69x_conf){.filter=BME69X_FILTER_OFF, .odr=BME69X_ODR_NONE,
        .os_hum=BME69X_OS_2X, .os_pres=BME69X_OS_2X, .os_temp=BME69X_OS_2X};
    return bme69x_set_conf(&config, &bme) == BME69X_OK;
}

uint32_t sensors_identity(void)
{
    if(scanning || parallel)return 0;
    if(!ready)ready=bme_setup();
    if(!ready || bme.variant_id!=BME690_VARIANT_GAS_HIGH)return 0;
    uint8_t id[4];
    if(bme69x_get_regs(BME69X_REG_UNIQUE_ID,id,4,&bme)!=BME69X_OK)return 0;
    uint32_t value=((uint32_t)(id[2]&127)<<24)|((uint32_t)id[3]<<16)|((uint32_t)id[1]<<8)|id[0];
    return value==0x7fffffffu?0:value;
}

static bool start_plan(const air_plan_t *p, uint32_t *wait_ms)
{
    if (parallel) return false;
    if (!ready) ready = bme_setup();
    if (!ready) return false;
    if (p->os_h!=config.os_hum || p->os_t!=config.os_temp || p->os_p!=config.os_pres) {
        config.os_hum=p->os_h;config.os_temp=p->os_t;config.os_pres=p->os_p;
        if(bme69x_set_conf(&config,&bme)!=BME69X_OK){ready=false;return false;}
    }
    /* Always select this conversion's profile. A previous e-nose sweep may
     * have finished or been cancelled at a different heater set point. */
    struct bme69x_heatr_conf heat = {
        .enable = p->heater ? BME69X_ENABLE : BME69X_DISABLE, .heatr_temp = p->temperature, .heatr_dur = p->duration
    };
    if (bme69x_set_heatr_conf(BME69X_FORCED_MODE, &heat, &bme) != BME69X_OK ||
        bme69x_set_op_mode(BME69X_FORCED_MODE, &bme) != BME69X_OK) {
        ready = false;
        return false;
    }
    uint32_t us = bme69x_get_meas_dur(BME69X_FORCED_MODE, &config, &bme);
    *wait_ms = (us + 999) / 1000 + (p->heater ? p->duration : 0) + 3;
    return true;
}

static reading_t read_forced(void)
{
    reading_t sample = {0};
    struct bme69x_data d;
    uint8_t count = 0;
    raw_adc=1024;raw_flags=raw_index=raw_range=0;
    if (bme69x_get_data(BME69X_FORCED_MODE, &d, &count, &bme) != BME69X_OK ||
        !count || !(d.status & BME69X_NEW_DATA_MSK)) {
        ready = false;
        return sample;
    }
    raw_flags=d.status;
    /* Reject out-of-range compensation results before converting to integers. */
    if (!(d.temperature >= -40 && d.temperature <= 85 &&
          d.humidity >= 0 && d.humidity <= 100 &&
          d.pressure >= 30000 && d.pressure <= 110000)) {
        ready = false;
        return sample;
    }
    sample.valid = true;
    /* Quantize once to the existing telemetry units. Truncating every
     * pressure sample biases a height estimate in the same direction. */
    sample.temp_centi = (int32_t)(d.temperature*100.f+(d.temperature<0?-.5f:.5f));
    sample.rh_centi = (uint32_t)(d.humidity*100.f+.5f);
    sample.pressure_pa = (uint32_t)(d.pressure+.5f);
    sample.gas = gas_state(true, d.status & BME69X_HEAT_STAB_MSK, d.status & BME69X_GASM_VALID_MSK);
    if (sample.gas==GAS_VALID && !gas_adc_inside(raw_adc))
        sample.gas=raw_adc>1023 ? GAS_INVALID : GAS_EDGE;
    if (sample.gas == GAS_VALID) {
        if (d.gas_resistance >= 1 && d.gas_resistance <= 110000000)
            sample.gas_ohm = (uint32_t)d.gas_resistance;
        else
            sample.gas = GAS_INVALID;
    }
    return sample;
}

static bool start_forced(uint16_t t,uint16_t d,uint32_t *ms)
{
    const air_plan_t profile={t,d,BME69X_OS_2X,BME69X_OS_2X,BME69X_OS_2X,true};
    return start_plan(&profile,ms);
}

/* Sensor worker owns this forced conversion. The UI may cancel the wait
 * under the worker mutex before starting a separate gas scan. */
bool sensors_lp_begin(const air_plan_t *p,uint32_t *ms)
{
    raw_adc=1024;raw_flags=raw_index=raw_range=0;
    if(scanning || !start_plan(p,ms))return false;
    scanning=true;
    return true;
}
reading_t sensors_lp_finish(void)
{
    if(!scanning)return (reading_t){0};
    scanning=false;
    return read_forced();
}

reading_t sensors_sample(void)
{
    uint32_t wait_ms;
    if (scanning || !start_forced(300, 100, &wait_ms)) return (reading_t){0};
    rtos_delay_milliseconds(wait_ms);
    return read_forced();
}

bool nose_sensor_begin(uint16_t temperature)
{
    uint32_t wait_ms;
    if (scanning || !start_forced(temperature, 180, &wait_ms)) return false;
    scan_due = rtos_get_time() + wait_ms;
    scanning = true;
    return true;
}

int nose_sensor_poll(uint32_t *ohms)
{
    if (!scanning) return -1;
    if (!badge_due(rtos_get_time(), scan_due)) return 0;
    scanning = false;
    reading_t sample = read_forced();
    if (!sample.valid || sample.gas != GAS_VALID) return -1;
    *ohms = sample.gas_ohm;
    return 1;
}

/* HP-354 runs autonomously on the BME690. SensorAPI returns a 3-slot
 * hardware FIFO. Do not derive timestamps or T/P/H from adjacent samples. */
void hp_sensor_stop(void)
{
    if(parallel)(void)bme69x_set_op_mode(BME69X_SLEEP_MODE,&bme);
    parallel=false;
    ready=false; /* next conversion reestablishes the forced profile */
}
bool hp_sensor_open(uint32_t *sensor,uint32_t *session)
{
    if(scanning || parallel || !sensor || !session)return false;
    ready=bme_setup();
    if(!ready || bme.variant_id!=BME690_VARIANT_GAS_HIGH)return false;
    *sensor=sensors_identity();
    if(!*sensor)return false;
    *session=rtos_get_time()|1u; /* local bookkeeping only */
    config.os_hum=BME69X_OS_1X;
    config.os_pres=BME69X_OS_16X;
    config.os_temp=BME69X_OS_2X;
    if(bme69x_set_conf(&config,&bme)!=BME69X_OK){ready=false;return false;}
    unsigned dur=bme69x_get_meas_dur(BME69X_PARALLEL_MODE,&config,&bme)/1000;
    if(dur>=HP_BASE){ready=false;return false;}
    struct bme69x_heatr_conf h={
        .enable=BME69X_ENABLE,.profile_len=HP_POINTS,.heatr_temp_prof=hp_temperature,
        .heatr_dur_prof=hp_multiplier,.shared_heatr_dur=HP_BASE-dur
    };
    parallel=true;
    if(bme69x_set_heatr_conf(BME69X_PARALLEL_MODE,&h,&bme)!=BME69X_OK ||
       bme69x_set_op_mode(BME69X_PARALLEL_MODE,&bme)!=BME69X_OK){
        hp_sensor_stop();return false;
    }
    return true;
}

int hp_sensor_read(hp_sample_t points[3])
{
    if(!parallel)return -1;
    struct bme69x_data d[3]={0};
    uint8_t n=0;
    memset(adc_fifo,0,sizeof adc_fifo);
    int rc=bme69x_get_data(BME69X_PARALLEL_MODE,d,&n,&bme);
    if(rc==BME69X_W_NO_NEW_DATA)return 0;
    if(rc!=BME69X_OK || n>3)return -1;
    uint32_t now=rtos_get_time();
    for(unsigned i=0;i<n;i++){
        hp_sample_t v={.ms=now,.step=d[i].gas_index,.meas=d[i].meas_index};
        v.flags=d[i].status;v.adc=1024;
        /* Bosch sorts the FIFO. Match the original field by both indices. */
        for(unsigned k=0;k<3;k++)if(adc_fifo[k].fresh && adc_fifo[k].step==v.step && adc_fifo[k].meas==v.meas){
            v.adc=adc_fifo[k].adc;v.range=adc_fifo[k].range;adc_fifo[k].fresh=false;break;
        }
        uint8_t mask=BME69X_NEW_DATA_MSK|BME69X_GASM_VALID_MSK|BME69X_HEAT_STAB_MSK;
        if(d[i].temperature>=-40 && d[i].temperature<=85 &&
           d[i].humidity>=0 && d[i].humidity<=100 && d[i].pressure>=30000 &&
           d[i].pressure<=110000 && d[i].gas_resistance>=1 && d[i].gas_resistance<=110000000){
            v.temp=(int16_t)(d[i].temperature*100);
            v.rh=(uint16_t)(d[i].humidity*100);
            v.pa=(uint32_t)d[i].pressure;
            v.ohms=(uint32_t)d[i].gas_resistance;
            v.valid=(d[i].status&mask)==mask && gas_adc_inside(v.adc);
        }
        points[i]=v;
    }
    return (int)n;
}

void nose_sensor_cancel(void)
{
    if (scanning && bme69x_set_op_mode(BME69X_SLEEP_MODE, &bme) != BME69X_OK)
        ready = false;
    scanning = false;
}

/* PCB1 R3=560k, R4=150k, C3=100nF. Each conversion batch owns a
 * complete start/read/stop/deinit cycle, including failed reads. Reusing
 * the same ADC setup for the next batch can leave the controller busy. */
static uint16_t battery_batch(unsigned range,unsigned *raw_out)
{
    uint16_t raw=0,mv=0;
    unsigned status=1;
    if(bk_adc_acquire()!=BK_OK){*raw_out=60001;return 0;}
    if(bk_adc_init(ADC_4)==BK_OK){
        adc_config_t cfg={.chan=ADC_4,.adc_mode=ADC_CONTINUOUS_MODE,
            .src_clk=ADC_SCLK_XTAL_26M,.clk=0x30a0c5,.saturate_mode=ADC_SATURATE_MODE_3,
            .steady_ctrl=7,.vol_div=range};
        status=2;
        if(bk_adc_set_config(&cfg)==BK_OK && bk_adc_start()==BK_OK){
            status=3;
            if(bk_adc_read(&raw,100)==BK_OK){
                mv=bk_adc_data_calculate(raw,ADC_4);
                status=0;
            }
            bk_adc_stop();
        }
        bk_adc_deinit(ADC_4);
    }
    bk_adc_release();
    *raw_out=status?60001+status:raw;
    return mv;
}
typedef struct {
    uint32_t ms;
    uint16_t raw,pin[5],mv;
    unsigned n;
} bat_frame_t;
static bat_frame_t bat_history[16];
static unsigned bat_next,bat_count;
static uint16_t confirmed_mv;

void battery_report(void)
{
    /* RAM only. Replay after USB enumeration, including rejected groups. */
    for(unsigned i=0;i<bat_count;i++){
        const bat_frame_t *f=bat_history+((bat_next+16-bat_count+i)%16);
        BK_LOGI("ink","VBT=%u,%u,%u,%u,%u,%u,%u,%u,%u\r\n",
            (unsigned)f->ms,f->raw,f->n,f->pin[0],f->pin[1],f->pin[2],f->pin[3],f->pin[4],f->mv);
        (void)f;
    }
}

static uint16_t battery_group(bat_frame_t *frame)
{
    const unsigned range=ADC_VOL_DIV_3;
    uint16_t pin[5]={0};
    unsigned used=0,raw=0;
    for(unsigned i=0;i<6;i++){
        if(i)rtos_delay_milliseconds(12);
        uint16_t value=battery_batch(range,&raw);
        if(raw>=60000)break;
        /* Never use a saturated sample as a voltage. */
        if(!i||!value||value>1200||raw==0||raw>=8191u)continue;
        unsigned pos=used++;
        while(pos && pin[pos-1]>value){
            pin[pos]=pin[pos-1];pos--;
        }
        pin[pos]=value;
    }
    BK_LOGI("ink","VAD=%u,%u,%u,%u,%u,%u,%u,%u\r\n",range,raw,used,pin[0],pin[1],pin[2],pin[3],pin[4]);
    frame->raw=(uint16_t)raw;frame->n=used;
    memcpy(frame->pin,pin,sizeof pin);
    if(raw>=60000 || used<4)return 0;
    uint16_t mid=pin[(used-1)/2];
    unsigned near=0;
    for(unsigned i=0;i<used;i++)
        if(pin[i]+16u>=mid && pin[i]<=mid+16u)near++;
    uint16_t mv=badge_battery_mv(mid);
    /* A split 3:2 vote is not a measurement. A second lobe, even
     * when it loses the vote, triggers a fresh conversion after release. */
    if(near<4 || mv>4500)return 0;
    return mv;
}
/* PCB1 dedicates GPIO28 to the divider. The SDK can report BK_OK
 * even when the previous peripheral prevented ADC4 from being mapped.
 * Verify the BK7258 GPIO control bits before and after each transition.
 * bit 2 = input, bit 3 = output disable, bit 5 = pull, bit 6 = peripheral. */
static bool pin_mode_ok(bool adc)
{
    const unsigned mask=(1u<<2)|(1u<<3)|(1u<<5)|(1u<<6);
    unsigned wanted=(1u<<3)|(adc?(1u<<6):0u);
    return (bk_gpio_get_value(PIN_VBAT)&mask)==wanted;
}
static bool battery_idle(void)
{
    int rc=gpio_dev_unmap(PIN_VBAT);
    rc|=bk_gpio_disable_output(PIN_VBAT);
    rc|=bk_gpio_disable_input(PIN_VBAT);
    rc|=bk_gpio_disable_pull(PIN_VBAT);
    return rc==BK_OK && pin_mode_ok(false);
}
static bool battery_close(uint16_t a,uint16_t b,unsigned tolerance)
{
    return a && b && a<=b+tolerance && b<=a+tolerance;
}

uint16_t battery_read(void)
{
    uint16_t candidate=0;
    for(unsigned round=0;round<3;round++){
        if(round)rtos_delay_milliseconds(35);
        bat_frame_t *f=&bat_history[bat_next];
        bat_next=(bat_next+1u)%16u;
        if(bat_count<16)bat_count++;
        *f=(bat_frame_t){.ms=rtos_get_time()};
        bool ready=battery_idle() && bk_adc_chan_init_gpio(ADC_4)==BK_OK && pin_mode_ok(true);
        uint16_t mv=0;
        if(ready){
            rtos_delay_milliseconds(75);
            ready=pin_mode_ok(true);
            if(ready){
                mv=battery_group(f);
                ready=pin_mode_ok(true);
            }
        }
        if(!battery_idle() || !ready){
            f->raw=60005;
            BK_LOGI("ink","VAD=3,60005,0,0,0,0,0,0\r\n");
            return 0;
        }
        if(f->raw>=60000)return 0;
        if(!mv){candidate=0;continue;}
        /* Never substitute an old high reading at a low-voltage boundary.
         * Require confirmation of startup and sudden changes in either
         * direction. Real sustained drops pass on the second clean group. */
        if(mv<BADGE_EPD_MIN_MV || battery_close(mv,confirmed_mv,150u) ||
           battery_close(mv,candidate,75u)){
            f->mv=mv;
            confirmed_mv=mv;
            return mv;
        }
        candidate=mv;
    }
    return 0;
}

static bool imu_write(uint8_t reg, uint8_t value)
{ return transfer(BADGE_IMU_I2C_ADDRESS, reg, &value, 1, true, false) == BK_OK; }

bool imu_stream_begin(void)
{
    uint8_t id=0;
    if(transfer(BADGE_IMU_I2C_ADDRESS,0,&id,1,false,false)!=BK_OK || id!=5)return false;
    /* QMI8658B: auto increment, little endian, ±8 g and ±2048 dps.
     * 0x8 ODR with gyro on is roughly 28 Hz. */
    if(imu_write(8,0) && imu_write(2,0x40)){
        /* CTRL1.SensorDisable can be set from the previous visit. */
        rtos_delay_milliseconds(3);
        uint8_t cfg[3]={0};
        if(imu_write(3,0x28) && imu_write(4,0x78) &&
           transfer(BADGE_IMU_I2C_ADDRESS,2,cfg,sizeof cfg,false,false)==BK_OK &&
           cfg[0]==0x40 && cfg[1]==0x28 && cfg[2]==0x78 && imu_write(8,3))return true;
    }
    (void)imu_stream_end();
    return false;
}
bool imu_stream_end(void)
{
    if(!imu_write(8,0) && !imu_write(8,0))return false;
    /* CTRL7 turns off both sensors. Also turn off the internal clock.
     * The I2C interface and configuration remain accessible. */
    return imu_write(2,0x41) || imu_write(2,0x41);
}
int imu_stream_next(int16_t axes[6])
{
    uint8_t flag=0,bytes[12];
    if(!axes || transfer(BADGE_IMU_I2C_ADDRESS,0x2e,&flag,1,false,false)!=BK_OK)return -1;
    if((flag&3u)!=3u)return 0;
    if(transfer(BADGE_IMU_I2C_ADDRESS,0x35,bytes,sizeof bytes,false,false)!=BK_OK)return -1;
    for(unsigned i=0;i<6;++i)
        axes[i]=(int16_t)((uint16_t)bytes[2*i] | ((uint16_t)bytes[2*i+1]<<8));
    return 1;
}
bool imu_read(int16_t axes[6])
{
    if(!imu_stream_begin())return false;
    rtos_delay_milliseconds(300);
    int result=imu_stream_next(axes);
    if(!result){rtos_delay_milliseconds(40);result=imu_stream_next(axes);}
    return imu_stream_end() && result==1;
}

#include "tag.h"
bool tag_read_bytes(unsigned reg,uint8_t *dst,unsigned n)
{
    if(!dst || !n || n>16 || !((reg<16+TAG_READ_MAX && reg+n<=16+TAG_READ_MAX) ||
        (reg==0x390 && n==4) || (reg==0x3bf && n==1)))return false;
    board_output(PIN_NFC_CSN,false);
    rtos_delay_milliseconds(8);
    bool ok=transfer(0x57,(uint16_t)reg,dst,n,false,true)==BK_OK;
    board_output(PIN_NFC_CSN,true);
    return ok;
}
bool tag_write_page(unsigned reg,const uint8_t *src,uint32_t epoch)
{
    if(!src || reg<16 || reg>=16+TAG_WRITE_MAX || reg%4)return false;
    if(epoch!=nfc_field_epoch())return false;
    uint8_t tx[4],rx[4];memcpy(tx,src,4);
    board_output(PIN_NFC_CSN,false);
    rtos_delay_milliseconds(8);
    bool sent=epoch==nfc_field_epoch() && transfer(0x57,(uint16_t)reg,tx,sizeof tx,true,true)==BK_OK;
    rtos_delay_milliseconds(22);
    bool ok=transfer(0x57,(uint16_t)reg,rx,sizeof rx,false,true)==BK_OK && !memcmp(rx,tx,sizeof tx);
    board_output(PIN_NFC_CSN,true);
    return sent && ok && epoch==nfc_field_epoch();
}
bool nfc_uid(uint8_t uid[7])
{
    uint8_t bytes[10];
    bool ok=uid && tag_read_bytes(0,bytes,sizeof bytes);
    if (ok) {
        memcpy(uid, bytes, 3);
        memcpy(uid + 3, bytes + 4, 4);
    }
    return ok;
}
