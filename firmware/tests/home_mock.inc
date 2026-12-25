/* Replace just the asynchronous worker. Test the same foreground, on-card
 * consent, storage and power scheduling as the board. */
static bool in_flight;
static unsigned sent,cancelled;
static uint32_t last_push;
static home_status_t worker_status;
static bool home_start(const home_target_t *t,const uint8_t *sample,uint32_t opened)
{
    (void)opened;
    assert(!in_flight && home_valid(t));
    in_flight=true;sent++;
    memcpy(&last_push,sample,4);
    for(unsigned i=0;i<3;i++){
        assert(sample[4+10*i]==16+i);
        assert(sample[5+10*i]==(uint8_t)(last_push*3u+i));
    }
    return true;
}
static void home_cancel(void){if(in_flight)cancelled++;in_flight=false;}
static bool home_busy(void){return in_flight;}
static home_status_t home_result(void){return worker_status;}
static bool home_id(const home_target_t *t,uint8_t id[8])
{
    assert(home_valid(t));memset(id,0x60,8);return true;
}
static void ink_wipe(void *p,size_t n){memset(p,0,n);}
#include "home_manager.inc"
