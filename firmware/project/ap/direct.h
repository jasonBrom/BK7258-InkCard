#pragma once
#include <stdint.h>
#include <stdbool.h>

/* Display-only values. Never place this struct in an IPC response, persisted
 * settings, debug output or the client discovery record. */
#define INK_DIRECT_IP "192.168.58.1"
typedef enum { DIRECT_OFF, DIRECT_STARTING, DIRECT_ON, DIRECT_STOPPING, DIRECT_FAILED } direct_state_t;
typedef struct { char ssid[16], password[17]; } direct_label_t;
static inline bool direct_running(unsigned s)
{
    return s==DIRECT_STARTING || s==DIRECT_ON || s==DIRECT_STOPPING;
}
static inline bool direct_expired(uint32_t now,uint32_t start,uint32_t active,
                                  uint32_t bulk,bool protected_bulk)
{
    /* Active transfers hold the caller's session lock. Allow a gap between
     * authenticated file records, but do not let a dashboard poll forever. */
    return (uint32_t)(now-active)>=600000u ||
        ((uint32_t)(now-start)>=1800000u &&
         (!protected_bulk || (uint32_t)(now-bulk)>=120000u));
}

static inline bool direct_bulk(uint8_t group,uint8_t op)
{
    /* Polls for the current task, OTA version or TF directory are not
     * transfers. Only actual file/data records get a grace period. */
    return (group=='B' && op==5) || (group=='X' && (op==5 || op==8)) ||
        (group=='U' && (op==1 || op==2)) || (group=='J' && op==3) ||
        (group=='D' && op>=4 && op<=8);
}
bool net_direct_start(void);
void net_direct_stop(void);
direct_state_t net_direct_view(direct_label_t *label);
bool net_link_online(void);
bool net_link_enter(uint32_t generation,bool paired,bool bulk);
void net_link_leave(void);
