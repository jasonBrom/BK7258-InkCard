#include <common/bk_include.h>
#include <components/bluetooth/bk_ble.h>
#include <components/bluetooth/bk_dm_bluetooth.h>
#include <components/event.h>
#include <components/netif.h>
#include <modules/wifi.h>
#include <os/os.h>
#include <string.h>
#include "bk_ef.h"
#include "connectivity.h"
#include "input_power.h"
#include "net_protocol.h"
#include "phone_air.h"
#include "bthome.h"
#include "ink_beacon.h"

/* Control frames work with the mandatory 23-byte ATT MTU. A single physically
 * approved connection may submit one authenticated Wi-Fi configuration.
 * Neither SSIDs nor passphrases ever appear in the readable attributes. */
enum { PROFILE = 10, NONE = 255, STATUS = 2, CCCD = 3, COMMAND = 5, KEY_FIRST = 7, AIR_DETAIL = 15, LAB_VALUE = 17, NET_LAB = 7 };
enum { JOIN_MS = 35000, PAIR_MS = 120000, LINK_MS = 300000, RETRY_MS = 60000 };
#define WIFI_SLOT "ink.wlan.v1"
#define UUID(n) {0xb1,0x55,0x7e,0xb7,0x68,0xa7,0xa2,0x94,0xa5,0x45,0x86,0x63,n,0x00,0xa8,0x52}
#define READABLE BK_BLE_PERM_SET(RD, ENABLE)
#define WRITABLE BK_BLE_PERM_SET(WRITE_REQ, ENABLE)
#define BY_APP (BK_BLE_PERM_SET(RI, ENABLE) | BK_BLE_PERM_SET(UUID_LEN, UUID_128))
#define CHAR_DECL {{0x03,0x28}, READABLE, 0, 0}
static ble_attm_desc_t attributes[] = {
    /* Primary Service declaration. The service value is database.uuid. */
    {{0x00,0x28}, READABLE, 0, 0},
    CHAR_DECL, {UUID(1), READABLE | BK_BLE_PERM_SET(NTF, ENABLE), BY_APP, 20},
    {{0x02,0x29}, READABLE | WRITABLE, 0, 2},
    CHAR_DECL, {UUID(2), WRITABLE, BY_APP, 20},
    CHAR_DECL, {UUID(3), READABLE, BY_APP, 17},
    CHAR_DECL, {UUID(4), READABLE, BY_APP, 17},
    CHAR_DECL, {UUID(5), READABLE, BY_APP, 17},
    CHAR_DECL, {UUID(6), READABLE, BY_APP, 17},
    CHAR_DECL, {UUID(7), READABLE, BY_APP, 20},
    CHAR_DECL, {UUID(8), READABLE | WRITABLE | BK_BLE_PERM_SET(WRITE_COMMAND, ENABLE), BY_APP, 244}
};
_Static_assert(LAB_VALUE+1 == sizeof(attributes)/sizeof(attributes[0]),"BLE value index");
static struct bk_ble_db_cfg database = {
    .prf_task_id = PROFILE, .uuid = UUID(0),
    .att_db_nb = sizeof(attributes) / sizeof(attributes[0]),
    .att_db = attributes, .svc_perm = BK_BLE_PERM_SET(SVC_UUID_LEN, UUID_128)
};
static uint8_t advertising[] = {
    2, 1, 6, 8, 9, 'I','n','k','C','a','r','d',
    17, 7, 0xb1,0x55,0x7e,0xb7,0x68,0xa7,0xa2,0x94,0xa5,0x45,0x86,0x63,0,0,0xa8,0x52
};

static beken_mutex_t guard;
static beken_semaphore_t wake, done;
static beken_thread_t worker_id;
static volatile int command_status;
static volatile bool ready;
static unsigned forgetting;
/* This SDK exposes init/deinit but no status getter in the AP library.
 * Only the radio worker owns the Bluetooth host lifecycle. */
static bool bluetooth_on, advertising_started;
static ink_beacon_config_t beacon_config;
void net_beacon(uint8_t mode,uint16_t mv,uint8_t power,const elevation_t *z)
{
    if(!ready)return;
    rtos_lock_mutex(&guard);
    bool changed=mode!=beacon_config.mode;
    beacon_config=ink_beacon_settings(mode,mv,power,z);
    rtos_unlock_mutex(&guard);
    if(changed)rtos_set_semaphore(&wake);
}

/* The BLE callback only copies small packets. ECC, flash and Wi-Fi calls
 * execute on the worker and never block the Bluetooth host or UI thread. */
static struct {
    uint8_t phase, wifi, conn, error;
    bool pending, subscribed, notify, submitted, got_ip, disconnected;
    uint32_t deadline, epoch, advertised_epoch;
    phone_air_t air;
    ink_session_t crypto;
    ink_packet_t packet;
} state = {.conn = NONE};

static bool expired(uint32_t now, uint32_t deadline)
{
    return (int32_t)(now - deadline) >= 0;
}

static void lab_clear(void);
static void close_session(void)
{
    lab_clear();
    state.phase = NET_OFFLINE;
    state.air = (phone_air_t){0};
    state.epoch++;
    state.pending = state.submitted = state.subscribed = state.notify = false;
    ink_wipe(&state.packet, sizeof(state.packet));
    ink_wipe(&state.crypto, sizeof(state.crypto));
}

static bool active(uint8_t connection)
{
    return state.phase && connection != NONE && state.conn == connection &&
           !expired(rtos_get_time(), state.deadline);
}

#include "lab_ble.inc"
static void status_packet(uint8_t out[20])
{
    memset(out, 0, 20);
    out[0] = 1;
    out[1] = state.phase;
    out[18] = state.error;
    if (state.phase != NET_LINKED) return;
    out[2] = state.wifi;
    out[3] = state.submitted << 2;
    phone_status(&state.air,true,rtos_get_time(),out);
}

static unsigned read_data(const ble_read_req_t *req, uint8_t out[20])
{
    if (!active(req->conn_idx)) return 0;
    if (state.phase==NET_LAB) {
        if(req->att_idx!=LAB_VALUE)return 0;
        unsigned n=lab_read(out);
        return n?n:2;
    }
    if (req->att_idx == STATUS) {
        status_packet(out);
        return 20;
    }
    if (req->att_idx == AIR_DETAIL)
        return phone_detail(&state.air,state.phase==NET_LINKED,rtos_get_time(),out);
    if (req->att_idx == CCCD) {
        out[0] = state.subscribed;
        out[1] = 0;
        return 2;
    }
    if (state.phase < NET_CONFIRM || req->att_idx < KEY_FIRST || req->att_idx > KEY_FIRST + 6 ||
        (req->att_idx - KEY_FIRST) % 2) return 0;
    unsigned offset = NET_CHUNK * ((req->att_idx - KEY_FIRST) / 2);
    unsigned len = NET_POINT - offset;
    if (len > NET_CHUNK) len = NET_CHUNK;
    memcpy(out, state.crypto.point + offset, len);
    return len;
}

static void write_data(const ble_write_req_t *req)
{
    if (!active(req->conn_idx) || !req->value || !req->len) return;
    if(state.phase==NET_LAB){
        if(req->att_idx==LAB_VALUE)lab_write(req->value,req->len);
        return;
    }
    if (req->att_idx == CCCD && req->len == 2) {
        state.subscribed = req->value[0] == 1 && !req->value[1];
        state.notify = state.subscribed;
        return;
    }
    if (req->att_idx != COMMAND || state.pending || state.submitted) return;
    uint8_t kind = req->value[0];
    if ((kind == 1 && state.phase != NET_PAIRING) ||
        (kind == 2 && state.phase != NET_LINKED)) return;
    if (!ink_append(&state.packet, req->value, req->len)) {
        state.error = 1;
        return;
    }
    if (state.packet.used == state.packet.size) {
        state.pending = true;
        rtos_set_semaphore(&wake);
    }
}

static void completed(ble_cmd_t cmd, ble_cmd_param_t *result)
{
    (void)cmd;
    command_status = result->status;
    rtos_set_semaphore(&done);
}

static void ble_event(ble_notice_t evt, void *arg)
{
    if (!arg) return;
    switch (evt) {
    case BLE_5_CREATE_DB: {
        const ble_create_db_t *db = arg;
        if (db->prf_id == PROFILE) {
            command_status = db->status;
            rtos_set_semaphore(&done);
        }
        break;
    }
    case BLE_5_CONNECT_EVENT: {
        const ble_conn_ind_t *conn = arg;
        rtos_lock_mutex(&guard);
        bool allowed = (state.phase == NET_PAIRING || state.phase == NET_LAB) && state.conn == NONE &&
                       state.advertised_epoch == state.epoch &&
                       !expired(rtos_get_time(), state.deadline);
        if (allowed) state.conn = conn->conn_idx;
        rtos_unlock_mutex(&guard);
        if (!allowed) bk_ble_disconnect(conn->conn_idx);
        break;
    }
    case BLE_5_DISCONNECT_EVENT: {
        const ble_discon_ind_t *conn = arg;
        rtos_lock_mutex(&guard);
        if (state.conn == conn->conn_idx) {
            close_session();
            state.conn = NONE;
            rtos_set_semaphore(&wake);
        }
        rtos_unlock_mutex(&guard);
        break;
    }
    case BLE_5_ATT_INFO_REQ: {
        ble_att_info_req_t *req = arg;
        if (req->prf_id == PROFILE) {
            req->length = req->att_idx == CCCD ? 2 : req->att_idx==LAB_VALUE ? 244 : 20;
            req->status = req->att_idx == COMMAND || req->att_idx == LAB_VALUE || req->att_idx == CCCD ? 0 : 3;
        }
        break;
    }
    case BLE_5_WRITE_EVENT: {
        const ble_write_req_t *req = arg;
        if (req->prf_id != PROFILE) break;
        rtos_lock_mutex(&guard);
        write_data(req);
        rtos_unlock_mutex(&guard);
        break;
    }
    case BLE_5_READ_EVENT: {
        const ble_read_req_t *req = arg;
        uint8_t bytes[20] = {0};
        if (req->prf_id != PROFILE) break;
        rtos_lock_mutex(&guard);
        unsigned len = read_data(req, bytes);
        rtos_unlock_mutex(&guard);
        bk_ble_read_response_value(req->conn_idx, len, bytes, req->prf_id, req->att_idx);
        break;
    }
    default: break;
    }
}

static bool await_result(int start)
{
    return start == BK_OK && rtos_get_semaphore(&done, 4000) == BK_OK && command_status == 0;
}

static bool start_ble(uint8_t *passive,unsigned count)
{
    ble_adv_param_t parameters = {
        .chnl_map = 7, .adv_intv_min = 120, .adv_intv_max = 160,
        .own_addr_type = OWN_ADDR_TYPE_PUBLIC_ADDR, .adv_prop = 3,
        .prim_phy = 1, .second_phy = 1
    };
    if(passive){
        parameters.adv_prop=0;
        parameters.adv_intv_min=1200;
        parameters.adv_intv_max=1600;
    }
    if (bk_bluetooth_init() != BK_OK) return false;
    bluetooth_on = true;
    bk_ble_set_notice_cb(ble_event);
    rtos_get_semaphore(&done, BEKEN_NO_WAIT);
    advertising_started =
        (passive || await_result(bk_ble_create_db(&database))) &&
        await_result(bk_ble_create_advertising(0, &parameters, completed)) &&
        await_result(bk_ble_set_adv_data(0,passive?passive:advertising,passive?count:sizeof advertising,completed)) &&
        await_result(bk_ble_start_advertising(0, 0, completed));
    return advertising_started;
}

static void stop_ble(uint8_t conn)
{
    if (!bluetooth_on) return;
    if (conn != NONE) bk_ble_disconnect(conn);
    else if (advertising_started) await_result(bk_ble_stop_advertising(0, completed));
    advertising_started = false;
    if (bk_bluetooth_deinit() == BK_OK) bluetooth_on = false;
}

/* The listener may have been serving USB or BLE throughout a DHCP change. */
static uint32_t ipv4_generation;
uint32_t net_generation(void){return __atomic_load_n(&ipv4_generation,__ATOMIC_ACQUIRE);}

static int wifi_event(void *arg, event_module_t module, int id, void *data)
{
    (void)arg;
    bool got = module == EVENT_MOD_NETIF && id == EVENT_NETIF_GOT_IP4 && data &&
               ((netif_event_got_ip4_t *)data)->netif_if == NETIF_IF_STA;
    bool lost = module == EVENT_MOD_WIFI && id == EVENT_WIFI_STA_DISCONNECTED;
    if (got || lost) {
        __atomic_add_fetch(&ipv4_generation,1,__ATOMIC_RELEASE);
        rtos_lock_mutex(&guard);
        state.got_ip = got;
        state.disconnected = lost;
        rtos_unlock_mutex(&guard);
        rtos_set_semaphore(&wake);
    }
    return BK_OK;
}

static void set_wifi(uint8_t status)
{
    rtos_lock_mutex(&guard);
    state.wifi = status;
    state.notify = true;
    rtos_unlock_mutex(&guard);
}

#include "direct.inc"
#include "wlan_idle.inc"

static bool start_wifi(const ink_wifi_t *wifi)
{
    wifi_sta_config_t cfg = {0};
    (void)station_stop();
    memcpy(cfg.ssid, wifi->ssid, sizeof(wifi->ssid));
    memcpy(cfg.password, wifi->pass, sizeof(wifi->pass));
    rtos_lock_mutex(&guard);
    state.got_ip = state.disconnected = false;
    rtos_unlock_mutex(&guard);
    bool ok = bk_wifi_sta_set_config(&cfg) == BK_OK && bk_wifi_sta_start() == BK_OK;
    if(ok)station_may_run=true;
    ink_wipe(&cfg, sizeof(cfg));
    return ok;
}

static bool process_command(ink_wifi_t *candidate)
{
    ink_packet_t packet;
    ink_session_t session;
    ink_wifi_t decoded = {0};
    rtos_lock_mutex(&guard);
    if (!state.pending || !active(state.conn)) {
        rtos_unlock_mutex(&guard);
        return false;
    }
    uint32_t epoch = state.epoch;
    packet = state.packet;
    session = state.crypto;
    rtos_unlock_mutex(&guard);
    bool exchange = packet.instruction == 1;
    bool ok = exchange ? ink_exchange(packet.bytes, &session) :
                         ink_decrypt(session.key, &packet, &decoded);
    rtos_lock_mutex(&guard);
    bool same_link = state.epoch == epoch && active(state.conn);
    if (same_link) {
        state.pending = false;
        ink_wipe(&state.packet, sizeof(state.packet));
        if (!ok) {
            state.error = 2;
            close_session();
        } else if (exchange) {
            state.crypto = session;
            state.phase = NET_CONFIRM;
            state.error = 0;
        } else {
            *candidate = decoded;
            state.submitted = true;
            ink_wipe(state.crypto.key, NET_KEY);
            state.wifi = NET_JOINING;
        }
        state.notify = true;
    }
    rtos_unlock_mutex(&guard);
    ink_wipe(&session, sizeof(session));
    ink_wipe(&packet, sizeof(packet));
    ink_wipe(&decoded, sizeof(decoded));
    return same_link && ok && !exchange;
}

static bool current_network(const ink_wifi_t *wifi)
{
    wifi_link_status_t info = {0};
    bool ok = bk_wifi_sta_get_link_status(&info) == BK_OK &&
              (info.state == WIFI_LINKSTATE_STA_CONNECTED || info.state == WIFI_LINKSTATE_STA_GOT_IP) &&
              strncmp(info.ssid, wifi->ssid, sizeof(info.ssid)) == 0;
    ink_wipe(&info, sizeof(info));
    return ok;
}

static void network_worker(void *arg)
{
    (void)arg;
    ink_wifi_t saved = {0}, candidate = {0};
    bool known = bk_get_env_enhance(WIFI_SLOT, &saved, sizeof(saved)) == (int)sizeof(saved) &&
                 ink_wifi_valid(&saved);
    bool running = false, joining = false, testing = false,beacon_running=false;
    uint8_t broadcast_data[31],sequence=0,beacon_page=0,prior_mode=BEACON_OFF;
    uint32_t next_beacon=0;
    bool beacon_wait=false,was_needed=false,was_direct=false,allowed=false;
    uint32_t retry_at = rtos_get_time(), join_until = 0;
    for (;;) {
        uint32_t now = rtos_get_time();
        rtos_lock_mutex(&guard);
        if (state.phase && expired(now, state.deadline)) close_session();
        bool needed = state.phase != NET_OFFLINE;
        ink_beacon_config_t cfg=beacon_config;
        bool beacon=cfg.mode && !needed;
        uint32_t epoch = state.epoch;
        bool restart = running && state.advertised_epoch != epoch;
        if (needed && !running) state.advertised_epoch = epoch;
        uint8_t conn = state.conn;
        bool got = state.got_ip, lost = state.disconnected;
        state.got_ip = state.disconnected = false;
        bool notify = state.notify && state.subscribed && active(conn);
        uint8_t report[20];
        if (notify) status_packet(report);
        state.notify = false;
        rtos_unlock_mutex(&guard);

        if(beacon_running && !beacon){
            stop_ble(NONE);beacon_running=false;
        }
        if(!beacon || cfg.mode!=prior_mode){beacon_wait=false;beacon_page=0;}
        prior_mode=cfg.mode;
        if(beacon && !running && (!beacon_wait || expired(now,next_beacon))){
            /* The radio worker is the only owner of both advertising
             * modes. Do not run pairing and a public beacon in parallel. */
            env_report_t latest={0};
            bool have=monitor_get(&latest);
            const env_report_t *sample=have?&latest:NULL;
            bool extended=cfg.mode==BEACON_INKCARD;
            unsigned count=extended?ink_home_ad(broadcast_data,sample,rtos_get_time(),&cfg,beacon_page,sequence):
                ink_bthome(broadcast_data,sample,rtos_get_time(),cfg.mv,sequence);
            bool ok=false;
            if(count){
                if(beacon_running){
                    ok=await_result(bk_ble_set_adv_data(0,broadcast_data,count,completed));
                }else ok=start_ble(broadcast_data,count);
            }
            if(!ok && bluetooth_on)stop_ble(NONE);
            if(ok!=beacon_running)
                BK_LOGI("ink","BEACON=%u,%u,%u\r\n",cfg.mode,(unsigned)ok,count);
            if(ok){
                sequence++;
                if(extended)beacon_page=(beacon_page+1u)%3u;
            }else beacon_page=0;
            uint32_t interval=extended?((cfg.power&1)?4000u:8000u):10000u;
            beacon_running=ok;beacon_wait=true;next_beacon=rtos_get_time()+(ok?interval:5000u);
        }
        if (needed && !running) {
            running = start_ble(NULL,0);
            if (!running) {
                stop_ble(NONE);
                rtos_lock_mutex(&guard);
                if (state.epoch == epoch) {
                    close_session();
                    state.error = 3;
                }
                rtos_unlock_mutex(&guard);
            }
        } else if (running && (!needed || restart)) {
            stop_ble(conn);
            rtos_lock_mutex(&guard);
            state.conn = NONE;
            rtos_unlock_mutex(&guard);
            running = false;
        } else if (running && notify) {
            bk_ble_send_noti_value(conn, sizeof(report), report, PROFILE, STATUS);
        }

        bool hotspot=direct_worker(&joining,testing,&retry_at);
        if(needed!=was_needed || hotspot!=was_direct)wake_listener();
        was_needed=needed;was_direct=hotspot;
        if(hotspot){
            rtos_get_semaphore(&wake,needed || beacon || beacon_running?250u:500u);
            continue;
        }
        if (__atomic_load_n(&forgetting,__ATOMIC_ACQUIRE)==1) {
            /* The worker owns both in-flight and persisted profiles. An all-zero
             * record cannot pass ink_wifi_valid. Flash wear levelling may leave
             * older copies, so this implements forget, not secure erasure. */
            known=joining=testing=false;
            ink_wipe(&saved,sizeof(saved));
            ink_wipe(&candidate,sizeof(candidate));
            (void)station_stop();
            bool ok=bk_set_env_enhance(WIFI_SLOT,&saved,sizeof(saved))==EF_NO_ERR;
            set_wifi(NET_OFFLINE);
            __atomic_store_n(&forgetting,ok?2u:3u,__ATOMIC_RELEASE);
            continue;
        }
        bool request = process_command(&candidate);
        bool wanted=station_policy(&joining,testing || request);
        now = rtos_get_time();
        if(wanted && !allowed)retry_at=now;
        allowed=wanted;
        if (request || (wanted && known && !net_online() && !joining && expired(now, retry_at))) {
            testing = request;
            set_wifi(NET_JOINING);
            joining = true;
            join_until = now + JOIN_MS;
            if (!start_wifi(testing ? &candidate : &saved)) join_until = now;
            got = lost = false;
        }
        if (got && joining && current_network(testing ? &candidate : &saved)) {
            if (testing) {
                bool persisted = bk_set_env_enhance(WIFI_SLOT, &candidate, sizeof(candidate)) == EF_NO_ERR;
                rtos_lock_mutex(&guard);
                state.error = persisted ? 0 : 4;
                rtos_unlock_mutex(&guard);
                if (persisted) {
                    saved = candidate;
                    known = true;
                }
                ink_wipe(&candidate, sizeof(candidate));
            }
            joining = testing = false;
            set_wifi(NET_ONLINE);
            /* Resume the foreground as soon as the STA has an address.
             * It can finish any pending upload without a polling timer. */
            controls_notify();
            wake_listener();
        } else if (joining && expired(now, join_until)) {
            (void)station_stop();
            if (testing) {
                rtos_lock_mutex(&guard);
                state.error = 5;
                rtos_unlock_mutex(&guard);
            }
            ink_wipe(&candidate, sizeof(candidate));
            retry_at = now + (testing ? 5000 : RETRY_MS);
            joining = testing = false;
            set_wifi(NET_ERROR);
        } else if (lost && !joining && net_online()) {
            set_wifi(NET_OFFLINE);
            retry_at = now + 2500;
        }
        uint32_t wait = BEKEN_WAIT_FOREVER;
        rtos_lock_mutex(&guard);
        if (state.phase) wait = 500;
        /* A passive advertisement repeats in the controller. Only a
         * payload deadline, mode change or management event needs the AP. */
        now=rtos_get_time();
        if(beacon && beacon_wait && !state.phase)
            wait=expired(now,next_beacon)?1u:next_beacon-now;
        if((beacon && !beacon_wait) || cfg.mode!=beacon_config.mode || (state.phase && beacon_running))wait=1u;
        if(station_may_run && !wanted && wait>2000u)wait=2000u;
        if(!station_requested && wanted && wait>1000u)wait=1000u;
        if(was_needed!=(state.phase!=NET_OFFLINE))wait=1u;
        if (joining || (wanted && known && state.wifi != NET_ONLINE)) {
            uint32_t next = joining ? join_until : retry_at;
            uint32_t until = expired(now, next) ? 1 : next - now;
            if (until < wait) wait = until;
        }
        if (state.notify || state.pending || running != (state.phase != 0)) wait = 1;
        rtos_unlock_mutex(&guard);
        rtos_get_semaphore(&wake, wait);
    }
}

void net_init(bool allow_wifi)
{
    if (guard) return;
    station_requested=allow_wifi;
    if (rtos_init_mutex(&guard) || rtos_init_semaphore(&wake, 1) || rtos_init_semaphore(&done, 1))
        return;
    if (bk_event_register_cb(EVENT_MOD_WIFI, EVENT_WIFI_STA_DISCONNECTED, wifi_event, NULL) ||
        bk_event_register_cb(EVENT_MOD_NETIF, EVENT_NETIF_GOT_IP4, wifi_event, NULL))
        return;
    ready = rtos_create_thread(&worker_id, BEKEN_DEFAULT_WORKER_PRIORITY, "ink_radio",
                               network_worker, 8192, NULL) == BK_OK;
}

bool net_mac(uint8_t mac[6])
{
    return ready && bk_wifi_sta_get_mac(mac)==BK_OK;
}

void net_forget(void)
{
    if (!ready) {__atomic_store_n(&forgetting,3u,__ATOMIC_RELEASE);return;}
    net_cancel();
    net_direct_stop();
    __atomic_store_n(&forgetting,1u,__ATOMIC_RELEASE);
    rtos_set_semaphore(&wake);
}

int net_forget_state(void)
{
    return (int)__atomic_load_n(&forgetting,__ATOMIC_ACQUIRE);
}

void net_pair(void)
{
    if (!ready) return;
    rtos_lock_mutex(&guard);
    if (!direct_running(direct.mode) && (!state.phase || state.phase==NET_LAB) && state.conn == NONE) {
        close_session();
        state.phase = NET_PAIRING;
        state.error = 0;
        state.deadline = rtos_get_time() + PAIR_MS;
    }
    rtos_unlock_mutex(&guard);
    rtos_set_semaphore(&wake);
}

void net_cancel(void)
{
    if (!ready) return;
    rtos_lock_mutex(&guard);
    close_session();
    rtos_unlock_mutex(&guard);
    rtos_set_semaphore(&wake);
}

void net_confirm(unsigned code)
{
    if (!ready) return;
    rtos_lock_mutex(&guard);
    if (state.phase == NET_CONFIRM && active(state.conn) && state.crypto.code == code) {
        state.phase = NET_LINKED;
        state.deadline = rtos_get_time() + LINK_MS;
        state.notify = true;
    }
    rtos_unlock_mutex(&guard);
    rtos_set_semaphore(&wake);
}

int net_state(void)
{
    if (!ready) return NET_ERROR;
    rtos_lock_mutex(&guard);
    int result = (state.phase && state.phase!=NET_LAB) ? state.phase : state.wifi;
    if (!state.phase && (state.error == 2 || state.error == 3)) result = NET_ERROR;
    /* A successful fallback to the previously stored WLAN must not appear
     * to confirm the new submission on the e-paper pairing screen. */
    if (state.phase == NET_LINKED && state.submitted)
        result = state.error == 5 ? NET_ERROR : state.wifi;
    rtos_unlock_mutex(&guard);
    return result;
}

unsigned net_code(void)
{
    if (!ready) return 0;
    rtos_lock_mutex(&guard);
    unsigned result = state.crypto.code;
    rtos_unlock_mutex(&guard);
    return result;
}

bool net_online(void)
{
    if (!guard) return false;
    rtos_lock_mutex(&guard);
    bool status = state.wifi == NET_ONLINE;
    rtos_unlock_mutex(&guard);
    return status;
}

bool net_app_linked(void)
{
    if (!ready) return false;
    rtos_lock_mutex(&guard);
    bool status = state.phase == NET_LINKED && active(state.conn);
    rtos_unlock_mutex(&guard);
    return status;
}

bool net_pair_active(void)
{
    if (!ready) return false;
    rtos_lock_mutex(&guard);
    bool status = state.phase != NET_OFFLINE && state.phase!=NET_LAB;
    rtos_unlock_mutex(&guard);
    return status;
}

static void publish_air(const env_report_t *report,bool raw,uint16_t mv,uint8_t supply)
{
    /* Never wait on the sensor mutex from a GATT callback or while
     * holding the radio lock. Recheck authorization after the snapshot. */
    rtos_lock_mutex(&guard);
    bool send=state.phase==NET_LINKED && active(state.conn) &&
        phone_update(&state.air,report,raw,mv,raw?state.air.power:supply,rtos_get_time());
    if (send) state.notify=true;
    rtos_unlock_mutex(&guard);
    if (send) rtos_set_semaphore(&wake);
}

void net_live(uint16_t mv,uint8_t supply)
{
    if (!ready) return;
    if (monitor_enabled()) {
        env_report_t latest;
        bool ok=monitor_get(&latest);
        publish_air(ok?&latest:NULL,false,mv,supply);
    } else {
        rtos_lock_mutex(&guard);
        if (state.phase==NET_LINKED && active(state.conn)) {
            state.air.power=supply&3;
            state.air.mv=mv;
        }
        rtos_unlock_mutex(&guard);
    }
}
void net_publish(const reading_t *sample, uint16_t mv)
{
    /* Fallback when the LP service failed to start. Its uncalibrated
     * reading may be shown briefly and must never create an air index. */
    if (!ready || !sample || monitor_enabled()) return;
    env_report_t e={.env=*sample,.published=rtos_get_time(),.climate=CLIMATE_OK};
    publish_air(&e,true,mv,0);
}
