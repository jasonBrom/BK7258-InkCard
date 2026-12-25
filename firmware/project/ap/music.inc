/* One active track. The voice task and music are mutually exclusive.
 * The task owns its buffers and DAC. The listener never touches the codec. */
#include "net_protocol.h"
#include "control.h"
#if __has_include("music_peer.h")
#include "music_peer.h"
#else
/* No manufacturing identity. Reject legacy sessions until provisioned. */
static const unsigned char music_peer[65]={0};
#endif
#include "connectivity.h"
#include "air_usb.h"
#include <components/netif.h>
#include <mbedtls/md.h>
enum { MUSIC_MAX=6*1024*1024, MUSIC_PORT=7259, MSG_LEN=192 };
typedef struct {
    unsigned size;
    char id[13],title[100],artist[40];
    uint8_t sha[32];
} track_t;
static track_t music_job;
static unsigned music_vol=46,music_phase,music_received,music_elapsed;
static bool music_owned, music_allowed;
static beken_thread_t player,listener;
static beken_semaphore_t listen_event;
static void notify_listener(void){rtos_set_semaphore(&listen_event);}
static beken_semaphore_t play_next;
static char music_addr[16];
#include "music_fetch.inc"
#include "scope.inc"

unsigned music_view(char *text, size_t cap, char *ip)
{
    uint32_t f=rtos_enter_critical();
    unsigned phase=music_phase;
    memcpy(ip,music_addr,16);
    if(cap) {
        if(phase==1||phase==2) snprintf(text,cap,"%s\n%s",music_job.title,music_job.artist);
        else text[0]=0;
    }
    rtos_exit_critical(f);
    return phase==1||phase==2||phase==8 ? phase:0;
}
void music_allow(bool yes)
{
    uint32_t f=rtos_enter_critical();
    music_allowed=yes;
    rtos_exit_critical(f);
}
void music_stop(void)
{
    uint32_t f=rtos_enter_critical();
    if(music_owned)__atomic_store_n(&cancel,true,__ATOMIC_RELEASE);
    rtos_exit_critical(f);
}
static bool decode_track(uint8_t *src)
{
    mp3dec_t *dec=psram_zalloc(sizeof(*dec));
    codec_t *c=os_zalloc(sizeof(*c));
    int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME], block[960] __attribute__((aligned(4)));
    if(!c||!dec){if(dec)psram_free(dec);if(c)os_free(c);return false;}
    mp3dec_init(dec);
    unsigned idx=0,rate=0,sent=0,gaps=0,frames=0,t=0;
    int left=(int)music_job.size;
    bool ready=false,ok=true;
    while(left>=4 && !cancelled()){
        mp3dec_frame_info_t info={0};
        int n=mp3dec_decode_frame(dec,src,left,pcm,&info);
        if(info.frame_bytes<=0||info.frame_bytes>left)break;
        src+=info.frame_bytes;left-=info.frame_bytes;
        if(!n)continue;
        if((info.hz!=44100 && info.hz!=48000 && info.hz!=32000) ||
            (info.channels!=1 && info.channels!=2) || n>1152 || (rate && rate!=(unsigned)info.hz)) {
            ok=false;break;
        }
        if(!ready){
            rate=(unsigned)info.hz;
            LOGM("decode hz=%u channels=%d heap=%u\r\n",rate,info.channels,(unsigned)rtos_get_free_heap_size());
            t=rtos_get_time();
            if(!codec_open_rate(c,false,rate)){codec_close(c);ok=false;break;}
            ready=true;
            uint32_t f=rtos_enter_critical();music_phase=2;rtos_exit_critical(f);
        }
        ++frames;
        int volume=(int)__atomic_load_n(&music_vol,__ATOMIC_RELAXED);
        for(int i=0;i<n;i++){
            int x=info.channels==2 ? ((int)pcm[2*i]+pcm[2*i+1])/2 : pcm[i];
            x=x*volume/100;
            if(sent+idx<2400)x=x*(int)(sent+idx)/2400;
            block[idx++]=(int16_t)x;
            if(idx==960){
                if(sent && !ring_buffer_get_fill_size(&c->ring))gaps++;
                if(!play_pcm(c,(uint8_t*)block)){ok=false;break;}
                idx=0;sent+=960;
                __atomic_store_n(&music_elapsed,(unsigned)((uint64_t)sent*1000/rate),__ATOMIC_RELAXED);
            }
        }
        if(!ok)break;
        if(frames%1000==0)LOGM("progress ms=%u gaps=%u\r\n",(unsigned)((uint64_t)sent*1000/rate),gaps);
    }
    if(ready){
        if(ok && !cancelled() && idx){
            memset(block+idx,0,(960-idx)*2);
            ok=play_pcm(c,(uint8_t*)block);
            if(ok)sent+=idx;
        }
        uint32_t drain=rtos_get_time();
        while(!cancelled() && ring_buffer_get_fill_size(&c->ring) && rtos_get_time()-drain<500)
            rtos_delay_milliseconds(4);
        if(!cancelled())rtos_delay_milliseconds(10);
        codec_close(c);
    }
    LOGM("end frames=%u sent=%u gaps=%u cancelled=%d ms=%u\r\n",frames,sent,gaps,cancelled(),ready?(unsigned)(rtos_get_time()-t):0u);
    psram_free(dec);os_free(c);
    return ready && ok && sent && left<4096;
}
static void music_player(void *arg)
{
    (void)arg;
    for(;;){
        if(rtos_get_semaphore(&play_next,BEKEN_WAIT_FOREVER)!=BK_OK)continue;
        unsigned result=4;
        bool scope=scope_live;
        bool released=wake_release_wait();
        if(!released)__atomic_store_n(&cancel,true,__ATOMIC_RELEASE);
        uint8_t *mp3=(scope||!released)?NULL:psram_malloc(music_job.size+16);
        if(scope && released)result=scope_capture();
        if(mp3 && released){
            if(music_fetch(mp3) && !cancelled()){
                memset(mp3+music_job.size,0,16);
                result=decode_track(mp3)?3:7;
            }else result=6;
            psram_free(mp3);
        }
        uint32_t f=rtos_enter_critical();
        music_phase=cancelled()?5:result;
        if(scope){scope_live=false;memset(&music_job,0,sizeof(music_job));}
        busy=music_owned=false;
        rtos_exit_critical(f);
        LOGM("state=%u free=%u\r\n",music_phase,(unsigned)rtos_get_free_heap_size());
    }
}

static void put32(uint8_t *p,unsigned val)
{ uint32_t n=htonl(val);memcpy(p,&n,4); }

#include "offline.h"
static void music_dispatch(uint8_t *msg,const uint8_t *usb_key)
{
    unsigned type=msg[0], vol=msg[1], status=0;
    if(type=='J'){job_reply(msg);return;}
    if(type=='B' && usb_key && !memcmp(msg+1,"BLE-LAB1",8)){
        uint32_t flags=rtos_enter_critical();
        bool idle=!busy && music_allowed;
        rtos_exit_critical(flags);
        bool opened=(idle || job_busy()) && net_lab_open();
        memset(msg,0,MSG_LEN);msg[0]='B';msg[1]=opened?0:1;memcpy(msg+2,"BLE-LAB1",8);
        return;
    }
    if(type=='L' && !usb_key){
        uint32_t flags=rtos_enter_critical();
        bool idle=!busy && music_allowed;
        rtos_exit_critical(flags);
        air_lab_reply(msg,idle);
        return;
    }
    if(type=='A' && usb_key){
        uint32_t flags=rtos_enter_critical();
        bool idle=!busy && music_allowed;
        rtos_exit_critical(flags);
        air_usb_reply(msg,idle);
        return;
    }
    bool launch=false;
    track_t q={0};
    if(type=='P'){
        memcpy(q.id,msg+4,12);
        for(unsigned i=0;q.id[i];i++)if(q.id[i]<'0'||q.id[i]>'9')status=2;
        uint32_t size;
        memcpy(&size,msg+16,4);
        q.size=ntohl(size);
        memcpy(q.sha,msg+20,32);
        memcpy(q.title,msg+52,99);
        memcpy(q.artist,msg+152,39);
        if(!*q.id || q.size<4096 || q.size>MUSIC_MAX || vol>80 || !*q.title)status=2;
    }
    bool online=net_online();
    uint32_t f=rtos_enter_critical();
    if(type=='P'){
        if(!online)status=3;
        if(!status && (busy||!music_allowed||!player))status=1;
        if(!status){
            music_job=q;
            __atomic_store_n(&music_vol,vol,__ATOMIC_RELAXED);
            __atomic_store_n(&music_elapsed,0,__ATOMIC_RELAXED);
            __atomic_store_n(&music_received,0,__ATOMIC_RELAXED);
            __atomic_store_n(&cancel,false,__ATOMIC_RELEASE);
            busy=music_owned=launch=true;
            music_phase=1;
        }
    }else if(type=='M' && usb_key){
        if(vol>=INPUT_COUNT)status=2;
        else if(busy||!music_allowed||!player)status=1;
        else{
            scope_mode=vol;
            memcpy(scope_key,usb_key,32);
            __atomic_store_n(&scope_ping,rtos_get_time(),__ATOMIC_RELEASE);
            __atomic_store_n(&cancel,false,__ATOMIC_RELEASE);
            __atomic_store_n(&music_received,0,__ATOMIC_RELAXED);
            __atomic_store_n(&music_elapsed,0,__ATOMIC_RELAXED);
            busy=music_owned=scope_live=launch=true;
            music_phase=8;
        }
    }else if(type=='Z' && usb_key){
        if(vol==1){
            if(!online)status=3;
            else if(busy||!music_allowed||!worker)status=1;
            else{
                route=XIAOZHI;xprobe=true;
                __atomic_store_n(&focus_requested,true,__ATOMIC_RELEASE);
                xphase(X_CONNECT);
                mbedtls_platform_zeroize(answer,sizeof(answer));
                __atomic_store_n(&finish,false,__ATOMIC_RELEASE);
                __atomic_store_n(&cancel,false,__ATOMIC_RELEASE);
                busy=true;publish(VOICE_THINKING);
            }
        }else if(vol!=0)status=2;
    }else if(type=='S'){
        if(music_owned)__atomic_store_n(&cancel,true,__ATOMIC_RELEASE);
    }else if(type=='V' && vol<=80){
        __atomic_store_n(&music_vol,vol,__ATOMIC_RELAXED);
    }else if(type!='Q')status=2;
    memset(msg,0,MSG_LEN);
    msg[3]=online;msg[0]=music_phase;msg[1]=status;
    msg[2]=__atomic_load_n(&music_vol,__ATOMIC_RELAXED);
    put32(msg+4,__atomic_load_n(&music_received,__ATOMIC_RELAXED));put32(msg+8,music_job.size);
    put32(msg+12,__atomic_load_n(&music_elapsed,__ATOMIC_RELAXED));
    memcpy(msg+16,music_job.id,12);
    memcpy(msg+28,music_job.title,100);
    memcpy(msg+128,music_job.artist,40);
    msg[168]=0x16;
    msg[169]=(uint8_t)scope_mode;
    if(type=='Z' && usb_key){
        /* Paired USB diagnostics. No PCM, question, or reply text. */
        msg[28]=0x19;msg[29]=wake_allowed;msg[30]=wake_owns;
        msg[31]=voice_state();
        put32(msg+32,wake_frames);put32(msg+36,wake_hits);
        put32(msg+40,wake_other);put32(msg+44,wake_failures);
        put32(msg+48,wake_peak);put32(msg+52,wake_avg);put32(msg+56,wake_slow);
        put32(msg+60,round_count);put32(msg+64,elapsed_encode);put32(msg+68,elapsed_first);
        msg[72]=0x91;msg[73]=voice_speaker_enabled();msg[74]=xstat.play_fault;
        put32(msg+76,xstat.played);put32(msg+80,xstat.play_samples/(SAMPLE_RATE/1000));
        msg[169]=xstat.heard_lines>255?255:xstat.heard_lines;
        msg[170]=0x18;msg[171]=xstat.phase;msg[172]=xstat.error;
        msg[173]=xstat.flags;msg[174]=xstat.http>>8;msg[175]=xstat.http;
        msg[176]=((unsigned)xstat.tls)>>8;msg[177]=xstat.tls;
        if(xstat.phase==X_BIND && !busy && rtos_get_time()-xissued<120000)memcpy(msg+178,xstat.code,6);
        msg[184]=busy;msg[185]=bridge.address.sin_port!=0;
        msg[186]=xstat.in_frames>>8;msg[187]=xstat.in_frames;
        msg[188]=xstat.out_frames>>8;msg[189]=xstat.out_frames;
        msg[190]=xstat.text_lines>>8;msg[191]=xstat.text_lines;
    }
    rtos_exit_critical(f);
    if(launch)rtos_set_semaphore(&play_next);
    if(type=='Z' && usb_key && !status && vol==1)signal_turn();
}
/* Independent cancellation and timeouts so that stop also works during fetch. */
#include "music_usb.inc"
static bool music_io(int fd,uint8_t *data,unsigned len,bool writing)
{
    uint32_t t=rtos_get_time();
    if(fd==-2)return net_lab_io(data,len,writing);
    if(fd<0)return music_usb_io(data,len,writing);
    while(len && rtos_get_time()-t<2500 && net_online()){
        int n=writing?lwip_send(fd,data,len,0):lwip_recv(fd,data,len,0);
        if(n<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR)){
            rtos_delay_milliseconds(8);continue;
        }
        if(n<=0)return false;
        data+=n;len-=n;
    }
    return !len;
}
#include "ink_update.inc"
#include "control_bulk.inc"
static void music_peer_session(int fd)
{
    uint8_t buf[MSG_LEN+16], plain[MSG_LEN], nonce[12]={'C'}, key[32];
    static const unsigned char domain[]="InkCard/Music/1";
    ink_session_t session={0};
    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    uint8_t peer[65];
    uint32_t generation=net_generation();
    bool linked=false;
    unsigned index=CONTROL_LEGACY;
    if(!music_io(fd,buf,4,false))goto done;
    bool joining=!memcmp(buf,"IC2P",4);
    if(joining){
        if(!control_pairing() || !music_io(fd,peer,65,false))goto done;
    }else if(!memcmp(buf,"IC2",3) && buf[3]>='0' && buf[3]<='3'){
        index=buf[3]-'0';
        if(!control_peer(index,peer))goto done;
    }else if(!memcmp(buf,"ICM1",4) && music_peer[0]==4 && control_legacy_allowed()){
        memcpy(peer,music_peer,65);
    }else goto done;
    if(!ink_exchange(peer,&session))goto done;
    memcpy(buf+4,session.point,65);
    const mbedtls_md_info_t *sha=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if(!sha||mbedtls_md_hmac(sha,session.key,32,domain,sizeof(domain)-1,key) ||
        mbedtls_gcm_setkey(&gcm,MBEDTLS_CIPHER_ID_AES,key,256))goto done;
    if(!music_io(fd,buf,69,true)|| !music_io(fd,buf,sizeof(buf),false))goto done;
    /* X keeps a LAN socket only for bulk data chunks. Counter zero uses
     * the established C/S nonces. All subsequent records bind the
     * counter in the nonce; one ephemeral key per socket, never reused. */
    for(uint32_t seq=0;seq<25000u;seq++){
        nonce[0]='C';put32(nonce+8,seq);
        if(mbedtls_gcm_auth_decrypt(&gcm,MSG_LEN,nonce,12,NULL,0,buf+MSG_LEN,16,buf,plain))goto done;
        if(!joining){
            /* A local revocation can happen between the hello and a chunk. */
            uint8_t identity[65];
            if(index==CONTROL_LEGACY?!control_legacy_allowed():
               !control_peer(index,identity) || memcmp(identity,peer,sizeof identity))goto done;
        }
        bool stream=fd>=0 && !joining && plain[0]=='X' && (plain[1]==5 || plain[1]==8);
        if(seq && !stream)goto done;
        if(fd>=0 && !seq){
            linked=net_link_enter(generation);
            if(!linked)goto done;
        }
        if(fd==-2 && (!net_lab_authenticated() ||
            (!joining && plain[0]!='L' && plain[0]!='J' && plain[0]!='D' && plain[0]!='U' && plain[0]!='B')))goto done;
        if(joining)control_register(plain,peer,session.code);
        else if(plain[0]=='B' && plain[1]==5){
            file_window(fd,&gcm,plain,index);goto done;
        }
        else if(stream || plain[0]=='D')control_request(plain,index,fd==-1);
        else if((fd>=0 || fd==-2) && plain[0]=='U'){
            ink_update_session(fd,&gcm,plain,sha);goto done;
        }else music_dispatch(plain,fd==-1?key:NULL);
        nonce[0]='S';
        if(mbedtls_gcm_crypt_and_tag(&gcm,MBEDTLS_GCM_ENCRYPT,MSG_LEN,nonce,12,NULL,0,plain,buf,16,buf+MSG_LEN) ||
           !music_io(fd,buf,sizeof(buf),true))goto done;
        if(!stream || plain[1] || up_le(plain+4)+(plain[2]==8?176u:0u)>=up_le(plain+8))break;
        if(!music_io(fd,buf,sizeof(buf),false))break;
    }
done:
    if(linked)net_link_leave();
    ink_wipe(plain,sizeof plain);ink_wipe(key,sizeof(key));ink_wipe(&session,sizeof(session));
    mbedtls_gcm_free(&gcm);
}
static bool service_usb(void)
{
    if(net_lab_pending()){
        music_peer_session(-2);
        net_lab_finished();
        return true;
    }
    uint32_t f=rtos_enter_critical();
    bool start=usb_start;
    if(start){usb_start=false;usb_live=true;usb_count=0;}
    rtos_exit_critical(f);
    if(start){
        music_peer_session(-1);
        f=rtos_enter_critical();usb_live=false;rtos_exit_critical(f);
    }
    return start;
}
static void music_listener(void *arg)
{
    (void)arg;
    for(;;){
        /* An offline card has no socket to poll. UART, BLE management and
         * station events wake the same bounded listener. Check
         * pending input first, so registration races cannot lose a start. */
        if(service_usb())continue;
        if(!net_online()){
            rtos_get_semaphore(&listen_event,net_lab_window()?85u:BEKEN_WAIT_FOREVER);
            continue;
        }
        rtos_get_semaphore(&listen_event,85u);
        if(service_usb() || !net_online())continue;
        uint32_t generation=net_generation();
        netif_ip4_config_t cfg={0};
        netif_if_t iface=NETIF_IF_STA;
        if(bk_netif_get_ip4_config(iface,&cfg)!=BK_OK || generation!=net_generation())continue;
        struct sockaddr_in addr={0};
        addr.sin_family=AF_INET;addr.sin_port=htons(MUSIC_PORT);
        if(lwip_inet_pton(AF_INET,cfg.ip,&addr.sin_addr)!=1 || !local_address(ntohl(addr.sin_addr.s_addr)))continue;
        int fd=lwip_socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
        if(fd<0)continue;
        unsigned long nb=1;
        if(lwip_bind(fd,(struct sockaddr*)&addr,sizeof(addr)) || lwip_listen(fd,2) || lwip_ioctl(fd,FIONBIO,&nb)){
            lwip_close(fd);rtos_delay_milliseconds(2000);continue;
        }
        uint32_t f=rtos_enter_critical();memcpy(music_addr,cfg.ip,16);rtos_exit_critical(f);
        LOGM("ready addr=%s port=7259 heap=%u\r\n",cfg.ip,(unsigned)rtos_get_free_heap_size());
        while(net_online() && generation==net_generation()){
            if(service_usb())continue;
            struct sockaddr_in peer={0};
            socklen_t n=sizeof(peer);
            int conn=lwip_accept(fd,(struct sockaddr*)&peer,&n);
            if(conn<0){
                if(errno!=EWOULDBLOCK && errno!=EAGAIN && errno!=EINTR)break;
                rtos_get_semaphore(&listen_event,85u);continue;
            }
            if(local_address(ntohl(peer.sin_addr.s_addr)) && !lwip_ioctl(conn,FIONBIO,&nb))music_peer_session(conn);
            lwip_close(conn);rtos_delay_milliseconds(60);
        }
        lwip_close(fd);
        f=rtos_enter_critical();memset(music_addr,0,sizeof music_addr);rtos_exit_critical(f);
    }
}
void music_init(void)
{
    if(!worker || listener || player)return;
    if(rtos_init_semaphore(&play_next,1)!=BK_OK || rtos_init_semaphore(&listen_event,1)!=BK_OK ||
       rtos_create_psram_thread(&player,5,"mp3",music_player,49152,NULL)!=BK_OK ||
       rtos_create_psram_thread(&listener,6,"musicnet",music_listener,20480,NULL)!=BK_OK)
        LOGM("cannot start\r\n");
    else{
        net_watch_listener(notify_listener);
        if(cli_register_command(&music_usb_command))LOGM("USB inactive\r\n");
    }
}
