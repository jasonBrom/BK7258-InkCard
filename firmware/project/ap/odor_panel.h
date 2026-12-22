/* Screen snapshot only. Never persisted in the Bosch state or AIR2.CSV. */
#ifndef INK_ODOR_PANEL_H
#define INK_ODOR_PANEL_H
#include "odor_delta.h"
typedef struct {
    int16_t drop,limit;
    uint8_t state,learn;
} od_scale_t;
typedef struct {
    od_scale_t fast,slow;
    uint8_t shifted,present;
    uint32_t fast_events,slow_events;
} od_panel_t;
static inline od_scale_t od_scale(od_out y,unsigned n,unsigned total) {
    od_scale_t d={(int16_t)y.drop,(int16_t)y.limit,(uint8_t)y.state,
        (uint8_t)(n<total?n*100/total:100)};
    return d;
}
/* Use one short phrase per display state. Temperature/humidity conflict
 * takes precedence over a positive indication on the other time scale. */
enum { OP_NONE,OP_WAIT,OP_LEARN,OP_QUIET,OP_COOL,OP_CLIMATE,OP_FAST,OP_SLOW,OP_SHIFT,OP_WATCH };
static inline int od_notice(const od_panel_t *p) {
    if(!p->present)return OP_NONE;
    if(p->fast.state==OD_WAIT)return OP_WAIT;
    if(p->fast.state==OD_CLIMATE||p->slow.state==OD_CLIMATE)return OP_CLIMATE;
    if(p->fast.state==OD_EVENT)return OP_FAST;
    if(p->shifted)return OP_SHIFT;
    if(p->slow.state==OD_EVENT)return OP_SLOW;
    if(p->fast.state==OD_LEARN)return OP_LEARN;
    if(p->fast.state==OD_WATCH||p->slow.state==OD_WATCH)return OP_WATCH;
    return p->fast.state==OD_COOL?OP_COOL:OP_QUIET;
}
static inline const char *od_notice_label(const od_panel_t *p) {
    static const char *const text[]={"等待读数","等待气阻稳定","气阻背景学习中","近期气阻平稳",
        "回到背景","温湿度波动","气阻快速下降","气阻缓慢下降","背景持续偏移","气阻变化待确认"};
    return text[od_notice(p)];
}
static inline const char *od_scale_label(od_scale_t s) {
    static const char *const text[]={"等待","学习","平稳","观察","下降","温湿度","恢复","偏移"};
    return s.state<8?text[s.state]:text[0];
}
#endif
