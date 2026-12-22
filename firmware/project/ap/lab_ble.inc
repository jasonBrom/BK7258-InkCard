/* All data are encrypted by the existing paired ICM1 controller.
 * Only lab, capture and device management requests use this endpoint.
 * Windows reads an uncached fragment of 18 bytes via each read request.
 * One complete ICM1 exchange per command; no key or nonce is reused. */
static struct {
    uint8_t rx[208],tx[208],id,answer;
    unsigned received,sent,available;
    uint32_t link;
    bool busy;
} lab;
static void lab_clear(void){ink_wipe(&lab,sizeof lab);}
static bool lab_link(void){
    return state.phase==NET_LAB && active(state.conn) && lab.link==state.epoch;
}
static void lab_write(const uint8_t *d,unsigned len){
    if(state.phase!=NET_LAB || len<3 || len>20)return;
    unsigned index=d[1],offset=index*18u;
    bool start=len==6 && (!memcmp(d+2,"ICM1",4) || (!memcmp(d+2,"IC2",3) && d[5]>='0' && d[5]<='3'));
    bool pair=len==20 && !memcmp(d+2,"IC2P",4);
    if(!index && (start || pair)){
        if(lab.busy || !d[0])return;
        lab_clear();lab.link=state.epoch;lab.id=d[0];
    }else if(!lab_link() || lab.available || d[0]!=lab.id ||
        (!lab.busy && (!index || lab.received<18 || memcmp(lab.rx,"IC2P",4))))return;
    if(offset!=lab.received || offset+len-2>sizeof lab.rx)return;
    memcpy(lab.rx+offset,d+2,len-2);lab.received+=len-2;
}
static unsigned lab_read(uint8_t *out){
    if(!lab_link() || !lab.available || lab.sent>=lab.available)return 0;
    unsigned n=lab.available-lab.sent;if(n>18)n=18;
    out[0]=lab.answer;out[1]=(uint8_t)(lab.sent/18);
    memcpy(out+2,lab.tx+lab.sent,n);lab.sent+=n;
    if(lab.sent==lab.available){lab.available=0;lab.sent=0;}
    return n+2;
}
bool net_lab_window(void){
    if(!ready)return false;
    rtos_lock_mutex(&guard);
    bool opened=state.phase==NET_LAB;
    rtos_unlock_mutex(&guard);return opened;
}
bool net_lab_open(void){
    if(!ready)return false;
    rtos_lock_mutex(&guard);
    if(!state.phase && state.conn==NONE){
        close_session();state.phase=NET_LAB;state.error=0;
        state.deadline=rtos_get_time()+PAIR_MS;
    }
    bool ok=state.phase==NET_LAB;
    rtos_unlock_mutex(&guard);
    if(ok)rtos_set_semaphore(&wake);
    return ok;
}
bool net_lab_pending(void){
    if(!ready)return false;
    rtos_lock_mutex(&guard);
    bool ok=lab_link() && !lab.busy && (lab.received==4 ||
        (lab.received==69 && !memcmp(lab.rx,"IC2P",4)));
    if(ok)lab.busy=true;
    rtos_unlock_mutex(&guard);return ok;
}
bool net_lab_io(uint8_t *data,unsigned len,bool write){
    uint32_t t=rtos_get_time();
    if(!ready || len>sizeof lab.rx)return false;
    for(;;){
        rtos_lock_mutex(&guard);
        bool ok=lab_link() && lab.busy;
        bool wait=ok && !write && lab.received<len;
        if(ok && write){
            ok=!lab.available;
            if(ok){
                memcpy(lab.tx,data,len);lab.available=len;lab.answer=lab.id;lab.sent=0;
            }
        }else if(ok && !wait){
            if(len==4 && lab.received==69 && !memcmp(lab.rx,"IC2P",4)){
                memcpy(data,lab.rx,4);memmove(lab.rx,lab.rx+4,65);lab.received=65;
                rtos_unlock_mutex(&guard);return true;
            }
            ok=lab.received==len;
            if(ok){memcpy(data,lab.rx,len);lab.received=0;}
        }
        rtos_unlock_mutex(&guard);
        if(!wait)return ok;
        if(rtos_get_time()-t>9500u)return false;
        rtos_delay_milliseconds(10);
    }
}
bool net_lab_authenticated(void){
    rtos_lock_mutex(&guard);
    bool ok=lab_link() && lab.busy;
    if(ok)state.deadline=rtos_get_time()+PAIR_MS;
    rtos_unlock_mutex(&guard);return ok;
}
void net_lab_finished(void){
    rtos_lock_mutex(&guard);
    lab.busy=false;
    rtos_unlock_mutex(&guard);
}
