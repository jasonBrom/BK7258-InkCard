/* No transport. Playback of normal message, ping and fragment boundaries. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <assert.h>
enum {X_CAP=12288};
typedef struct {const uint8_t *data;size_t avail;} xtls_t;
typedef struct {xtls_t t;char buf[X_CAP+1];} xclient_t;
static uint32_t clock_ms;
static uint32_t rtos_get_time(void){return clock_ms++;}
static bool xalive(void){return true;}
static unsigned failed,pongs,acks;
static bool xfail(unsigned code){failed=code;return false;}
static bool xread(xtls_t*t,void*p,unsigned n,unsigned ms){
    assert(ms==5000);
    if(n>t->avail)return false;
    memcpy(p,t->data,n);t->data+=n;t->avail-=n;return true;
}
static bool xsend(xtls_t *t,const void *p,size_t n){
    (void)t;assert(n==4&&!memcmp(p,"\x40\x02\x05\x08",4));acks++;return true;
}
static bool xws_send(xclient_t*c,unsigned op,const void*p,unsigned len){
    (void)c;assert(op==10&&len==1&&*(const char*)p=='x');pongs++;return true;
}
static unsigned xbe16(const uint8_t*p){return p[0]*256u+p[1];}
#include "xz_frames.inc"
static xclient_t client;
static unsigned n;
static int get(const uint8_t *p,size_t len,bool mqtt){
    client.t=(xtls_t){p,len};n=0;failed=0;
    return mqtt?xmq_read(&client,&n,5000):xws_read(&client,&n,5000);
}
#define WS(...) get((uint8_t[]){__VA_ARGS__},sizeof((uint8_t[]){__VA_ARGS__}),false)
#define MQ(...) get((uint8_t[]){__VA_ARGS__},sizeof((uint8_t[]){__VA_ARGS__}),true)
int main(void){
    assert(WS(0x89,1,'x')==0&&pongs==1);
    assert(WS(0x8a,0)==0&&!failed);
    assert(WS(0x01,1,'a',0x89,1,'x',0,1,'b',0x8a,0,0x80,1,'c')==1);
    assert(!strcmp(client.buf,"abc")&&pongs==2&&n==3&&!failed);
    assert(WS(2,2,0,7,0x80,2,8,9)==2&&n==4&&!memcmp(client.buf,"\0\7\10\11",4));
    assert(WS(0x80,1,0)==-1&&failed==23);
    assert(WS(0x81,0x81,3)==-1);
    assert(WS(0x81,126,0,2,3,1)==-1);
    assert(WS(0x09,1,'x')==-1);
    assert(WS(0x88,0)==-1);
    static uint8_t whole[X_CAP+4]={0x81,126,X_CAP>>8,0};
    memset(whole+4,'k',X_CAP);
    assert(get(whole,sizeof whole,false)==1&&n==X_CAP&&strlen(client.buf)==X_CAP);
    whole[3]=1;
    assert(get(whole,sizeof whole,false)==-1);
    assert(MQ(0xd0,0)==0&&!failed);
    assert(MQ(0x20,2,0,0)==3&&!failed);
    assert(MQ(0x30,6,0,2,'t','1','{','}')==1&&n==2&&!strcmp(client.buf,"{}")&&!acks);
    assert(MQ(0x32,8,0,2,'t','1',5,8,'[',']')==1&&n==2&&!strcmp(client.buf,"[]")&&acks==1);
    assert(MQ(0x32,5,0,2,'t','1',5)==-1&&failed==24&&acks==1);
    assert(MQ(0x34,8,0,2,'t','1',5,8,'[',']')==-1&&acks==1);
    assert(MQ(0x30,3,0,32,'x')==-1);
    puts("PASS WS control, interleaved fragments, full-capacity frame, MQTT CONNACK, QoS 0 + 1, PUBACK");
}
