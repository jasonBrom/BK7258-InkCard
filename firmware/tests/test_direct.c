/* Drive the same radio state machine used by the card with a deterministic
 * mock clock. This test has no sockets, real credentials or radio. */
#include "ui.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>

enum { BK_OK, NET_ONLINE, NET_LAB, NET_OFFLINE, NETIF_IF_AP,
       WIFI_SECURITY_WPA2_AES,WIFI_SECURITY_WPA3_WPA2_MIXED,NET_JOINING };
typedef struct {
    char ssid[33],password[65];
    unsigned channel,max_con,disable_dns_server,security;
} wifi_ap_config_t;
typedef struct { char ip[16],mask[16],gateway[16],dns[16]; } netif_ip4_config_t;
static int ready=1,guard,wake,failed,issued;
static bool ap,joining;
static unsigned forgetting;
static uint32_t tick=0xfffee000u,ipv4_generation,retry_at;
static wifi_ap_config_t cfg;
static struct { int phase,wifi;bool submitted,got_ip,disconnected; } state;
static void rtos_lock_mutex(int *p){assert(p==&guard && !*p);*p=1;}
static void rtos_unlock_mutex(int *p){assert(p==&guard && *p);*p=0;}
static void rtos_set_semaphore(int *p){assert(!guard);*p=1;}
static uint32_t rtos_get_time(void){return tick;}
static void rtos_delay_milliseconds(unsigned t){assert(!guard);tick+=t;}
static void ink_wipe(void *p,size_t n){memset(p,0,n);}
static uint32_t net_generation(void){return ipv4_generation;}
static void set_wifi(int s){assert(!guard);state.wifi=s;}
int bk_trng_driver_init(void){assert(!guard);return failed==1;}
int bk_fill_rand(void *out,size_t n){
    assert(!guard);
    issued++;
    for(unsigned i=0;i<n;i++)((uint8_t*)out)[i]=failed==3?0:i+issued;
    return failed==2;
}
static int bk_wifi_sta_stop(void){assert(!guard);return failed==4;}
static int bk_wifi_ap_set_config(const wifi_ap_config_t *c){
    assert(!guard && !ap && c->max_con==1 && c->security==WIFI_SECURITY_WPA2_AES);
    assert(strlen(c->password)==16 && strlen(c->ssid)==12 && !memcmp(c->ssid,"InkCard-",8));
    cfg=*c;return failed==5;
}
static int bk_wifi_ap_get_config(wifi_ap_config_t *c){
    assert(!guard);*c=cfg;
    if(failed==6)c->security=0;
    if(failed==7)c->password[10]=0;
    return failed==8;
}
static int bk_netif_set_ip4_config(int i,const netif_ip4_config_t *c){
    assert(!guard && i==NETIF_IF_AP && !strcmp(c->ip,INK_DIRECT_IP) &&
           !strcmp(c->mask,"255.255.255.0") && !strcmp(c->gateway,c->ip));
    return failed==9;
}
static int bk_wifi_ap_start(void){assert(!guard && !ap);ap=true;return failed==10;}
static int bk_netif_get_ip4_config(int i,netif_ip4_config_t *c){
    assert(!guard && ap && i==NETIF_IF_AP);
    strcpy(c->ip,failed==11?"0.0.0.0":INK_DIRECT_IP);
    return failed==12;
}
static int bk_wifi_ap_stop(void){assert(!guard);ap=false;return 0;}
#include "direct.inc"
#include "direct_panel.inc"
#include "wlan_idle.inc"
static unsigned notifications;
static void notify(void){assert(!guard);notifications++;}
static void standby_tests(void)
{
    state.phase=NET_OFFLINE;state.wifi=NET_ONLINE;
    net_watch_listener(notify);assert(notifications==1);
    net_wifi_request(true);assert(wake);
    wake=0;net_wifi_request(true);assert(!wake);
    assert(net_link_enter(net_generation(),true,true));
    net_wifi_request(false);
    assert(station_policy(&joining,false) && net_wifi_serving() && net_link_online());
    net_link_leave();
    uint32_t old=net_generation();
    failed=4;
    assert(!station_policy(&joining,false) && !net_wifi_serving() && !net_link_online());
    assert(station_may_run);
    /* Interleave the foreground governor between the failed stop and
     * its retry. Only an authenticated session may extend the lease. */
    net_wifi_request(net_wifi_serving());
    assert(!station_requested);
    assert(!net_link_enter(old,true,true) && notifications==2);
    failed=0;
    assert(!station_policy(&joining,false) && !net_wifi_serving() && notifications==3);
    assert(!station_policy(&joining,false) && notifications==3 && !station_may_run);
    /* SSID lost, driver still running, retry or auto-rejoin pending. */
    state.wifi=NET_OFFLINE;station_may_run=true;
    assert(!station_policy(&joining,false) && !station_may_run && notifications==4);
    assert(!station_policy(&joining,false) && notifications==4);
    state.wifi=NET_JOINING;joining=true;
    assert(station_policy(&joining,true) && joining);
    assert(!station_policy(&joining,false) && !joining);
    state.phase=NET_LAB;
    assert(!station_policy(&joining,false));
    state.phase=1;
    assert(station_policy(&joining,false));
    net_wifi_request(true);state.phase=NET_OFFLINE;
    assert(station_policy(&joining,false) && !net_wifi_serving());
    puts("PASS station standby: lost network, stop race, file and OTA veto, stop retry, pairing and stale leases");
}

static bool radio(void){return direct_worker(&joining,false,&retry_at);}
static void open_direct(void){
    state.wifi=NET_ONLINE;
    assert(net_link_online() && net_direct_start());
    assert(net_direct_view(NULL)==DIRECT_STARTING && !net_link_online());
    assert(radio() && ap && net_link_online() && state.wifi==NET_OFFLINE);
    assert(net_direct_view(NULL)==DIRECT_ON && !net_direct_start());
}
static void stopped(void){
    direct_label_t d,empty={0};memset(&d,0xff,sizeof d);
    assert(!radio() && !ap && !guard && !net_link_online() && retry_at==tick);
    assert(net_direct_view(&d)==DIRECT_OFF && !memcmp(&d,&empty,sizeof d));
    assert(!memcmp(&direct.label,&empty,sizeof empty));
}
int main(void){
    assert(!direct_bulk('J',0) && !direct_bulk('D',0) && !direct_bulk('U',0));
    assert(direct_bulk('J',3) && direct_bulk('D',8) && direct_bulk('U',2) && direct_bulk('X',5));
    state.phase=1;assert(!net_direct_start());state.phase=0;
    state.submitted=true;assert(!net_direct_start());state.submitted=false;
    forgetting=1;assert(!net_direct_start());forgetting=0;
    state.wifi=NET_ONLINE;
    assert(net_link_enter(net_generation(),true,true) && !net_direct_start());
    net_link_leave();
    assert(net_direct_start() && !direct_worker(&joining,true,&retry_at));
    assert(net_direct_view(NULL)==DIRECT_FAILED && state.wifi==NET_ONLINE);
    for(failed=1;failed<=12;failed++){
        state.wifi=NET_ONLINE;joining=true;retry_at=0;
        assert(net_direct_start() && !radio() && !joining && !ap && retry_at==tick);
        direct_label_t label;
        assert(net_direct_view(&label)==DIRECT_FAILED && !label.ssid[0] && !label.password[0]);
    }
    failed=0;
    open_direct();
    direct_label_t prev=direct.label;
    assert(!net_link_enter(net_generation()-1,true,false));
    tick+=599999;assert(radio());tick++;stopped(); /* including clock rollover */
    open_direct();assert(strcmp(prev.password,direct.label.password));
    tick+=599999;
    assert(net_link_enter(net_generation(),false,false));net_link_leave();
    tick++;stopped(); /* enrollment is not a paired heartbeat */
    open_direct();
    for(int i=0;i<3;i++){
        tick+=590000;assert(radio());
        assert(net_link_enter(net_generation(),true,false));net_link_leave();
    }
    tick+=30000;stopped(); /* a dashboard alone cannot keep AP on indefinitely */
    open_direct();
    tick+=400000;assert(net_link_enter(net_generation(),true,true));
    tick+=1800000;assert(radio());net_link_leave();tick+=119999;assert(radio());tick++;stopped();
    open_direct();
    assert(net_link_enter(net_generation(),true,true));
    net_direct_stop();assert(radio() && ap && net_link_online());
    assert(net_direct_view(NULL)==DIRECT_STOPPING && !net_link_enter(net_generation(),true,true));
    net_link_leave();stopped();
    model_t m={.view=DIRECT_OPTIONS,.direct_begin=true};
    assert(direct_panel(&m,true) && !direct_paint(&m) && radio());
    assert(direct_panel(&m,true) && m.view==OWNER_REQUEST && m.via_direct && m.manage_open);
    assert(direct_paint(&m) && !strcmp(direct.label.password,m.hotspot.password));
    m.owner_code=1;assert(direct_paint(&m) && !m.hotspot.password[0] && m.clean_request);
    m.owner_code=0;assert(direct_paint(&m));
    tick+=600000;stopped();
    assert(direct_panel(&m,true) && direct_paint(&m) && m.owner_deny && !m.via_direct &&
        m.view==DIRECT_OPTIONS && !m.hotspot.password[0]);
    standby_tests();
    puts("PASS direct AP, 12 faults, rollover, password redraw, enrollment, idle and hard bounds, protected file/OTA, station retry");
    return 0;
}
