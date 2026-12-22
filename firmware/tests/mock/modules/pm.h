#pragma once
typedef unsigned pm_sleep_mode_e;
typedef unsigned pm_wakeup_source_e;
enum { PM_MODE_LOW_VOLTAGE, PM_MODE_DEFAULT, PM_SLEEP_MODULE_NAME_APP };
int bk_pm_module_vote_sleep_ctrl(unsigned,unsigned,unsigned);
int bk_pm_ap_sleep_mode_set(pm_sleep_mode_e);
