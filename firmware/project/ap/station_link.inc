/* Only ink_radio owns this flag. An IPv4 loss changes the public status
 * to NET_OFFLINE before the STA driver has necessarily stopped scanning.
 * Keep that fact separate from a real authenticated network session. */
static bool station_may_run;
static bool station_stop(void)
{
    station_may_run=bk_wifi_sta_stop()!=BK_OK;
    return !station_may_run;
}

/* A LAN transfer keeps the station awake only after authentication.
 * Use the same lock as station_policy when acquiring or revoking a lease. */
static bool lan_session;

bool net_link_enter(uint32_t generation)
{
    if(!ready)return false;
    rtos_lock_mutex(&guard);
    bool ok=!lan_session && generation==net_generation() && state.wifi==NET_ONLINE;
    if(ok)lan_session=true;
    rtos_unlock_mutex(&guard);
    return ok;
}

void net_link_leave(void)
{
    rtos_lock_mutex(&guard);
    lan_session=false;
    rtos_unlock_mutex(&guard);
    rtos_set_semaphore(&wake);
}
