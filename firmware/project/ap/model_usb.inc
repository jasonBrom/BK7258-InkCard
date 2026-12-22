/* 3.0.13 paired USB extension. No general-purpose file transfer: a single
 * fixed data slot, two known package sizes and no caller-supplied path.
 * The transport may run on a different task from the sensor / TF owner. */
enum { PUT_IDLE,PUT_RECEIVE,PUT_QUEUE,PUT_BUSY,PUT_DONE,PUT_FAIL, PUT_MAX=AI_OFFSET+AI_LIMIT+4 };
enum { PUT_WAIT=18000, PUT_PAYLOAD=176 };
static struct {
    uint32_t nonce,expected,heard,epoch,card_epoch,model_id;
    uint16_t length,received;
    uint8_t phase,error,kind,channels;
    bool present;
    _Alignas(4) uint8_t data[PUT_MAX];
} put;
static uint8_t slot_step,slot_result;
/* Independent of the TF readback ID. Only an actual disk readback may set
 * phase PUT_DONE. Even a successful built-in scan leaves PUT_FAIL intact. */
typedef struct {
    uint32_t cached,free_count,total,cluster_bytes,prior;
    uint16_t written;
    uint8_t fs,quality,preference;
} slot_info_t;
static slot_info_t slot_info;
void air_usb_slot_space(unsigned kind,unsigned quality,uint32_t cached,
                        uint32_t free_count,uint32_t total,uint32_t cluster_bytes)
{
    uint32_t f=rtos_enter_critical();
    slot_info.fs=(uint8_t)kind;slot_info.quality=(uint8_t)quality;
    slot_info.cached=cached;slot_info.free_count=free_count;
    slot_info.total=total;slot_info.cluster_bytes=cluster_bytes;
    rtos_exit_critical(f);
}
void air_usb_slot_bytes(unsigned written)
{
    uint32_t f=rtos_enter_critical();
    slot_info.written=(uint16_t)written;
    rtos_exit_critical(f);
}
void air_usb_preference(uint32_t previous,unsigned status)
{
    uint32_t f=rtos_enter_critical();
    slot_info.prior=previous;slot_info.preference=(uint8_t)status;
    rtos_exit_critical(f);
}
void air_usb_slot_note(unsigned stage,unsigned result)
{
    uint32_t f=rtos_enter_critical();
    slot_step=(uint8_t)stage;slot_result=(uint8_t)result;
    rtos_exit_critical(f);
}
static bool can_trial(void)
{
    return put.phase==PUT_FAIL && put.error==6 && put.present && put.epoch==put.card_epoch &&
           put.length==PUT_MAX && put.received==PUT_MAX && put.nonce;
}
const uint8_t *air_usb_trial_data(void)
{
    uint32_t f=rtos_enter_critical();
    const uint8_t *p=(!allowed && batch.nonce==put.nonce && !batch.goal && can_trial())?put.data:NULL;
    rtos_exit_critical(f);
    return p;
}
static bool put_active(void){return put.phase>=PUT_RECEIVE && put.phase<=PUT_BUSY;}
static void put_error(uint8_t err){put.phase=PUT_FAIL;put.error=err;}
static uint16_t put_read16(const uint8_t *p){return (uint16_t)(p[0]|(unsigned)p[1]<<8);}

/* Called in the foreground only. Never touch a card from the USB task.
 * A key press, missing power, media change or stale transfer cancels it. */
bool air_usb_model_tick(bool idle,bool present,uint32_t epoch,air_model_writer save)
{
    uint32_t now=rtos_get_time();
    uint32_t f=rtos_enter_critical();
    if(!present || epoch!=put.card_epoch){
        put.kind=put.channels=0;put.model_id=0;
    }
    put.present=present;put.card_epoch=epoch;
    if(put.phase==PUT_RECEIVE || put.phase==PUT_QUEUE){
        if(!idle || !present || put.epoch!=epoch || (uint32_t)(now-put.heard)>=PUT_WAIT)
            put_error(7);
    }
    bool commit=put.phase==PUT_QUEUE;
    if(commit)put.phase=PUT_BUSY;
    bool occupied=put_active();
    if(occupied)allowed=false;
    rtos_exit_critical(f);
    if(commit){
        uint8_t err=4;
        uint32_t n=put.length;
        /* Buffer is immutable while PUT_BUSY. Checking only the CRC of
         * an entire record with appended CRC would yield a constant. */
        if(n>=4 && get_u32(put.data+n-4)==put.expected &&
           badge_crc32(put.data,n-4)==put.expected && save)
            err=save(put.data,n,put.expected,epoch);
        f=rtos_enter_critical();
        if(err)put_error(err);
        else{
            put.phase=PUT_DONE;put.error=0;put.model_id=put.expected;
            put.kind=put.data[2]=='L'?2u:1u;put.channels=put.data[4];
        }
        rtos_exit_critical(f);
    }
    return occupied;
}
static void model_command(uint8_t data[192],bool ready)
{
    uint8_t op=data[1],err=0;
    bool token=data[2]=='M' && data[3]=='3';
    uint32_t nonce=get_u32(data+4),expected=get_u32(data+12);
    unsigned length=put_read16(data+8),pos=put_read16(data+10);
    uint32_t now=rtos_get_time();
    env_report_t e={0};
    bool fresh=op==8 && monitor_get(&e);
    uint32_t f=rtos_enter_critical();
    if(!token || op<8 || op>14)err=2;
    else if(op==14){
        if(!can_trial() || nonce!=put.nonce || expected!=put.expected || length!=PUT_MAX || pos)err=3;
        else if(!ready || !allowed || requested || demo_request || aux_busy())err=1;
        else { requested=true;pending=(batch_t){.nonce=nonce}; }
    }
    else if(op==9){
        if(!nonce || pos || (length!=PUT_MAX && length!=356u))err=2;
        else if(!put.present)err=8;
        else if(!ready || !allowed || requested || demo_request || aux_busy() || put_active())err=1;
        else{
            slot_info=(slot_info_t){0};
            slot_step=slot_result=0;put.phase=PUT_RECEIVE;put.error=0;put.nonce=nonce;put.expected=expected;
            put.length=(uint16_t)length;put.received=0;put.epoch=put.card_epoch;
            put.heard=now;allowed=false;
        }
    }else if(op!=8){
        if(!nonce || nonce!=put.nonce || length!=put.length || expected!=put.expected)err=3;
        else if(op==12)err=put.error;
        else if(put.phase!=PUT_RECEIVE)err=put.error?put.error:3;
        else if(op==13)put_error(7);
        else if(!ready || !put.present || put.card_epoch!=put.epoch || (uint32_t)(now-put.heard)>=PUT_WAIT){
            err=7;put_error(err);
        }else if(op==10){
            if(pos!=put.received || pos>=length)err=4;
            else{
                unsigned n=length-pos;
                if(n>PUT_PAYLOAD)n=PUT_PAYLOAD;
                memcpy(put.data+pos,data+16,n);
                put.received=(uint16_t)(pos+n);put.heard=now;
            }
        }else if(op==11){
            if(pos!=length || put.received!=length)err=4;
            else{put.phase=PUT_QUEUE;put.heard=now;}
        }
    }
    memset(data,0,192);
    data[0]='A';data[1]=err;data[2]=op;data[3]=put.phase;
    put_u32(data+4,put.nonce);put_u16(data+8,put.length);
    put_u16(data+10,put.received);put_u32(data+12,put.expected);
    data[16]=(uint8_t)(UP_VERSION>>16);data[17]=(uint8_t)(UP_VERSION>>8);data[18]=(uint8_t)UP_VERSION;data[19]=(uint8_t)(1u|(put.present?2u:0u));
    bool ok=fresh && !e.recovering && e.env.valid && e.env.gas==GAS_VALID && eco2_ready(&e.q);
    put_u32(data+20,ok?e.q.eco2_ppm:UINT32_MAX);
    data[24]=ok?e.q.eco2_accuracy:0;data[25]=ok;
    data[26]=put.kind;data[27]=put.channels;put_u32(data+28,put.model_id);
    put_u32(data+32,e.serial);put_u32(data+36,ticket);
    if(op==8){
        data[40]=slot_step; data[41]=slot_result; data[42]=put.error; data[43]=last.usb_trial;
        put_u32(data+44,last.id);
        for(unsigned i=0;i<AI_NAMES;i++)put_u16(data+48+2*i,last.score[i]);
        put_u16(data+56,last.complete);put_u16(data+58,last.rejected);
        data[60]=last.state;data[61]=last.reference;data[62]=last.local;data[63]=last.count;
        for(unsigned i=0;i<HP_REASONS;i++)put_u16(data+64+2*i,last.reasons[i]);
        data[74]=last.reference?4u:!last.id?0u:last.usb_trial?3u:last.embedded?2u:1u;
        data[75]=last.fallback;
        put_u16(data+76,slot_info.written);
        data[78]=slot_info.fs;data[79]=slot_info.quality;
        put_u32(data+80,slot_info.free_count);put_u32(data+84,slot_info.total);
        put_u32(data+88,slot_info.cluster_bytes);put_u32(data+92,slot_info.cached);
        data[136]=last.gate;data[137]=last.tf_attempts;
        data[138]=odor_session(last.id,last.reference,last.local)?1:0;
        data[96]=slot_info.preference;put_u32(data+100,slot_info.prior);
        /* Read-only extension. Zero bits always mean unavailable.
         * The UI's pre-scan snapshot never reaches this endpoint. */
        data[104]=1;
        if(fresh){
            bool pair=e.env.valid && e.climate==CLIMATE_OK;
            bool good=!e.recovering && e.env.valid && e.env.gas==GAS_VALID && iaq_ready(&e.q);
            bool tv=good && tvoc_ready(&e.q);
            data[105]=(uint8_t)(1u|(e.recovering?2u:0u)|(pair?4u:0u)|(good?8u:0u)|
                 (tv?16u:0u)|(e.post_scan || e.thermal_tail?32u:0u)|
                 (tv && tvoc_outside(e.q.tvoc_ppb)?64u:0u)|(e.adjusting?128u:0u));
            if(pair){
                put_u16(data+106,(uint16_t)e.env.temp_centi);put_u16(data+108,e.env.rh_centi);
                put_u32(data+112,e.env.pressure_pa);
            }
            if(good){
                put_u16(data+110,e.q.iaq10);put_u16(data+116,(uint16_t)display_iaq(&e));
                data[118]=e.q.accuracy;put_u32(data+128,e.env.gas_ohm);
            }
            if(tv){
                data[119]=e.q.tvoc_accuracy;
                put_u32(data+120,e.q.tvoc_ppb);put_u32(data+124,display_tvoc(&e));
            }
            put_u32(data+132,e.published);
        }
    }
    rtos_exit_critical(f);
}
