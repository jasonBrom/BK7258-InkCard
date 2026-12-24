#pragma once
#include "air.h"
#include "climate.h"
#include "reference_window.h"
#include "odor_watch.h"
#include "odor_panel.h"

typedef struct {
    air_result_t q;
    reading_t env;
    odor_view_t odor;
    uint32_t serial, published;
    bool recovering, filtered, resumed_reference;
    uint8_t climate;
    bool adjusting, post_scan, thermal_tail, mature_return;
    int16_t raw_temp_centi;
    uint16_t index10;
    uint32_t ppb;
    od_panel_t study;
} env_report_t;

static inline unsigned display_iaq(const env_report_t *e)
{return e->filtered?e->index10:e->q.iaq10;}
static inline uint32_t display_tvoc(const env_report_t *e)
{return e->filtered?e->ppb:e->q.tvoc_ppb;}
/* 3.3.0.1 release notes, laboratory qualification only. Do not clip. */
static inline bool tvoc_outside(uint32_t ppb){return ppb<50u || ppb>1200u;}
static inline bool climate_without_gas(const env_report_t *e)
{
    return e->recovering && e->climate==CLIMATE_OK && e->env.valid &&
        e->env.gas==GAS_COOLING && e->env.gas_ohm==0 && !e->q.valid;
}

static inline bool iaq_ready(const air_result_t *q)
{
    return q->valid && q->accuracy>0 && q->accuracy<=3 && q->stabilized &&
        q->run_in && q->error>=0;
}
static inline bool static_iaq_ready(const air_result_t *q)
{
    return iaq_ready(q) && q->has_static && q->static_accuracy>0 && q->static_accuracy<=3;
}
static inline bool tvoc_ready(const air_result_t *q)
{
    return iaq_ready(q) && q->tvoc && q->tvoc_accuracy>0 && q->tvoc_accuracy<=3;
}

static inline bool eco2_ready(const air_result_t *q)
{
    return iaq_ready(q) && q->eco2 && q->eco2_accuracy>0 && q->eco2_accuracy<=3 &&
        q->eco2_ppm>0 && q->eco2_ppm<=1000000u;
}

bool monitor_start(void);
bool monitor_enabled(void);
void monitor_reference(reference_t *out);
bool monitor_trims(air_trim_t *out);
bool monitor_save_trims(const air_trim_t *s);
bool monitor_get(env_report_t *out);
void monitor_pause(void);
bool monitor_paper(bool enter);
void monitor_resume(void);
void monitor_resume_reference(void);
/* Boot counters for normal LP scheduling. Intentional pauses and the
 * first conversion after a pause are excluded. No sensor history here. */
typedef struct {
    uint32_t samples, warnings, max_late_ms;
    uint32_t battery_samples, battery_warnings, battery_max_late_ms;
} monitor_timing_t;
monitor_timing_t monitor_timing(void);
