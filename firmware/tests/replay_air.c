/* Forward only the raw environmental input and device time into BSEC.
 * The recorded outputs are read solely for cross-platform comparison. */
#include "monitor.h"
#include <stdio.h>
#include <string.h>

static uint8_t slots[2][512];
static unsigned len[2], writes;
bool baseline_save(unsigned slot,const void *p,unsigned n){
    if(slot>=2 || n>sizeof slots[0])return false;
    memcpy(slots[slot],p,n);len[slot]=n;writes++;return true;
}
bool baseline_load(unsigned slot,void *p,unsigned n){
    if(slot>=2 || n!=len[slot])return false;
    memcpy(p,slots[slot],n);return true;
}
uint32_t sensors_identity(void){return 1;}
static uint32_t maxDiff[7], diffs[7];
static unsigned exact, rows, planError, fieldError, stateError, gateError, bad, iaq, tvoc, events;
static odor_watch_t watch;
static int check(unsigned k,int x,int y){
    unsigned d=(unsigned)(x>y?x-y:y-x);
    if(d>maxDiff[k])maxDiff[k]=d;
    diffs[k]+=d!=0;
    return d!=0;
}
static int run(const int32_t *v){
    air_plan_t p={0};
    const uint32_t now=(uint32_t)v[1];
    const reading_t r={
      .valid=v[8]>=30000 && v[8]<=110000, .temp_centi=v[6],.rh_centi=(uint32_t)v[7],
      .pressure_pa=(uint32_t)v[8],.gas=(gas_state_t)v[13],.gas_ohm=(uint32_t)v[9]};
    bool scheduled=air_plan(now,&p);
    bool plan=!scheduled||p.temperature!=v[4]||p.duration!=v[5];
    planError+=plan;
    if(scheduled)air_process(r);
    air_result_t q=air_result();
    odor_view_t o=odor_feed(&watch,&q);
    bool flag=q.accuracy!=v[17]||q.tvoc_accuracy!=v[21]||q.run_in!=v[19]||q.stabilized!=v[18]||
        q.tvoc!=v[22]||q.comp_ok!=v[24]||q.valid!=v[25]||q.control!=v[35]||q.error!=v[36]||
        (int)q.generation!=v[32]||q.restored!=v[33]||(int)q.save_errors!=v[34];
    bool gate=iaq_ready(&q)!=(v[25]&&v[17]&&v[18]&&v[19]&&v[36]>=0) ||
        tvoc_ready(&q)!=(v[25]&&v[17]&&v[18]&&v[19]&&v[36]>=0&&v[22]&&v[21]);
    bool change=o.state!=v[26]||o.limit!=v[28]||(int)o.events!=v[30]||(int)o.duration_s!=v[31];
    fieldError+=flag;gateError+=gate;stateError+=change;
    int diff=0;
    diff+=check(0,q.temp_centi,v[14]);diff+=check(1,q.hum_centi,v[15]);diff+=check(2,q.iaq10,v[16]);
    diff+=check(3,(int)q.tvoc_ppb,v[20]);diff+=check(4,q.gas_log,v[23]);diff+=check(5,o.delta,v[27]);
    diff+=check(6,o.reference,v[29]);
    exact+=!(diff||plan||change||flag||gate);
    if((plan||change||flag||gate)&&bad++<5)
        printf("mismatch serial=%d plan=%u metadata=%u gate=%u odor=%u\n",(int)v[0],
            (unsigned)plan,(unsigned)flag,(unsigned)gate,(unsigned)change);
    rows++;iaq+=iaq_ready(&q);tvoc+=tvoc_ready(&q);events=o.events;
    return 0;
}
int main(void){
    setbuf(stdout,NULL);
    FILE *f=fopen("lp.bin","rb");
    if(!f || !air_init()){puts("open or init error");return 2;}
    static int32_t batch[16][37];
    size_t n;
    while((n=fread(batch,sizeof batch[0],16,f))!=0){
        for(size_t i=0;i<n;i++)run(batch[i]);
    }
    if(ferror(f)||!feof(f)||!rows){puts("invalid stream");return 3;}
    fclose(f);
    printf("rows=%u exact=%u public_iaq=%u public_tvoc=%u events=%u writes=%u\n",rows,exact,iaq,tvoc,events,writes);
    printf("errors plan=%u metadata=%u gates=%u event_state=%u\n",planError,fieldError,gateError,stateError);
    printf("arithmetic differences [temp x100, RH x100, IAQ x10, TVOC ppb, gas x1000, delta, reference]\n");
    bool tolerance=true;
    for(unsigned k=0;k<7;k++){
        printf("%s%u/%u",k?" ":"count/max ",(unsigned)diffs[k],(unsigned)maxDiff[k]);
        if(maxDiff[k]>1)tolerance=false;
    }
    puts("");
    if(!tolerance || planError || fieldError || gateError || stateError)return 1;
    puts("PASS raw sensor replay with identical gates and heater controls");
    return 0;
}
