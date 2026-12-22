#define main unused_main
#include "test_model_slot.c"
#undef main
static unsigned lab(unsigned op,unsigned goal,unsigned tag,int p501){
 memset(f,0,192);f[0]='L';f[1]=op;f[2]=goal;f[3]=tag;f[4]=29;
 memcpy(f+8,p501?"EXP501v1":"STD354v1",8);memcpy(f+176,"LAB1",4);
 air_lab_reply(f,true);assert(f[0]=='L' && !memcmp(f+176,"LAB1",4));return f[1];
}
int main(void){
 assert(!air_usb_poll(true,&hp));
 for(unsigned i=1;i<256;i++)if(i!=2 && i!=3 && i!=4)assert(lab(i,1,1,0)==2);
 assert(lab(2,61,2,1)==2 && lab(2,200,2,0)==2 && lab(2,2,4,0)==2);
 assert(!lab(0,0,0,0) && f[3]);
 memset(f,0,192);f[0]='A';f[1]=2;f[2]=9;f[3]=1;f[4]=19;memcpy(f+8,"EXP501v1",8);
 air_usb_reply(f,true);assert(f[1]==2);
 assert(!lab(2,5,0,1));assert(lab(2,5,0,0)==1);
 assert(air_usb_poll(true,&hp));air_usb_setup(&hp);
 assert(hp.profile501 && hp.capture_goal==5 && !hp.capture_tag && air_usb_lease());
 memset(f,0,192);f[1]=4;f[4]=29;air_usb_reply(f,true);assert(f[1]==3 && air_usb_lease());
 hp_wire_t w={.completed=3,.crc=112};hp.complete=1;hp.state=AI_ACTIVE;
 for(unsigned i=0;i<200;i++)((uint8_t*)w.rows)[i]=i;
 air_usb_record(&hp,&w);
 for(unsigned p=0;p<2;p++){
   assert(!lab(3,p,1,0) && f[15]==1 && f[20]==3 && !memcmp(f+168,"EXP501v1",8));
   for(unsigned i=0;i<100;i++)assert(f[28+i]==100*p+i);
 }
 assert(!lab(4,0,0,0) && !air_usb_lease());
 assert(!air_usb_poll(true,&hp));assert(!lab(2,60,2,0));
 assert(air_usb_poll(true,&hp));air_usb_setup(&hp);assert(!hp.profile501 && air_usb_lease());
 tick+=18001;assert(!air_usb_lease() && !saves);
 puts("PASS LAB1 252 disallowed opcodes, legacy constraints, duplicate busy, USB isolation, 2-part data, stop and expired lease");
 return 0;
}
