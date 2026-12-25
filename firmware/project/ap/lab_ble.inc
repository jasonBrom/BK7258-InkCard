/* All data are encrypted by the existing paired ICM1 controller.
 * Paired file and update sessions can opt into larger, numbered ciphertext blocks.
 * Windows reads an uncached fragment of 18 bytes via each read request.
 * One complete ICM1 exchange per command; no key or nonce is reused. */
static struct {
    uint8_t rx[208],tx[208],id,answer;
    unsigned received,sent,available;
    uint32_t link;
    bool busy,image_ready;
    uint8_t *image_block; /* Owned by the active session, never a flash pointer. */
    unsigned image_size,image_pos,received_block;
} lab;
static void lab_clear(void){ink_wipe(&lab,sizeof lab);}
static bool lab_link(void){
    return state.phase==NET_LAB && active(state.conn) && lab.link==state.epoch;
}
enum { LAB_CHUNK=4096,LAB_TAG=16,LAB_MAX=244 };
static unsigned lab_expected(void)
{
    unsigned n=lab.image_size-lab.image_pos;
    return (n>LAB_CHUNK?LAB_CHUNK:n)+LAB_TAG;
}
static void lab_write(const uint8_t *d,unsigned len){
    if(state.phase!=NET_LAB || len<3)return;
    if(!d[0]){
        if(!lab.image_ready || !lab.image_block || !lab_link() || !lab.busy || lab.available ||
           len<=6 || len>LAB_MAX || lab.id!=d[1])return;
        unsigned seq=d[2]+256u*d[3],off=d[4]+256u*d[5],size=len-6;
        if(seq!=lab.image_pos/LAB_CHUNK || off!=lab.received_block ||
           off+size>lab_expected())return;
        memcpy(lab.image_block+off,d+6,size);
        lab.received_block+=size;
        return;
    }
    if(len>20 || lab.image_block)return;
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
    if(!lab_link())return 0;
    if(lab.image_block && lab.image_ready && !lab.available){
        /* Progress only. The sender still requires the authenticated IKU1
         * messages for whole-image verification and for installation. */
        unsigned seq=lab.image_pos/LAB_CHUNK;
        out[0]=0;out[1]='U';out[2]=lab.id;out[3]=1;
        out[4]=(uint8_t)seq;out[5]=(uint8_t)(seq>>8);
        out[6]=(uint8_t)lab.received_block;out[7]=(uint8_t)(lab.received_block>>8);
        return 8;
    }
    if(!lab.available || lab.sent>=lab.available)return 0;
    unsigned n=lab.available-lab.sent;if(n>18)n=18;
    out[0]=lab.answer;out[1]=(uint8_t)(lab.sent/18);
    memcpy(out+2,lab.tx+lab.sent,n);lab.sent+=n;
    if(lab.sent==lab.available){
        /* image_begin reserves the sink before the worker prepares the
         * opening receipt. A fast central must see neither progress nor
         * a writable sink until it consumes that receipt in full. */
        if(lab.image_block && lab.available==48)lab.image_ready=true;
        lab.available=0;lab.sent=0;
    }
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
    if((!state.phase || state.phase==NET_LAB) && state.conn==NONE){
        if(!state.phase){close_session();state.phase=NET_LAB;state.error=0;}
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
bool net_lab_image_begin(uint8_t *chunk,unsigned bytes)
{
    rtos_lock_mutex(&guard);
    bool ok=chunk && bytes && bytes<=3400u*1024u && lab_link() && lab.busy &&
        !lab.image_block && !lab.received && !lab.available;
    if(ok){
        lab.image_block=chunk;lab.image_size=bytes;lab.image_ready=false;
        lab.image_pos=lab.received_block=0;
    }
    rtos_unlock_mutex(&guard);
    return ok;
}
bool net_lab_image_wait(unsigned at)
{
    uint32_t start=rtos_get_time();
    while(rtos_get_time()-start<45000u){
        rtos_lock_mutex(&guard);
        bool ok=lab_link() && lab.busy && lab.image_block && lab.image_pos==at;
        bool done=ok && lab.received_block==lab_expected();
        rtos_unlock_mutex(&guard);
        if(!ok || done)return done;
        rtos_delay_milliseconds(5);
    }
    return false;
}
bool net_lab_image_accept(unsigned at)
{
    rtos_lock_mutex(&guard);
    bool ok=lab_link() && lab.busy && lab.image_block && lab.image_pos==at &&
            lab.received_block==lab_expected();
    if(ok){
        /* Called only after successful authentication by the worker. */
        lab.image_pos+=lab.received_block-LAB_TAG;
        lab.received_block=0;
        if(lab.image_pos==lab.image_size)lab.image_block=NULL;
        state.deadline=rtos_get_time()+PAIR_MS;
    }
    rtos_unlock_mutex(&guard);
    return ok;
}
void net_lab_image_end(void)
{
    rtos_lock_mutex(&guard);
    lab.image_block=NULL;lab.image_ready=false;
    lab.received_block=lab.image_pos=lab.image_size=0;
    rtos_unlock_mutex(&guard);
}
void net_lab_drain(void)
{
    uint32_t start=rtos_get_time();
    while(rtos_get_time()-start<2400u){
        rtos_lock_mutex(&guard);
        bool pending=lab_link() && lab.available;
        rtos_unlock_mutex(&guard);
        if(!pending)break;
        rtos_delay_milliseconds(10);
    }
}
void net_lab_finished(void){
    rtos_lock_mutex(&guard);
    lab.busy=false;
    rtos_unlock_mutex(&guard);
}
