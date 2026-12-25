/* The monitor and wheel must not wait for the router or HA. No worker,
 * socket or radio demand before the user enables Wi-Fi on the card. */
#include "home_push.h"
#include "input_power.h"
#include "home_policy.h"
#include "control.h"
#include "badge_core.h"
#include "connectivity.h"
#include "ink_beacon.h"
#include "net_protocol.h"
#include "bk_ef.h"
#include <driver/trng.h>
#include <lwip/sockets.h>
#include <os/os.h>
#include <string.h>

static struct {
    home_target_t target;
    uint8_t sample[HOME_SAMPLE_SIZE];
    uint32_t generation,started,window;
    unsigned cancel,busy;
    home_status_t result;
} push_job;
static beken_semaphore_t push_ready;
static beken_thread_t push_thread;

static bool home_live(void)
{
    uint32_t now=rtos_get_time();
    return !__atomic_load_n(&push_job.cancel,__ATOMIC_ACQUIRE) &&
        now-push_job.started<HOME_HTTP_MS && now-push_job.window<HOME_WINDOW_MS &&
        net_generation()==push_job.generation && net_online();
}
static bool home_random(void *buf,size_t n)
{
    return bk_fill_rand(buf,n)==BK_OK;
}
#include "home_http.inc"

static void home_worker(void *unused)
{
    (void)unused;
    for(;;){
        if(rtos_get_semaphore(&push_ready,BEKEN_WAIT_FOREVER)!=BK_OK)continue;
        if(!__atomic_load_n(&push_job.busy,__ATOMIC_ACQUIRE))continue;
        home_status_t result=bk_trng_driver_init()==BK_OK?
            home_send(&push_job.target,push_job.sample):HOME_LOCAL;
        ink_wipe(&push_job.target,sizeof push_job.target);
        ink_wipe(push_job.sample,sizeof push_job.sample);
        push_job.result=result;
        __atomic_store_n(&push_job.busy,0u,__ATOMIC_RELEASE);
        /* A quiet dashboard may otherwise sleep well past the receipt. */
        controls_notify();
    }
}
static bool home_busy(void)
{
    return __atomic_load_n(&push_job.busy,__ATOMIC_ACQUIRE)!=0;
}
static void home_cancel(void)
{
    __atomic_store_n(&push_job.cancel,1u,__ATOMIC_RELEASE);
}
static home_status_t home_result(void)
{
    return push_job.result; /* read only after home_busy returned false */
}
static bool home_start(const home_target_t *t,const uint8_t *sample,uint32_t window)
{
    if(home_busy())return false;
    if(!push_thread){
        if(rtos_init_semaphore(&push_ready,1)!=BK_OK)return false;
        if(rtos_create_thread(&push_thread,BEKEN_DEFAULT_WORKER_PRIORITY,
            "ink_home",home_worker,6144,NULL)!=BK_OK){
            rtos_deinit_semaphore(&push_ready);
            push_thread=NULL;
            return false;
        }
    }
    push_job.target=*t;
    memcpy(push_job.sample,sample,sizeof push_job.sample);
    push_job.started=rtos_get_time();
    push_job.window=window;
    push_job.generation=net_generation();
    __atomic_store_n(&push_job.cancel,0u,__ATOMIC_RELEASE);
    __atomic_store_n(&push_job.busy,1u,__ATOMIC_RELEASE);
    if(rtos_set_semaphore(&push_ready)==BK_OK)return true;
    ink_wipe(&push_job.target,sizeof push_job.target);
    ink_wipe(push_job.sample,sizeof push_job.sample);
    __atomic_store_n(&push_job.busy,0u,__ATOMIC_RELEASE);
    return false;
}
#include "home_manager.inc"
