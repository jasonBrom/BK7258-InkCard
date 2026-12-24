/* Included in connectivity.c. Radio API calls live on ink_radio and run
 * outside guard. A local button is the only source of a start request. */
#include <driver/trng.h>
/* Only ink_radio owns this flag. An IPv4 loss changes the public status
 * to NET_OFFLINE before the STA driver has necessarily stopped scanning.
 * Keep that fact separate from a real authenticated network session. */
static bool station_may_run;
static bool station_stop(void)
{
    station_may_run=bk_wifi_sta_stop()!=BK_OK;
    return !station_may_run;
}
static struct {
    direct_state_t mode;
    direct_label_t label;
    uint32_t since,active,bulk;
    bool session,paired,file,have_bulk,stop;
} direct;

direct_state_t net_direct_view(direct_label_t *dst)
{
    if(dst)ink_wipe(dst,sizeof *dst);
    if(!ready)return DIRECT_OFF;
    rtos_lock_mutex(&guard);
    direct_state_t s=direct.stop?DIRECT_STOPPING:direct.mode;
    if(dst && s==DIRECT_ON)*dst=direct.label;
    rtos_unlock_mutex(&guard);
    return s;
}
bool net_direct_start(void)
{
    if(!ready)return false;
    rtos_lock_mutex(&guard);
    bool allow=!direct_running(direct.mode) && !direct.session && !direct.stop &&
        (!state.phase || state.phase==NET_LAB) && !state.submitted &&
        __atomic_load_n(&forgetting,__ATOMIC_ACQUIRE)!=1;
    if(allow)direct.mode=DIRECT_STARTING;
    rtos_unlock_mutex(&guard);
    if(allow)rtos_set_semaphore(&wake);
    return allow;
}
void net_direct_stop(void)
{
    if(!ready)return;
    rtos_lock_mutex(&guard);
    if(direct_running(direct.mode))direct.stop=true;
    rtos_unlock_mutex(&guard);
    rtos_set_semaphore(&wake);
}
bool net_link_online(void)
{
    if(!ready)return false;
    rtos_lock_mutex(&guard);
    bool up=direct.mode==DIRECT_ON || (!direct_running(direct.mode) && state.wifi==NET_ONLINE);
    rtos_unlock_mutex(&guard);
    return up;
}
/* Exactly one LAN worker. Acquire only after authenticating the first
 * record. Bad packets and incomplete handshakes must not extend the lease. */
bool net_link_enter(uint32_t generation,bool paired,bool bulk)
{
    rtos_lock_mutex(&guard);
    bool ok=!direct.session && !direct.stop && generation==net_generation() &&
        (direct.mode==DIRECT_ON || (!direct_running(direct.mode) && state.wifi==NET_ONLINE));
    if(ok){direct.session=true;direct.paired=paired;direct.file=bulk;}
    rtos_unlock_mutex(&guard);
    return ok;
}
void net_link_leave(void)
{
    rtos_lock_mutex(&guard);
    if(direct.session && direct.mode==DIRECT_ON && direct.paired){
        direct.active=rtos_get_time();
        if(direct.file){direct.bulk=direct.active;direct.have_bulk=true;}
    }
    direct.session=direct.paired=direct.file=false;
    bool notify=direct.stop;
    rtos_unlock_mutex(&guard);
    if(notify)rtos_set_semaphore(&wake);
}
static bool direct_credentials(direct_label_t *out)
{
    static const char alphabet[]="23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    _Static_assert(sizeof alphabet==33,"direct alphabet");
    uint8_t r[20]={0};
    bool ok=!bk_trng_driver_init() && !bk_fill_rand(r,sizeof r);
    /* A stuck generator must not create an open or predictable network. */
    unsigned diff=0;
    for(unsigned i=5;i<sizeof r;i++)diff|=(r[i]^r[4])&31u;
    ink_wipe(out,sizeof *out);
    if(ok && diff){
        memcpy(out->ssid,"InkCard-",8);
        for(unsigned i=0;i<4;i++)out->ssid[8+i]=alphabet[r[i]&31u];
        for(unsigned i=0;i<16;i++)out->password[i]=alphabet[r[4+i]&31u];
    }
    ink_wipe(r,sizeof r);
    return ok && diff;
}
static bool direct_setup(direct_label_t *out)
{
    if(!direct_credentials(out))return false;
    wifi_ap_config_t config={0},actual={0};
    netif_ip4_config_t address={.ip=INK_DIRECT_IP,.mask="255.255.255.0",
                              .gateway=INK_DIRECT_IP,.dns=INK_DIRECT_IP};
    memcpy(config.ssid,out->ssid,sizeof out->ssid);
    memcpy(config.password,out->password,sizeof out->password);
    config.max_con=1;
    config.channel=6;
    config.disable_dns_server=1;
    config.security=WIFI_SECURITY_WPA2_AES;
    bool ok=bk_wifi_ap_set_config(&config)==BK_OK &&
        bk_wifi_ap_get_config(&actual)==BK_OK &&
        (actual.security==WIFI_SECURITY_WPA2_AES || actual.security==WIFI_SECURITY_WPA3_WPA2_MIXED) &&
        !memcmp(config.ssid,actual.ssid,sizeof out->ssid) &&
        !memcmp(config.password,actual.password,sizeof out->password) &&
        bk_netif_set_ip4_config(NETIF_IF_AP,&address)==BK_OK &&
        bk_wifi_ap_start()==BK_OK;
    ink_wipe(&actual,sizeof actual);
    ink_wipe(&config,sizeof config);
    if(!ok)return false;
    for(unsigned i=0;i<40;i++){
        netif_ip4_config_t assigned={0};
        if(bk_netif_get_ip4_config(NETIF_IF_AP,&assigned)==BK_OK &&
           !strcmp(assigned.ip,INK_DIRECT_IP))return true;
        rtos_delay_milliseconds(50);
    }
    return false;
}
/* True while the normal station state machine must remain suspended.
 * Never replace the stored station profile. A reboot also ends an AP. */
static bool direct_worker(bool *joining,bool testing,uint32_t *retry_at)
{
    rtos_lock_mutex(&guard);
    if(direct.mode==DIRECT_ON && !direct.session &&
       direct_expired(rtos_get_time(),direct.since,direct.active,direct.bulk,direct.have_bulk))
        direct.stop=true;
    if(direct.stop && !direct.session)direct.mode=DIRECT_STOPPING;
    direct_state_t phase=direct.mode;
    if(phase==DIRECT_STARTING && testing){
        direct.mode=DIRECT_FAILED;
        phase=DIRECT_FAILED;
    }
    rtos_unlock_mutex(&guard);
    if(phase==DIRECT_ON)return true;
    if(!direct_running(phase))return false;
    direct_label_t next={0};
    bool ok=false;
    if(phase==DIRECT_STARTING){
        set_wifi(NET_OFFLINE);
        __atomic_add_fetch(&ipv4_generation,1,__ATOMIC_RELEASE);
        *joining=false;
        ok=station_stop() && direct_setup(&next);
        rtos_lock_mutex(&guard);
        if(direct.stop)ok=false;
        if(ok){
            direct.since=direct.active=rtos_get_time();
            direct.have_bulk=false;
            direct.label=next;
            direct.mode=DIRECT_ON;
        }
        rtos_unlock_mutex(&guard);
        ink_wipe(&next,sizeof next);
        if(ok)return true;
    }
    bk_wifi_ap_stop();
    __atomic_add_fetch(&ipv4_generation,1,__ATOMIC_RELEASE);
    rtos_lock_mutex(&guard);
    ink_wipe(&direct.label,sizeof direct.label);
    direct.mode=phase==DIRECT_STARTING && !direct.stop?DIRECT_FAILED:DIRECT_OFF;
    direct.stop=false;
    state.got_ip=state.disconnected=false;
    rtos_unlock_mutex(&guard);
    *retry_at=rtos_get_time();
    return false;
}
