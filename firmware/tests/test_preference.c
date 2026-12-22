/* Reboot and power-loss tests for the odor preference. No hardware I/O. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include "bk_ef.h"
#define PIN_USB_PRESENT_N 2
static uint8_t memory[12],rc=6;
static bool present=true,usb=true,writable=true;
static int length,writes;
static uint32_t epoch=17,disk=0xE4740F95u,seen;
static unsigned status;
int bk_get_env_enhance(const char *k,void *dst,int n){
    assert(!strcmp(k,"ink.hp.prev") && n==(int)sizeof memory);
    memcpy(dst,memory,length);return length;
}
int bk_set_env_enhance(const char *k,const void *src,int n){
    assert(!strcmp(k,"ink.hp.prev") && n==(int)sizeof memory);
    if(!writable)return -1;
    ++writes;memcpy(memory,src,n);length=n;return 0;
}
static uint32_t inference_builtin_id(void){return 0xE36D2E1A;}
static uint32_t inference_disk_id(void){return disk;}
static uint32_t card_change_count(void){return epoch;}
static bool card_present(void){return present;}
static bool board_level(unsigned p){assert(p==PIN_USB_PRESENT_N);return !usb;}
static void air_usb_preference(uint32_t old,unsigned n){seen=old;status=n;}
static uint8_t storage_install_model(const uint8_t *b,unsigned n,uint32_t id,uint32_t e){
    (void)b;(void)n;(void)id;(void)e;return rc;
}
#include "odor_choice.inc"
static uint32_t restart(void){pref_seen=false;pref_id=0;return odor_prior();}
int main(void){
    const uint32_t target=inference_builtin_id();
    assert(!restart());
    assert(install_odor(NULL,0,disk,epoch)==6 && !restart());
    usb=false;assert(install_odor(NULL,0,target,epoch)==6 && !restart());
    usb=true;present=false;assert(install_odor(NULL,0,target,epoch)==6 && !restart());
    present=true;assert(install_odor(NULL,0,target,epoch-1)==6 && !restart());
    assert(!writes);
    assert(install_odor(NULL,0,target,epoch)==6 && restart()==disk);
    assert(status==2 && seen==disk && writes==1);
    assert(install_odor(NULL,0,target,epoch)==6 && status==1 && writes==1);
    memory[0]^=1;assert(!restart());memory[0]^=1;
    memory[10]^=1;assert(!restart());memory[10]^=1;
    length--;assert(!restart());length++;assert(restart()==disk);
    rc=0;assert(!install_odor(NULL,0,disk,epoch) && !restart() && writes==2);
    rc=6;writable=false;
    assert(install_odor(NULL,0,target,epoch)==6 && status==3 && odor_prior()==disk && !restart());
    disk=0;writable=true;assert(install_odor(NULL,0,target,epoch)==6 && !restart() && writes==2);
    puts("PASS preserved previous model, saved CRC exclusion, reboot, torn marker, power, card and failed save");
    return 0;
}
