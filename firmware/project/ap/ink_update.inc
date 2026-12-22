/* Only authenticated TCP or Bluetooth sessions can enter. Both use the
 * same manifest, AEAD records, digest checks and header-last RBL writer. */
#include "ink_update.h"
#include <driver/flash_partition.h>
#include <driver/flash.h>
#include <components/system.h>
enum { UP_FREE, UP_REQUEST, UP_LOCK, UP_DENY };
static unsigned up_state;
static uint32_t up_get(const uint8_t *p)
{uint32_t x;memcpy(&x,p,4);return ntohl(x);}

void ink_update_poll(bool idle)
{
    if(__atomic_load_n(&up_state,__ATOMIC_ACQUIRE)!=UP_REQUEST)return;
    if(!idle || board_level(PIN_USB_PRESENT_N)){
        __atomic_store_n(&up_state,UP_DENY,__ATOMIC_RELEASE);return;
    }
    epd_service(rtos_get_time(),true);
    unsigned expected=UP_REQUEST;
    if(!__atomic_compare_exchange_n(&up_state,&expected,UP_LOCK,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))return;
    /* Only during the final write. The monitor owns the LP sensor and
     * keeps sampling; no UI-driven TF write or assistant starts here. */
    while(__atomic_load_n(&up_state,__ATOMIC_ACQUIRE)==UP_LOCK)rtos_delay_milliseconds(30);
}
static bool up_layout(void)
{
    const bk_logic_partition_t *p=bk_flash_partition_get_info(BK_PARTITION_OTA);
    return p && p->partition_start_addr==UP_START && p->partition_length==UP_CAP;
}
static bool up_power(void)
{return !board_level(PIN_USB_PRESENT_N);}
static bool up_commit(const uint8_t *src,unsigned len,uint8_t *tmp)
{
    if(!up_layout() || !up_power() || !up_rbl(src,len))return false;
    uint8_t *rx=tmp+UP_STEP;
    flash_protect_type_t saved=bk_flash_get_protect_type();
    if(bk_flash_set_protect_type(FLASH_PROTECT_NONE)!=BK_OK)return false;
    bool ok=false;
    /* Invalidate the OTA header first. Sectors are always relative to
     * the fixed SDK partition. Never erase the running app or EasyFlash. */
    for(unsigned off=0;off<len;off+=UP_STEP){
        if(!up_power() || bk_flash_partition_erase(BK_PARTITION_OTA,off,UP_STEP)!=BK_OK)goto end;
        if(!off){
            memset(rx,0,UP_HEAD);
            if(bk_flash_partition_read(BK_PARTITION_OTA,rx,0,UP_HEAD)!=BK_OK)goto end;
            for(unsigned i=0;i<UP_HEAD;i++)if(rx[i]!=0xff)goto end;
        }
        unsigned begin=off?off:UP_HEAD,stop=off+UP_STEP<len?off+UP_STEP:len;
        unsigned count=stop-begin;
        memcpy(tmp,src+begin,count);memset(rx,0,count);
        if(bk_flash_partition_write(BK_PARTITION_OTA,tmp,begin,count)!=BK_OK ||
           bk_flash_partition_read(BK_PARTITION_OTA,rx,begin,count)!=BK_OK ||
           memcmp(rx,src+begin,count))goto end;
        rtos_delay_milliseconds(2);
    }
    if(!up_power())goto end;
    memcpy(tmp,src,UP_HEAD);memset(rx,0,UP_HEAD);
    ok=bk_flash_partition_write(BK_PARTITION_OTA,tmp,0,UP_HEAD)==BK_OK &&
        bk_flash_partition_read(BK_PARTITION_OTA,rx,0,UP_HEAD)==BK_OK && !memcmp(rx,src,UP_HEAD);
    if(!ok)bk_flash_partition_erase(BK_PARTITION_OTA,0,UP_STEP);
end:
    if(bk_flash_set_protect_type(saved)!=BK_OK){bk_flash_set_protect_type(saved);ok=false;}
    return ok;
}
static bool up_reply(int fd,mbedtls_gcm_context *gcm,unsigned phase,unsigned err,unsigned n)
{
    uint8_t msg[32]={0},out[48],iv[12]={'R',phase};
    memcpy(msg,"IKU1",4);msg[4]=phase;msg[5]=err;msg[6]=up_power();msg[7]=up_layout();
    put32(msg+8,UP_VERSION);put32(msg+12,n);put32(msg+16,UP_CAP);
    put32(msg+20,rtos_get_time());
    return !mbedtls_gcm_crypt_and_tag(gcm,MBEDTLS_GCM_ENCRYPT,sizeof msg,iv,sizeof iv,
         NULL,0,msg,out,16,out+sizeof msg) && music_io(fd,out,sizeof out,true);
}
static void ink_update_session(int fd,mbedtls_gcm_context *gcm,const uint8_t *msg,const mbedtls_md_info_t *sha)
{
    unsigned op=msg[1],len=up_get(msg+4),version=up_get(msg+8);
    if(op==0){up_reply(fd,gcm,0,0,0);return;}
    if(op>2 || !up_manifest(msg,len,version,op==2)){up_reply(fd,gcm,0,1,0);return;}
    if(!up_layout() || (op==2 && !up_power())){up_reply(fd,gcm,0,2,0);return;}
    uint32_t f=rtos_enter_critical();
    bool owned=!busy && music_allowed;
    if(owned)busy=true;
    rtos_exit_critical(f);
    if(!owned || job_busy()){if(owned){f=rtos_enter_critical();busy=false;rtos_exit_critical(f);}
        up_reply(fd,gcm,0,3,0);return;}
    uint8_t *image=psram_malloc(len),*tmp=os_malloc(UP_STEP*2u);
    unsigned error=4;
    if(!image || !tmp){up_reply(fd,gcm,0,error,0);goto done;}
    if(fd==-2 && !net_lab_image_begin(tmp,len)){up_reply(fd,gcm,0,3,0);goto done;}
    if(!up_reply(fd,gcm,0,0,len))goto done;
    uint32_t start=rtos_get_time();
    error=5;
    for(unsigned at=0;at<len;at+=UP_STEP){
        uint8_t iv[12]={'D'};
        put32(iv+8,at);
        unsigned size=len-at<UP_STEP?len-at:UP_STEP;
        if(rtos_get_time()-start>(fd==-2?3600000u:120000u))goto done;
        if(fd==-2?!net_lab_image_wait(at):!music_io(fd,tmp,size+16u,false))goto done;
        if(mbedtls_gcm_auth_decrypt(gcm,size,iv,12,NULL,0,tmp+size,16,tmp,image+at)){
            up_reply(fd,gcm,1,6,0);goto done;
        }
        if(fd==-2 && !net_lab_image_accept(at))goto done;
    }
    uint8_t digest[32];
    if(mbedtls_md(sha,image,len,digest) || memcmp(digest,msg+40,32) || !up_rbl(image,len)){
        error=6;up_reply(fd,gcm,1,error,0);goto done;
    }
    if(!up_reply(fd,gcm,1,0,len))goto done;
    error=0;
    if(op==2){
        /* Independent last acknowledgement. A dry run can never arm the
         * writer. A broken connection before this point writes nothing. */
        uint8_t iv[12]={'A'},ack[32];
        error=7;
        if(!music_io(fd,tmp,48,false) || mbedtls_gcm_auth_decrypt(gcm,32,iv,12,NULL,0,
            tmp+32,16,tmp,ack) || memcmp(ack,digest,32))goto done;
        __atomic_store_n(&up_state,UP_REQUEST,__ATOMIC_RELEASE);
        for(unsigned i=0;i<255 && __atomic_load_n(&up_state,__ATOMIC_ACQUIRE)==UP_REQUEST;i++)
            rtos_delay_milliseconds(20);
        if(__atomic_load_n(&up_state,__ATOMIC_ACQUIRE)!=UP_LOCK || job_busy())error=3;
        else error=up_commit(image,len,tmp)?0:8;
        up_reply(fd,gcm,2,error,error?0:len);
        if(!error){
            if(fd==-2)net_lab_drain();
            rtos_delay_milliseconds(650);bk_reboot();
        }
    }
done:
    if(fd==-2)net_lab_image_end();
    __atomic_store_n(&up_state,UP_FREE,__ATOMIC_RELEASE);
    if(tmp)os_free(tmp);
    if(image)psram_free(image);
    f=rtos_enter_critical();busy=false;rtos_exit_critical(f);
    LOGM("FWUP=%u,%u,%u\r\n",op,error,len);
}
