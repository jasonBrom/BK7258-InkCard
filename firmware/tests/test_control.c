/* Single-threaded event-loop simulation. Exercise the real command parser,
 * frame ownership, cancellation, persistence, stale telemetry and consent. */
#include "ui_fixtures.h"
#include "bthome.h"
void bk_reboot(void);
#include "control.c"
#include "profile_store.inc"

static model_t m;
static uint32_t ms=10000,sensor=99;
static bool busy,failed,tf=true,freeze;
static unsigned rebooted,writes,ads,allocations;
static int answer;
static char installed[128];
static struct {char key[20];uint8_t data[100];int size;} ef[6];
static int env_index(const char *key){
    for(unsigned i=0;i<6;i++)if(!strcmp(key,ef[i].key) || !ef[i].key[0])return i;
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
void rtos_delay_milliseconds(unsigned t){ms+=freeze?1000:t;if(!freeze)pump();}
static uint8_t q[192],a[192];
static void start(unsigned op,unsigned kind,unsigned slot){
    memset(q,0,sizeof q);q[0]='D';q[1]=op;q[2]=kind;q[3]=slot;
}
static void ask(unsigned peer,unsigned err){
    memcpy(a,q,192);control_request(a,peer);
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
    m.beacon_change=true;failed=true;
    assert(profile_tick(&m) && m.beacon_error && !m.beacon);
    failed=false;
    profile_load(&m,++ms);
    assert(m.height.reference==100321.f && m.height.reference_old && !m.beacon);
    m.beacon_change=true;assert(profile_tick(&m) && m.beacon && profile_slot==1);
    profile_load(&m,++ms);assert(m.beacon && m.height.reference_type==HEIGHT_QNH);
    sensor++;profile_load(&m,++ms);assert(!m.beacon && m.height.reference_type==HEIGHT_STANDARD);
    sensor--;profile_load(&m,++ms);assert(m.beacon);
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
    start(PUT,TXT,1);ask(0,C_INPUT);
    start(PUT,AIR_LOG,0);ask(0,C_UNSUPPORTED);
    start(PUT,NFC_FILE,0);set32(q+8,n);set32(q+12,crc);ask(0,0);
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
int main(void){
    m.mv=3950;m.status=1;m.page=ENV_PAGE;
    profile_test();
    start(SNAPSHOT,0,0);ask(0,0);
    assert(le(a+4)==UP_VERSION && (le(a+16)&3)==3 && le(a+28)==(uint32_t)-125);
    m.direct=DIRECT_ON;strcpy(m.player_ip,INK_DIRECT_IP);
    strcpy(m.hotspot.password,"TEST2345TEST6789");
    ask(0,0);assert((le(a+16)&8192u) && !strcmp((char*)a+80,INK_DIRECT_IP));
    for(unsigned i=0;i+16<=sizeof a;i++)assert(memcmp(a+i,m.hotspot.password,16)!=0);
    m.direct=DIRECT_OFF;memset(m.player_ip,0,sizeof m.player_ip);memset(&m.hotspot,0,sizeof m.hotspot);
    mock_report.published=ms-21000;ask(0,0);assert(!(le(a+16)&63));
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
    test_options=0;start(ACT,VOICE_PAGE,0);ask(0,C_CONSENT);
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
    unsigned gen=book_revision();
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
    puts("PASS book catalog pages, stale media and scan, guarded open by index");
    puts("PASS Link: enrollment, denial, expiry, stale telemetry, auth scopes, cancellation, byte counters, CRC, card swap, duplicate blocks and retention");
    puts("PASS BTHome V2 exact advertisement, climate age, battery omission, QNH restore, torn write and changed sensor");
}
