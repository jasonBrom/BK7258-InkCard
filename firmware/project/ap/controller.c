#include "ui.h"
#include "book.h"
#include "photo_files.h"
#include "voice.h"
#include "connectivity.h"
#include "nose.h"
#include "storage.h"
#include <stdio.h>
#include <string.h>

bool app_voice_active(int state)
{
    return state==VOICE_FOLLOW || state==VOICE_TEXT || state==VOICE_STARTING || state==VOICE_LISTENING || state==VOICE_THINKING || state==VOICE_PLAYING;
}

static bool configure_bridge(void)
{
    char cfg[128]={0}, host[16]={0}, secret[65]={0}, extra;
    unsigned port=0;
    int n=storage_size("VOICE.CFG");
    bool ok=n>0 && n<(int)sizeof cfg && storage_read("VOICE.CFG",cfg,n) &&
        sscanf(cfg,"%15s %u %64s %c",host,&port,secret,&extra)==3 &&
        port>0 && port<=65535 && voice_configure(host,(uint16_t)port,secret);
    /* Do not put the key in logs or in the display model. */
    for (unsigned i=0;i<sizeof cfg;i++) ((volatile char*)cfg)[i]=0;
    for (unsigned i=0;i<sizeof secret;i++) ((volatile char*)secret)[i]=0;
    return ok;
}

void app_photos(model_t *m)
{
    storage_read_begin();
    unsigned slots=photo_index(m->ids,100);
    slots+=originals_scan(m->ids+slots,100-slots);
    if(m->projection)m->ids[slots++]=255;
    m->photo_count=2+slots;
    m->photo=0;
    m->auto_photo=false;
    storage_read_end();
}

void app_media(model_t *m)
{
    storage_read_begin();
    book_scan();
    app_photos(m);
    if (!app_voice_active(voice_state())) m->bridge=configure_bridge();
    if (nose_state()==NOSE_RUNNING) nose_cancel();
    nose_init();
    storage_read_end();
}

void app_sample(model_t *m,uint32_t now,reading_t env,bool periodic)
{
    m->env=env;
    if (!periodic && m->used) return;
    m->history[m->next].time=now;
    m->history[m->next].r=env;
    m->history[m->next].iaq10=(uint16_t)display_iaq(&m->air);
    m->history[m->next].tvoc=display_tvoc(&m->air);
    m->history[m->next].eco2=m->air.q.eco2_ppm;
    m->history[m->next].static10=m->air.q.static10;
    m->history[m->next].valid=(uint8_t)(iaq_ready(&m->air.q) | (tvoc_ready(&m->air.q)<<1) |
        (static_iaq_ready(&m->air.q)<<2) | ((m->air.climate!=CLIMATE_OK)<<3) |
        ((eco2_ready(&m->air.q) && !m->air.recovering && !m->hold_air)<<4));
    m->next=(m->next+1)%HISTORY_POINTS;
    if (m->used<HISTORY_POINTS) m->used++;
}

static unsigned cycle(unsigned index,int dir,unsigned len)
{
    return dir>0 ? (index+1)%len : (index+len-1)%len;
}

#include "trim_actions.inc"
#include "height_actions.inc"
#include "module_actions.inc"

static void leave(model_t *m)
{
    if(m->view==PC_VIEW)m->pc=(pc_panel_t){0};
    height_fix_cancel(&m->height,m->now);
    if(m->via_direct){
        m->via_direct=false;m->clean_request=true;
        memset(&m->hotspot,0,sizeof m->hotspot);
    }
    if(m->view==TAG || m->view==TAG_DETAIL || m->view==TAG_WRITE || m->view==TAG_RESULT)
        memset(&m->tag,0,sizeof m->tag);
    m->tag_from_index=m->pair_from_tag=m->speed_from_options=m->book_speed_cover=false;
    m->gc16_shelf=m->gc16_base=false;
    m->hp_pending=false;
    if(inference_active())inference_stop(&m->hp,AI_CANCEL);
    if (m->page==BOOK_PAGE && m->view!=ROOT) book_close();
    if (m->view==PAIR) net_cancel();
    if (m->page==VOICE_PAGE) voice_stop();
    if (nose_state()==NOSE_RUNNING) nose_cancel();
    m->reply_page=0;m->reply_pinned=false;
    m->view=ROOT;
    m->auto_photo=false;
    m->focus=0;
}

static void tag_home(model_t *m);
static void back(model_t *m)
{
    switch (m->view) {
    case PC_VIEW:m->pc=(pc_panel_t){0};m->view=DIRECTORY;m->focus=DIR_PC;break;
    case FRAME_OPTIONS:m->view=ALBUM;m->focus=0;break;
    case MODULE_PLAY:m->view=ROOT;game_list(m);break;
    case ENERGY_OPTIONS:m->page=HUB_PAGE;m->view=DIRECTORY;m->focus=DIR_ENERGY;break;
    case HA_OPTIONS:m->page=HUB_PAGE;m->view=DIRECTORY;m->focus=DIR_HA;break;
    case DIRECT_OPTIONS:
        if(direct_running(m->direct))m->direct_end=true;
        m->direct_begin=false;m->page=HUB_PAGE;m->view=DIRECTORY;m->focus=DIR_DIRECT;break;
    case OWNER_REQUEST:
        m->owner_deny=true;
        m->focus=m->via_direct?DIR_DIRECT:DIR_OWNER;
        if(m->via_direct){
            if(!m->owner_code)m->direct_end=true;
            m->clean_request=true;m->via_direct=false;
            memset(&m->hotspot,0,sizeof m->hotspot);
        }
        m->page=HUB_PAGE;m->view=DIRECTORY;break;
    case ALT_VIEW:
        if(m->height.fix.kind){height_fix_cancel(&m->height,m->now);break;}
        m->view=DIRECTORY;m->focus=DIR_HEIGHT;break;
    case ALT_MENU:m->view=ALT_VIEW;m->focus=0;break;
    case ALT_EDIT:m->view=ALT_MENU;break;
    case TRIM_LIST:m->view=DIRECTORY;m->focus=DIR_TRIM;break;
    case TRIM_COMPARE:m->view=TRIM_LIST;m->focus=ENV_COMPARE;break;
    case TRIM_EDIT:
        if(m->compare_edit){compare_cancel(m);break;}
        if(m->focus<TRIM_COUNT)m->trim_draft.value[m->focus]=m->trim_before;
        if(m->focus==ENV_STRATEGY)m->trim_draft.air_only=(unsigned)m->trim_before;
        m->view=TRIM_LIST;break;
    case TRIM_CONFIRM:m->view=TRIM_LIST;m->focus=ENV_SAVE;break;
    case DIRECTORY: m->page=HUB_PAGE;m->view=ROOT;m->focus=setting_entry(m->focus);break;
    case ASSIST_PREFS:m->view=DIRECTORY;m->focus=DIR_ASSISTANT;break;
    case PURGE_PROMPT:m->view=DISPLAY_OPTIONS;m->focus=DISPLAY_PURGE;break;
    case DISPLAY_OPTIONS:m->view=DIRECTORY;m->focus=DIR_DISPLAY;break;
    case KEY_GUIDE:m->view=DISPLAY_OPTIONS;m->focus=3;break;
    case READING:
        if(book_count()>1){
            book_close();m->focus=book_choice();m->view=BOOK_LIST;
        }else leave(m);
        break;
    case BOOK_LIST:leave(m);break;
    case BOOK_MENU: m->view=READING; break;
    case BOOK_STYLE:m->view=BOOK_MENU;m->focus=0;break;
    case BOOK_LINKS:m->view=BOOK_MENU;m->focus=3;break;
    case BOOK_INFO:m->view=BOOK_MENU;m->focus=6u+!!book_sections()+!!book_links();break;
    case BOOK_SEEK:
        if(book_sections() && m->focus==0){m->view=BOOK_CONTENTS;break;}
        m->focus=3u+!!book_sections()+!!book_links();m->view=BOOK_MENU;break;
    case BOOK_CONTENTS: m->view=BOOK_MENU;m->focus=3u+!!book_links();break;
    case GRAY_PROMPT:
        m->view=m->page==CARD_PAGE?FRAME_OPTIONS:m->gc16_shelf?ROOT:BOOK_INFO;
        m->gc16_shelf=false;
        m->focus=m->page==CARD_PAGE?2:0;
        break;
    case SPEED_PROMPT:
        if(m->page==BOOK_PAGE && !m->book_speed_cover){m->focus=4u+!!book_sections()+!!book_links();m->view=BOOK_MENU;}
        else if(m->speed_from_options){
            m->view=DISPLAY_OPTIONS;m->speed_from_options=false;
        }else leave(m);
        break;
    case PAIR:
        net_cancel();
        if(m->pair_from_tag){m->pair_from_tag=false;tag_home(m);m->focus=5;}
        else m->view=SETTINGS;
        break;
    case TAG:
        memset(&m->tag,0,sizeof m->tag);
        m->view=m->tag_from_index?DIRECTORY:SETTINGS;
        m->focus=m->tag_from_index?(unsigned)DIR_NFC:2u;
        m->tag_from_index=false;
        break;
    case TAG_DETAIL:case TAG_WRITE:m->view=TAG;break;
    case TAG_RESULT:tag_home(m);break;
    case DEVICE:m->view=SETTINGS;m->focus=3;break;
    case FORGET: case FORGET_RESULT: m->view=SETTINGS; m->focus=4; break;
    case MIC_CHECK: m->mic_request=false; m->view=DEVICE; break;
    case AXES: m->view=DEVICE; break;
    case HP_RESULT:
        m->hp_pending=false;
        if(inference_active())inference_stop(&m->hp,AI_CANCEL);
        m->view=SMELL_MENU;m->focus=m->focus==5?5:4;break;
    case SMELL_RESULT: nose_cancel(); m->view=SMELL_MENU; break;
    default: leave(m); break;
    }
}

static void start_pair(model_t *m)
{
    if(direct_running(m->direct)){m->note="请先关闭临时直连";return;}
    m->page=STATUS_PAGE;
    m->view=PAIR;
    net_pair();
}

#include "tag_actions.inc"

static void open_root(model_t *m)
{
    m->focus=0;
    switch (m->page) {
    case ENV_PAGE:
        if (!m->env.valid) m->sample_request=true;
        else {m->view=TREND; m->focus=(m->air.q.enabled || (m->hold_air && m->previous_air.q.enabled))?4:0;}
        break;
    case CARD_PAGE: m->view=ALBUM; break;
    case VOICE_PAGE:
        if (!net_online() && !app_voice_active(voice_state())) { voice_stop(); start_pair(m); }
        else {m->reply_page=0;m->reply_pinned=false;voice_toggle();}
        break;
    case BOOK_PAGE: {
        book_scan();
        /* A failed scan already tried both power intervals. Do not
         * immediately probe the legacy text file a second time. */
        if(!book_count() && card_no_reply())break;
        if(book_count()>1){m->focus=book_choice();m->view=BOOK_LIST;break;}
        book_open();
        if(book_external() && book_total())m->view=READING;
        break;
    }
    case NOSE_PAGE: m->view=SMELL_MENU; m->focus=4; break;
    case STATUS_PAGE: m->view=SETTINGS; break;
    case GAME_PAGE: game_list(m);break;
    case HUB_PAGE:m->view=DIRECTORY;m->focus=menu_entry(false,0);break;
    default: break;
    }
}

static void change_page(model_t *m,page_t page)
{
    leave(m);m->page=page;
    if(m->page==STATUS_PAGE)m->uid_ok=nfc_uid(m->uid);
    if(m->page==GAME_PAGE){m->quick_pages=0;game_list(m);}
    if(m->page==HUB_PAGE)m->focus=0;
}
void app_open_page(model_t *m,page_t page)
{
    if((unsigned)page>=PAGE_COUNT)return;
    m->gc16_request=false;
    change_page(m,page);
}
#include "book_actions.inc"

static void directory_open(model_t *m)
{
    unsigned i=m->focus;
    if(i<=GAME_PAGE){
        change_page(m,(page_t)i);
        if(i==STATUS_PAGE)open_root(m);
    }else if(i==DIR_PC){
        change_page(m,HUB_PAGE);m->view=PC_VIEW;m->focus=0;
        m->quick_pages=0;m->pc=(pc_panel_t){0};
    }else if(i==DIR_ENERGY){
        change_page(m,HUB_PAGE);m->view=ENERGY_OPTIONS;m->focus=m->energy;
    }else if(i==DIR_HA){
        change_page(m,HUB_PAGE);m->view=HA_OPTIONS;m->focus=m->home_ready?3:m->beacon?2:0;
    }else if(i==DIR_DIRECT){
        change_page(m,HUB_PAGE);m->focus=0;
        if(m->direct==DIRECT_ON){
            m->via_direct=true;m->view=OWNER_REQUEST;m->manage_open=true;
        }else m->view=DIRECT_OPTIONS;
    }else if(i==DIR_OWNER){
        change_page(m,HUB_PAGE);m->view=OWNER_REQUEST;m->manage_open=true;m->focus=0;
    }
    else if(i==DIR_NFC){
        change_page(m,STATUS_PAGE);m->tag_from_index=true;tag_home(m);
    }else if(i==DIR_ASSISTANT){
        /* Stay on the source page. Entering this preference panel must
         * never arm the wake microphone or initiate a connection. */
        m->view=ASSIST_PREFS;m->focus=0;
        m->voice_draft=(voice_options()&~ASSIST_MUTE)|(voice_speaker_enabled()?0u:ASSIST_MUTE);
    }else if(i==DIR_TRIM){
        change_page(m,ENV_PAGE);trim_open(m);
    }else if(i==DIR_HEIGHT){
        change_page(m,ENV_PAGE);height_open(m);
    }else{
        change_page(m,ENV_PAGE);
        m->view=DISPLAY_OPTIONS;m->focus=m->quick_pages?0:1;
    }
}

static const char *trial_problem(const model_t *m)
{
    /* Eligibility is electrical only. BME690 observes local air, not
     * the display. Its warmup, humidity transients and heater recovery
     * must neither block a new session nor terminate an active one.
     * The driver still uses the controller's native factory sequence. */
    return scan_power_ok(m->status&1u,m->mv)?NULL:"请先接通 USB 供电";
}
bool app_trial_ok(const model_t *m)
{
    return trial_problem(m)==NULL;
}
/* Repaint only on power eligibility changes. Never queue a delayed
 * approval. Factory play keeps the usual display power policy. */
bool app_trial_status(model_t *m)
{
    if(m->view!=SPEED_PROMPT && m->view!=GRAY_PROMPT && m->view!=PURGE_PROMPT)return false;
    const char *msg=m->view==GRAY_PROMPT?
        ((m->status&1u) || m->focus>=GOPT_SMOOTH?NULL:"请先接通 USB 供电"):trial_problem(m);
    if(m->note==msg)return false;
    m->note=msg;
    return true;
}
void app_input(model_t *m,button_t key,bool can_confirm)
{
    m->gc16_request=m->gc16_base=m->purge_request=false;
    m->note=NULL;
    if(key==KEY_HOME){
        if(m->via_direct || m->view==DIRECT_OPTIONS){m->direct_begin=false;m->direct_end=true;}
        leave(m);m->quick_pages=0;m->page=ENV_PAGE;return;
    }
    if (key==KEY_BACK) {
        if(m->view==ROOT){
            if(m->page==VOICE_PAGE){
                int v=voice_state();
                if(app_voice_active(v) || v==VOICE_DONE || (v==VOICE_ERROR && voice_pages())){leave(m);return;}
                voice_stop();
            }
            page_t from=m->page;
            if(from==HUB_PAGE){change_page(m,ENV_PAGE);return;}
            change_page(m,HUB_PAGE);
            if(from==NOSE_PAGE || from==GAME_PAGE || from==STATUS_PAGE){
                m->view=DIRECTORY;m->focus=(unsigned)from;
            }
            return;
        }
        back(m); return;
    }
    if(m->view==PC_VIEW){if(key==KEY_OK)back(m);return;}
    if(m->view==REMOTE_CONFIRM){
        if(key==KEY_OK && can_confirm)m->remote_accept=true;
        return;
    }
    if(m->page==GAME_PAGE && (m->view==ROOT || m->view==MODULE_PLAY)){
        game_input(m,key);return;
    }
    if(m->view==DIRECT_OPTIONS){
        if(key==KEY_OK && can_confirm && !direct_running(m->direct)){
            if(!scan_power_ok(m->status&1u,m->mv))m->note="电量不足";
            else m->direct_begin=true;
        }
        return;
    }
    if(m->view==OWNER_REQUEST){
        if(key==KEY_OK && can_confirm && m->owner_code)m->owner_accept=true;
        else if(m->via_direct && !m->owner_code){
            if(key==KEY_OK && can_confirm){leave(m);m->page=ENV_PAGE;}
            else if(key==KEY_NEXT || key==KEY_PREV)m->manage_open=true;
        }
        else if(key==KEY_OK && !m->owner_code)m->manage_open=true;
        return;
    }
    if(m->view==ENERGY_OPTIONS){
        if(key==KEY_PREV || key==KEY_NEXT){
            m->focus=cycle(m->focus,key==KEY_NEXT?1:-1,ENERGY_COUNT);m->note=NULL;
        }else if(key==KEY_OK && can_confirm){
            m->energy_target=(uint8_t)m->focus;m->energy_change=true;m->note=NULL;
        }
        return;
    }
    if(m->view==HA_OPTIONS){
        if(key==KEY_PREV || key==KEY_NEXT){
            m->focus=cycle(m->focus,key==KEY_NEXT?1:-1,4);m->note=NULL;
        }else if(key==KEY_OK && can_confirm){
            if(m->focus==3){
                if(!m->home_ready)m->note="请先连接 USB";
                else if(!m->home_enabled && !scan_power_ok(m->status&1u,m->mv))m->note="电量不足";
                else {m->home_toggle=true;m->note=NULL;}
            }else if(scan_power_ok(m->status&1u,m->mv)){
                m->beacon_target=m->focus==0?BEACON_INKCARD:m->focus==1?BEACON_BASIC:BEACON_OFF;
                m->beacon_change=true;m->note=NULL;
            }
            else m->note="电量不足";
        }
        return;
    }
    if(m->page==HUB_PAGE && m->view==ROOT){
        if(key==KEY_OK){m->view=DIRECTORY;m->focus=menu_entry(m->focus!=0,0);}
        else if(key==KEY_NEXT || key==KEY_AUTO){
            if(m->focus)change_page(m,ENV_PAGE);else m->focus=1;
        }else if(key==KEY_PREV || key==KEY_SOUND){
            if(m->focus)m->focus=0;else change_page(m,BOOK_PAGE);
        }
        return;
    }
    if(m->view==PURGE_PROMPT){
        /* Only a fresh centre press after this prompt reached the glass.
         * No saved setting, repeat on power-good, or unconfirmed shortcut. */
        if(key==KEY_OK && can_confirm && app_trial_ok(m) && !m->music){
            m->purge_request=true;
            m->view=DISPLAY_OPTIONS;
            m->focus=DISPLAY_PURGE;
        }else app_trial_status(m);
        return;
    }
    if(m->view==GRAY_PROMPT){
        /* A monochrome selector: moving the pointer never starts a gray
         * waveform. Only the choice that was on glass can be confirmed. */
        unsigned count=m->gc16_shelf?GOPT_COUNT:GOPT_SMOOTH;
        if(key==KEY_PREV || key==KEY_NEXT){
            m->focus=cycle(m->focus,key==KEY_PREV?-1:1,count);
            app_trial_status(m);
            return;
        }
        if(key!=KEY_OK || !can_confirm || m->gray_fault || m->music || m->focus>=count){
            app_trial_status(m);return;
        }
        bool once=m->focus<GOPT_SMOOTH;
        if(once && !(m->status&1u)){app_trial_status(m);return;}
        if(m->page==CARD_PAGE && m->photo>=2){
            m->view=ALBUM;m->auto_photo=false;
        }else if(m->page==BOOK_PAGE){
            const book_card_t *b=m->gc16_shelf?book_jacket(book_choice()):NULL;
            if(!(b?b:book_card())->tone){back(m);return;}
            m->view=m->gc16_shelf?ROOT:BOOK_INFO;
            if(!once){
                static const uint8_t modes[]={COVER_SMOOTH,COVER_PURE,COVER_SOFT,COVER_INK};
                m->cover_mode=modes[m->focus-GOPT_SMOOTH];
            }
        }else {back(m);return;}
        m->gc16_request=once;m->gc16_base=m->focus==GOPT_BASE;
        m->gc16_shelf=false;m->focus=0;
        return;
    }
    if(key==KEY_AUTO && !m->gray_fault && !m->music){
        bool shelf=m->page==BOOK_PAGE && m->view==ROOT;
        const book_card_t *b=shelf?book_jacket(book_choice()):NULL;
        if((m->page==BOOK_PAGE && (shelf || m->view==BOOK_INFO) && (b?b:book_card())->tone) ||
           (m->page==CARD_PAGE && m->view==FRAME_OPTIONS && m->focus==2 && m->photo>=2)){
            m->gc16_shelf=shelf;
            m->focus=shelf && !(m->status&1u)?GOPT_SMOOTH:GOPT_FAST;
            m->quick_pages=0;m->view=GRAY_PROMPT;
            app_trial_status(m);
            return;
        }
    }
    if(m->view==SPEED_PROMPT){
        if(key==KEY_PREV || key==KEY_NEXT){
            int dir=key==KEY_NEXT?1:-1;
            m->quick_profile=cycle(m->quick_profile,dir,QUICK_PROFILES);
            return;
        }
        if(key==KEY_OK && can_confirm){
            const char *problem=trial_problem(m);
            if(problem){m->note=problem;return;}
            if(m->speed_from_options && m->focus==DISPLAY_CHAT){
                m->page=VOICE_PAGE;m->focus=0;
            }
            m->speed_from_options=false;
            {
                m->trial_until=m->now+90000u;m->quick_pages=40u;
                if(m->book_speed_cover)book_open();
                m->book_speed_cover=false;
                m->view=m->page==BOOK_PAGE && book_external()?READING:ROOT;
            }
        }
        return;
    }
    if(key==KEY_HOP)return;
    if(m->view==BOOK_LIST || m->view==READING || m->view==BOOK_MENU || m->view==BOOK_CONTENTS || m->view==BOOK_SEEK ||
       m->view==BOOK_STYLE || m->view==BOOK_LINKS || m->view==BOOK_INFO){
        reading_input(m,key);return;
    }
    if(m->view==TAG || m->view==TAG_DETAIL || m->view==TAG_WRITE || m->view==TAG_RESULT){
        tag_input(m,key,can_confirm);return;
    }
    if(m->view==ALT_VIEW || m->view==ALT_MENU || m->view==ALT_EDIT){
        height_input(m,key);return;
    }
    if(m->view==TRIM_LIST || m->view==TRIM_EDIT || m->view==TRIM_COMPARE || m->view==TRIM_CONFIRM){
        trim_input(m,key,can_confirm);return;
    }
    if(m->page==ENV_PAGE && m->view==ROOT && key==KEY_AUTO){
        m->quick_pages=0;m->clean_request=true;return;
    }
    if(m->view==ROOT && key==KEY_SOUND && m->page!=VOICE_PAGE && m->page!=GAME_PAGE){
        if(m->quick_pages)m->quick_pages=0;
        else {
            m->book_speed_cover=m->page==BOOK_PAGE;
            m->view=SPEED_PROMPT;m->quick_profile=QUICK_BALANCED;
        }
        return;
    }
    if(m->view==ALBUM && m->page==CARD_PAGE && key==KEY_SOUND){
        m->auto_photo=false;m->view=FRAME_OPTIONS;m->focus=0;return;
    }
    if (key==KEY_SOUND) {
        if (m->view==ROOT && m->page==VOICE_PAGE && !m->bridge) {
            voice_toggle_speaker();
            return;
        }
        key=KEY_PREV;
    }
    if (key==KEY_AUTO && m->page==VOICE_PAGE && m->view==ROOT) {
        int state=voice_state();
        unsigned pages=voice_pages();
        if(pages>1 && (state==VOICE_TEXT || state==VOICE_PLAYING || state==VOICE_FOLLOW ||
           state==VOICE_DONE || state==VOICE_THINKING || state==VOICE_ERROR)){
            /* One long down-stroke recalls the original question. Another
             * releases the pin and follows the latest answer page. */
            m->reply_page=m->reply_page?0u:pages-1u;
            m->reply_pinned=m->reply_page==0;
        }else if (!app_voice_active(state)) {
            voice_stop();
            m->view=TRANSCRIBE;
            m->focus=0;
        }
        return;
    }
    if (key==KEY_AUTO && m->page==CARD_PAGE && (m->view==ROOT || m->view==ALBUM)) {
        m->auto_photo=!m->auto_photo;
        m->view=ALBUM;
        m->slide_due=m->now+300000;
        return;
    }
    int dir=key==KEY_PREV?-1:(key==KEY_NEXT||key==KEY_AUTO)?1:0;
    if (!dir && key!=KEY_OK) return;
    switch (m->view) {
    case PC_VIEW:case DIRECT_OPTIONS:case REMOTE_CONFIRM:case OWNER_REQUEST:case ENERGY_OPTIONS:case HA_OPTIONS:case MODULE_PLAY:case PLAY: case SPEED_PROMPT: case GRAY_PROMPT: case PURGE_PROMPT: case TRIM_LIST: case TRIM_COMPARE: case TRIM_EDIT: case TRIM_CONFIRM: case ALT_VIEW: case ALT_MENU: case ALT_EDIT: break;
    case DIRECTORY:
        if(dir){
            bool settings=setting_entry(m->focus);
            m->focus=menu_entry(settings,cycle(menu_position(m->focus),dir,menu_size(settings)));
        }
        else directory_open(m);
        break;
    case DISPLAY_OPTIONS:
        if(dir)m->focus=cycle(m->focus,dir,DISPLAY_COUNT);
        else if(m->focus==DISPLAY_KEYS)m->view=KEY_GUIDE;
        else if(m->focus==DISPLAY_PURGE){
            m->quick_pages=0;m->view=PURGE_PROMPT;
            app_trial_status(m);
        }
        else if(m->focus==DISPLAY_CHAT || (m->focus==DISPLAY_TRIAL && !m->quick_pages)){
            m->quick_pages=0;m->quick_profile=QUICK_BALANCED;
            m->view=SPEED_PROMPT;m->speed_from_options=true;
        }else{
            if(m->focus!=DISPLAY_TRIAL)m->quick_pages=0;
            if(m->focus==DISPLAY_CLEAR)m->clean_request=true;
            m->view=ROOT;m->focus=0;
        }
        break;
    case KEY_GUIDE:if(!dir)back(m);break;
    case ASSIST_PREFS:
        if(dir)m->focus=cycle(m->focus,dir,PREF_COUNT);
        else if(m->focus==PREF_DATA){
            unsigned scope=m->voice_draft&ASSIST_DATA;
            m->voice_draft=(m->voice_draft&~ASSIST_DATA)|
                (!scope?ASSIST_EXTRA:scope==ASSIST_EXTRA?ASSIST_PRIVATE:0u);
        }else if(m->focus==PREF_SAVE){
            if(!can_confirm){m->note="等画面稳定后再确认";break;}
            if(!scan_power_ok(m->status&1,m->mv)){m->note="电量不足，未保存";break;}
            if(voice_options_save(m->voice_draft))m->note="已保存并应用";
            else {m->voice_draft=voice_options();m->note="保存失败，已限制功能";}
        }else if(m->focus==PREF_WAKE)m->voice_draft^=ASSIST_PRESS;
        else if(m->focus==PREF_LIGHT)m->voice_draft^=ASSIST_LIGHT;
        else if(m->focus==PREF_FOLLOW)m->voice_draft^=ASSIST_SINGLE;
        else if(m->focus==PREF_VOICE)m->voice_draft^=ASSIST_MUTE;
        break;
    case ROOT:
        if (dir) {
            if(m->page==VOICE_PAGE && (voice_state()==VOICE_DONE||voice_state()==VOICE_ERROR||voice_state()==VOICE_FOLLOW||voice_state()==VOICE_TEXT||voice_state()==VOICE_PLAYING||voice_state()==VOICE_THINKING)){
                unsigned pages=voice_pages();
                if(pages>1){
                    if(dir>0 && m->reply_page+1<pages)m->reply_page++;
                    else if(dir<0 && m->reply_page)m->reply_page--;
                    m->reply_pinned=m->reply_page+1<pages;
                    break;
                }
            }
            if(m->page==NOSE_PAGE || m->page==STATUS_PAGE){
                unsigned id=m->page;change_page(m,HUB_PAGE);m->view=DIRECTORY;m->focus=id;
            }else{
                change_page(m,navigate(m->page,dir<0?PIN_LEFT:PIN_RIGHT));
                if(m->page==HUB_PAGE && dir<0)m->focus=1;
            }
        } else open_root(m);
        break;
    case TRANSCRIBE:
        if (app_voice_active(voice_state())) {
            if (!dir) voice_local(m->focus==1);
        } else if (dir) {
            voice_stop();
            m->focus=1-m->focus;
        } else if (!m->focus) voice_local(false);
        else if (!net_online()) m->note="请先在设置中配网";
        else if (m->bridge || (m->bridge=configure_bridge())) voice_local(true);
        else m->note="请检查 TF 卡中的 VOICE.CFG";
        break;
    case TREND:
        if (dir) m->focus=cycle(m->focus,dir,8);
        else m->sample_request=true;
        break;
    case FRAME_OPTIONS:
        if(dir)m->focus=cycle(m->focus,dir,4);
        else if(m->focus==0)m->frame_style=(m->frame_style+1)%FRAME_COUNT;
        else if(m->focus==1){
            m->frame_tone=(m->frame_tone+1)%PRINT_COUNT;
            m->frame_gray=GRAY_OFF;
        }else if(m->focus==2){
            if(!m->gray_fault){
                m->frame_gray=(m->frame_gray+1)%GRAY_COUNT;
                m->quick_pages=0;
            }
        }else {m->view=ALBUM;m->focus=0;}
        break;
    case ALBUM:
        m->auto_photo=false;
        if (dir) m->photo=cycle(m->photo,dir,m->photo_count);
        else m->view=ROOT;
        break;
    case BOOK_LIST:case READING:case BOOK_MENU:case BOOK_CONTENTS:case BOOK_SEEK:case BOOK_STYLE:case BOOK_LINKS:case BOOK_INFO:break;
    case SMELL_MENU:
        if (dir) m->focus=cycle(m->focus,dir,6);
        else if(m->focus==4 || m->focus==5){
            m->hp=(inference_t){.state=AI_WAIT,.reference=m->focus==4};
            m->hp_pending=true;m->view=HP_RESULT;
        }else{
            app_air_capture(m);
            monitor_pause();m->sensor_owned=true;
            nose_start(m->focus==3 ? NOSE_IDENTIFY : (int)m->focus);
            m->view=SMELL_RESULT;
        }
        break;
    case HP_RESULT: case SMELL_RESULT: if (!dir) back(m); break;
    case SETTINGS:
        if (dir) m->focus=cycle(m->focus,dir,5);
        else if (direct_running(m->direct) && (m->focus<2 || m->focus==4))
            m->note="请先关闭临时直连";
        else if (m->focus<2) start_pair(m);
        else if (m->focus==2)tag_home(m);
        else if(m->focus==3) m->view=DEVICE;
        else {m->view=FORGET; m->focus=0;}
        break;
    case FORGET:
        if (dir) m->focus=1-m->focus;
        else if (!m->focus) back(m);
        else if (can_confirm) {m->home_forget=true;net_forget(); m->view=FORGET_RESULT;}
        break;
    case FORGET_RESULT:
        if (!dir && net_forget_state()!=1) back(m);
        break;
    case PAIR:
        if (dir) break;
        if (net_state()==NET_CONFIRM) {
            if (can_confirm && m->code==net_code()) net_confirm(m->code);
        } else if (!net_pair_active()) net_pair();
        else if (net_app_linked()) back(m);
        break;
    case TAG:case TAG_DETAIL:case TAG_WRITE:case TAG_RESULT:break;
    case MIC_CHECK:
        if (dir) {m->mic_request=false; m->view=DEVICE;}
        else if (can_confirm || mic_active(&m->meter)) m->mic_request=true;
        break;
    case DEVICE:
        if (dir) {m->view=MIC_CHECK; m->mic_request=false;}
        else {m->imu_ok=imu_read(m->imu); m->view=AXES;}
        break;
    case AXES: if (!dir) m->imu_ok=imu_read(m->imu); break;
    }
}
