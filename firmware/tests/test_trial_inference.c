#define main normal_inference_tests
#include "test_inference.c"
#undef main
#include "trial_data.h"
static void custom_run(inference_t *r,bool card,uint32_t prior,unsigned why)
{
    clock_ms=0xfffff783u;
    assert(inference_custom(r,clock_ms,card,prior));
    assert(!inference_disk_id());
    for(int i=0;i<3200 && inference_active();i++)clock_ms+=inference_step(r,clock_ms);
    assert(!inference_active() && (r->state==AI_OK || r->state==AI_NO_RESULT));
    assert(!r->usb_trial && !r->local && !r->reference && r->count==2);
    assert(r->embedded==(why!=0) && r->fallback==why);
    assert(r->id==inference_builtin_id() && !strcmp(r->name[0],(const char*)real_model+8) &&
           !strcmp(r->name[1],(const char*)real_model+40));
}
int main(void)
{
    inference_t r,t;
    size=sizeof file;memcpy(file,real_model,size);
    uint32_t id=0;assert(inference_probe(file,size,&id) && id==TRIAL_ID);
    run(&t);
    assert(!t.usb_trial&&!t.local&&!t.reference&&t.id==id && (t.state==AI_OK||t.state==AI_NO_RESULT));
    assert(inference_builtin_id()==id && inference_disk_id()==id);
    custom_run(&r,true,0,0);
    custom_run(&r,false,0,1);assert(!memcmp(r.score,t.score,sizeof t.score));
    size=-1;assert(!inference_disk_id());custom_run(&r,true,0,2);
    make_file(2);
    uint32_t other=inference_disk_id();assert(other && other!=id);
    custom_run(&r,true,other,4);
    memset(file+AI_OFFSET,0,AI_LIMIT);seal();
    assert(!inference_custom(&r,clock_ms,true,0) && r.state==AI_CONFIG && !r.embedded);
    memcpy(file,real_model,size);
    mode=1;assert(!inference_custom(&r,clock_ms,true,0) && r.state==AI_SENSOR && !r.embedded);
    mode=0;
    file[149]^=1;
    assert(!inference_custom(&r,clock_ms,true,0) && r.state==AI_FORMAT && !r.embedded);
    assert(!grouped && r.tf_attempts==2);
    memcpy(file,real_model,size);read_failures=1;int before=mounts,k=opens;
    custom_run(&r,true,0,0);assert(mounts==before+2 && r.tf_attempts==2 && opens==k+1);
    read_failures=2;k=opens;
    assert(!inference_custom(&r,clock_ms,true,0) && r.tf_attempts==2 && !r.embedded && opens==k && !grouped);
    file[149]^=1;
    puts("PASS TF priority, embedded fixture for absence, retry transient, reject corrupt or persistent failure without heater");
    assert(!inference_trial(&r,clock_ms,file,size));
    assert(!inference_trial(&r,clock_ms,NULL,size));
    assert(!inference_trial(&r,clock_ms,real_model,size-1));
    clock_ms=0xfffff783u;
    assert(inference_trial(&r,clock_ms,real_model,size));
    for(int i=0;i<3200 && inference_active();i++)clock_ms+=inference_step(&r,clock_ms);
    assert(!inference_active()&&r.usb_trial&&r.id==id&&r.state==t.state&&r.complete==t.complete);
    assert(!memcmp(r.score,t.score,sizeof t.score));
    puts("PASS identical ICM3 scores via RAM and TF");
    return 0;
}
