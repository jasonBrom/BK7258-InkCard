/* These records are independent of both Bosch algorithm slots. A failed
 * readback never changes the current session, and the old slot remains. */
static climate_t climate;
static reference_log_t ref_log;
static uint32_t trim_chip,trim_revision;
static int trim_active=-1;
static bool trim_read(unsigned i,air_trim_blob_t *x)
{
    return bk_get_env_enhance(i?"ink.trim1":"ink.trim0",x,sizeof *x)==(int)sizeof *x &&
        trim_matches(x,trim_chip);
}
static void trim_load(void)
{
    trim_chip=sensors_identity();
    trim_active=-1;trim_revision=0;
    climate=(climate_t){.trim={.air_only=1}};
    ref_log=(reference_log_t){0};
    if(!trim_chip)return;
    for(unsigned i=0;i<2;i++){
        air_trim_blob_t x={0};
        if(trim_read(i,&x) && (trim_active<0 || (int32_t)(x.revision-trim_revision)>0)){
            trim_active=(int)i;trim_revision=x.revision;climate.trim=x.values;
            /* Import calibration from TRM1. Its zero schedule value was
             * implicit, even after saving an unrelated trim. Migrate only
             * in RAM; leave both slots and BSEC history intact at boot. */
            if(x.magic==INK_TRIM_LEGACY)climate.trim.air_only=1u;
        }
    }
}
bool monitor_trims(air_trim_t *out)
{
    if(!out || !enabled || !trim_chip)return false;
    rtos_lock_mutex(&guard);*out=climate.trim;rtos_unlock_mutex(&guard);
    return true;
}
bool monitor_save_trims(const air_trim_t *s)
{
    if(!enabled || !trim_chip || !s || !trim_ok(s))return false;
    rtos_lock_mutex(&guard);
    bool ok=!memcmp(s,&climate.trim,sizeof *s);
    if(!ok && !suspended){
        unsigned slot=trim_active==0?1u:0u;
        air_trim_blob_t next={.magic=INK_TRIM_MAGIC,.sensor=trim_chip,
            .revision=trim_revision+1u,.values=*s},verify={0};
        next.crc=badge_crc32(&next,offsetof(air_trim_blob_t,crc));
        ok=bk_set_env_enhance(slot?"ink.trim1":"ink.trim0",&next,sizeof next)==EF_NO_ERR &&
            trim_read(slot,&verify) && !memcmp(&next,&verify,sizeof next);
        if(ok){
            if(memcmp(s->value,climate.trim.value,sizeof s->value)){
                climate=(climate_t){.trim=*s};
                latest=(env_report_t){0};
                ref_log=(reference_log_t){0};
            }else climate.trim=*s;
            trim_active=(int)slot;trim_revision=next.revision;
        }
    }
    rtos_unlock_mutex(&guard);
    return ok;
}
