/* Run with tests/check_ota.py: compile actual storage code against a RAM model. */
#include "badge_core.h"
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "ink_update.h"
static uint8_t flash[UP_CAP],scratch[UP_STEP*2],image[UP_CAP];
static int protection=1,drop=-1,cut=-1;
static unsigned erases,writes,reads;
enum{BK_OK=0,FLASH_PROTECT_NONE=0,BK_PARTITION_OTA=12,PIN_USB_PRESENT_N=9};
typedef int flash_protect_type_t;
typedef struct{unsigned partition_start_addr,partition_length;}bk_logic_partition_t;
static bk_logic_partition_t layout={UP_START,UP_CAP};
static bk_logic_partition_t* bk_flash_partition_get_info(int id){assert(id==12);return &layout;}
static int board_level(int pin){assert(pin==9);return (int)erases==cut;}
static void rtos_delay_milliseconds(unsigned ms){assert(ms==2);}
static int bk_flash_get_protect_type(void){return protection;}
static int bk_flash_set_protect_type(int p){protection=p;return 0;}
static int bk_flash_partition_erase(int p,unsigned pos,unsigned len){
    assert(!protection && p==12 && pos+len<=UP_CAP && len==4096 && pos%4096==0);
    erases++;memset(flash+pos,255,len);return 0;
}
static int bk_flash_partition_write(int p,const uint8_t* d,unsigned pos,unsigned len){
    assert(!protection && p==12 && pos+len<=UP_CAP && len<=4096);
    if(pos==0)assert(len==UP_HEAD && reads==erases+1);
    writes++;if((int)pos!=drop)memcpy(flash+pos,d,len);return 0;
}
static int bk_flash_partition_read(int p,uint8_t* d,unsigned pos,unsigned len){
    assert(p==12 && pos+len<=UP_CAP);reads++;memcpy(d,flash+pos,len);return 0;
}
#include "store.inc"
static void reset(void){assert(protection==1);drop=cut=-1;erases=writes=reads=0;memset(flash,0x55,sizeof flash);}
int main(int argc,char **argv){
    assert(argc==2);
    FILE* in=fopen(argv[1],"rb");assert(in);
    unsigned n=fread(image,1,sizeof image,in);fclose(in);
    uint8_t msg[192]={0};memcpy(msg+12,"INK-BK7258-462000-RBL1",22);
    assert(!up_manifest(msg,n,UP_VERSION,true)&&up_manifest(msg,n,UP_VERSION,false));
    assert(!up_manifest(msg,n,UP_VERSION-1u,true)&&up_manifest(msg,n,UP_VERSION+1u,true));
    assert(!up_manifest(msg,UP_CAP+1,UP_VERSION+1u,true));
    msg[12]^=1;assert(!up_manifest(msg,n,UP_VERSION+1u,true));
    assert(up_rbl(image,n) && !up_rbl(image,n-1) && !up_rbl(image,0));
    reset();layout.partition_start_addr++;assert(!up_commit(image,n,scratch)&&!erases);layout.partition_start_addr--;
    reset();image[n-1]^=1;assert(!up_commit(image,n,scratch)&&!erases);image[n-1]^=1;
    reset();image[92]^=1;assert(!up_commit(image,n,scratch)&&!erases);image[92]^=1;
    reset();cut=0;assert(!up_commit(image,n,scratch)&&!erases);
    reset();cut=4;assert(!up_commit(image,n,scratch)&&flash[0]==255);
    reset();drop=4096;assert(!up_commit(image,n,scratch)&&flash[0]==255);
    reset();drop=0;assert(!up_commit(image,n,scratch)&&flash[0]==255);
    reset();assert(up_commit(image,n,scratch)&&!memcmp(flash,image,n)&&protection==1);
    printf("PASS %u bytes, %u sectors, signature last, partition mismatch, wrong version, CRC, interrupted write, readback, power loss\n",n,erases);
}
