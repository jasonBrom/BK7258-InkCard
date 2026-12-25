#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <assert.h>
enum { BK_OK, NET_ONLINE, NET_LAB, NET_OFFLINE, NET_JOINING };
static int ready=1,guard,wake,failed;
static bool joining;
static uint32_t ipv4_generation;
static struct { int phase,wifi;bool got_ip,disconnected; } state;
static void rtos_lock_mutex(int *p){assert(p==&guard && !*p);*p=1;}
static void rtos_unlock_mutex(int *p){assert(p==&guard && *p);*p=0;}
static void rtos_set_semaphore(int *p){assert(!guard);*p=1;}
static uint32_t net_generation(void){return ipv4_generation;}
static int bk_wifi_sta_stop(void){assert(!guard);return failed==4;}
#include "station_link.inc"
#include "wlan_idle.inc"
static unsigned notifications;
static void notify(void){assert(!guard);notifications++;}
static void standby_tests(void)
{
    state.phase=NET_OFFLINE;state.wifi=NET_ONLINE;
    net_watch_listener(notify);assert(notifications==1);
    net_wifi_request(true);assert(wake);
    wake=0;net_wifi_request(true);assert(!wake);
    assert(net_link_enter(net_generation()));
    assert(!net_link_enter(net_generation()));
    net_wifi_request(false);
    assert(station_policy(&joining,false) && net_wifi_serving() && (state.wifi==NET_ONLINE));
    net_link_leave();
    uint32_t old=net_generation();
    failed=4;
    assert(!station_policy(&joining,false) && !net_wifi_serving() && !(state.wifi==NET_ONLINE));
    assert(station_may_run);
    /* Interleave the foreground governor between the failed stop and
     * its retry. Only an authenticated session may extend the lease. */
    net_wifi_request(net_wifi_serving());
    assert(!station_requested);
    assert(!net_link_enter(old) && notifications==2);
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
int main(void)
{
    standby_tests();
    return 0;
}
