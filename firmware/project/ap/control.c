/* InkCard Link. One transport worker serializes authenticated sessions.
 * Snapshotting, navigation and all removable-media operations run on the
 * foreground task. A timed-out client never leaves a stack pointer there. */
#include "control.h"
#include "home_push.h"
#include "reader/document.h"
#include "board_io.h"
#include <components/system.h>
#include "storage.h"
#include "book.h"
#include "voice.h"
#include "air_readout.h"
#include "ink_beacon.h"
#include "connectivity.h"
#include "offline.h"
#include "ink_update.h"
#include "bk_ef.h"
#include <os/os.h>
#include <os/mem.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

enum { IDLE,QUEUED,HANDLING,COMPLETE,ABANDONED,STREAMING };
enum { SNAPSHOT,ACT,OPTION,LIST,PUT,APPEND,COMMIT,GET,FETCH,REMOVE,CLOSE,RESET,CATALOG,JACKET,TF_METER,PC_SAMPLE,FLUSH_BOOK,ENERGY_STATS,HOME_PREVIEW,HOME_WIFI,PANEL_GET };
enum { PHOTO=1,TXT,COVER,GAME,NFC_FILE,MODEL,AIR_LOG,CLIMATE_LOG,DISPLAY,ORIGINAL,ORIGINAL_END=ORIGINAL+10,JACKET_DATA=20,PROJECTION=21 };
enum { CHUNK=176,MAX_BOOK=2097152,MAX_LOG=4194304 };
static struct {
    unsigned state,peer;
    bool wired;
    uint8_t request[192],answer[192];
} mailbox;
static struct {
    uint32_t opened,code;
    bool accepting,pending,committing;
    uint8_t public_key[65],result,slot;
} enrollment;
typedef struct { uint32_t magic;uint8_t pub[65],pad[3];uint32_t crc; } client_t;
static const char *const keys[]={"ink.host0","ink.host1","ink.host2","ink.host3"};
static client_t clients[CONTROL_PEERS];
static uint32_t active_reset;
static uint8_t reset_mode;
static uint8_t last_setting;
static struct {
    uint8_t *p;
    bool uploading,spooled;
    char tmp[20];
    uint32_t flushed,running;
    uint32_t n,position,crc,epoch,time;
    uint8_t peer,type,slot;
} transfer;

static uint32_t le(const uint8_t *p){return igp_get(p);}
static void set32(uint8_t *p,uint32_t x){p[0]=x;p[1]=x>>8;p[2]=x>>16;p[3]=x>>24;}
static void release_buffer(void)
{
    if(transfer.tmp[0])control_spool_drop(transfer.tmp,transfer.epoch);
    if(transfer.p)psram_free(transfer.p);
    memset(&transfer,0,sizeof transfer);
}
static bool valid_client(const client_t *c)
{
    return c->magic==0x32504349u && c->pub[0]==4 &&
        badge_crc32(c,offsetof(client_t,crc))==c->crc;
}
static bool legacy_revoked;
bool control_legacy_allowed(void)
{
    return !__atomic_load_n(&legacy_revoked,__ATOMIC_ACQUIRE);
}
void control_init(void)
{
    uint32_t blocked=0;
    int size=bk_get_env_enhance("ink.noicm",&blocked,sizeof blocked);
    __atomic_store_n(&legacy_revoked,size>0,__ATOMIC_RELEASE);
    memset(clients,0,sizeof clients);
    for(unsigned i=0;i<CONTROL_PEERS;i++){
        client_t c={0};
        if(bk_get_env_enhance(keys[i],&c,sizeof c)==sizeof c && valid_client(&c))clients[i]=c;
    }
}
bool control_peer(unsigned index,uint8_t point[65])
{
    if(index>=CONTROL_PEERS)return false;
    uint32_t f=rtos_enter_critical();
    client_t c=clients[index];
    rtos_exit_critical(f);
    if(!valid_client(&c))return false;
    memcpy(point,c.pub,sizeof c.pub);return true;
}
static unsigned client_count(void)
{
    unsigned count=0;
    for(unsigned i=0;i<CONTROL_PEERS;i++)count+=valid_client(&clients[i]);
    return count;
}
static bool replace_client(unsigned i,const uint8_t *point)
{
    client_t c={0},v={0};
    if(point){
        c.magic=0x32504349u;memcpy(c.pub,point,sizeof c.pub);
        c.crc=badge_crc32(&c,offsetof(client_t,crc));
    }
    if(bk_set_env_enhance(keys[i],&c,sizeof c)!=EF_NO_ERR ||
       bk_get_env_enhance(keys[i],&v,sizeof v)!=sizeof v || memcmp(&c,&v,sizeof c))return false;
    uint32_t f=rtos_enter_critical();clients[i]=v;rtos_exit_critical(f);
    return true;
}

/* This action revokes only management credentials. Keep the station
 * profile, sensor state, TF contents and independent HA pairing intact. */
static bool forget_management(void)
{
    static const uint32_t blocked=0x31464349u;
    uint32_t check=0;
    bool ok=true;
    if(control_legacy_allowed()){
        ok=bk_set_env_enhance("ink.noicm",&blocked,sizeof blocked)==EF_NO_ERR &&
           bk_get_env_enhance("ink.noicm",&check,sizeof check)==sizeof check && check==blocked;
        if(ok)__atomic_store_n(&legacy_revoked,true,__ATOMIC_RELEASE);
    }
    for(unsigned i=0;i<CONTROL_PEERS;i++){
        if(valid_client(&clients[i]) && !replace_client(i,NULL))ok=false;
    }
    net_cancel();
    return ok;
}
static uint8_t issue_slot(void)
{
    unsigned empty=CONTROL_PEERS;
    for(unsigned i=0;i<CONTROL_PEERS;i++){
        if(!valid_client(&clients[i])){
            if(empty==CONTROL_PEERS)empty=i;
        }else if(!memcmp(clients[i].pub,enrollment.public_key,65)){
            enrollment.slot=i;return C_OK;
        }
    }
    if(empty==CONTROL_PEERS)return C_NO_SLOTS;
    enrollment.slot=empty;
    return replace_client(empty,enrollment.public_key)?C_OK:C_IO;
}
bool control_pairing(void)
{
    uint32_t f=rtos_enter_critical();
    bool yes=enrollment.accepting && !enrollment.pending &&
        (uint32_t)(rtos_get_time()-enrollment.opened)<120000u;
    rtos_exit_critical(f);
    return yes;
}
void control_register(uint8_t d[192],const uint8_t key[65],uint32_t code)
{
    bool valid=!memcmp(d,"PAIR-LINK-2",11) && code<1000000u && key[0]==4;
    memset(d,0,192);d[0]='P';d[1]=C_CONSENT;
    if(!valid || !control_pairing())return;
    uint32_t f=rtos_enter_critical();
    if(!enrollment.accepting || enrollment.pending || (uint32_t)(rtos_get_time()-enrollment.opened)>=120000u){rtos_exit_critical(f);return;}
    enrollment.code=code;enrollment.result=C_TIMEOUT;enrollment.slot=255;
    enrollment.accepting=false;enrollment.pending=true;
    memcpy(enrollment.public_key,key,65);
    rtos_exit_critical(f);
    controls_notify();
    uint32_t t=rtos_get_time();
    for(;;){
        rtos_delay_milliseconds(40);
        f=rtos_enter_critical();
        if(!enrollment.pending){
            d[1]=enrollment.result;d[2]=enrollment.slot;
            rtos_exit_critical(f);return;
        }
        /* A stalled panel may not grant authorization after the timeout. */
        if(!enrollment.committing && (uint32_t)(rtos_get_time()-t)>65000u){
            enrollment.pending=false;d[1]=C_TIMEOUT;
            rtos_exit_critical(f);return;
        }
        rtos_exit_critical(f);
    }
}
static bool pairing_tick(model_t *m)
{
    bool redraw=false;
    uint32_t f=rtos_enter_critical();
    m->owner_count=client_count();
    if(m->manage_open){
        m->manage_open=false;
        enrollment.accepting=true;enrollment.opened=m->now;
        m->note=NULL;redraw=true;
    }
    if(m->view!=OWNER_REQUEST || m->owner_deny || m->now-enrollment.opened>=120000u)
        enrollment.accepting=false;
    bool waiting=enrollment.pending;
    uint32_t code=enrollment.code+1u; /* zero is a valid comparison value */
    bool reject=waiting && (m->view!=OWNER_REQUEST || m->owner_deny ||
        m->now-enrollment.opened>=120000u);
    bool grant=waiting && !reject && m->owner_accept && m->owner_code==code;
    m->owner_accept=m->owner_deny=false;
    if(reject || grant){enrollment.committing=true;enrollment.accepting=false;}
    if(!reject && !grant && m->owner_code!=(waiting?code:0u)){
        m->owner_code=waiting?code:0u;redraw=true;
    }
    bool advertise=enrollment.accepting;
    if(m->view==OWNER_REQUEST && m->can_join!=advertise)redraw=true;
    m->can_join=advertise;
    rtos_exit_critical(f);
    if(advertise && redraw)net_lab_open();
    if(reject || grant){
        uint8_t result=reject?C_CONSENT:!scan_power_ok(m->status&1u,m->mv)?C_POWER:issue_slot();
        f=rtos_enter_critical();enrollment.result=result;enrollment.pending=enrollment.committing=false;rtos_exit_critical(f);
        m->owner_code=0;m->owner_count=client_count();
        if(m->view==OWNER_REQUEST){
            if(!result)app_open_page(m,ENV_PAGE);
            else m->note=result==C_NO_SLOTS?"配对已满，请先忘记配对设备":"配对失败";
            redraw=true;
        }
    }
    return redraw;
}
static void snapshot(model_t *m,uint8_t *a)
{
    env_report_t r={0};
    bool have=monitor_get(&r) && r.serial && r.env.valid;
    uint32_t age=have?(uint32_t)(rtos_get_time()-r.published):UINT32_MAX;
    bool climate=have && !r.recovering && !r.adjusting && r.climate==CLIMATE_OK && age<20000u;
    bool gas=have && !r.recovering && r.env.gas==GAS_VALID && age<20000u &&
             !m->sensor_owned && !job_busy() && !m->sulfur_auto;
    air_height_t h=air_height(&m->height,r.env,climate,m->now);
    uint32_t flags=(unsigned)climate | ((unsigned)gas<<1) | ((unsigned)(gas&&iaq_ready(&r.q))<<2) |
        ((unsigned)(gas&&tvoc_ready(&r.q))<<3) | ((unsigned)(gas&&eco2_ready(&r.q))<<4) |
        ((unsigned)(have&&h.ready && age<20000u && !m->sensor_owned)<<5) |
        ((unsigned)(r.recovering || m->sensor_owned || m->sulfur_auto)<<6) |
        ((unsigned)job_busy()<<7) | ((unsigned)net_online()<<8) |
        ((unsigned)h.expired<<9) | ((unsigned)m->height_write_failed<<10) |
        ((unsigned)m->beacon_error<<11) | ((unsigned)voice_options_fault()<<12) |
        (1u<<14) | (1u<<15) | ((unsigned)card_present()<<16) | /* signed dm, bulk, TF */
        (1u<<17) | ((unsigned)(m->beacon==BEACON_INKCARD)<<18) | ((unsigned)m->energy<<19) |
        ((unsigned)m->energy_quiet<<21) | ((unsigned)m->paper_idle<<22) |
        ((unsigned)m->energy_rate<<23) | ((unsigned)m->demand.reserve<<26) |
        (1u<<27) | ((unsigned)m->home_ready<<28) | ((unsigned)m->home_enabled<<29);
    set32(a+4,UP_VERSION);set32(a+8,r.serial);set32(a+12,age);
    set32(a+16,flags);set32(a+20,m->status);set32(a+24,m->mv);
    set32(a+28,r.env.temp_centi);set32(a+32,r.env.rh_centi);set32(a+36,r.env.pressure_pa);
    set32(a+40,r.env.gas_ohm);set32(a+44,display_iaq(&r));set32(a+48,display_tvoc(&r));
    set32(a+52,r.q.eco2_ppm);set32(a+56,h.metres);set32(a+60,m->now);
    a[64]=m->page;a[65]=m->view;a[66]=m->focus;a[67]=r.q.accuracy;
    a[68]=!!m->beacon;a[69]=voice_options();a[70]=m->height.reference_type;a[71]=client_count();
    set32(a+72,(uint32_t)(m->height.reference+.5f));a[76]=m->photo;
    a[77]=m->photo_count;a[78]=m->air_only;a[79]=last_setting;
    if(flags&256u)memcpy(a+80,m->player_ip,16);
    air_trim_t trim={0};
    if(monitor_trims(&trim))for(unsigned i=0;i<TRIM_COUNT;i++)set32(a+96+i*4,trim.value[i]);
    set32(a+112,book_page());set32(a+116,book_total());
    a[182]=(uint8_t)book_count();a[183]=book_count()?(uint8_t)(book_choice()+1):0;
    set32(a+184,book_sections());set32(a+188,book_text_crc());
    set32(a+120,inference_builtin_id());set32(a+124,card_change_count());
    set32(a+128,m->height.local_height10);a[132]=m->hp.state;
    a[133]=m->frame_style;a[134]=m->frame_tone;a[135]=1; /* BKG4 + D1/21 */
    if(!m->gray_fault){
        /* Preserve the original BKG4 flag. Report requested and actually
         * rendered modes separately, including mono and low-memory paths. */
        unsigned jacket=m->cover_mode==COVER_PURE?GRAY_PURE:
            m->cover_mode==COVER_SMOOTH?GRAY_SMOOTH:GRAY_OFF;
        unsigned photo=m->frame_gray;
        if(m->gray_shown && m->gc16_shown==GC16_PRINT && m->page==CARD_PAGE && m->view==ALBUM)
            photo=3;
        if(m->gray_shown && m->gc16_shown==GC16_COVER && m->page==BOOK_PAGE &&
           (m->view==ROOT || m->view==BOOK_INFO))jacket=3;
        a[135]|=(uint8_t)(2u|(photo<<2)|(jacket<<4)|(m->gray_shown?128u:0u));
        if(m->page==BOOK_PAGE && (m->view==ROOT || m->view==BOOK_INFO)){
            const book_card_t *b=m->view==ROOT?book_jacket(book_choice()):NULL;
            if((b?b:book_card())->tone)a[135]|=64;
        }
    }
    set32(a+136,m->hp.id);set32(a+140,h.decimetres);
    if(m->hp.state==AI_OK && m->hp.best<m->hp.count && m->hp.best<AI_NAMES){
        memcpy(a+144,m->hp.name[m->hp.best],AI_NAME);
    }
    a[176]=m->hp.complete;a[177]=m->hp.votes;a[178]=m->hp.best;
    a[179]=m->hp.count;a[180]=m->hp.error;
    if(m->view==OWNER_REQUEST){
        uint32_t f=rtos_enter_critical();
        a[181]=(m->owner_code || enrollment.pending || enrollment.committing)?2:1;
        rtos_exit_critical(f);
    }
}
#include "control_file.inc"
#include "control_loop.inc"
