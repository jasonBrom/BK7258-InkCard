/* Called only by ink_radio after direct_worker. The check and revocation
 * are under the same mutex as net_link_enter, so either an authenticated
 * session wins or a new client observes NET_OFFLINE. Never forget pairing. */
static bool station_requested;
static void (*listener_notify)(void);
void net_wifi_request(bool enabled)
{
    if(!ready)return;
    rtos_lock_mutex(&guard);
    bool change=station_requested!=enabled;
    station_requested=enabled;
    rtos_unlock_mutex(&guard);
    if(change)rtos_set_semaphore(&wake);
}
bool net_wifi_serving(void)
{
    if(!ready)return false;
    rtos_lock_mutex(&guard);
    /* A pending stop must never renew its own Wi-Fi grace period. */
    bool busy=direct.session;
    rtos_unlock_mutex(&guard);
    return busy;
}
void net_watch_listener(void (*notify)(void))
{
    if(!ready)return;
    rtos_lock_mutex(&guard);
    listener_notify=notify;
    rtos_unlock_mutex(&guard);
    if(notify)notify();
}
static void wake_listener(void)
{
    rtos_lock_mutex(&guard);
    void (*notify)(void)=listener_notify;
    rtos_unlock_mutex(&guard);
    if(notify)notify();
}
static bool station_policy(bool *joining,bool testing)
{
    rtos_lock_mutex(&guard);
    bool wanted=station_requested || testing || direct.session ||
        (state.phase!=NET_OFFLINE && state.phase!=NET_LAB);
    bool stop=!wanted && (station_may_run || *joining ||
        state.wifi==NET_ONLINE || state.wifi==NET_JOINING);
    if(!wanted){
        if(stop){
            __atomic_add_fetch(&ipv4_generation,1,__ATOMIC_RELEASE);
        }
        state.wifi=NET_OFFLINE;
        state.got_ip=state.disconnected=false;
        *joining=false;
    }
    rtos_unlock_mutex(&guard);
    if(stop){
        (void)station_stop();
        wake_listener();
    }
    return wanted;
}
