/* Host only. Exercise the real update session using a memory-backed Flash
 * and the host's AEAD implementation. No serial device or wireless link. */
#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#endif
#include "memory.inc"
#include "state.inc"
typedef int mbedtls_gcm_context;
typedef int mbedtls_md_info_t;
typedef int (*bridge)(unsigned,const uint8_t*,unsigned,uint8_t*,uint8_t*);
static bridge call;
static bool music_allowed=true,busy;
static unsigned reboots,grant,elapsed;
static uint32_t rtos_get_time(void){return elapsed;}
static uint32_t rtos_enter_critical(void){return 0;}
static void rtos_exit_critical(uint32_t f){(void)f;}
static void rtos_delay_milliseconds(unsigned ms){
    elapsed+=ms;
    if(ms==20 && up_state==UP_REQUEST)up_state=grant?UP_LOCK:UP_DENY;
}
static void bk_reboot(void){reboots++;}
#define job_busy() false
#define psram_malloc malloc
#define psram_free free
#define os_malloc malloc
#define os_free free
#define LOGM(...) ((void)0)
static bool music_io(int fd,uint8_t* p,unsigned n,bool wr){
    (void)fd;return call(wr?1:0,NULL,n,p,NULL)==0;
}
#define mbedtls_md(sha,data,n,out) call(2,NULL,n,(uint8_t*)(data),out)
#define mbedtls_gcm_auth_decrypt(ctx,n,iv,l,a,b,tag,t,src,dst) \
    call(3,iv,n,(uint8_t*)(src),dst)
#define mbedtls_gcm_crypt_and_tag(ctx,mode,n,iv,l,a,b,src,dst,t,tag) \
    call(4,iv,n,(uint8_t*)(src),dst)
#include "session.inc"
unsigned simulate(uint8_t *msg,bridge cb,unsigned idle,uint8_t*expected,unsigned n){
    call=cb;grant=idle;erases=writes=reads=reboots=elapsed=0;
    assert(!busy && up_state==UP_FREE && protection==1);
    memset(flash,0xff,sizeof flash);
    ink_update_session(7,NULL,msg,NULL);
    assert(!busy && up_state==UP_FREE && protection==1);
    if(reboots)assert(reboots==1 && n && !memcmp(flash,expected,n));
    else assert(!writes && !erases);
    return reboots;
}
