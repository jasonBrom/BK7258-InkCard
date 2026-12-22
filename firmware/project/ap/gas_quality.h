#pragma once
#include "terminal.h"

/* Empirical policy for this board. Keep the original sensor calibration. */
enum {
    GAS_AIR_LIMIT = 64, GAS_AIR_TIMEOUT_MS = 18000, GAS_GAP_MS = 110,
    GAS_COOLDOWN_MS = 30000, GAS_NOSE_MAX_ROUNDS = 32, GAS_SPREAD_PERCENT = 5
};

static inline bool gas_adc_inside(unsigned raw)
{
    return raw > 0 && raw < 1023;
}

static inline bool gas_consistent(uint32_t a, uint32_t b, uint32_t c, uint32_t *mid)
{
    uint32_t lo = a < b ? a : b, hi = a > b ? a : b;
    *mid = c < lo ? lo : c > hi ? hi : c;
    if (c < lo) lo=c;
    if (c > hi) hi=c;
    return lo && (uint64_t)(hi-lo)*100 < (uint64_t)*mid*GAS_SPREAD_PERCENT;
}

typedef struct {
    reading_t result;
    uint32_t gas[3];
    unsigned tries, run, misses, edges;
} gas_batch_t;

/* One environment reading per observation. Retries only refine gas resistance. */
static inline bool gas_collect(gas_batch_t *b, reading_t r)
{
    b->tries++;
    if (r.valid && !b->result.valid) {
        b->result=r;
        b->result.gas_ohm=0;
        b->result.gas=GAS_HEATING;
    }
    if (r.valid) b->misses=0;
    else ++b->misses;
    if (r.gas==GAS_EDGE) ++b->edges;
    if (r.valid && r.gas==GAS_VALID && r.gas_ohm && r.gas_ohm<=110000000u) {
        b->gas[b->run++ % 3]=r.gas_ohm;
        uint32_t mid;
        if (b->run>=3 && gas_consistent(b->gas[0],b->gas[1],b->gas[2],&mid)) {
            b->result.gas_ohm=mid;
            b->result.gas=GAS_VALID;
            return true;
        }
    } else {
        b->run=0;
    }
    if (b->tries>=GAS_AIR_LIMIT || b->misses>=3) {
        b->result.gas=b->result.valid ? GAS_INVALID : GAS_NO_SAMPLE;
        b->result.gas_ohm=0;
        return true;
    }
    return false;
}
