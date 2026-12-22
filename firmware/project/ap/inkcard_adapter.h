/* InkCard 3.0.18. Same LP input as the original watch. Only the raw
 * resistance impulse flag links the two detection states. */
#ifndef INK_ODOR_ADAPTER_H
#define INK_ODOR_ADAPTER_H
#include "air.h"
#include "odor_trend.h"
typedef struct { od_ctx fast; ot_ctx slow; } ink_odor_t;
typedef struct { od_out fast, slow; } ink_trace_t;
static inline int ink_odor_qualified(const air_plan_t *plan,
                                     const reading_t *r, const air_result_t *q,
                                     int attempted, int recovering, unsigned adc,
                                     unsigned flags) {
    return attempted && !recovering && r->valid && r->gas==GAS_VALID && plan->heater &&
      r->gas_ohm>0 && r->gas_ohm<=110000000u && adc>0 && adc<1023 &&
      (flags&176u)==176u && plan->temperature==320 && plan->duration==100 &&
      q->valid && q->stabilized && q->run_in && q->comp_ok && q->temp_ok &&
      q->hum_ok && q->accuracy>0 && q->accuracy<=3 && q->error>=0 && q->control>=0;
}
static inline od_out ink_odor_observe(od_ctx *s, uint32_t started, const air_plan_t *plan,
                                     const reading_t *r, const air_result_t *q,
                                     int attempted, int recovering, unsigned adc,
                                     unsigned flags, int floor_x1000) {
    int ok=ink_odor_qualified(plan,r,q,attempted,recovering,adc,flags);
    return od_step_raw(s,started,q->gas_log,q->temp_centi,q->hum_centi,ok,floor_x1000,r->gas_ohm);
}
static inline ink_trace_t ink_odor_both(ink_odor_t *s, uint32_t started, const air_plan_t *plan,
                                      const reading_t *r, const air_result_t *q,
                                      int attempted, int recovering, unsigned adc,
                                      unsigned flags, int floor_x1000) {
    int ok=ink_odor_qualified(plan,r,q,attempted,recovering,adc,flags);
    ink_trace_t result;
    result.fast=od_step_raw(&s->fast,started,q->gas_log,q->temp_centi,q->hum_centi,ok,floor_x1000,r->gas_ohm);
    result.slow=ot_step_checked(&s->slow,started,q->gas_log,q->temp_centi,q->hum_centi,ok,s->fast.impulse,r->gas_ohm);
    return result;
}
#endif
