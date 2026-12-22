#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>
enum{NONE=255,NET_LAB=7,PAIR_MS=120000};
static struct {unsigned phase,conn,epoch,deadline,error;}state={0,NONE,0,0,0};
static unsigned guard,wake,tick,ready=1;
static unsigned rtos_get_time(void){return tick;}
static void rtos_delay_milliseconds(unsigned d){tick+=d;}
static void rtos_lock_mutex(unsigned *p){assert(!(*p)++);}
static void rtos_unlock_mutex(unsigned *p){assert((*p)--);}
static void rtos_set_semaphore(unsigned *p){*p=1;}
static void ink_wipe(void *d,unsigned n){memset(d,0,n);}
static bool active(unsigned c){return c!=NONE && tick<state.deadline;}
static void lab_clear(void);
static void close_session(void){state.epoch++;state.phase=0;lab_clear();}
#include "lab_ble.inc"
static void chunks(unsigned n){
    uint8_t raw[208]={0},part[20];
    for(unsigned i=0;i<n;i++)raw[i]=(uint8_t)(i+20);
    assert(net_lab_io(raw,n,true));
    for(unsigned i=0;i<n;i+=18){
        unsigned len=lab_read(part);
        assert(len==2+(n-i>18?18:n-i) && part[0]==45 && part[1]==i/18 && !memcmp(part+2,raw+i,len-2));
    }
    assert(!lab_read(part));
}
int main(void){
    uint8_t open[6]={45,0,'I','C','M','1'},block[20]={45,0},out[208];
    assert(net_lab_open() && wake);state.conn=2;
    for(unsigned rep=0;rep<120;rep++){
        lab_write(open,sizeof open);assert(net_lab_pending());assert(!net_lab_pending());
        assert(net_lab_io(out,4,false) && !memcmp(out,"ICM1",4));
        chunks(69);
        block[1]=1;lab_write(block,20);assert(!lab.received);
        for(unsigned i=0;i<208;i+=18){
            block[1]=i/18;for(unsigned k=0;k<18;k++)block[2+k]=i+k;
            lab_write(block,(i==198)?12:20);
        }
        assert(net_lab_io(out,208,false));for(unsigned i=0;i<208;i++)assert(out[i]==i);
        assert(net_lab_authenticated());chunks(208);net_lab_finished();tick+=2000;
    }
    lab_write(open,6);assert(net_lab_pending());assert(net_lab_io(out,4,false));
    assert(!net_lab_io(out,208,false));net_lab_finished();
    close_session();assert(!net_lab_authenticated() && !net_lab_pending());
    puts("PASS 120 LAB BLE exchanges, partial write guard, timeout, disconnect");
}
