#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Single BME690, parallel mode, HP-354, 140 ms time base, continuous 1/0.
 * Air monitoring and the four-point local classifier never supply these rows. */
enum { HP_IDLE, HP_ACTIVE, HP_STOPPED, HP_SENSOR_ERROR, HP_LOW_POWER, HP_LINK_LOST, HP_LIMIT };
enum { HP_POINTS=10, HP_BLOCK=20, HP_LINE=140, HP_BASE=140 };
/* Exactly one cause for each rejected sweep. A gap with no observed step
 * zero is treated separately when splitting the accepted runs on the host. */
enum { HP_MISSING, HP_UNSTABLE, HP_ADC_EDGE, HP_PHYSICS, HP_TIMING, HP_REASONS };
extern uint16_t hp_temperature[HP_POINTS],hp_multiplier[HP_POINTS];
typedef struct {
    uint32_t ms,pa,ohms;
    int16_t temp;
    uint16_t rh;
    uint8_t step,meas;
    bool valid;
    uint16_t adc;
    uint8_t flags, range;
} hp_sample_t;
typedef struct {
    uint8_t status,tag;
    bool saved;
    uint16_t completed;
    uint32_t sensor,session,board,crc;
    uint8_t rows[HP_POINTS][HP_BLOCK];
} hp_wire_t;
typedef struct {
    hp_wire_t feed;
    uint32_t last_ms;
    uint16_t cycle,accepted,dropped,reasons[HP_REASONS];
    uint8_t filled,meas,current_tag;
    hp_sample_t p[HP_POINTS];
} hp_run_t;

/* BSEC consumes physical gas endpoints on its requested schedule. The UI
 * and training path apply a second, stricter stability gate in hp_accept. */
static inline bool hp_gas_endpoint(hp_sample_t p){
    return p.step<HP_POINTS && (p.flags&0xa0u)==0xa0u && p.adc>0 && p.adc<1023 &&
        p.temp>=-4000 && p.temp<=8500 && p.rh<=10000 && p.pa>=30000 && p.pa<=110000 &&
        p.ohms && p.ohms<=110000000;
}

/* The previous endpoint may be step 9 of another sweep. Both the counter
 * and time stamp wrap. A missing boundary cannot be a consecutive vote. */
static inline bool hp_adjacent(const hp_run_t *r,hp_sample_t p){
    if(p.step>=HP_POINTS)return false;
    uint32_t dt=p.ms-r->last_ms;
    unsigned expected=HP_BASE*hp_multiplier[p.step];
    unsigned tolerance=115u+expected/8u;
    return p.meas==(uint8_t)(r->meas+hp_multiplier[p.step]) &&
           dt>=expected-tolerance && dt<=expected+tolerance;
}

bool hp_start(hp_run_t *r,uint32_t board,uint32_t sensor,uint32_t session,uint8_t tag);
bool hp_accept(hp_run_t *r,hp_sample_t p);
bool hp_read(const hp_wire_t *r,unsigned part,uint8_t data[20]);
int hp_csv(const hp_run_t *r,unsigned i,char line[HP_LINE]);
bool hp_sensor_open(uint32_t *sensor,uint32_t *session);
int hp_sensor_read(hp_sample_t points[3]);
void hp_sensor_stop(void);
