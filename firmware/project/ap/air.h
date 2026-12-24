#pragma once
#include "terminal.h"
/* BSEC_W_SC_CALL_TIMING_VIOLATION, verified against the linked library. */
enum { AIR_TIMING_WARNING=100 };
typedef struct {
    uint16_t temperature, duration;
    uint8_t os_t, os_h, os_p;
    bool heater;
} air_plan_t;
typedef struct {
    uint32_t time, tvoc_ppb, eco2_ppm, generation, static10;
    uint16_t iaq10, hum_centi;
    int16_t temp_centi, gas_log; /* BSEC compensated gas scaled by 1000 */
    uint8_t accuracy, tvoc_accuracy, eco2_accuracy, static_accuracy;
    bool has_static, eco2;
    bool enabled, valid, stabilized, run_in, restored, tvoc, temp_ok, hum_ok, comp_ok;
    int error, control;
    unsigned save_errors;
} air_result_t;
bool air_init(void);
bool air_plan(uint32_t now,air_plan_t *p);
bool air_process(reading_t sample);
/* Incomplete LP frame: omit resistance and profile part together. */
bool air_process_climate(reading_t sample);
void air_defer_checkpoint(uint32_t now);
void air_heat(int16_t value);
air_result_t air_result(void);
uint32_t air_next(void);
bool sensors_lp_begin(const air_plan_t *p,uint32_t *ms);
reading_t sensors_lp_finish(void);
bool baseline_load(unsigned slot,void *data,unsigned size);
bool baseline_save(unsigned slot,const void *data,unsigned size);
unsigned sensors_adc(void);
unsigned sensors_range(void);
unsigned sensors_flags(void);
unsigned sensors_index(void);
uint32_t sensors_identity(void);
