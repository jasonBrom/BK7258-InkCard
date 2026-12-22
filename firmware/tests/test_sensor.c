/* Exercise production I2C field parsing and Bosch compensation on all
 * captured gas bytes. Synthetic P/T/H inputs deliberately stay fixed. */
#include "../project/ap/sensors.c"
#include <assert.h>
#include <stdio.h>
int rtos_init_mutex(beken_mutex_t *p){(void)p;return 0;}
int rtos_lock_mutex(beken_mutex_t *p){(void)p;return 0;}
int rtos_unlock_mutex(beken_mutex_t *p){(void)p;return 0;}
static unsigned flags,msb,lsb,fields,stale;
static bool bus_error;
void rtos_delay_milliseconds(unsigned n){(void)n;}
int bk_i2c_memory_write(unsigned i,i2c_mem_param_t *p){(void)i;(void)p;assert(0);return -1;}
int bk_i2c_memory_read(unsigned i,i2c_mem_param_t *p)
{
    assert(i==I2C_ID_0 && p->dev_addr==0x76 && p->mem_addr_size==1);
    memset(p->data,0,p->data_size);
    if(p->mem_addr==BME69X_REG_FIELD0){
        assert(p->data_size==17);
        ++fields;
        if(bus_error)return -1;
        if(stale){stale--;return 0;}
        p->data[0]=flags&128;
        p->data[15]=msb;
        p->data[16]=lsb;
    }else assert(p->data_size==1);
    return 0;
}
unsigned rtos_get_time(void){return 200;}
static uint16_t pin_data[18];
static unsigned at,released,acquired,mode;
static bool map_failure,missing_mux,stuck_pull,lose_mux,bad_release;
static unsigned reg28,unmaps;
int gpio_dev_unmap(unsigned p){
    assert(p==28&&released==acquired);
    reg28=0x10109;
    unmaps++;
    return bad_release && unmaps==2?-1:0;
}
int bk_gpio_disable_input(unsigned p){assert(p==28);return 0;}
int bk_gpio_disable_output(unsigned p){assert(p==28);return 0;}
int bk_gpio_disable_pull(unsigned p){assert(p==28);if(stuck_pull)reg28|=32;return 0;}
uint32_t bk_gpio_get_value(unsigned p){assert(p==28);return reg28;}
int bk_adc_acquire(void){assert(reg28==0x10148);acquired++;return BK_OK;}
int bk_adc_init(unsigned c){assert(c==ADC_4);return BK_OK;}
int bk_adc_chan_init_gpio(unsigned c){
    assert(c==ADC_4&&acquired==released&&reg28==0x10109&&(unmaps%2)==1);
    if(map_failure)return -1;
    if(!missing_mux)reg28=0x10148;
    return BK_OK;
}
int bk_adc_set_config(adc_config_t*c){assert(c->chan==ADC_4);mode=c->vol_div;assert(mode==ADC_VOL_DIV_3);return BK_OK;}
int bk_adc_start(void){return BK_OK;}
int bk_adc_read(uint16_t*out,unsigned t){
    assert(t==100&&acquired==released+1);*out=pin_data[at++%18];return *out==65534?-1:BK_OK;
}
int bk_adc_data_calculate(uint16_t n,unsigned c){assert(c==ADC_4);return n==8191?1083:n;}
void bk_adc_stop(void){}
void bk_adc_deinit(unsigned c){assert(c==ADC_4);}
void bk_adc_release(void){released++;if(lose_mux && at==6)reg28=8;}
static uint16_t read_test(uint16_t a,uint16_t b,uint16_t c,uint16_t d,uint16_t e){
    at=0;uint16_t v[]={1020,a,b,c,d,e};for(int r=0;r<3;r++)memcpy(pin_data+r*6,v,sizeof v);
    unmaps=0;reg28=0x148; /* already muxed on boot */
    uint16_t mv=battery_read();
    assert(released==acquired&&unmaps>=2&&unmaps<=6&&!(unmaps%2)&&!(reg28&64));
    return mv;
}
int main(void)
{
    assert(read_test(777,778,775,779,778)==3683);
    assert(!read_test(634,634,635,0,1160));
    assert(read_test(634,634,635,634,1160)==3001);
    assert(!read_test(777,778,777,65535,0));
    assert(!read_test(777,778,777,8191,0));
    assert(read_test(777,778,777,777,0)==3678);
    assert(!read_test(0,0,0,0,0));
    assert(!read_test(1110,1099,1101,1102,1103));
    assert(!read_test(800,811,500,542,962));
    assert(!read_test(778,65534,777,778,779)&&released==acquired);
    assert(!read_test(8191,8191,8191,8191,8191));
    assert(!read_test(830,831,830,830,65534));
    unsigned before=acquired;
    missing_mux=true;assert(!read_test(830,831,830,830,830));missing_mux=false;
    map_failure=true;assert(!read_test(830,831,830,830,830));map_failure=false;
    stuck_pull=true;assert(!read_test(830,831,830,830,830));stuck_pull=false;
    assert(acquired==before);
    lose_mux=true;assert(!read_test(830,831,830,830,830));lose_mux=false;
    bad_release=true;assert(!read_test(830,831,830,830,830));bad_release=false;
    assert(read_test(809,830,830,830,834)==3929);
    assert(read_test(827,829,829,829,834)==3924);
    assert(read_test(830,830,831,831,833)==3933);
    assert(!read_test(830,831,8191,831,8191));
    assert(!read_test(680,682,833,833,837));
    assert(!read_test(680,682,682,833,837));
    assert(read_test(833,833,833,833,837)==3943);
    const uint16_t step[]={999,680,680,682,681,681,999,833,833,833,833,837};
    memcpy(pin_data,step,sizeof step);at=unmaps=0;
    assert(battery_read()==3943 && at==12);
    assert(read_test(680,680,681,681,682)==3223 && at==12);
    assert(read_test(518,518,519,518,518)<2500 && at==6);
    battery_report();
    assert(bat_count==16);
    assert(released==acquired);
    puts("PASS VBAT ADC4 P28 reset, missing mux, stuck pull, cleanup, DIV3, actual USB samples, saturation, low voltage, timeouts");
    bme=(struct bme69x_dev){.intf=BME69X_I2C_INTF,.intf_ptr=&address,.read=bme_read,
        .write=bme_write,.delay_us=delay_us,.amb_temp=25,.calib={.par_p1=12500}};
    unsigned good=0,edge=0,heating=0;
    for(unsigned n=0;n<248;n++){
        unsigned seq,ohm,t,h,p;
        assert(scanf("%u%u%u%u%u%u%u%u",&seq,&flags,&msb,&lsb,&ohm,&t,&h,&p)==8 && seq==n+1);
        reading_t r=read_forced();
        assert(r.valid && r.pressure_pa==100000 && fields==seq);
        if(r.gas==GAS_EDGE){assert(raw_adc==1023 && ohm==5684 && !r.gas_ohm);edge++;}
        else if(r.gas==GAS_HEATING){assert(!r.gas_ohm);heating++;}
        else {assert(r.gas==GAS_VALID && r.gas_ohm==ohm);good++;}
    }
    assert(good==240 && edge==5 && heating==3);
    flags=128; msb=0;lsb=0x3d;
    assert(read_forced().gas==GAS_EDGE && raw_adc==0);
    lsb=0x7d;
    assert(read_forced().gas==GAS_VALID && raw_adc==1);
    msb=255;lsb=0xbd;
    assert(read_forced().gas==GAS_VALID && raw_adc==1022);
    lsb=0x9d;
    assert(read_forced().gas==GAS_INVALID);
    stale=5;
    assert(!read_forced().valid && raw_adc==1024);
    lsb=0xfd;stale=1;
    assert(read_forced().gas==GAS_EDGE && raw_adc==1023);
    bus_error=true;
    assert(!read_forced().valid && raw_adc==1024);
    puts("PASS Bosch driver: 248 gas register pairs, one field read per fresh frame, ADC 0/1/1022/1023, stale data, gas-invalid and bus fault");
}
