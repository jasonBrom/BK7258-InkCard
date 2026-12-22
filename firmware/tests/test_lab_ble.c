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
    assert(lab_read(part)==(lab.image_block?8u:0u));
}
static void transfer(unsigned n,unsigned mtu)
{
    uint8_t open[6]={45,0,'I','C','M','1'},frame[245]={0},part[20],chunk[4112];
    lab_write(open,sizeof open);assert(net_lab_pending());
    assert(net_lab_io(part,4,false) && net_lab_authenticated());
    assert(!net_lab_image_begin(NULL,n) && !net_lab_image_begin(chunk,0));
    assert(!net_lab_image_begin(chunk,3400u*1024+1) && net_lab_image_begin(chunk,n));
    assert(!net_lab_image_begin(chunk,n));
    /* Poll and send before the OTA worker posts the phase-zero receipt.
     * Reserve the buffer, but do not offer it to the client yet. */
    frame[1]=45;
    for(unsigned i=0;i<32;i++){
        assert(!lab_read(part));
        lab_write(frame,7);
        assert(!lab.received_block);
    }
    chunks(48);
    assert(lab.image_ready);
    for(unsigned at=0;at<n;at+=4096){
        unsigned seq=at/4096,count=(n-at>4096?4096:n-at)+16;
        memset(chunk,0,sizeof chunk);
        assert(!net_lab_image_accept(at));
        frame[1]=45;frame[2]=(uint8_t)seq;frame[3]=seq>>8;
        for(unsigned i=0;i<count;){
            unsigned k=mtu-6;if(k>count-i)k=count-i;
            frame[4]=i;frame[5]=i>>8;
            for(unsigned j=0;j<k;j++)frame[6+j]=(uint8_t)(i+j+seq+99);
            frame[1]++;lab_write(frame,6+k);frame[1]--;
            frame[2]++;lab_write(frame,6+k);frame[2]--;
            frame[4]++;lab_write(frame,6+k);frame[4]--;
            lab_write(frame,245);lab_write(frame,6);
            assert(lab_read(part)==8 && !memcmp(part,"\0U\055\1",4));
            assert(part[4]+256u*part[5]==seq && part[6]+256u*part[7]==i);
            lab_write(frame,6+k);lab_write(frame,6+k);
            i+=k;
            assert(lab.received_block==i);
        }
        assert(net_lab_image_wait(at));
        for(unsigned j=0;j<count;j++)assert(chunk[j]==(uint8_t)(j+seq+99));
        assert(!net_lab_image_accept(at+1));
        assert(net_lab_image_accept(at));tick+=200;
    }
    assert(!lab_read(part) && !lab.image_block);
    chunks(48);net_lab_image_end();net_lab_finished();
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
    transfer(5000,20);transfer(4110,180);transfer(4096,244);transfer(3400*1024,244);
    lab_write(open,6);assert(net_lab_pending());assert(net_lab_io(out,4,false));
    uint8_t tmp[4112];assert(net_lab_image_begin(tmp,4096));
    assert(!net_lab_image_wait(0) && !net_lab_image_accept(0));
    close_session();state.conn=NONE;
    assert(!net_lab_image_wait(0) && !net_lab_image_accept(0));
    net_lab_image_end();net_lab_finished();
    assert(net_lab_open());state.conn=2;
    lab_write(open,6);assert(net_lab_pending());assert(net_lab_io(out,4,false));
    assert(!net_lab_io(out,208,false));net_lab_finished();
    close_session();assert(!net_lab_authenticated() && !net_lab_pending());
    puts("PASS 120 LAB BLE exchanges, OTA 20/180/244, full slot, loss, retry, partial write guard, timeout, disconnect");
}
