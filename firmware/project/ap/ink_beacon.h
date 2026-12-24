#pragma once
#include "beacon_mode.h"
#include "monitor.h"
#include "air_readout.h"
#include <string.h>

/* Local, unencrypted, non-connectable broadcasts. A complete legacy
 * advertisement fits in 31 bytes, no scan response or name required.
 * The service UUID is ccf62254-4b46-4193-9159-9dfea61f0db2.
 * No Wi-Fi, books, personal identifiers, voice or model data here. */
typedef struct {
    uint8_t mode,power,kind;
    uint16_t mv;
    float qnh,local_pa,local_scale;
    int32_t local_height10;
    uint32_t reference_at;
    bool reference_old;
} ink_beacon_config_t;

static inline ink_beacon_config_t ink_beacon_settings(uint8_t mode,uint16_t mv,uint8_t power,
                                                       const elevation_t *z)
{
    return (ink_beacon_config_t){.mode=mode,.mv=mv,.power=power,
        .kind=z->reference_type,.qnh=z->reference,.local_pa=z->local_pa,
        .local_scale=z->local_scale,.local_height10=z->local_height10,
        .reference_at=z->reference_at,.reference_old=z->reference_old};
}

static inline void adv16(uint8_t *p,uint32_t v)
{
    p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);
}
static inline void adv24(uint8_t *p,uint32_t v)
{
    adv16(p,v);p[2]=(uint8_t)(v>>16);
}
static inline int32_t adv_height(const ink_beacon_config_t *cfg,reading_t e,uint32_t now)
{
    /* The same calculation as the home tile, without waking the IMU. */
    elevation_t z={.reference_type=cfg->kind,.reference=cfg->qnh,.local_pa=cfg->local_pa,
        .local_scale=cfg->local_scale,.local_height10=cfg->local_height10,
        .reference_at=cfg->reference_at,.reference_old=cfg->reference_old};
    air_height_t h=air_height(&z,e,true,now);
    return h.ready?h.decimetres:INT32_MIN;
}
static inline unsigned ink_home_ad(uint8_t out[31],const env_report_t *a,uint32_t now,
                                   const ink_beacon_config_t *cfg,unsigned page,uint8_t seq)
{
    if(!cfg || cfg->mode!=BEACON_INKCARD || page>2 || !a || !a->serial ||
       now-a->published>15000u || a->adjusting || a->climate!=CLIMATE_OK ||
       (a->recovering && !climate_without_gas(a)))return 0;
    const reading_t *e=&a->env;
    if(!e->valid || e->temp_centi< -4000 || e->temp_centi>8500 ||
       e->rh_centi>10000 || e->pressure_pa<30000 || e->pressure_pa>110000)return 0;
    static const uint8_t head[]={2,1,6,27,0x21,0xb2,0x0d,0x1f,0xa6,0xfe,0x9d,0x59,0x91,
        0x93,0x41,0x46,0x4b,0x54,0x22,0xf6,0xcc};
    memcpy(out,head,sizeof head);
    uint8_t *p=out+sizeof head;
    p[0]=(uint8_t)(0x10u+page);p[1]=seq;
    const bool gas=!a->recovering && e->gas==GAS_VALID && e->gas_ohm;
    if(!page){
        adv16(p+2,(uint16_t)e->temp_centi);
        adv16(p+4,e->rh_centi);
        adv24(p+6,e->pressure_pa);
        p[9]=(uint8_t)((cfg->power&1?cfg->power&3:0) | (!gas?4u:0u));
    }else if(page==1){
        /* Only expose a *live* BSEC result. All-ones means missing, not
         * zero. Preserve compensated equivalents and their original units. */
        const air_result_t *q=&a->q;
        bool ready=gas && iaq_ready(q) && display_iaq(a)<=5000u;
        adv16(p+2,ready?(display_iaq(a)|((unsigned)q->accuracy<<14)):0xffffu);
        uint32_t v=display_tvoc(a);
        adv24(p+4,ready && tvoc_ready(q) && v<0xffffffu?v:0xffffffu);
        adv24(p+7,ready && eco2_ready(q)?q->eco2_ppm:0xffffffu);
    }else{
        adv16(p+2,cfg->mv>=2500 && cfg->mv<=4500?cfg->mv:0xffffu);
        int32_t dm=adv_height(cfg,*e,now);
        adv24(p+4,dm>=-100000 && dm<=200000?(uint32_t)dm:0x800000u);
        /* 10 ohm units leave headroom for the high-resistance range. */
        unsigned ohm=e->gas_ohm;
        adv24(p+7,gas && ohm>=5u && ohm<167772145u?(ohm+5u)/10u:0xffffffu);
    }
    return 31;
}
