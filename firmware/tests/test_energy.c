/* Real scheduling policy and independent two-slot flash records. */
#include "ui.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
static uint8_t bytes[2][16];
static bool cut,fail;
static unsigned writes;
static unsigned slot(const char *key)
{
    if(!strcmp(key,"ink.pwr0"))return 0;
    assert(!strcmp(key,"ink.pwr1"));return 1;
}
static int bk_get_env_enhance(const char *k,void *dst,int n)
{
    assert(n==16);memcpy(dst,bytes[slot(k)],16);return 16;
}
enum{EF_NO_ERR=0};
static int bk_set_env_enhance(const char *k,const void *src,int n)
{
    assert(n==16);writes++;
    if(fail)return -1;
    memcpy(bytes[slot(k)],src,cut?12:16);return EF_NO_ERR;
}
#include "energy_store.inc"

static void save(model_t *m,unsigned mode)
{
    m->energy_change=true;m->energy_target=(uint8_t)mode;
    assert(energy_tick(m) && !m->energy_change && !energy_tick(m));
}
static void recordings(void)
{
    model_t m={.mv=3300};
    energy_load(&m);
    assert(m.energy==ENERGY_ECO && !writes);
    save(&m,ENERGY_ECO);save(&m,ENERGY_READER);
    assert(!writes && m.energy==ENERGY_ECO);
    m.mv=3800;save(&m,ENERGY_READER);
    assert(m.energy==ENERGY_READER && writes==1);
    energy_load(&m);assert(m.energy==ENERGY_READER);
    save(&m,ENERGY_READER);assert(writes==1);
    fail=true;save(&m,ENERGY_ONLINE);
    assert(m.energy==ENERGY_READER && writes==2);
    fail=false;cut=true;save(&m,ENERGY_ONLINE);
    energy_load(&m);assert(m.energy==ENERGY_READER);
    cut=false;save(&m,ENERGY_ONLINE);energy_load(&m);
    assert(m.energy==ENERGY_ONLINE && energy_slot==1);
    for(unsigned i=0;i<128;i++){
        bytes[1][i/8]^=(uint8_t)(1u<<(i%8));
        energy_load(&m);assert(m.energy==ENERGY_READER && !energy_slot);
        bytes[1][i/8]^=(uint8_t)(1u<<(i%8));
    }
    m.status=1;m.mv=0;energy_load(&m);save(&m,ENERGY_ECO);
    energy_load(&m);assert(!m.energy && energy_slot==0);
}
int main(void)
{
    recordings();
    const uint32_t t=UINT32_MAX-16522u;
    energy_policy_t p={.used_at=t};
    assert(!energy_wifi(&p,t,ENERGY_ECO,false,false,false) && !p.quiet);
    assert(!energy_wifi(&p,t+59999u,ENERGY_ECO,false,false,false) && !p.quiet);
    assert(!energy_wifi(&p,t+60000u,ENERGY_ECO,false,false,false) && p.quiet);
    assert(energy_wifi(&p,t+61000u,ENERGY_ECO,false,true,true) && !p.quiet);
    assert(energy_wifi(&p,t+150999u,ENERGY_ECO,false,false,false) && p.quiet);
    assert(!energy_wifi(&p,t+151000u,ENERGY_ECO,false,false,false));
    assert(!energy_wifi(&p,t+61001u,ENERGY_ECO,false,false,false));
    assert(energy_wifi(&p,t,ENERGY_ONLINE,false,false,false) && !p.quiet);
    assert(energy_wifi(&p,t,ENERGY_READER,true,false,false) && !p.quiet);
    assert(!energy_paper(&p,t,ENERGY_READER,true));
    assert(energy_rest_wait(&p,t+19992u)==8u);
    assert(energy_paper(&p,t+20000u,ENERGY_READER,true));
    assert(energy_rest_wait(&p,t+20001u)==UINT32_MAX);
    assert(!energy_paper(&p,t+20002u,ENERGY_READER,false));
    for(unsigned mode=0;mode<ENERGY_COUNT;mode++){
        p=(energy_policy_t){.used_at=t};
        unsigned wifi=0,rest=0,held=0;
        for(unsigned ms=0;ms<86400000u;ms+=1000u){
            wifi+=energy_wifi(&p,t+ms,mode,false,false,false);
            rest+=energy_paper(&p,t+ms,mode,true);
            held+=p.quiet;
        }
        assert(wifi==(mode==ENERGY_ONLINE?86400u:0u));
        assert(rest==(mode==ENERGY_READER?86380u:0u));
        assert(held==(mode==ENERGY_ONLINE?0u:86340u));
        for(unsigned k=0;k<200;k++)assert(!energy_paper(&p,t+k*1000u,mode,false));
        printf("PASS simulated idle reading day mode=%u STA=%us rest=%us quiet=%us\n",mode,wifi,rest,held);
    }
    energy_demand_t d={0};
    energy_voltage(&d,t,false,3300);
    energy_voltage(&d,t+30000u,false,3800);assert(!d.reserve && !d.qualification);
    energy_voltage(&d,t+40000u,false,3540);
    energy_voltage(&d,t+40001u,false,3540);assert(!d.reserve);
    energy_voltage(&d,t+70000u,false,3500);
    assert(d.reserve && energy_rate(&d,t,true)==E_RATE_RESERVE);
    energy_voltage(&d,t+80000u,false,3590);assert(d.reserve);
    energy_voltage(&d,t+100000u,false,3790);assert(d.reserve);
    energy_voltage(&d,t+130000u,false,3830);assert(!d.reserve);
    d.reserve=true;energy_voltage(&d,t,true,3800);assert(!d.reserve && !d.qualification);
    p=(energy_policy_t){.reserve=true,.used_at=t};
    assert(energy_wifi(&p,t,ENERGY_ECO,false,true,false));
    assert(energy_wifi(&p,t+17999u,ENERGY_ECO,false,false,false));
    assert(!energy_wifi(&p,t+18000u,ENERGY_ECO,false,false,false));
    assert(energy_wifi(&p,t+19000u,ENERGY_ECO,false,true,false));
    energy_observe(&d,t,true,true,false);
    for(unsigned i=1;i<=5;i++)energy_observe(&d,t+i*60000u,true,true,false);
    assert(energy_rate(&d,t+300000u,true)==E_RATE_STILL);
    energy_observe(&d,t+301000u,true,true,true);
    assert(energy_rate(&d,t+301000u,true)==E_RATE_TRACK);
    d.reserve=true;
    assert(energy_rate(&d,t+301001u,true)==E_RATE_TRACK);
    assert(energy_rate(&d,t+301001u,false)==E_RATE_LIVE);
    energy_observe(&d,t+362000u,true,true,false);
    assert(energy_rate(&d,t+362000u,true)==E_RATE_RESERVE);
    puts("PASS current demand, reserve hysteresis, real input priority, timer wrap and recovery");
    puts("PASS low power, wrap, grace, mode changes, 128 flash bit errors and torn writes");
}
