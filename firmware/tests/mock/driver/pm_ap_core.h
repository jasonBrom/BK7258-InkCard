#pragma once
#include <modules/pm.h>
typedef struct { unsigned period_tick,period_cnt; int (*callback)(pm_sleep_mode_e,pm_wakeup_source_e,void*); } pm_ap_rtc_info_t;
int bk_pm_ap_rtc_regsiter_wakeup(pm_sleep_mode_e,pm_ap_rtc_info_t*);
int bk_pm_ap_rtc_unregsiter_wakeup(pm_sleep_mode_e);
