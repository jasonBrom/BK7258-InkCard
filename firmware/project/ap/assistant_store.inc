/* A profile is edited only on the device, outside an active conversation.
 * Two small matching records guard against a torn write reviving an old
 * permission. With damaged or inconsistent records stay quiet and private
 * until an explicit save. A blank pair is the factory default. */
#include "bk_ef.h"
#include "badge_core.h"

typedef struct { uint32_t magic,flags,crc; } assistant_record_t;
static const char *const assistant_key[2]={"ink.voice0","ink.voice1"};
static unsigned assistant_flags;
static bool assistant_fault,assistant_saved;
unsigned voice_options(void)
{
    return __atomic_load_n(&assistant_flags,__ATOMIC_ACQUIRE);
}
bool voice_options_fault(void){return assistant_fault;}
static bool assistant_valid(unsigned flags)
{
    return !(flags&~63u) && (flags&ASSIST_DATA)!=ASSIST_DATA;
}
static void assistant_apply(unsigned flags,bool fault,bool saved)
{
    assistant_fault=fault;assistant_saved=saved;
    __atomic_store_n(&assistant_flags,flags,__ATOMIC_RELEASE);
    if(voice_speaker_enabled()==!!(flags&ASSIST_MUTE))voice_toggle_speaker();
}
static assistant_record_t assistant_record(unsigned flags)
{
    assistant_record_t rec={0x31505649u,flags,0};
    rec.crc=badge_crc32(&rec,offsetof(assistant_record_t,crc));
    return rec;
}
static void assistant_boot(void)
{
    assistant_record_t a={0},b={0};
    int na=bk_get_env_enhance(assistant_key[0],&a,sizeof a);
    int nb=bk_get_env_enhance(assistant_key[1],&b,sizeof b);
    assistant_record_t expect=assistant_record(a.flags);
    if(!na && !nb)assistant_apply(0,false,false);
    else if(na==(int)sizeof a && nb==(int)sizeof b && assistant_valid(a.flags) &&
        !memcmp(&a,&expect,sizeof a) && !memcmp(&a,&b,sizeof a))assistant_apply(a.flags,false,true);
    else assistant_apply(ASSIST_RESTRICTED,true,false);
}
bool voice_options_save(unsigned flags)
{
    if(!assistant_valid(flags))return false;
    if(!assistant_saved || voice_options()!=flags){
        assistant_record_t rec=assistant_record(flags),verify;
        for(unsigned i=0;i<2;i++){
            if(bk_set_env_enhance(assistant_key[i],&rec,sizeof rec)!=EF_NO_ERR ||
               bk_get_env_enhance(assistant_key[i],&verify,sizeof verify)!=(int)sizeof verify ||
               memcmp(&verify,&rec,sizeof verify)){
                assistant_apply(ASSIST_RESTRICTED,true,false);
                return false;
            }
        }
    }
    assistant_apply(flags,false,true);
    return true;
}
