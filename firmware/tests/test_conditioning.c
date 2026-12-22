/* Run actual Sel_IAQ 3.3.0.1 against the chosen package using a dummy
 * sensor. The fixture is provided at build time, not linked into the app. */
#define main legacy_tests
#include "test_inference.c"
#undef main
#include "trial_data.h"
int main(void){
    setbuf(stdout,NULL);
    assert(sizeof real_model==sizeof file);
    uint32_t id=0,prev[10],next[10];
    assert(inference_probe(real_model,sizeof file,&id) && id==ODOR_SESSION_MODEL);
    for(int i=0;i<10;i++){prev[i]=100000000;next[i]=110000000;}
    assert(odor_session(id,false,false) && !odor_session(id,true,false));
    assert(!odor_session(id,false,true) && !odor_session(id+1,false,false));
    assert(odor_gate(6,6,70000,true,prev,next)==1);
    assert(odor_gate(7,3,75000,true,prev,next)==1);
    assert(odor_gate(7,4,64999,false,prev,next)==1);
    assert(odor_gate(7,4,65000,true,prev,next)==0);
    assert(odor_gate(7,4,65000,true,next,prev)==0);
    prev[9]--;assert(odor_gate(8,6,80000,true,prev,next)==2);
    assert(odor_gate(8,6,80000,true,next,prev)==2);
    assert(odor_gate(8,6,80000,false,prev,next)==0);
    size=sizeof file;memcpy(file,real_model,sizeof file);
    inference_t r={0};
    for(mode=0;mode<=4;mode+=4){
        clock_ms=0xfffff783u;unsigned start=clock_ms;
        assert(inference_custom(&r,clock_ms,true,0) && !r.embedded && r.id==id);
        for(unsigned t=0;t<12000 && inference_active();t++){
            clock_ms+=inference_step(&r,clock_ms);
            if(r.complete<7)assert(!r.usable && !r.votes);
        }
        printf("diagnostic active=%u grouped=%d sec_ms=%u steps=%u\n",inference_active(),grouped,(unsigned)(clock_ms-start),step);
        assert(!inference_active() && !grouped);
        if(!mode)assert(r.complete>=8 && r.state==AI_OK && r.votes==2 && r.usable>=2);
        else assert(r.state==AI_INCOMPLETE && !r.complete && !r.votes && clock_ms-start>ODOR_SESSION_MS);
        printf("PASS 3542FB99 mode %d state %d cycles %u votes %u time %u ms\n",mode,r.state,r.complete,r.votes,(unsigned)(clock_ms-start));
    }
    return 0;
}
