/* Cross-language phone fixture, no radio calls or physical data. */
#include <assert.h>
#include <stdio.h>
#include "phone_air.h"
static uint16_t u16(const uint8_t *p){return (uint16_t)(p[0]+256u*p[1]);}
static uint32_t u32(const uint8_t *p){return u16(p)+((uint32_t)u16(p+2)<<16);}
static env_report_t good(uint32_t at)
{
    return (env_report_t){.env={true,GAS_VALID,-385,10000,101052,71560},
        .serial=1,.published=at,.filtered=true,.index10=816,.ppb=245,.climate=CLIMATE_OK,
        .q={.valid=true,.stabilized=true,.run_in=true,.accuracy=3,.iaq10=885,
            .has_static=true,.static_accuracy=1,.static10=12400,.tvoc=true,
            .tvoc_accuracy=2,.tvoc_ppb=312}};
}
static void format(uint8_t x[20],uint8_t y[20])
{
    for(int i=0;i<2;i++)for(int j=0;j<20;j++)printf("%02x",(unsigned)(i?y:x)[j]);
    puts("");
}
static void packet(phone_air_t *p,uint32_t at,bool output)
{
    uint8_t a[22]={33,1,3,5},b[22]={44};
    a[21]=77;b[21]=88;
    phone_status(p,true,at,a+1);
    assert(phone_detail(p,true,at,b+1)==20);
    assert(a[0]==33 && a[21]==77 && b[0]==44 && b[21]==88);
    assert(a[20]==b[2] && !!(a[4]&1)==!!(b[3]&PHONE_CLIMATE));
    if(output)format(a+1,b+1);
}
int main(int argc,char **argv)
{
    bool output=argc>1 && !strcmp(argv[1],"--wire");
    uint32_t start=UINT32_MAX-700;
    phone_air_t p={0};
    uint8_t a[20],b[20];
    memset(a,0xfe,20);memset(b,0xfe,20);
    assert(!phone_update(&p,NULL,false,0,0,11));
    env_report_t e=good(start);
    assert(phone_update(&p,&e,false,3931,3,start));
    assert(!phone_update(&p,&e,false,3931,3,start+149));
    packet(&p,start+333,output);
    phone_status(&p,false,start,a);
    assert(phone_detail(&p,false,start,b)==0);
    assert(a[0]==0xfe && a[1]==0xfe && a[2]==0xfe && a[18]==0xfe && a[19]==0);
    for(int i=4;i<18;i++)assert(a[i]==0);
    for(int i=0;i<20;i++)assert(b[i]==0);
    memset(a,0,20);a[0]=1;a[1]=3;a[2]=5;a[3]=4;a[18]=4;
    phone_status(&p,true,start+7500,a);
    assert(a[0]==1 && a[1]==3 && a[2]==5 && a[3]==7 && a[18]==4 && a[19]==1);
    assert((int16_t)u16(a+4)==-385 && u16(a+6)==10000 && u32(a+8)==101052 &&
           u32(a+12)==71560 && u16(a+16)==3931);
    assert(phone_detail(&p,true,start+7500,b)==20);
    assert(b[0]==1 && b[1]==1 && b[2]==15 && b[3]==27 && u16(b+4)==7500 &&
           u16(b+6)==816 && u32(b+8)==12400 && u32(b+12)==245 &&
           b[16]==3 && !b[17] && !b[18] && !b[19]);
    phone_status(&p,true,start+7501,a);
    assert(a[3]==4 && u16(a+16)==3931 && a[18]==4);
    for(int i=4;i<16;i++)assert(a[i]==0);
    phone_detail(&p,true,start+7501,b);
    assert(!b[2] && !b[3] && u16(b+4)==65535);
    for(int i=6;i<16;i++)assert(!b[i]);
    packet(&p,start+7501,output);
    assert(phone_update(&p,NULL,false,3931,3,start+7501));
    assert(!phone_update(&p,NULL,false,3931,3,start+7600));
    e=good(7100);e.recovering=true;
    assert(phone_update(&p,&e,false,3926,0,7120));
    assert(p.flags==PHONE_PAUSED && !p.sample.valid && !p.grades);
    packet(&p,7121,output);
    {
        phone_air_t live={0};
        env_report_t pair=good(7600);pair.recovering=true;
        pair.env.gas=GAS_COOLING;pair.env.gas_ohm=0;pair.q=(air_result_t){0};
        assert(phone_update(&live,&pair,false,3926,0,7670));
        assert(live.flags==(PHONE_CLIMATE|PHONE_SETTLING) && live.sample.valid && !live.grades &&
               !live.ppb && !live.index10 && !live.sample.gas_ohm);
    }
    e=good(10100);e.climate=CLIMATE_HELD;e.adjusting=true;e.post_scan=true;
    assert(phone_update(&p,&e,false,3900,0,10101));
    assert(p.flags==(PHONE_IAQ|PHONE_STATIC|PHONE_TVOC|PHONE_ADJUSTING|PHONE_SETTLING) && !p.sample.valid);
    packet(&p,10102,output);
    e=good(13100);e.q.accuracy=0;
    assert(phone_update(&p,&e,false,4000,1,13200));
    assert(p.flags==PHONE_CLIMATE && !p.index10 && !p.static10 && !p.ppb);
    packet(&p,13201,output);
    assert(phone_update(&p,&e,true,3999,1,13100));
    assert(p.flags==(PHONE_RAW|PHONE_CLIMATE) && !p.grades);
    packet(&p,13102,output);
    e=good(16100);e.filtered=false;e.q.static10=10000000;e.q.tvoc_ppb=10000000;
    e.env=(reading_t){true,GAS_VALID,8500,0,110000,110000000};
    assert(phone_update(&p,&e,false,4234,1,16100));
    assert(p.flags==15 && p.index10==885 && p.static10==10000000 && p.ppb==10000000);
    packet(&p,16102,output);
    uint8_t rev=p.revision;
    for(int i=0;i<1024;i++){
        e=good(300u+3000u*i);
        e.serial=2+i;
        switch(i%8){
        case 0:e.env.gas=GAS_EDGE;break;
        case 1:e.env.gas_ohm=0;break;
        case 2:e.q.stabilized=false;break;
        case 3:e.q.error=-1;break;
        case 4:e.q.run_in=false;break;
        case 5:e.q.static10=10000001;e.ppb=10000001;break;
        case 6:e.index10=5001;break;
        case 7:e.env.valid=false;break;
        }
        if(i%3==0)e.env.rh_centi=10001;
        if(i%3==1)e.env.temp_centi=8501;
        if(i%3==2)e.env.pressure_pa=29999;
        assert(phone_update(&p,&e,false,3822,1,e.published));
        assert(!(p.flags&(PHONE_STATIC|PHONE_TVOC|PHONE_CLIMATE)));
        assert(!!(p.flags&PHONE_IAQ)==(i%8==5));
        assert(p.revision==(uint8_t)(rev+i+1));
        packet(&p,e.published+10,false);
    }
    e=good(20100);
    e.env=(reading_t){true,GAS_VALID,2362,5100,101202,128400};
    e.index10=786;e.q.static10=882;e.ppb=174;
    assert(phone_update(&p,&e,false,3910,3,20600));
    packet(&p,20600,output);
    if(!output)puts("PASS BLE air 1024 updates, no preapproval details, unchanged legacy status, paired revisions, stale/held/paused, wrap, separate scales");
    return 0;
}
