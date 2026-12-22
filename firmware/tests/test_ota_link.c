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
#include <stdatomic.h>
static unsigned reboots,grant;
static _Atomic unsigned elapsed;
static bool ble;
static uint32_t rtos_get_time(void){return elapsed;}
static uint32_t rtos_enter_critical(void){return 0;}
static void rtos_exit_critical(uint32_t f){(void)f;}
static void rtos_delay_milliseconds(unsigned ms){
    elapsed+=ms;
    if(ble && (ms==5 || ms==10))call(5,NULL,ms,NULL,NULL);
    if(ms==20 && up_state==UP_REQUEST)up_state=grant?UP_LOCK:UP_DENY;
}
static void bk_reboot(void){reboots++;}
#define job_busy() false
#define psram_malloc malloc
#define psram_free free
#define os_malloc malloc
#define os_free free
#define LOGM(...) ((void)0)
/* WinRT/Bleak can be replaced by this in-process GATT endpoint. Only the
 * encrypted control exchange is set up by the Python harness. After that,
 * every fragment goes through the production lab state machine. */
enum { NONE=255,NET_LAB=7,PAIR_MS=120000 };
static struct {unsigned phase,conn,epoch,deadline,error;}state;
static unsigned ready=1,wake;
static atomic_flag guard=ATOMIC_FLAG_INIT;
static void rtos_lock_mutex(atomic_flag *m){while(atomic_flag_test_and_set(m)){}}
static void rtos_unlock_mutex(atomic_flag *m){atomic_flag_clear(m);}
static void rtos_set_semaphore(unsigned *p){*p=1;}
static void ink_wipe(void *d,unsigned n){memset(d,0,n);}
static bool active(unsigned c){return c!=NONE && elapsed<state.deadline;}
static void lab_clear(void);
static void close_session(void){state.epoch++;state.phase=0;lab_clear();}
#include "lab_ble.inc"
unsigned radio_read(uint8_t *out){
    rtos_lock_mutex(&guard);
    unsigned len=lab_read(out);
    rtos_unlock_mutex(&guard);return len;
}
void radio_write(const uint8_t *src,unsigned n){
    rtos_lock_mutex(&guard);
    if(!n)close_session();else lab_write(src,n);
    rtos_unlock_mutex(&guard);
}
void radio_start(unsigned id){
    uint8_t hello[]={id,0,'I','C','M','1'},start[4];
    elapsed=0;close_session();state.conn=NONE;assert(net_lab_open());state.conn=2;
    lab_write(hello,6);assert(net_lab_pending());
    assert(net_lab_io(start,4,false) && net_lab_authenticated());
}
static bool music_io(int fd,uint8_t* p,unsigned n,bool wr){
    if(fd==-2)return net_lab_io(p,n,wr);
    (void)fd;return call(wr?1:0,NULL,n,p,NULL)==0;
}
#define mbedtls_md(sha,data,n,out) call(2,NULL,n,(uint8_t*)(data),out)
#define mbedtls_gcm_auth_decrypt(ctx,n,iv,l,a,b,tag,t,src,dst) \
    call(3,iv,n,(uint8_t*)(src),dst)
#define mbedtls_gcm_crypt_and_tag(ctx,mode,n,iv,l,a,b,src,dst,t,tag) \
    call(4,iv,n,(uint8_t*)(src),dst)
#include "session.inc"
unsigned simulate(uint8_t *msg,bridge cb,unsigned idle,uint8_t*expected,unsigned n){
    call=cb;grant=idle&1;ble=(idle&2)!=0;erases=writes=reads=reboots=elapsed=0;
    assert(!busy && up_state==UP_FREE && protection==1);
    memset(flash,0xff,sizeof flash);
    ink_update_session(ble?-2:7,NULL,msg,NULL);
    if(ble)net_lab_finished();
    assert(!busy && up_state==UP_FREE && protection==1);
    if(reboots)assert(reboots==1 && n && !memcmp(flash,expected,n));
    else assert(!writes && !erases);
    return reboots;
}
