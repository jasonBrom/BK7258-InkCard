#pragma once
#include <stdbool.h>
#include <stdint.h>

/* The installed 30-minute HP-354 configuration was tested for this
 * start-up policy. Do not change the timing of unknown configurations,
 * the embedded backup, the local classifier, capture or sulfur reference. */
#define ODOR_SESSION_MODEL UINT32_C(0x3542FB99)
#define ODOR_SESSION_MS 138000u
#define ODOR_CONDITION_CYCLES 6u
static inline bool odor_session(uint32_t id,bool reference,bool local){
    return id==ODOR_SESSION_MODEL && !reference && !local;
}
/* Compare the same heater endpoints across two adjacent sweeps. The
 * ratio bound is symmetric, invariant to scale and independent of label. */
static inline bool odor_pair_stable(const uint32_t previous[10],const uint32_t current[10]){
    for(unsigned i=0;i<10;i++){
        uint32_t a=previous[i],b=current[i];
        if(!a || !b || (uint64_t)a*10u>(uint64_t)b*11u ||
           (uint64_t)b*10u>(uint64_t)a*11u)return false;
    }
    return true;
}
/* 0 = eligible to score, 1 = still conditioning, 2 = restart the pair. */
static inline unsigned odor_gate(unsigned physical,unsigned complete,unsigned elapsed,
                                  bool pending,const uint32_t previous[10],const uint32_t current[10]){
    if(physical<=ODOR_CONDITION_CYCLES || complete<4 || elapsed<65000u)return 1;
    return pending && !odor_pair_stable(previous,current)?2u:0u;
}
