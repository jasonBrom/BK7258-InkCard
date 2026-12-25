#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "ui.h"
#include "badge_core.h"
#include "panel_cycle.h"

enum { EF_NO_ERR=0 };
static uint8_t records[2][64];
static unsigned written,damaged,duration;
static bool inverted;
void controls_profile(bool reverse,unsigned hold_ms)
{
    inverted=reverse;duration=hold_ms;
}
static int index_of(const char *k)
{
    assert(!strcmp(k,"ink.ui0") || !strcmp(k,"ink.ui1"));
    return k[6]-'0';
}
static int bk_get_env_enhance(const char *k,void *p,int n)
{
    assert(n>0 && n<=64);
    memcpy(p,records[index_of(k)],n);
    return n;
}
static int bk_set_env_enhance(const char *k,const void *p,int n)
{
    unsigned i=index_of(k);
    written++;assert(n>0 && n<=64);
    memcpy(records[i],p,n);
    if(damaged)records[i][damaged-1]^=1;
    return EF_NO_ERR;
}
#include "panel_store.inc"

int main(void)
{
    model_t m={.status=1};
    panel_load(&m);
    assert(panel_slot==-1 && !inverted && duration==800 && !m.prefs.full);
    assert(m.frame_tone==PRINT_DIFFUSE && !m.frame_gray && !m.cover_mode);
    m.prefs=(panel_prefs_t){1,IDLE_30,COVER_SMOOTH,1,HOLD_SHORT,FRAME_PRINT,PHOTO_SYSTEM,0};
    m.panel_change=true;
    assert(panel_store(&m) && written==1 && inverted && duration==600);
    m.panel_change=true;assert(panel_store(&m) && written==1);
    m=(model_t){.status=1};panel_load(&m);
    assert(m.prefs.full && m.frame_style==FRAME_PRINT && m.cover_mode==COVER_SMOOTH);
    assert(m.frame_gray==GRAY_SMOOTH && inverted && duration==600);
    for(damaged=1;damaged<=sizeof(panel_record_t);damaged++){
        m.prefs.image=COVER_INK;m.panel_change=true;
        assert(!panel_store(&m) && m.note && m.cover_mode==COVER_SMOOTH);
        panel_load(&m);assert(m.prefs.image==COVER_SMOOTH && m.prefs.reverse);
    }
    damaged=0;
    unsigned before=written;
    m.status=0;m.mv=3240;m.prefs.full=0;m.panel_change=true;
    assert(!panel_store(&m) && m.prefs.full && written==before);
    m.status=1;
    for(unsigned image=0;image<COVER_COUNT;image++){
        for(unsigned photo=0;photo<PHOTO_COUNT;photo++){
            m.prefs.image=image;m.prefs.photo=photo;m.panel_change=true;
            assert(panel_store(&m));panel_load(&m);
            assert(m.cover_mode==image && m.prefs.photo==photo);
            if(photo){
                assert(m.frame_gray==(photo==PHOTO_PURE?GRAY_PURE:photo==PHOTO_SMOOTH?GRAY_SMOOTH:GRAY_OFF));
                if(photo<=PHOTO_INK)assert(m.frame_tone==photo-1);
            }else{
                assert(m.frame_gray==(image==COVER_PURE?GRAY_PURE:image==COVER_SMOOTH?GRAY_SMOOTH:GRAY_OFF));
                assert(m.frame_tone==(image==COVER_INK?PRINT_INK:PRINT_DIFFUSE));
            }
        }
    }
    panel_record_t x=panel_saved;
    x.prefs.image=255;x.serial++;
    x.crc=badge_crc32(&x,offsetof(panel_record_t,crc));
    memcpy(records[!panel_slot],&x,sizeof x);panel_load(&m);
    assert(panel_valid(&m.prefs) && m.prefs.image==COVER_SMOOTH);
    for(unsigned i=0;i<IDLE_COUNT;i++){
        uint32_t minutes=panel_idle_minutes(i),length=60000u*minutes,now=UINT32_MAX-112u;
        if(i==IDLE_OFF){assert(panel_rest_wait(now,0,minutes)==UINT32_MAX);continue;}
        assert(panel_rest_wait(now,now,minutes)==length);
        assert(panel_rest_wait(now+length-1,now,minutes)==1);
        assert(!panel_rest_wait(now+length,now,minutes));
    }
    puts("PASS panel settings: immediate commit, no-op, readback damage, power, 32 overrides, idle wrap");
}
