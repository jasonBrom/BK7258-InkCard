/* Independent of sensor identity and both elevation slots. Firmware
 * rollback must still see the user's calibrated height and BTHome mode. */
typedef struct { uint32_t tag,serial,mode,crc; } energy_record_t;
static energy_record_t energy_saved;
static int energy_slot;
static const char *energy_name(unsigned slot){return slot?"ink.pwr1":"ink.pwr0";}
static bool energy_read(unsigned slot,energy_record_t *e)
{
    return bk_get_env_enhance(energy_name(slot),e,sizeof *e)==(int)sizeof *e &&
        e->tag==0x31525750u && e->mode<ENERGY_COUNT &&
        e->crc==badge_crc32(e,offsetof(energy_record_t,crc));
}
static void energy_load(model_t *m)
{
    energy_slot=-1;
    energy_saved=(energy_record_t){.tag=0x31525750u,.mode=ENERGY_ECO};
    for(int i=0;i<2;i++){
        energy_record_t e={0};
        if(energy_read(i,&e) && (energy_slot<0 || (int32_t)(e.serial-energy_saved.serial)>0)){
            energy_saved=e;energy_slot=i;
        }
    }
    m->energy=m->energy_target=(uint8_t)energy_saved.mode;
    m->energy_change=false;
}
static bool energy_tick(model_t *m)
{
    if(!m->energy_change)return false;
    m->energy_change=false;
    if(m->energy_target==m->energy)return true;
    if(m->energy_target>=ENERGY_COUNT || !scan_power_ok(m->status&1u,m->mv)){
        m->note="电量不足";return true;
    }
    int slot=energy_slot==0?1:0;
    energy_record_t e=energy_saved,verify={0};
    e.serial++;e.mode=m->energy_target;
    e.crc=badge_crc32(&e,offsetof(energy_record_t,crc));
    if(bk_set_env_enhance(energy_name(slot),&e,sizeof e)!=EF_NO_ERR ||
       !energy_read(slot,&verify) || memcmp(&e,&verify,sizeof e)){
        m->note="未能保存设置";return true;
    }
    energy_saved=e;energy_slot=slot;m->energy=m->energy_target;
    return true;
}
