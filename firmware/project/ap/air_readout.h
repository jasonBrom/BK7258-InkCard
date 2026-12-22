#pragma once
#include "elevation.h"

/* Home consumes the same pressure that is printed immediately above
 * the estimate. Do not start the gyro, request an extra conversion or
 * replace a missing reading with sea level. The six-axis view owns the
 * live filter. A stored local reference still works after leaving it. */
typedef struct {
    int32_t metres,decimetres;
    unsigned kind;
    bool ready,expired;
} air_height_t;
static inline air_height_t air_height(const elevation_t *z,reading_t e,bool climate_valid,uint32_t now)
{
    air_height_t h={0};
    if(!e.valid || e.pressure_pa<30000u || e.pressure_pa>110000u)return h;
    if(!climate_valid){e.temp_centi=INT16_MIN;e.rh_centi=0;}
    bool local=z->reference_type==HEIGHT_LOCAL && z->local_pa>=30000.f && z->local_pa<=110000.f &&
        z->local_height10>=-5000 && z->local_height10<=90000;
    bool qnh=z->reference_type==HEIGHT_QNH && z->reference>=80000.f && z->reference<=110000.f;
    h.expired=(local || qnh) && (z->reference_old || (uint32_t)(now-z->reference_at)>=10800000u);
    /* Age changes the label, not the saved pressure reference. */
    h.kind=(local || qnh)?z->reference_type:HEIGHT_STANDARD;
    int32_t n=h.kind==HEIGHT_STANDARD?height_absolute((float)e.pressure_pa,101325.f):height_estimate(z,e);
    if(n==INT32_MIN)return h;
    h.decimetres=n;
    h.metres=(n+(n<0?-5:5))/10;
    h.ready=true;
    return h;
}

#include "iaq_band.h"

/* Compare the same whole numbers that would select bands on the panel.
 * A sign expresses the current sample relative to the filtered value.
 * Held samples must not be labelled "current". */
static inline int air_grade_gap(bool live,unsigned filtered10,unsigned raw10)
{
    if(!live || filtered10>5000u || raw10>5000u)return 0;
    unsigned a=air_grade((raw10+5u)/10u),b=air_grade((filtered10+5u)/10u);
    return (a>b)-(a<b);
}
