#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

/* Paired D15 only. Fixed numerical fields, no pc name, text or history. */
enum { PC_CPU, PC_RAM, PC_GPU, PC_CPU_TEMP, PC_GPU_TEMP, PC_DISK, PC_GAUGES };
enum { PC_USED, PC_TOTAL, PC_READ, PC_WRITE, PC_RX, PC_TX, PC_COUNTERS };
enum { PC_STALE=9500, PC_THROTTLE=1200, PC_HISTORY=30 };
typedef struct {
    uint16_t gauge[PC_GAUGES]; /* 0.1 percent or 0.1 deg C, UINT16_MAX missing */
    uint32_t value[PC_COUNTERS]; /* MiB or KiB/s, UINT32_MAX missing */
} pc_metrics_t;
typedef struct {
    pc_metrics_t data;
    uint32_t received;
    unsigned owner;
    uint32_t traffic[PC_HISTORY]; /* Combined KiB/s. Never persisted. */
    unsigned count;
    bool live,disconnected;
} pc_panel_t;

static inline void pc_record(pc_panel_t *p,const pc_metrics_t *d)
{
    uint32_t rx=d->value[PC_RX],tx=d->value[PC_TX];
    uint32_t sum=rx>UINT32_MAX-tx?UINT32_MAX:rx+tx;
    if(p->count==PC_HISTORY)
        memmove(p->traffic,p->traffic+1,(PC_HISTORY-1)*sizeof *p->traffic);
    else p->count++;
    p->traffic[p->count-1]=sum;
}
static inline bool pc_expire(pc_panel_t *p,uint32_t now)
{
    if(!p->live || (uint32_t)(now-p->received)<PC_STALE)return false;
    *p=(pc_panel_t){.disconnected=true};
    return true;
}
static inline uint32_t pc_u32(const uint8_t *q)
{
    return q[0] | ((uint32_t)q[1]<<8) | ((uint32_t)q[2]<<16) | ((uint32_t)q[3]<<24);
}
static inline bool pc_decode(const uint8_t *q,pc_metrics_t *d)
{
    if(q[2]!=1 || q[3]!=0 || memcmp(q+44,"PC01",4))return false;
    for(unsigned i=0;i<PC_GAUGES;i++){
        uint16_t x=(uint16_t)(q[8+2*i]+256u*q[9+2*i]);
        unsigned hi=(i==PC_CPU_TEMP || i==PC_GPU_TEMP)?1500u:1000u;
        if(x!=UINT16_MAX && x>hi)return false;
        d->gauge[i]=x;
    }
    for(unsigned i=0;i<PC_COUNTERS;i++)d->value[i]=pc_u32(q+20+i*4);
    uint32_t used=d->value[PC_USED],total=d->value[PC_TOTAL];
    return d->gauge[PC_CPU]!=UINT16_MAX && d->gauge[PC_RAM]!=UINT16_MAX &&
        total && used<=total && total<=1024u*1024u*64u;
}
