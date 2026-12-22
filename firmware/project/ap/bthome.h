#pragma once
#include "monitor.h"
#include <string.h>

/* https://bthome.io/format/ — service data UUID FCD2, little endian,
 * version 2, regular updates. Every field is optional. Never encode
 * estimated eCO2 as a CO2 sensor, or ppb as BTHome's mass-based TVOC. */
static inline unsigned ink_bthome(uint8_t out[31],const env_report_t *a,
                                   uint32_t now,uint16_t mv,uint8_t sequence)
{
    if(!a || !a->serial || a->recovering || a->adjusting || !a->env.valid ||
       a->climate!=CLIMATE_OK || now-a->published>15000u)return 0;
    const reading_t *e=&a->env;
    if(e->temp_centi< -4000 || e->temp_centi>8500 || e->rh_centi>10000 ||
       e->pressure_pa<30000 || e->pressure_pa>110000)return 0;
    const uint8_t ad[]={2,1,6, 4,8,'I','n','k', 0,0x16,0xd2,0xfc,0x40,
        0,sequence,2,(uint8_t)e->temp_centi,(uint8_t)((uint16_t)e->temp_centi>>8),
        3,(uint8_t)e->rh_centi,(uint8_t)(e->rh_centi>>8),
        4,(uint8_t)e->pressure_pa,(uint8_t)(e->pressure_pa>>8),(uint8_t)(e->pressure_pa>>16)};
    memcpy(out,ad,sizeof ad);
    unsigned n=sizeof ad;
    if(mv>=2500 && mv<=4500){
        out[n++]=12;out[n++]=(uint8_t)mv;out[n++]=(uint8_t)(mv>>8);
    }
    out[8]=(uint8_t)(n-9);
    return n;
}
