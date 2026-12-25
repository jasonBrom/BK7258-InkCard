/* Owned by the foreground, including EasyFlash. Only the paired USB
 * command can set a destination. It always installs it disabled. */
typedef struct {
    uint32_t magic;
    home_target_t target;
    uint8_t enabled,reserved;
    uint32_t crc;
} home_record_t;
static const char home_slot[]="ink.home1";
static home_record_t home_record;
static home_clock_t home_clock;
static uint32_t home_check,home_serial;
static bool home_wait_sample,home_unverified;

static bool home_store(const home_record_t *record)
{
    home_record_t verify={0};
    bool ok=bk_set_env_enhance(home_slot,record,sizeof *record)==EF_NO_ERR &&
        bk_get_env_enhance(home_slot,&verify,sizeof verify)==(int)sizeof verify &&
        !memcmp(&verify,record,sizeof verify);
    ink_wipe(&verify,sizeof verify);
    home_unverified=!ok;
    return ok;
}
static void home_apply(model_t *m)
{
    home_cancel();
    home_clock=(home_clock_t){0};
    home_wait_sample=false;
    home_serial=0;
    m->home_ready=home_record.magic!=0;
    m->home_enabled=home_record.enabled!=0;
    m->home_toggle=m->home_forget=false;
    m->home_status=HOME_WAIT;
}
void home_push_load(model_t *m)
{
    if(bk_get_env_enhance(home_slot,&home_record,sizeof home_record)!=(int)sizeof home_record ||
       home_record.magic!=0x31574349u || home_record.enabled>1 || home_record.reserved ||
       home_record.crc!=badge_crc32(&home_record,offsetof(home_record_t,crc)) ||
       !home_valid(&home_record.target)){
        ink_wipe(&home_record,sizeof home_record);
    }
    home_apply(m);
}
bool home_push_clear(model_t *m)
{
    bool erase=m->home_ready || home_record.magic || home_unverified;
    /* If a write fails, stop sending and keep the remove action available.
     * A second attempt must actually touch flash, even after a bad readback. */
    home_record.enabled=0;
    home_apply(m);
    if(erase && !home_store(&(home_record_t){0})){
        m->note="未能保存设置";
        return false;
    }
    ink_wipe(&home_record,sizeof home_record);
    m->home_ready=false;
    return true;
}
static bool home_save(model_t *m,home_record_t *record)
{
    record->crc=badge_crc32(record,offsetof(home_record_t,crc));
    bool ok=home_store(record);
    if(ok){
        home_record=*record;
        home_apply(m);
    }else{
        /* Stop even if the flash is not writable. Do not silently continue
         * pushing to a destination the user tried to disable or replace. */
        home_cancel();
        home_clock=(home_clock_t){0};
        home_record.enabled=m->home_enabled=false;
        m->note="未能保存设置";
    }
    ink_wipe(record,sizeof *record);
    return ok;
}
bool home_push_enable(model_t *m,bool enabled)
{
    if(!m->home_ready || m->home_forget || !home_record.magic)return false;
    if(m->home_enabled==enabled && !home_unverified)return true;
    home_record_t next=home_record;
    next.enabled=enabled;
    return home_save(m,&next);
}
unsigned home_push_control(model_t *m,const uint8_t *q,uint8_t *a)
{
    if(q[3]!=1 || q[2]>2)return C_INPUT;
    if(q[2]){
        if(memcmp(q+44,"ICW1",4))return C_INPUT;
        if(q[2]==1){
            home_record_t next={.magic=0x31574349u};
            memcpy(next.target.host,q+4,4);
            next.target.port=(uint16_t)(q[8]+q[9]*256u);
            memcpy(next.target.key,q+12,HOME_KEY_SIZE);
            if(!home_valid(&next.target)){
                ink_wipe(&next,sizeof next);
                return C_RANGE;
            }
            if(!home_save(m,&next))return C_IO;
        }else if(!home_push_clear(m))return C_IO;
    }
    /* No key or sample in the response. Route ID allows the setup tool to
     * verify read-back and match the HA device title without displaying it. */
    a[4]=m->home_ready;a[5]=m->home_enabled;a[6]=(uint8_t)home_clock.status;
    a[7]=home_clock.failures;
    if(m->home_ready){
        memcpy(a+8,home_record.target.host,4);
        adv16(a+12,home_record.target.port);
        if(!home_id(&home_record.target,a+16))return C_IO;
    }
    uint32_t now=rtos_get_time();
    uint32_t stats[]={home_clock.attempts,home_clock.delivered,home_clock.last_ms,
        home_clock.demand_ms,home_clock.delivered?now-home_clock.last_ack:UINT32_MAX,
        m->home_enabled?home_remaining(&home_clock,now,m->status&1u):UINT32_MAX};
    memcpy(a+24,stats,sizeof stats); /* BK7258 is little-endian */
    a[48]=!!(m->status&1u);a[49]=m->demand.reserve;a[50]=m->paper_idle;
    a[51]=m->energy;
    return C_OK;
}
static bool home_sample(model_t *m,uint8_t out[HOME_SAMPLE_SIZE],uint32_t *serial)
{
    env_report_t r={0};
    if(!monitor_get(&r) || !r.serial || r.serial==home_serial)return false;
    uint32_t now=rtos_get_time();
    ink_beacon_config_t cfg=ink_beacon_settings(BEACON_INKCARD,m->mv,m->status,&m->height);
    memcpy(out,&r.serial,4);
    for(unsigned i=0;i<3;i++){
        uint8_t ad[31];
        if(ink_home_ad(ad,&r,now,&cfg,i,(uint8_t)(r.serial*3u+i))!=31)return false;
        memcpy(out+4+i*10,ad+21,10);
    }
    *serial=r.serial;
    return true;
}
static void home_advance(model_t *m,uint32_t now,bool allowed,bool online)
{
    home_clock_t *c=&home_clock;
    bool usb=m->status&1u;
    if(c->active){
        if(c->status==HOME_SENDING && !home_busy()){
            home_finish(c,now,home_result());
            return;
        }
        if(!allowed || usb!=c->usb || now-c->started>=HOME_WINDOW_MS){
            home_cancel();
            home_finish(c,now,!allowed || usb!=c->usb?HOME_PAUSED:
                c->status==HOME_JOIN?HOME_OFFLINE:HOME_NETWORK);
            return;
        }
        if(!online || c->status==HOME_SENDING)return;
    }else if(!allowed || home_busy() || home_remaining(c,now,usb))return;
    /* Check at most once a second for an eligible sample. Don't start a
     * battery join just to discover that the sensor is still warming up. */
    if(home_wait_sample && now-home_check<1000u)return;
    uint8_t sample[HOME_SAMPLE_SIZE];
    uint32_t serial=0;
    home_check=now;
    if(!home_sample(m,sample,&serial)){home_wait_sample=true;return;}
    home_wait_sample=false;
    if(!c->active)home_begin(c,now,usb);
    if(!online)return;
    if(!home_start(&home_record.target,sample,c->started)){
        home_finish(c,now,HOME_LOCAL);
        return;
    }
    home_serial=serial;
    c->status=HOME_SENDING;
}
bool home_push_tick(model_t *m,bool allowed,bool online,bool *redraw)
{
    if(m->home_forget)(void)home_push_clear(m);
    if(m->home_toggle){
        m->home_toggle=false;
        (void)home_push_enable(m,!m->home_enabled);
        *redraw=true;
    }
    if(!m->home_enabled)return false;
    home_advance(m,rtos_get_time(),allowed,online);
    if(m->home_status!=home_clock.status){
        m->home_status=(uint8_t)home_clock.status;
        /* ACKs change a counter, not the persistent switch on the EPD. */
    }
    return home_clock.active;
}

/* Bound the UI sleep independently of air screen deadlines. DHCP and the
 * worker signal completion via controls_notify. Only the window deadline
 * needs a timer while waiting. A blocked scheduler will retry on real events. */
uint32_t home_push_wait(uint32_t now,bool usb)
{
    if(home_clock.active){
        uint32_t age=now-home_clock.started;
        uint32_t left=age<HOME_WINDOW_MS?HOME_WINDOW_MS-age:0;
        if(home_wait_sample && left>1000u)left=1000u;
        return left;
    }
    uint32_t wait=home_remaining(&home_clock,now,usb);
    if(wait)return wait;
    if(home_wait_sample)return 3000u;
    return home_busy()?UINT32_MAX:0u;
}
