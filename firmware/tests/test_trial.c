#define main mock_base_main
#include "test_model_slot.c"
#undef main
#include "trial_data.h"
#include "ink_update.h"
static int transfer(unsigned op,unsigned pos,uint32_t session)
{
    uint32_t id=lab_u32(real_model+sizeof(real_model)-4);
    memset(f,0,sizeof f);f[0]='A';f[1]=op;f[2]='M';f[3]='3';
    memcpy(f+4,&session,4);f[8]=sizeof(real_model)&255;f[9]=sizeof(real_model)>>8;
    f[10]=pos&255;f[11]=pos>>8;memcpy(f+12,&id,4);
    if(op==10)memcpy(f+16,real_model+pos,sizeof(real_model)-pos<176?sizeof(real_model)-pos:176);
    air_usb_reply(f,true);return f[1];
}
static void send_model(uint32_t nonce)
{
    assert(!transfer(9,0,nonce));
    for(unsigned p=0;p<sizeof(real_model);p+=176){assert(!transfer(10,p,nonce));foreground(true,true);}
    assert(!transfer(11,sizeof(real_model),nonce));foreground(true,true);
}
int main(void)
{
    seed();foreground(true,true);assert(transfer(14,0,8)==3);
    fail=3;send_model(8);assert(transfer(12,2141,8)==6);
    assert(!request(8,0,0)&&((unsigned)f[16]<<16|(unsigned)f[17]<<8|f[18])==UP_VERSION&&f[40]==6&&f[41]==255&&f[42]==6&&f[26]==0);
    assert(f[76]==255 && !f[77] && f[78]==3 && f[79]==1 && lab_u32(f+80)==540);
    assert(old_exists());untouched();foreground(true,true);
    assert(transfer(14,0,7)==3);assert(!transfer(14,0,8));
    assert(air_usb_poll(true,&hp));air_usb_setup(&hp);
    assert(hp.usb_trial && !hp.reference && !hp.capture_goal);
    assert(air_usb_trial_data() && !memcmp(air_usb_trial_data(),real_model,2141));
    hp.state=AI_OK;hp.id=TRIAL_ID;hp.count=2;hp.score[0]=800;
    assert(!air_usb_poll(true,&hp));assert(!request(8,0,0) && !f[26] && f[43]==1);
    assert(lab_u32(f+44)==hp.id && lab_u32(f+48)==800 && f[74]==3);
    hp=(inference_t){.state=AI_WAIT};foreground(true,true);
    hp=(inference_t){.state=AI_OK,.id=TRIAL_ID,.count=2,.embedded=true,.fallback=4};
    foreground(true,true);
    assert(!request(8,0,0) && !f[26] && !f[43] && f[74]==2 && f[75]==4 && f[42]==6);
    fail=0;memset(&hp,0,sizeof hp);foreground(true,true);send_model(9);
    assert(!request(8,0,0)&&f[40]==16&&f[26]==1&&lab_u32(f+28)==TRIAL_ID);
    assert(!memcmp(card[find(TARGET)].b,real_model,2141)&&card[find(BACKUP)].b[0]==21);
    assert(transfer(14,0,9)==3);untouched();
    puts("PASS 2141-byte USB staging, failure, RAM retry and TF readback");
    return 0;
}
