#pragma once
#include "terminal.h"
bool controls_start(void);
typedef enum { KEY_NONE, KEY_PREV, KEY_NEXT, KEY_OK, KEY_BACK, KEY_HOME, KEY_AUTO, KEY_SOUND, KEY_HOP } button_t;
button_t controls_read(void);
void controls_flush(void);
void controls_profile(bool reverse,unsigned hold_ms);
bool controls_pending(void);
void controls_notify(void);
void controls_play(bool active);
void wait_for_event(uint32_t timeout);
/* Foreground diagnostics. A sleep vote permits the SoC to idle, it cannot
 * tell us whether a radio or the second core kept the whole SoC awake. */
typedef struct {
    uint32_t votes, refused, rtc_events, last_ms, longest_ms;
    uint64_t voted_ms;
    uint32_t key_irqs, key_actions, key_fallback, supply_irqs, battery_actions;
} energy_stats_t;
energy_stats_t energy_stats(void);
