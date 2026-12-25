#pragma once
#include <stdbool.h>
#include <stdint.h>

/* This demand is independent of the user-activity Wi-Fi grace period. Even
 * a failed join must stop asking for the station. No RTC or wall clock. */
enum {
    HOME_USB_MS=60000u, HOME_BATTERY_MS=600000u, HOME_WINDOW_MS=15000u,
    HOME_HTTP_MS=4500u, HOME_SETTLE_MS=15000u,
    HOME_SAMPLE_SIZE=34, HOME_KEY_SIZE=32
};
typedef enum {
    HOME_WAIT, HOME_JOIN, HOME_SENDING, HOME_ACK, HOME_OFFLINE,
    HOME_NETWORK, HOME_PAIR, HOME_REPLY, HOME_LOCAL, HOME_PAUSED
} home_status_t;
typedef struct {
    uint8_t host[4];
    uint16_t port;
    uint8_t key[HOME_KEY_SIZE];
} home_target_t;
typedef struct {
    uint32_t last,started,attempts,delivered,last_ack,last_ms,demand_ms;
    uint8_t failures;
    bool scheduled,usb,active;
    home_status_t status;
} home_clock_t;

static inline bool home_valid(const home_target_t *t)
{
    const uint8_t *p=t->host;
    if(!t->port || !p[3] || p[3]==255 ||
       !(p[0]==10 || (p[0]==172 && (p[1]&240)==16) || (p[0]==192 && p[1]==168)))return false;
    unsigned mix=0;
    for(unsigned i=1;i<HOME_KEY_SIZE;i++)mix|=t->key[i]^t->key[0];
    return mix!=0;
}

static inline uint32_t home_delay(const home_clock_t *clock,bool usb)
{
    if(!clock->scheduled)return 0;
    /* Send a new supply state promptly. Do not let contact bounce wake
     * the station continuously. */
    if(clock->usb!=usb)return HOME_SETTLE_MS;
    uint32_t base=usb?HOME_USB_MS:HOME_BATTERY_MS;
    uint32_t limit=usb?900000u:3600000u;
    unsigned shift=clock->failures;
    if(shift)shift--; /* first retry at normal cadence */
    if(shift>4)shift=4;
    uint32_t delay=base<<shift;
    return delay>limit?limit:delay;
}
static inline uint32_t home_remaining(const home_clock_t *clock,uint32_t now,bool usb)
{
    uint32_t delay=home_delay(clock,usb);
    uint32_t elapsed=now-clock->last;
    return elapsed>=delay?0:delay-elapsed;
}
static inline void home_begin(home_clock_t *clock,uint32_t now,bool usb)
{
    if(clock->usb!=usb)clock->failures=0;
    clock->usb=usb;
    clock->attempts++;
    clock->started=now;
    clock->status=HOME_JOIN;
    clock->active=true;
}
static inline void home_finish(home_clock_t *clock,uint32_t now,home_status_t result)
{
    if(!clock->active)return;
    clock->active=false;
    clock->last_ms=now-clock->started;
    clock->demand_ms+=clock->last_ms;
    clock->last=now;
    clock->scheduled=true;
    clock->status=result;
    if(result==HOME_ACK){
        clock->failures=0;
        clock->last_ack=now;
        clock->delivered++;
    }else if(result!=HOME_PAUSED && clock->failures<5)clock->failures++;
}
