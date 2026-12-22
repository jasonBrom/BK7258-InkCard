/* Check production board adapters and bus cleanup, not just pure arithmetic. */
#include "../project/ap/sensors.c"
#include <assert.h>
#include <limits.h>
#include <stdio.h>

static uint8_t imu[128],eeprom[1024];
static unsigned locked,operations,tick,start,epoch,edge,fail,commits,suppressed;
static bool select_tag,bad_conf,bad_readback;
static int16_t sample_axes[6]={-4096,7,4094,INT16_MIN,INT16_MAX,-127};

uint32_t nfc_field_epoch(void){return epoch;}
int rtos_lock_mutex(beken_mutex_t *p){assert(!locked && p==&bus_guard);locked=1;return 0;}
int rtos_unlock_mutex(beken_mutex_t *p){assert(locked && p==&bus_guard);locked=0;return 0;}
void rtos_delay_milliseconds(unsigned n){
    assert(!locked);tick+=n;
    if(n==edge && select_tag)++epoch;
}
void board_output(unsigned pin,bool high){
    assert(pin==PIN_NFC_CSN && !locked && high==select_tag);
    select_tag=!high;if(!high)start=tick;
}
static uint8_t *address_for(unsigned i,i2c_mem_param_t *p,bool writing)
{
    assert(i==I2C_ID_0 && p->data && p->data_size && p->timeout_ms==100 && locked);
    unsigned reg=p->mem_addr,n=p->data_size;
    if(p->dev_addr==0x6b){
        assert(p->mem_addr_size==1 && !select_tag && n+reg<=sizeof imu);
        if(n>1)assert(imu[2]==0x40);
        if(writing){
            assert(n==1 && (reg==2 || reg==3 || reg==4 || reg==8));
            if(reg==8 && *p->data)
                assert(*p->data==3 && !imu[8] && imu[2]==0x40 && imu[3]==0x28 && imu[4]==0x78);
            if(reg==2 && *p->data==0x41)assert(!imu[8]);
        }else{
            assert((reg==0 && n==1) || (reg==0x2e && n==1) || (reg==2 && n==3) ||
                   (reg==0x35 && n==12 && (imu[0x2e]&3u)==3u));
        }
        return imu+reg;
    }
    assert(p->dev_addr==0x57 && select_tag && tick-start>=8 && p->mem_addr_size==2);
    if(writing)assert(tick-start==8 && n==4 && reg%4==0 && reg>=16 && reg<=60);
    else assert(n<=16 && ((reg+n<=888) || (reg==0x390&&n==4) || (reg==0x3bf&&n==1)));
    return eeprom+reg;
}
int bk_i2c_memory_read(unsigned i,i2c_mem_param_t *p)
{
    const uint8_t *a=address_for(i,p,false);
    if(++operations==fail)return -1;
    memcpy(p->data,a,p->data_size);
    if(p->dev_addr==0x6b && p->mem_addr==2 && bad_conf)p->data[1]^=16;
    if(p->dev_addr==0x57 && tick-start>8){
        assert(tick-start==30);
        if(bad_readback)*p->data^=1;
    }
    return 0;
}
int bk_i2c_memory_write(unsigned i,i2c_mem_param_t *p)
{
    uint8_t *a=address_for(i,p,true);
    if(++operations==fail)return -1;
    if(suppressed){--suppressed;return -1;}
    if(p->dev_addr==0x57)++commits;
    memcpy(a,p->data,p->data_size);
    return 0;
}
int main(void)
{
    bus_guard=&operations;
    assert(!imu_stream_begin() && operations==1);
    imu[0]=5;
    for(unsigned j=1;j<=7;j++){
        fail=operations+j;
        assert(!imu_stream_begin() && !imu[8] && !locked);
    }
    bad_conf=true;assert(!imu_stream_begin() && !imu[8] && imu[2]==0x41);
    bad_conf=false;
    assert(imu_stream_begin() && imu[8]==3);
    for(int i=0;i<6;i++){
        uint16_t v=(uint16_t)sample_axes[i];
        imu[0x35+i*2]=v;imu[0x36+i*2]=v>>8;
    }
    int16_t axes[6]={0};
    for(unsigned i=0;i<3;i++){
        imu[0x2e]=i;assert(imu_stream_next(axes)==0 && !axes[0]);
    }
    imu[0x2e]=3;
    assert(imu_stream_next(NULL)==-1);
    for(unsigned j=1;j<=2;j++){
        fail=operations+j;
        assert(imu_stream_next(axes)==-1 && !locked && !axes[0]);
    }
    assert(imu_stream_next(axes)==1 && !memcmp(sample_axes,axes,sizeof axes));
    suppressed=1;assert(imu_stream_end() && !imu[8] && imu[2]==0x41);
    unsigned t=tick;
    assert(imu_read(axes) && tick>=t+300 && !imu[8] && imu[2]==0x41);
    imu[0x2e]=1;
    assert(!imu_read(axes) && !imu[8] && imu[2]==0x41);
    puts("PASS QMI8658B identity, config readback, 12-byte burst, DRDY, signed axes, bus faults, oscillator shutdown");

    uint8_t temp[20]={0},page[4]={3,0,254,0};
    t=operations;
    assert(!tag_read_bytes(0,temp,0) && !tag_read_bytes(0,temp,17));
    assert(!tag_read_bytes(887,temp,2) && !tag_read_bytes(0x390,temp,3));
    assert(!tag_read_bytes(0x3bf,temp,2) && !tag_read_bytes(0x3bc,temp,4));
    assert(!tag_read_bytes(UINT_MAX-8,temp,16) && !tag_read_bytes(12,NULL,1));
    assert(!tag_write_page(12,page,epoch) && !tag_write_page(17,page,epoch) && !tag_write_page(64,page,epoch));
    assert(!tag_write_page(0x390,page,epoch) && !tag_write_page(16,NULL,epoch) && operations==t);
    for(unsigned i=0;i<10;i++)eeprom[i]=i;
    assert(nfc_uid(temp) && temp[2]==2 && temp[3]==4 && temp[6]==7 && !select_tag);
    assert(tag_read_bytes(0x390,temp,4) && tag_read_bytes(0x3bf,temp,1));
    fail=operations+1;assert(!tag_read_bytes(0,temp,16) && !select_tag);
    t=operations;assert(!tag_write_page(16,page,epoch-1u) && !commits && !select_tag && t==operations);
    edge=8;assert(!tag_write_page(16,page,epoch) && !commits && !select_tag);
    edge=22;assert(!tag_write_page(16,page,epoch) && commits==1 && !select_tag);
    edge=0;bad_readback=true;assert(!tag_write_page(60,page,epoch));
    bad_readback=false;
    fail=operations+1;assert(!tag_write_page(60,page,epoch) && !select_tag);
    fail=operations+2;assert(!tag_write_page(60,page,epoch) && !select_tag);
    assert(tag_write_page(60,page,epoch) && !memcmp(page,eeprom+60,4) && !locked && !select_tag);
    puts("PASS FM11NT082C 16-bit address guards, CSN timing, 4-byte EEPROM verify, edge veto, failure cleanup");
}
