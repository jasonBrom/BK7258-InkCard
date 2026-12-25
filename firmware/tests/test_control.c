/* Single-threaded event-loop simulation. Exercise the real command parser,
 * frame ownership, cancellation, persistence, stale telemetry and consent. */
#define INK_WINDOW_SAVES
#include "ui_fixtures.h"
#include "bthome.h"
void bk_reboot(void);
#include "control.c"
#include "profile_store.inc"
#include "home_mock.inc"
#include "panel_store.inc"
void controls_profile(bool reverse,unsigned ms){(void)reverse;(void)ms;}

static void check_pack(const uint8_t *payload,unsigned n,const uint8_t *original,unsigned size,unsigned stride)
{
    uint8_t result[COVER_LIMIT];
    unsigned got=0;
    assert(n<size && size<=sizeof result);
    for(unsigned i=0;i<n;){
        unsigned code=payload[i++],run=code<128?code+1:257-code;
        assert(code!=128 && run<=size-got);
        if(code<128){assert(i+run<=n);memcpy(result+got,payload+i,run);i+=run;}
        else{assert(i<n);memset(result+got,payload[i++],run);}
        got+=run;
    }
    assert(got==size);
    for(unsigned i=stride;i<size;i++)result[i]^=result[i-stride];
    assert(!memcmp(result,original,size));
}
static void jacket_codec(void)
{
    uint8_t raw[48*400],packed[sizeof raw+1];
    unsigned cases=0,seed=42;
    memset(raw,0x55,202);
    unsigned len=jacket_pack(packed,raw,202,2);
    const uint8_t known[]={1,85,85,129,0,185,0};
    assert(len==sizeof known && !memcmp(known,packed,len));
    assert(!jacket_pack(packed,raw,0,0) && !jacket_pack(packed,raw,3,2));
    for(unsigned pitch=1;pitch<=48;pitch++)for(unsigned h=1;h<=400;h+=19){
        unsigned n=pitch*h;
        for(unsigned i=0;i<n;i++){
            seed=1664525*seed+1013904223;
            raw[i]=i>=pitch && i%300>137?raw[i-pitch]:(uint8_t)(seed>>24);
        }
        packed[n]=0x5e;
        len=jacket_pack(packed,raw,n,pitch);
        assert(packed[n]==0x5e);
        if(len){check_pack(packed,len,raw,n,pitch);cases++;}
    }
    assert(cases>800);
}
static model_t m;
static uint32_t ms=10000,sensor=99;
static bool busy,failed,tf=true,freeze;
static unsigned rebooted,writes,ads,allocations;
static int answer;
static char installed[128];
static struct {char key[20];uint8_t data[100];int size;} ef[20];
static int env_index(const char *key){
    for(unsigned i=0;i<20;i++)if(!strcmp(key,ef[i].key) || !ef[i].key[0])return i;
    assert(0);return 0;
}
int bk_get_env_enhance(const char *k,void *p,int n){
    int i=env_index(k);if(ef[i].size!=n)return 0;memcpy(p,ef[i].data,n);return n;
}
int bk_set_env_enhance(const char *k,const void *p,int n){
    int i=env_index(k);assert(n<=100);
    strcpy(ef[i].key,k);ef[i].size=n;memcpy(ef[i].data,p,n);
    if(failed)ef[i].data[n-1]^=1;
    return 0;
}
void bk_reboot(void){rebooted++;}
uint32_t sensors_identity(void){return sensor;}
bool card_present(void){return tf;}
void *psram_malloc(size_t n){allocations++;return malloc(n);}
void psram_free(void *p){assert(allocations);allocations--;free(p);}
unsigned rtos_get_time(void){return ms;}
uint32_t rtos_enter_critical(void){return 1;}
void rtos_exit_critical(uint32_t t){assert(t==1);}
bool job_busy(void){return busy;}
bool net_lab_open(void){ads++;return true;}
uint32_t inference_builtin_id(void){return 42;}
bool inference_probe(const uint8_t *p,unsigned n,uint32_t *id){(void)p;(void)n;(void)id;return false;}
uint8_t storage_install_model(const uint8_t *p,unsigned n,uint32_t id,uint32_t epoch){
    (void)p;(void)n;(void)id;(void)epoch;assert(0);return 1;
}
static unsigned staged;
bool control_spool(char tmp[20],unsigned pos,const uint8_t *data,unsigned bytes,uint32_t epoch){
    assert(tf && epoch==fixture_epoch && bytes && staged==pos && data);
    strcpy(tmp,"1:/test.tmp");staged+=bytes;return true;
}
void control_spool_drop(const char *tmp,uint32_t epoch){(void)tmp;(void)epoch;staged=0;}
bool control_spool_finish(const char *tmp,const char *name,unsigned n,uint32_t epoch){
    assert(epoch==fixture_epoch && tmp[0] && name && staged==n);staged=0;return true;
}
bool control_card_write(const char *file,const uint8_t *bytes,unsigned n,uint32_t epoch){
    assert(!strcmp(file,"NFC.TXT") && epoch==fixture_epoch && n<sizeof installed);
    if(failed)return false;
    writes++;if(bytes)memcpy(installed,bytes,n);installed[n]=0;
    nfc_text=bytes?installed:NULL;return true;
}
static void pump(void){
    bool redraw=false;m.now=ms;control_tick(&m,!busy,&redraw);
    if(m.owner_code && answer && enrollment.pending){
        if(answer==1)m.owner_accept=true;else m.owner_deny=true;
    }
}
void controls_notify(void){if(!freeze)pump();}
energy_stats_t energy_stats(void){
    return (energy_stats_t){5,1,3,2890,30000,UINT64_C(0x10000abcd),21,10,1,2,4};
}
monitor_timing_t monitor_timing(void){
    return (monitor_timing_t){543,2,7100,123,1,7012};
}
void rtos_delay_milliseconds(unsigned t){ms+=freeze?1000:t;if(!freeze)pump();}
static uint8_t q[192],a[192];
static void start(unsigned op,unsigned kind,unsigned slot){
    memset(q,0,sizeof q);q[0]='D';q[1]=op;q[2]=kind;q[3]=slot;
}
static bool test_wired,test_active;
bool card_meter_active(void){return test_active;}
bool card_meter_start(void){test_active=true;return true;}
void card_meter_stop(void){test_active=false;}
uint32_t card_meter_poll(bool allow){test_active&=allow;return test_active?59000u:0u;}
static void ask(unsigned peer,unsigned err){
    memcpy(a,q,192);control_request(a,peer,test_wired);
    assert(a[0]=='D' && a[2]==q[1] && a[1]==err && a[3]==1);
}
static void enroll(int button,unsigned err){
    uint8_t k[65]={4,1},out[65],d[192]="PAIR-LINK-2";
    m.view=OWNER_REQUEST;m.manage_open=true;pump();assert(control_pairing());
    answer=button;
    control_register(d,k,0);
    assert(d[0]=='P' && d[1]==err && !control_pairing());
    if(!err){
        assert(!d[2] && control_peer(0,out) && !memcmp(out,k,65));
        assert(m.page==ENV_PAGE && m.view==ROOT);
    }else assert(!control_peer(0,out));
}
static void profile_test(void){
    profile_load(&m,ms);assert(!m.beacon && !m.height.reference_old);
    assert(height_reference(&m.height,HEIGHT_QNH,100321,++ms));
    profile_tick(&m);assert(profile_slot==0 && !m.height_write_failed);
    m.beacon_target=BEACON_BASIC;m.beacon_change=true;failed=true;
    assert(profile_tick(&m) && m.beacon_error && !m.beacon);
    failed=false;
    profile_load(&m,++ms);
    assert(m.height.reference==100321.f && m.height.reference_old && !m.beacon);
    m.beacon_target=BEACON_BASIC;m.beacon_change=true;assert(profile_tick(&m) && m.beacon==BEACON_BASIC && profile_slot==1);
    profile_load(&m,++ms);assert(!m.beacon && m.height.reference_type==HEIGHT_QNH);
    sensor++;profile_load(&m,++ms);assert(!m.beacon && m.height.reference_type==HEIGHT_STANDARD);
    sensor--;profile_load(&m,++ms);assert(!m.beacon);
    m.beacon_target=BEACON_INKCARD;m.beacon_change=true;
    assert(profile_tick(&m) && m.beacon==BEACON_INKCARD && !m.beacon_error);
    profile_load(&m,++ms);assert(!m.beacon && m.height.reference==100321.f);
    m.beacon_target=3;m.beacon_change=true;
    assert(profile_tick(&m) && m.beacon_error && !m.beacon);
    m.beacon_target=BEACON_BASIC;m.beacon_change=true;
    assert(profile_tick(&m) && m.beacon==BEACON_BASIC && !m.beacon_error);
    uint8_t ad[31]={0};
    mock_report=(env_report_t){.serial=22,.published=ms,.climate=CLIMATE_OK,
        .env={true,GAS_VALID,-125,4950,101300,93210}};
    const uint8_t wanted[]={2,1,6,4,8,'I','n','k',19,0x16,0xd2,0xfc,0x40,0,7,
        2,0x83,0xff,3,0x56,0x13,4,0xb4,0x8b,1,12,0x3c,0xf};
    assert(ink_bthome(ad,&mock_report,ms,3900,7)==sizeof wanted && !memcmp(ad,wanted,sizeof wanted));
    assert(ink_bthome(ad,&mock_report,ms,0,7)==sizeof wanted-3 && ad[8]==16);
    assert(!ink_bthome(ad,&mock_report,ms+15001,3900,7));
    mock_report.recovering=true;assert(!ink_bthome(ad,&mock_report,ms,3900,7));
    mock_report.recovering=false;
}
static void file_test(void){
    const char msg[]="https://example.org/ink";
    const unsigned n=sizeof msg-1;uint32_t crc=badge_crc32(msg,n);
    start(LIST,0,0);tf=false;ask(0,C_TF);tf=true;ask(0,0);
    fixture_tf_timeout=true;
    ask(0,C_IO);assert(a[88]=='T' && a[89]=='F' && a[90]==1);
    fixture_tf_timeout=false;
    ask(0,0);assert(!a[88] && !a[89] && !a[90]);
    start(PUT,TXT,1);ask(0,C_INPUT);
    start(PUT,AIR_LOG,0);ask(0,C_UNSUPPORTED);
    assert(control_media_idle());
    start(PUT,NFC_FILE,0);set32(q+8,n);set32(q+12,crc);ask(0,0);
    assert(!control_media_idle() && !control_pending());
    ask(1,C_OCCUPIED);
    q[1]=COMMIT;ask(0,C_FORMAT);
    q[1]=APPEND;ask(1,C_CHANGED);set32(q+4,1);ask(0,C_RANGE);set32(q+4,0);
    memcpy(q+16,msg,n);q[16]^=1;ask(0,0);q[1]=COMMIT;ask(0,C_FORMAT);assert(!writes);
    q[1]=PUT;ask(0,0);q[1]=APPEND;q[16]^=1;ask(0,0);ask(0,0);
    assert(le(a+4)==n);q[16]^=1;ask(0,C_RANGE);q[16]^=1;
    q[1]=COMMIT;fixture_epoch++;ask(0,C_CHANGED);assert(!writes);
    q[1]=PUT;ask(0,0);q[1]=APPEND;ask(0,0);q[1]=COMMIT;
    failed=true;ask(0,C_IO);failed=false;ask(0,0);assert(writes==1 && !strcmp(msg,nfc_text));
    q[1]=PUT;ask(0,C_OCCUPIED);q[1]=GET;ask(0,0);
    assert(le(a+8)==n && le(a+12)==crc);
    q[1]=FETCH;ask(0,0);assert(!memcmp(a+16,msg,n));
    q[1]=REMOVE;ask(0,C_INPUT);memcpy(q+16,"REMOVE",6);ask(0,0);
    assert(!nfc_text && writes==2 && !allocations);
    start(PUT,TXT,0);set32(q+8,1024);ask(0,0);
    q[1]=CLOSE;ask(1,C_OCCUPIED);ms+=120001;pump();assert(!allocations);
}
static void files_anywhere(void)
{
    m.status=1;m.mv=3900;m.page=HUB_PAGE;m.view=DIRECTORY;
    static uint8_t part[CONTROL_WINDOW];
    memset(part,'X',sizeof part);
    uint32_t crc=0;
    for(unsigned i=0;i<17;i++)crc=badge_crc_extend(crc,part,sizeof part);
    crc=badge_crc_extend(crc,part,67);
    start(PUT,18,2);q[5]=1;set32(q+8,17u*CONTROL_WINDOW+67);set32(q+12,crc);
    ask(0,C_OK);assert(a[20] && !memcmp("B4K1",a+16,4));
    unsigned at=0;
    for(unsigned i=0;i<18;i++){
        unsigned bytes=i==17?67:CONTROL_WINDOW;
        q[1]=APPEND;set32(q+4,at);
        assert(control_push(q,1,part,bytes)==C_CHANGED);
        assert(control_push(q,0,NULL,bytes)==C_OK);
        for(unsigned j=0;j<bytes;){
            unsigned take=bytes-j>4096?4096:bytes-j;
            assert(control_push(q,0,part+j,take)==C_OK);
            j+=take;at+=take;set32(q+4,at);
        }
        assert(control_push(q,0,part,1)==C_RANGE);
        q[1]=FLUSH_BOOK;ask(0,C_OK);assert(le(a+4)==at);
    }
    q[1]=COMMIT;busy=true;ask(0,C_BUSY);busy=false;ask(0,C_OK);
    assert(m.page==HUB_PAGE && m.view==DIRECTORY && !staged);
    app_photos(&m);tf=false;
    start(PUT,PHOTO,1);ask(0,C_TF);
    unsigned count=m.photo_count;
    unsigned n=PHOTO_LEGACY;
    memcpy(part,"BKG1\xe0\x01\x20\x03",8);
    for(unsigned i=0;i<2;i++){
        part[24]^=55;
        set32(part+8,badge_crc32(part+12,n-12));
        start(PUT,PROJECTION,0);set32(q+8,n);set32(q+12,badge_crc32(part,n));
        ask(0,C_OK);q[1]=APPEND;
        assert(control_push(q,0,part,n)==C_OK);
        q[1]=COMMIT;ask(0,C_OK);
        assert(m.page==CARD_PAGE && m.view==ALBUM && m.photo_count==count+1 && m.photo==count);
        assert(!memcmp(m.projection,part,n));
    }
    psram_free(m.projection);m.projection=NULL;tf=true;
    assert(!allocations);
    puts("PASS 17 windows + tail, ownership, non-home commit, busy gate and volatile projection without TF");
}
/* Replay an entire day on battery, with 3 s monitor publications. The
 * network is synthetic. This counts requested Wi-Fi time, not mAh. */
static void home_day(bool router)
{
    energy_policy_t policy={0};
    m.status=0;m.view=ROOT;m.page=ENV_PAGE;
    bool paint=false;
    home_push_load(&m);
    assert(m.home_enabled);
    ms=UINT32_MAX-7200000u;
    for(unsigned second=0;second<86400;second++,ms+=1000){
        if(!(second%3)){mock_report.published=ms;mock_report.serial++;}
        bool online=router && home_clock.active && ms-home_clock.started>=3000u;
        if(in_flight){assert(online);in_flight=false;worker_status=HOME_ACK;}
        assert(!energy_wifi(&policy,ms,ENERGY_ECO,false,false,false));
        bool active=home_push_tick(&m,true,online,&paint);
        assert(!paint && !policy.grace);
        if(active){
            unsigned elapsed=ms-home_clock.started;
            assert(elapsed<HOME_WINDOW_MS && home_push_wait(ms,false)==HOME_WINDOW_MS-elapsed);
        }else{
            assert(home_clock.scheduled && home_push_wait(ms,false)>0);
        }
    }
    assert(!in_flight && !home_clock.active);
    if(router){
        assert(home_clock.attempts==144 && home_clock.delivered==144);
        assert(home_clock.demand_ms==144u*4000u);
    }else{
        assert(home_clock.attempts==26 && !home_clock.delivered);
        assert(home_clock.demand_ms==26u*HOME_WINDOW_MS);
    }
    printf("PASS Wi-Fi day %s: %u requests, %u acknowledged, %u s demand, no 90 s grace\n",
           router?"3s join + 1s receipt":"router absent",home_clock.attempts,
           home_clock.delivered,home_clock.demand_ms/1000u);
}
static void home_test(void)
{
    const model_t saved=m;
    const env_report_t original=mock_report;
    const uint32_t old_time=ms;
    bool redraw=false;
    test_wired=true;
    home_push_load(&m);
    assert(!m.home_enabled && !m.home_ready && !home_push_tick(&m,true,true,&redraw));
    start(HOME_WIFI,0,1);
    ask(0,C_OK);
    assert(!a[4] && !a[5] && le(a+40)==UINT32_MAX);
    start(HOME_WIFI,1,1);
    ask(0,C_INPUT);memcpy(q+44,"ICW1",4);
    q[4]=10;q[7]=2;adv16(q+8,8123);
    ask(0,C_RANGE); /* zero key */
    for(unsigned i=0;i<32;i++)q[12+i]=(uint8_t)(i+1);
    q[4]=127;ask(0,C_RANGE);
    q[4]=192;q[5]=168;q[6]=1;q[7]=255;ask(0,C_RANGE);
    q[7]=2;test_wired=false;ask(0,C_UNSUPPORTED);
    test_wired=true;m.status=0;ask(0,C_POWER);
    m.status=1;busy=true;ask(0,C_BUSY);busy=false;
    failed=true;ask(0,C_IO);failed=false;
    ask(0,C_OK);
    for(unsigned i=0;i<192;i++)assert(!mailbox.request[i]);
    assert(a[4] && !a[5] && !memcmp(a+8,q+4,6));
    for(unsigned i=0;i<=160;i++)assert(memcmp(a+i,q+12,32));
    home_push_load(&m);
    assert(m.home_ready && !m.home_enabled);
    assert(!home_push_tick(&m,true,true,&redraw) && !sent);
    m.page=ENV_PAGE;m.view=ROOT;test_wired=false;
    start(OPTION,6,1);ask(0,C_INPUT);
    memcpy(q+8,"IHW1",4);ask(0,C_OK);
    assert(m.view==REMOTE_CONFIRM && m.remote_action==2 && m.remote_value==1);
    ms+=45000;pump();assert(last_setting==3 && !m.home_enabled);
    ask(0,C_OK);m.remote_accept=true;pump();home_push_load(&m);
    assert(last_setting==2 && m.home_enabled && m.home_ready);ask(0,C_CHANGED);
    q[3]=0;q[4]=1;ask(0,C_OK);m.remote_accept=true;pump();home_push_load(&m);
    assert(last_setting==2 && !m.home_enabled && m.home_ready);
    test_wired=true;
    puts("PASS D2 Wi-Fi switch requires a fresh paired state and local confirmation");
    m.view=HA_OPTIONS;m.focus=0;
    app_input(&m,KEY_OK,false);assert(!m.home_toggle);
    app_input(&m,KEY_OK,true);assert(m.home_toggle);
    assert(!home_push_tick(&m,false,true,&redraw) && redraw && m.home_enabled);
    home_push_load(&m);
    assert(m.home_enabled && m.home_ready);
    m.page=ENV_PAGE;m.view=ROOT;redraw=false;
    ms=UINT32_MAX-6200;mock_report.published=ms-16000;
    assert(!home_push_tick(&m,true,false,&redraw) && !sent);
    mock_report.published=ms+=1500;
    assert(home_push_tick(&m,true,false,&redraw) && !sent);
    ms+=4500;
    assert(home_push_tick(&m,true,true,&redraw) && sent==1 && last_push==mock_report.serial);
    worker_status=HOME_ACK;in_flight=false;ms+=450;
    assert(!home_push_tick(&m,true,true,&redraw) && !redraw);
    start(HOME_WIFI,0,1);ask(0,C_OK);
    assert(le(a+24)==1 && le(a+28)==1 && le(a+32)==4950 && le(a+36)==4950);
    assert(a[6]==HOME_ACK && le(a+44)<=60000);
    ms=home_clock.last+59999;
    mock_report.published=ms;mock_report.serial++;
    assert(!home_push_tick(&m,true,true,&redraw));
    ms++;assert(home_push_tick(&m,true,true,&redraw) && sent==2);
    ms+=30;worker_status=HOME_REPLY;in_flight=false;
    assert(!home_push_tick(&m,true,true,&redraw));
    assert(home_clock.delivered==1 && home_clock.failures==1);
    m.status=0;
    ms+=14999;
    assert(!home_push_tick(&m,true,true,&redraw));
    ms++;mock_report.published=ms;mock_report.serial++;
    assert(home_push_tick(&m,true,false,&redraw));
    ms+=14999;assert(home_push_tick(&m,true,false,&redraw));
    ms++;assert(!home_push_tick(&m,true,false,&redraw));
    assert(home_clock.status==HOME_OFFLINE && home_clock.last_ms==15000);
    for(unsigned i=0;i<8;i++){
        unsigned delay=home_delay(&home_clock,false);
        assert(delay==(i==0?600000u:i==1?1200000u:i==2?2400000u:3600000u));
        ms+=delay-1;mock_report.published=ms;mock_report.serial++;
        assert(!home_push_tick(&m,true,false,&redraw));
        ms++;assert(home_push_tick(&m,true,false,&redraw));
        ms+=15000;assert(!home_push_tick(&m,true,false,&redraw));
    }
    ms+=3600000;mock_report.serial++;mock_report.published=ms;
    assert(!home_push_tick(&m,false,false,&redraw));
    assert(home_push_tick(&m,true,true,&redraw) && in_flight);
    assert(!home_push_tick(&m,false,true,&redraw) && !in_flight && cancelled==1);
    m.status=1;ms+=20000;mock_report.serial++;mock_report.published=ms;
    assert(home_push_tick(&m,true,true,&redraw));
    assert(home_push_wait(ms+HOME_WINDOW_MS,true)==0);
    home_day(true);home_day(false);
    m.status=1;
    start(HOME_WIFI,2,1);memcpy(q+44,"ICW1",4);
    failed=true;ask(0,C_IO);
    assert(!m.home_enabled && m.home_ready && !in_flight && cancelled==2);
    failed=false;ask(0,C_OK);
    assert(!m.home_enabled && !m.home_ready && !in_flight && !home_unverified);
    home_push_load(&m);assert(!m.home_ready);
    m=saved;mock_report=original;ms=old_time;
    puts("PASS D19 wired, opt-in, readback, sample freshness, receipt, wrap, budget, backoff, cancellation and forget");
}
/* Management credentials and a Home Assistant destination have different
 * owners. Exercise both wire actions through the real confirmation loop. */
static void reset_scope_test(void)
{
    m=(model_t){.status=1,.page=ENV_PAGE,.view=ROOT,.mv=3930};
    bool wired=test_wired;
    test_wired=true;
    uint8_t client[65]={4,7,1};
    assert(replace_client(0,client));
    panel_load(&m);
    m.prefs=(panel_prefs_t){.full=1,.idle=IDLE_30,.image=COVER_PURE,.reverse=1,
                           .hold=HOLD_LONG,.style=FRAME_MATTE,.photo=PHOTO_GRAIN};
    m.panel_change=true;
    assert(panel_store(&m));
    const panel_prefs_t before=m.prefs;
    start(HOME_WIFI,1,1);memcpy(q+44,"ICW1",4);
    q[4]=10;q[7]=2;adv16(q+8,8123);
    for(unsigned i=0;i<HOME_KEY_SIZE;i++)q[12+i]=(uint8_t)(i+1);
    ask(0,C_OK);assert(home_push_enable(&m,true));
    start(RESET,3,0);ask(0,C_INPUT);
    memcpy(q+16,"CONFIRM",7);ask(0,C_OK);
    assert(m.view==REMOTE_CONFIRM && m.remote_action==7);
    ms+=45000;pump();assert(last_setting==3 && client_count()==1 && m.home_enabled);
    ask(0,C_OK);m.remote_accept=true;pump();assert(last_setting==2);
    control_init();panel_load(&m);home_push_load(&m);
    assert(!client_count() && !control_legacy_allowed() && m.home_ready && m.home_enabled);
    assert(!memcmp(&m.prefs,&before,sizeof before));
    assert(replace_client(0,client));
    assert(voice_options_save(ASSIST_MUTE));
    m.energy=ENERGY_READER;
    start(RESET,2,0);memcpy(q+16,"CONFIRM",7);ask(0,C_OK);
    assert(m.view==REMOTE_CONFIRM && m.remote_action==6);
    assert(client_count()==1 && m.home_enabled && m.prefs.full);
    m.remote_accept=true;pump();assert(last_setting==2);
    control_init();panel_load(&m);home_push_load(&m);
    assert(client_count()==1 && !m.home_ready && !m.home_enabled);
    assert(!memcmp(&m.prefs,&(panel_prefs_t){0},sizeof m.prefs));
    assert(m.energy_target==ENERGY_ECO && m.energy_change && voice_options()==ASSIST_RESTRICTED);
    test_wired=wired;
    puts("PASS D11 forget preserves HA and preferences; restore defaults preserves clients");
}
int main(void){
    m.mv=3950;m.status=1;m.page=ENV_PAGE;
    _Static_assert(HUB_PAGE==7 && PC_VIEW==42 && PC_SAMPLE==15,"D15 wire compatibility");
    start(PC_SAMPLE,1,0);ask(0,C_CONSENT);
    m.page=HUB_PAGE;m.view=PC_VIEW;
    ask(0,C_INPUT);memcpy(q+44,"PC01",4);set32(q+4,42);set32(q+20,100);set32(q+24,99);
    ask(0,C_INPUT);set32(q+24,200);q[9]=4;ask(0,C_INPUT);q[9]=0;
    q[14]=q[15]=255;ask(0,C_OK);
    assert(le(a+4)==42 && m.pc.live && m.pc.data.value[PC_TOTAL]==200 && m.pc.data.gauge[PC_CPU_TEMP]==UINT16_MAX);
    ask(0,C_BUSY);ms+=2000;ask(1,C_OCCUPIED);ask(0,C_OK);
    assert(!pc_expire(&m.pc,ms+9499));ms+=9500;ask(1,C_OK);assert(m.pc.owner==1);
    m.pc.received=UINT32_MAX-500;
    assert(!pc_expire(&m.pc,1000) && pc_expire(&m.pc,9000) && !m.pc.live && m.pc.disconnected);
    assert(!m.pc.data.value[PC_USED] && !writes && !allocations);
    /* The same golden frame as desktop/cmd/inkmeter TestFrame. */
    const uint8_t pc_vector[]={0x44,15,1,0,42,0,0,0,0x38,1,0xaf,2,0xe6,3,0xff,0xff,
        0xd0,2,0xf1,0,0xf8,0x2b,0,0,0,0x40,0,0,0xb0,0xad,1,0,0xa4,0x4c,0,0,
        0x35,0x19,0,0,24,0,0,0,'P','C','0','1'};
    memcpy(q,pc_vector,sizeof pc_vector);ask(1,C_OK);
    const pc_metrics_t expected={{312,687,998,65535,720,241},{11256,16384,110000,19620,6453,24}};
    assert(!memcmp(&m.pc.data,&expected,sizeof expected));
    assert(m.pc.count==1 && m.pc.traffic[0]==6477);
    for(unsigned j=0;j<45;j++){
        pc_metrics_t d={0};d.value[PC_RX]=j;pc_record(&m.pc,&d);
    }
    assert(m.pc.count==PC_HISTORY && m.pc.traffic[0]==15 && m.pc.traffic[29]==44);
    m.page=ENV_PAGE;m.view=ROOT;m.pc=(pc_panel_t){0};ms=10000;
    puts("PASS D15 page, format, ownership, throttle, timer wrap and data expiry");
    start(TF_METER,1,0);ask(0,C_UNSUPPORTED);
    test_wired=true;ask(0,C_INPUT);memcpy(q+4,"TF-RAIL1",8);
    m.status=0;ask(0,C_POWER);m.status=1;
    busy=true;ask(0,C_BUSY);busy=false;
    ask(0,C_OK);assert(a[4] && le(a+8)==59000);
    ask(0,C_BUSY);q[2]=2;ask(0,C_OK);assert(a[4]);
    start(LIST,0,0);ask(0,C_BUSY);
    start(TF_METER,0,0);memcpy(q+4,"TF-RAIL1",8);ask(0,C_OK);
    assert(!a[4] && !test_active);test_wired=false;
    puts("PASS meter USB only, power gate, busy, status, no timer extension, no writes");
    profile_test();
    start(SNAPSHOT,0,0);ask(0,0);
    assert(le(a+4)==UP_VERSION && (le(a+16)&3)==3 && le(a+28)==(uint32_t)-125);
    strcpy(m.player_ip,"192.0.2.12");
    ask(0,0);assert(!(le(a+16)&8192u) && !(le(a+16)&256u) && !a[80]);
    memset(m.player_ip,0,sizeof m.player_ip);
    uint8_t saved_mode=m.beacon;
    start(HOME_PREVIEW,0,0);ask(0,C_UNSUPPORTED);
    test_wired=true;ask(0,0);
    assert(a[4]==1 && a[5]==saved_mode && a[6]==3 && a[7]==31 && le(a+8)==22);
    for(unsigned i=0;i<3;i++)
        assert(a[16+31*i+4]==0x21 && a[16+31*i+21]==16+i && a[16+31*i+22]==66+i);
    assert(m.beacon==saved_mode && !m.beacon_change && m.view==ROOT);
    home_test();start(HOME_PREVIEW,0,0);
    mock_report.published=ms-21000;ask(0,C_BUSY);
    test_wired=false;start(SNAPSHOT,0,0);ask(0,0);assert(!(le(a+16)&63));
    freeze=true;ask(0,C_TIMEOUT);freeze=false;assert(!control_pending());
    uint8_t bad[192]="PAIR-LINK-2",key[65]={4};control_register(bad,key,4);assert(bad[1]==C_CONSENT);
    enroll(-1,C_CONSENT);failed=true;enroll(1,C_IO);failed=false;enroll(1,C_OK);
    assert(ads>=3 && client_count()==1);
    m.page=HUB_PAGE;m.view=OWNER_REQUEST;m.manage_open=true;pump();
    start(SNAPSHOT,0,0);ask(0,0);assert(a[181]==1 && m.view==OWNER_REQUEST && control_pairing());
    start(ACT,CARD_PAGE,0);ask(0,C_BUSY);
    start(ACT,ENV_PAGE,0);busy=true;ask(0,C_BUSY);busy=false;
    assert(m.view==OWNER_REQUEST && control_pairing());
    enrollment.committing=true;ask(0,C_BUSY);enrollment.committing=false;
    enrollment.pending=true;answer=0;
    start(SNAPSHOT,0,0);ask(0,0);assert(a[181]==2);
    start(ACT,ENV_PAGE,0);ask(0,C_BUSY);assert(m.view==OWNER_REQUEST);
    enrollment.pending=false;ask(0,C_OK);assert(!control_pairing() && m.page==ENV_PAGE && m.view==ROOT);
    start(SNAPSHOT,0,0);ask(0,0);assert(!a[181]);
    start(ACT,CARD_PAGE,0);busy=true;ask(0,C_BUSY);busy=false;
    ask(0,0);assert(m.page==CARD_PAGE);
    start(ACT,ENV_PAGE,0);ask(0,0);assert(m.page==ENV_PAGE);
    m.manage_open=false;
    start(ACT,STATUS_PAGE,0);ask(0,0);
    assert(m.page==STATUS_PAGE && m.view==DEVICE && !m.manage_open);
    start(ACT,ENV_PAGE,0);ask(0,0);
    start(ACT,21,0x12);ask(0,C_INPUT);
    start(ACT,23,2);ask(0,C_INPUT);
    start(ACT,CARD_PAGE,0);ask(0,0);
    start(ACT,21,0x40);ask(0,C_RANGE);
    start(ACT,21,0x05);ask(0,C_RANGE);
    start(ACT,21,0x23);ask(0,0);
    assert(m.view==ALBUM && m.frame_style==FRAME_PRINT && m.frame_tone==PRINT_ATKINSON);
    start(SNAPSHOT,0,0);ask(0,0);assert(a[133]==2 && a[134]==3 && (a[135]&1));
    start(ACT,23,GRAY_COUNT);ask(0,C_RANGE);
    start(ACT,23,GRAY_SMOOTH);ask(0,0);assert(m.frame_gray==GRAY_SMOOTH);
    start(ACT,23,GRAY_PURE);ask(0,0);assert(m.frame_gray==GRAY_PURE);
    start(SNAPSHOT,0,0);ask(0,0);assert(a[135]==(3u|(GRAY_PURE<<2)));
    start(ACT,23,5);ask(0,C_RANGE);
    start(ACT,23,16);ask(0,C_RANGE);
    start(ACT,23,32);ask(0,C_RANGE);
    {
        model_t original=m;
        m.status=0;start(ACT,23,GC16_ONCE);ask(0,C_POWER);
        m.status=1;m.photo=0;ask(0,C_MISSING);
        m.photo=2;m.photo_count=3;m.ids[0]=255;m.projection=NULL;ask(0,C_MISSING);
        m.ids[0]=1;m.auto_photo=true;ask(0,C_BUSY);
        m.auto_photo=false;m.gray_fault=true;ask(0,C_UNSUPPORTED);
        m.gray_fault=false;m.view=GRAY_PROMPT;ask(0,C_BUSY);
        m.view=PURGE_PROMPT;ask(0,C_BUSY);assert(!m.purge_request);
        m.view=ALBUM;ask(0,0);
        assert(m.gc16_request && m.frame_gray==GRAY_PURE);
        ask(0,C_BUSY);
        start(SNAPSHOT,0,0);ask(0,0);assert(a[135]==(3u|(GRAY_PURE<<2)));
        m.gc16_request=false;m.gc16_shown=GC16_PRINT;m.gray_shown=true;
        start(SNAPSHOT,0,0);ask(0,0);assert(a[135]==0x8f);
        start(ACT,23,GC16_ONCE);ask(0,C_BUSY);
        m.gc16_shown=GC16_NONE;m.gray_shown=false;m.gc16_request=true;
        start(ACT,23,0);ask(0,0);assert(!m.gc16_request && m.frame_gray==GRAY_OFF);
        m=original;
        puts("PASS 0x23 once, cable, source, autoplay, consent, replay and actual mode");
    }
    m.auto_photo=true;
    start(ACT,23,16|(FRAME_MATTE<<2)|GRAY_SMOOTH);ask(0,0);
    assert(!m.auto_photo && m.frame_style==FRAME_MATTE && m.frame_gray==GRAY_SMOOTH);
    m.gray_fault=true;
    start(SNAPSHOT,0,0);ask(0,0);assert(a[135]==1);
    start(ACT,23,GRAY_SMOOTH);ask(0,C_UNSUPPORTED);
    start(ACT,23,GRAY_OFF);ask(0,0);assert(!m.frame_gray);m.gray_fault=false;
    start(ACT,23,GRAY_SMOOTH);ask(0,0);
    start(ACT,21,0x23);ask(0,0);assert(!m.frame_gray);
    start(ACT,ENV_PAGE,0);ask(0,0);
    test_options=0;start(ACT,VOICE_PAGE,0);ask(0,C_CONSENT);
    panel_load(&m);
    start(PANEL_GET,0,0);ask(0,0);assert(a[4]==1 && !memcmp(a+5,&m.prefs,PANEL_FIELDS));
    start(OPTION,5,PANEL_FIELDS);memcpy(q+8,"ICP1",4);ask(0,C_INPUT);
    q[3]=PANEL_IMAGE;q[4]=COVER_COUNT;ask(0,C_RANGE);
    q[4]=COVER_SMOOTH;q[5]=COVER_INK;ask(0,C_CHANGED);
    q[5]=COVER_SOFT;ask(0,C_OK);assert(m.view==REMOTE_CONFIRM && m.remote_action==8);
    ms+=45000;pump();assert(last_setting==3 && !m.prefs.image);
    ask(0,C_OK);m.remote_accept=true;pump();
    assert(last_setting==2 && m.prefs.image==COVER_SMOOTH);
    panel_load(&m);assert(m.frame_gray==GRAY_SMOOTH && m.cover_mode==COVER_SMOOTH);
    ask(0,C_CHANGED);
    puts("PASS D20 read, field bounds, stale update, local confirmation, timeout and persisted panel choice");
    for(unsigned i=0;i<=3;i++){start(OPTION,2,i);ask(0,C_UNSUPPORTED);}
    assert(!m.beacon_change && m.view==ROOT);
    profile_load(&m,ms);assert(!m.beacon);
    m.energy=ENERGY_READER;m.energy_quiet=m.paper_idle=true;
    start(SNAPSHOT,0,0);ask(0,0);assert(!a[68] && ((le(a+16)>>17)&63)==57);
    start(ENERGY_STATS,0,0);ask(0,0);
    assert(a[4]==1 && a[5]==ENERGY_READER && a[6] && a[7]);
    assert(le(a+8)==5 && le(a+12)==1 && le(a+16)==3 && le(a+20)==2890 &&
           le(a+24)==30000 && le(a+28)==0xabcd && le(a+32)==1 && le(a+40)==m.status);
    assert(a[46]==1 && !a[47]);
    assert(!memcmp(a+132,"WAK1",4) && le(a+136)==21 && le(a+140)==10 &&
           le(a+144)==1 && le(a+148)==2 && le(a+152)==543 && le(a+156)==2 &&
           le(a+160)==7100 && le(a+164)==123 && le(a+168)==1 &&
           le(a+172)==7012 && le(a+176)==4);
    m.battery_time.active=true;
    start(ENERGY_STATS,0,0);ask(0,0);
    assert(a[47]==1 && !le(a+48));
    m.battery_time.active=false;m.battery_time.have_last=true;
    for(unsigned i=0;i<E_BUCKETS;i++)m.battery_time.last.ms[i]=i+200u;
    m.battery_time.last.drive=42;m.battery_time.last.wifi=75;
    m.battery_time.last.permitted=UINT64_C(0x10000abcd);m.battery_time.last.activations=52;
    start(ENERGY_STATS,0,0);ask(0,0);
    assert(a[47]==2 && le(a+48)==200 && le(a+96)==206 && le(a+104)==75 &&
           le(a+112)==42 && le(a+120)==0xabcd && le(a+124)==1 && le(a+128)==52);
    m.energy=ENERGY_ECO;m.energy_quiet=m.paper_idle=false;
    start(OPTION,2,BEACON_OFF);ask(0,C_UNSUPPORTED);
    start(SNAPSHOT,0,0);ask(0,0);assert(!a[68] && ((le(a+16)>>17)&63)==1);
    start(OPTION,3,0);set32(q+4,113000);ask(0,C_RANGE);
    set32(q+4,102100);ask(0,0);assert(m.view==REMOTE_CONFIRM);
    m.remote_accept=true;pump();assert(m.height.reference==102100.f && last_setting==2);
    start(RESET,1,0);ask(0,C_INPUT);memcpy(q+16,"CONFIRM",7);ask(0,0);
    ms+=45000;pump();assert(last_setting==3 && !rebooted);
    ask(0,0);m.view=ROOT;pump();assert(!rebooted && last_setting==3);
    file_test();assert(!allocations && !control_pending());
    extern unsigned fixture_books;
    fixture_books=8;book_scan();
    start(LIST,0,0);ask(0,0);
    assert(a[68]==1 && a[79]>=8 && a[81]==1 && le(a+84)==book_revision());
    assert(a[82]==1 && a[83]==1);
    jacket_codec();
    unsigned gen=book_revision();
    unsigned num=0;
    while(num<book_count() && strcmp(book_list_kind(num),"EPUB"))num++;
    assert(num<book_count());
    start(JACKET,JACKET_DATA,num);
    set32(q+4,card_change_count());set32(q+8,gen-1);ask(0,C_CHANGED);
    set32(q+8,gen);q[3]=200;ask(0,C_RANGE);q[3]=(uint8_t)num;
    unsigned before=book_choice(),commits=writes;
    ask(0,C_OK);
    assert(!book_total() && book_choice()==before && writes==commits);
    unsigned total=le(a+8),digest=le(a+12);
    assert(total>28u && total<=COVER_LIMIT);
    ask(1,C_OCCUPIED);
    start(FETCH,JACKET_DATA,num);set32(q+8,total);set32(q+12,digest);
    ask(1,C_CHANGED);
    q[1]=APPEND;ask(0,C_INPUT);q[1]=FETCH;
    uint8_t packet[COVER_LIMIT];
    for(unsigned pos=0;pos<total;pos+=176){
        set32(q+4,pos);ask(0,0);
        assert(le(a+4)==pos && le(a+8)==total && le(a+12)==digest);
        memcpy(packet+pos,a+16,total-pos>176?176:total-pos);
    }
    assert(badge_crc32(packet,total)==digest && !memcmp(packet,"ICJ1",4));
    assert(le(packet+4)==card_change_count() && le(packet+8)==gen && le(packet+12)==num);
    assert(le(packet+16)==book_list_bytes(num));
    assert(packet[24] && packet[25] && !packet[26] && !packet[27]);
    assert(total==28u+packet[24]+packet[25]+((le(packet+20)%65536+7)/8)*(le(packet+20)>>16));
    start(CLOSE,0,0);ask(0,0);
    start(JACKET,JACKET_DATA,num);
    set32(q+4,card_change_count());set32(q+8,gen);
    set32(q+12,2);ask(0,C_RANGE);
    set32(q+12,1);ask(0,C_OK);
    unsigned zip=le(a+8),offset=28u+packet[24]+packet[25];
    digest=le(a+12);assert(zip>offset && zip<total);
    uint8_t packed[COVER_LIMIT];
    start(FETCH,JACKET_DATA,num);set32(q+8,zip);set32(q+12,digest);
    for(unsigned pos=0;pos<zip;pos+=176){
        set32(q+4,pos);ask(0,0);
        memcpy(packed+pos,a+16,zip-pos>176?176:zip-pos);
    }
    assert(badge_crc32(packed,zip)==digest && !memcmp(packed,"ICJ2",4));
    assert(!memcmp(packed+4,packet+4,offset-4));
    check_pack(packed+offset,zip-offset,packet+offset,total-offset,(le(packet+20)%65536+7)/8);
    start(CLOSE,0,0);ask(0,0);
    assert(!allocations && !book_total() && book_choice()==before && writes==commits);
    puts("PASS ICJ2 lossless cover predictor, raw fallback, 48 strides, legacy frames and no writes");
    start(ACT,22,num);set32(q+4,card_change_count());set32(q+8,gen);ask(0,0);
    assert(book_choice()==num && !book_total() && m.page==BOOK_PAGE && m.view==ROOT);
    start(ACT,ENV_PAGE,0);ask(0,0);
    start(ACT,21,18);ask(0,C_INPUT);
    start(ACT,CARD_PAGE,0);ask(0,0);
    start(ACT,21,64);ask(0,C_RANGE);q[3]=5;ask(0,C_RANGE);
    for(unsigned style=0;style<4;style++)for(unsigned method=0;method<5;method++){
        start(ACT,21,style*16+method);ask(0,0);
        assert(m.view==ALBUM && !m.auto_photo);
        start(SNAPSHOT,0,0);ask(0,0);
        assert(a[133]==style && a[134]==method && a[135]==(3u|(GRAY_SMOOTH<<4)));
    }
    start(ACT,ENV_PAGE,0);ask(0,0);
    puts("PASS jacket preview D13 bound to TF and catalogue, owner and CRC, no opening; D1/22 and four frame styles");
    start(CATALOG,0,0);set32(q+4,card_change_count());set32(q+8,gen);
    ask(0,0);assert(a[4]==book_count() && a[6]==3 && le(a+8)==gen);
    for(unsigned i=0;i<3;i++){
        const uint8_t *row=a+12+i*60;
        assert(row[2]<=52 && !memcmp(row+8,book_list_title(i),row[2]));
    }
    q[2]=book_count()-1;ask(0,0);assert(a[6]==1);
    q[2]=250;ask(0,C_RANGE);q[2]=1;
    fixture_epoch++;ask(0,C_CHANGED);
    set32(q+4,card_change_count());book_scan();ask(0,C_CHANGED);
    start(ACT,20,book_count()-1);set32(q+4,card_change_count());set32(q+8,gen);
    ask(0,C_CHANGED);set32(q+8,book_revision());ask(0,0);
    assert(m.page==BOOK_PAGE && m.view==READING && book_total()>0);
    start(ACT,ENV_PAGE,0);ask(0,0);
    extern unsigned fixture_windows;
    fixture_windows=3;
    assert(book_select(book_count()-1) && book_parts()==3 && book_part()==1);
    book_turn_deferred(book_total());
    assert(book_part()==2 && book_page()==1);
    book_turn_deferred(1);
    assert(book_mark());
    book_turn_deferred(book_total()-book_page()+1);
    assert(book_part()==3 && book_page()==1 && book_flush());
    book_close();book_open();
    assert(book_part()==3 && book_page()==1 && book_jump() && book_part()==2 && book_page()==2);
    book_turn_deferred(-2);
    assert(book_part()==1 && book_page()==book_total());
    assert(!book_seek_part(0) && !book_seek_part(4) && book_seek_part(3));
    assert(book_part()==3 && book_page()==1);
    book_close();fixture_windows=0;
    puts("PASS reader forward/back boundaries, cross-window bookmark and restored position");
    files_anywhere();
    puts("PASS book catalog pages, stale media and scan, guarded open by index");
    puts("PASS Link: enrollment, denial, expiry, stale telemetry, auth scopes, cancellation, byte counters, CRC, card swap, duplicate blocks and retention");
    puts("PASS BTHome V2 legacy decode, climate age, battery omission, QNH restore, torn write and changed sensor");
    m=(model_t){.status=1,.view=FORGET_CLIENTS,.focus=1,.home_ready=true,.home_enabled=true};
    uint8_t mock[65]={4,2,3,4};
    for(unsigned i=0;i<CONTROL_PEERS;i++){mock[1]=i;assert(replace_client(i,mock));}
    assert(client_count()==4 && control_legacy_allowed());
    m.forget_clients=true;busy=true;pump();busy=false;assert(client_count()==4 && m.note);
    m.forget_clients=true;m.status=0;m.mv=3200;pump();assert(client_count()==4);
    m.status=1;m.forget_clients=true;m.view=ROOT;pump();assert(client_count()==4);
    m.view=FORGET_CLIENTS;m.forget_clients=true;failed=true;pump();failed=false;
    assert(m.note && client_count()==4 && m.view==FORGET_CLIENTS);
    m.forget_clients=true;pump();assert(!client_count() && !control_legacy_allowed());
    assert(m.home_enabled && m.home_ready && !m.home_forget && m.view==OWNER_REQUEST);
    control_init();assert(!client_count() && !control_legacy_allowed());
    puts("PASS forget all: guarded by local confirmation, errors, power and transfers, HA preserved, reboot and legacy revoke");
    reset_scope_test();
}
