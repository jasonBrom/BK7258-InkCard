/* UI thread only. Protect the older EF record until its replacement is
 * verifiably readable. A relative zero belongs to the walk, not a reboot. */
#include <string.h>
#include <stddef.h>
typedef struct {
    uint32_t magic,revision,sensor,kind;
    float reference,pressure,scale;
    int32_t height;
    uint32_t broadcast,crc;
} card_profile_t;
static int profile_slot=-1;
static card_profile_t saved_profile;
static bool profile_read(int slot,card_profile_t *p)
{
    return bk_get_env_enhance(slot?"ink.ui1":"ink.ui0",p,sizeof *p)==(int)sizeof *p &&
        p->magic==0x31465549u && p->crc==badge_crc32(p,offsetof(card_profile_t,crc)) &&
        p->kind<=HEIGHT_QNH && p->broadcast<=BEACON_INKCARD && p->reference>=80000.f && p->reference<=110000.f &&
        (p->kind!=HEIGHT_LOCAL || (p->pressure>=30000.f && p->pressure<=110000.f &&
            p->height>=-5000 && p->height<=90000 && p->scale>=0 && p->scale<12000.f));
}
static void profile_load(model_t *m,uint32_t now)
{
    uint32_t id=sensors_identity();
    height_reset(&m->height);
    profile_slot=-1;
    saved_profile=(card_profile_t){.magic=0x31465549u,.sensor=id,.reference=101325.f};
    for(int i=0;i<2;i++){
        card_profile_t p={0};
        if(profile_read(i,&p) && p.sensor==id && id &&
            (profile_slot<0 || (int32_t)(p.revision-saved_profile.revision)>0)){
            profile_slot=i;saved_profile=p;
        }
    }
    /* No background advertisements left behind by an older installation. */
    m->beacon=m->beacon_target=BEACON_OFF;
    elevation_t *z=&m->height;
    z->reference_type=saved_profile.kind;z->reference=saved_profile.reference;
    z->local_pa=saved_profile.pressure;z->local_scale=saved_profile.scale;
    z->local_height10=saved_profile.height;
    z->reference_at=now;
    /* The BK7258 may have lost wall time. Display the user's reference
     * but flag its age as unknown and do not assert freshly calibrated
     * height in assistant answers. */
    m->restored_height=z->reference_old=z->reference_type!=HEIGHT_STANDARD;
    m->beacon_error=m->height_write_failed=m->beacon_change=false;
}
static bool profile_save(model_t *m,uint8_t beacon)
{
    if(beacon>BEACON_INKCARD)return false;
    const elevation_t *z=&m->height;
    card_profile_t next={.magic=0x31465549u,.sensor=saved_profile.sensor,
        .kind=z->reference_type,.reference=z->reference,.broadcast=beacon};
    if(z->reference_type==HEIGHT_LOCAL){
        next.pressure=z->local_pa;next.scale=z->local_scale;next.height=z->local_height10;
    }
    if(!memcmp(&next.sensor,&saved_profile.sensor,offsetof(card_profile_t,crc)-offsetof(card_profile_t,sensor)))return true;
    if(!next.sensor || !scan_power_ok(m->status&1u,m->mv))return false;
    int slot=profile_slot==0?1:0;
    next.revision=saved_profile.revision+1;
    next.crc=badge_crc32(&next,offsetof(card_profile_t,crc));
    card_profile_t verify={0};
    if(bk_set_env_enhance(slot?"ink.ui1":"ink.ui0",&next,sizeof next)!=EF_NO_ERR ||
       !profile_read(slot,&verify) || memcmp(&next,&verify,sizeof next))return false;
    profile_slot=slot;saved_profile=next;
    return true;
}
static bool profile_tick(model_t *m)
{
    if(m->beacon_change){
        m->beacon_change=false;
        m->beacon_error=!profile_save(m,m->beacon_target);
        if(!m->beacon_error)m->beacon=m->beacon_target;
        return true;
    }
    /* No periodic writes. Even a failed save is attempted only once per
     * deliberate reference change. A new calibration can always retry. */
    static uint32_t previous_time;
    static unsigned previous_type;
    if(previous_time==m->height.reference_at && previous_type==m->height.reference_type)return false;
    previous_type=m->height.reference_type;previous_time=m->height.reference_at;
    if(!m->height.reference_old)m->restored_height=false;
    m->height_write_failed=!profile_save(m,m->beacon);
    return m->view==ALT_VIEW;
}
