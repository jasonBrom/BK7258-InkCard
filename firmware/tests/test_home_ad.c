/* Production packet encoder and the Home Assistant integration use these
 * same three advertising vectors. No real identifiers or air log data. */
#include "ink_beacon.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    env_report_t a={.serial=12,.climate=CLIMATE_OK,.published=UINT32_MAX-8100u,
        .env={true,GAS_VALID,-125,4950,101325,93210},
        .q={.valid=true,.accuracy=3,.stabilized=true,.run_in=true,.iaq10=827,
            .eco2=true,.eco2_accuracy=2,.eco2_ppm=983,
            .tvoc=true,.tvoc_accuracy=3,.tvoc_ppb=327},
        .filtered=true,.index10=824,.ppb=322};
    ink_beacon_config_t cfg={.mode=BEACON_INKCARD,.power=3,.mv=3900};
    uint8_t buf[33],*p=buf+1;
    for(unsigned i=0;i<3;i++){
        memset(buf,0x5a,sizeof buf);
        assert(ink_home_ad(p,&a,0,&cfg,i,(uint8_t)(254+i))==31);
        assert(p[0]==2 && p[1]==1 && p[2]==6 && p[3]==27 && p[4]==0x21);
        assert(buf[0]==0x5a && buf[32]==0x5a && p[21]==0x10+i && p[22]==(uint8_t)(254+i));
        if(i==1){
            assert(p[23]==0x38 && p[24]==0xc3 && p[25]==0x42 && p[26]==1);
            assert(p[28]==0xd7 && p[29]==3);
        }
        if(i==2)assert(!p[25] && !p[26] && !p[27]);
        for(unsigned j=0;j<31;j++)printf("%02x",p[j]);
        puts("");
    }
    assert(!ink_home_ad(p,&a,6900,&cfg,1,0));
    assert(!ink_home_ad(p,&a,0,&cfg,3,0));
    cfg.mode=BEACON_BASIC;
    assert(!ink_home_ad(p,&a,0,&cfg,0,0));cfg.mode=BEACON_INKCARD;
    a.adjusting=true;assert(!ink_home_ad(p,&a,0,&cfg,0,0));a.adjusting=false;
    a.env.rh_centi=10001;assert(!ink_home_ad(p,&a,0,&cfg,0,0));a.env.rh_centi=5000;
    a.q.accuracy=0;
    assert(ink_home_ad(p,&a,0,&cfg,1,0)==31);
    for(int i=23;i<31;i++)assert(p[i]==255);
    a.q.accuracy=1;a.q.tvoc_accuracy=0;
    assert(ink_home_ad(p,&a,0,&cfg,1,0)==31);
    assert(p[24]==0x43 && p[25]==255 && p[26]==255 && p[27]==255 && p[28]==0xd7);
    a.recovering=true;assert(!ink_home_ad(p,&a,0,&cfg,2,1));
    a.q.valid=false;a.env.gas=GAS_COOLING;a.env.gas_ohm=0;
    assert(ink_home_ad(p,&a,0,&cfg,0,1)==31 && p[30]==7);
    assert(ink_home_ad(p,&a,0,&cfg,1,1)==31);
    for(int i=23;i<31;i++)assert(p[i]==255);
    cfg.mv=0;
    assert(ink_home_ad(p,&a,0,&cfg,2,1)==31 && p[23]==255 && p[24]==255 && p[28]==255);
    puts("PASS Home Assistant BLE, filtered units, rollover, consent, interrupted gas, expired and invalid inputs");
    return 0;
}
