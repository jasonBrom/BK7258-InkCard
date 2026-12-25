#pragma once
#include "input_power.h"
#include "panel_prefs.h"
#include "mic_meter.h"
#include "module.h"
#include "monitor.h"
#include "elevation.h"
#include "beacon_mode.h"
#include "home_policy.h"
#include "energy_meter.h"
#include "pc_panel.h"
#include "tag.h"
#include "inference.h"

#define HISTORY_POINTS 288u
typedef enum { ROOT, TREND, ALBUM, READING, BOOK_MENU, SMELL_MENU, SMELL_RESULT,
               SETTINGS, PAIR, TAG, DEVICE, AXES, FORGET, FORGET_RESULT, MIC_CHECK, TRANSCRIBE, HP_RESULT, PLAY, SPEED_PROMPT, DIRECTORY, DISPLAY_OPTIONS, KEY_OPTIONS, TRIM_LIST, TRIM_EDIT, TRIM_CONFIRM, ALT_VIEW, ALT_MENU, ALT_EDIT, TAG_DETAIL, TAG_WRITE, TAG_RESULT, BOOK_CONTENTS, BOOK_SEEK, TRIM_COMPARE, ASSIST_PREFS, MODULE_PLAY, HA_OPTIONS, OWNER_REQUEST, REMOTE_CONFIRM, FORGET_CLIENTS, BOOK_LIST, FRAME_OPTIONS, PC_VIEW, BOOK_STYLE, BOOK_LINKS, BOOK_INFO, ENERGY_OPTIONS, GRAY_PROMPT, PURGE_PROMPT } view_t;
enum { ENV_STRATEGY=TRIM_COUNT, ENV_COMPARE, ENV_RESET, ENV_OPTIONS };
enum { PREF_WAKE, PREF_LIGHT, PREF_FOLLOW, PREF_VOICE, PREF_DATA, PREF_COUNT };
enum { BOOK_TOC_ROWS=6 };
enum { QUICK_BALANCED, QUICK_LIGHT, QUICK_DEEP, QUICK_PROFILES };
enum { DISPLAY_REFRESH, DISPLAY_IDLE, DISPLAY_IMAGE, DISPLAY_PURGE, DISPLAY_COUNT };
enum { LINK_BLE, LINK_WIFI, LINK_FORGET, LINK_RESET_WIFI, LINK_COUNT };
enum { DIR_NFC=7, DIR_TRIM, DIR_HEIGHT, DIR_DISPLAY, DIR_ASSISTANT, DIR_HA, DIR_INFO, DIR_KEYS, DIR_PC, DIR_ENERGY, DIRECTORY_COUNT };
static inline bool setting_entry(unsigned id){
    return id==STATUS_PAGE || id==DIR_TRIM || id==DIR_ENERGY ||
           (id>=DIR_DISPLAY && id<=DIR_KEYS);
}
static inline unsigned menu_entry(bool settings,unsigned k){
    static const uint8_t functions[]={NOSE_PAGE,DIR_HEIGHT,DIR_PC,DIR_NFC,GAME_PAGE};
    static const uint8_t options[]={STATUS_PAGE,DIR_DISPLAY,DIR_KEYS,DIR_TRIM,DIR_ENERGY,DIR_ASSISTANT,DIR_HA,DIR_INFO};
    return settings?options[k%sizeof options]:functions[k%sizeof functions];
}
static inline unsigned menu_size(bool settings){return settings?8u:5u;}
static inline unsigned menu_position(unsigned id){
    bool settings=setting_entry(id);
    for(unsigned n=0;n<menu_size(settings);n++)if(menu_entry(settings,n)==id)return n;
    return 0;
}
typedef struct {
    page_t page;
    view_t view;
    unsigned reply_page,voice_draft;
    uint8_t energy,energy_target;
    bool energy_change,energy_quiet,paper_idle;
    uint8_t energy_rate;
    energy_demand_t demand;
    energy_meter_t battery_time;
    uint8_t beacon,beacon_target,home_status;
    bool home_ready,home_enabled,home_toggle,home_forget;
    bool beacon_change, beacon_error, height_write_failed, restored_height;
    bool manage_open,owner_accept,owner_deny;
    bool can_join,forget_clients,pair_from_voice;
    panel_prefs_t prefs;
    bool panel_change;
    unsigned owner_code,owner_count,remote_action,remote_value;
    bool remote_accept;
    air_trim_t remote_trim;
    game_library_t games;
    bool reply_pinned;
    tag_ui_t tag;
    elevation_t height;
    pc_panel_t pc;
    air_trim_t trim_draft,trim_saved;
    reference_t comparison;
    uint32_t compare_due;
    bool compare_edit;
    int16_t trim_before;
    bool trim_ready,air_only;
    uint32_t book_save_at;
    unsigned page_pick,place;
    uint8_t type_size,type_space,type_margin;
    uint8_t cover_mode;
    bool gray_fault,gray_shown;
    /* Request consumed by one paint. Result records the scene that
     * actually reached BUSY release, never an automatic level preference. */
    bool gc16_request,gc16_base,gc16_shelf;
    uint8_t gc16_shown;
    bool part_pick;
    uint32_t trial_until;
    unsigned quick_pages,quick_profile;
    bool clean_request,purge_request;
    bool tag_from_index;
    unsigned focus, photo, photo_count;
    uint8_t ids[101]; /* 100 TF photos and a volatile projection */
    uint8_t *projection;
    uint8_t frame_style,frame_tone,frame_gray;
    bool auto_photo, sample_request, bridge, uid_ok, imu_ok, csv_failed;
    uint8_t uid[7];
    int16_t imu[6];
    uint16_t mv;
    unsigned status, code;
    int tf, net, voice, nose, forgot;
    const char *note;
    reading_t env;
    env_report_t air, previous_air;
    bool hold_air, hold_gas;
    inference_t hp;
    bool sulfur_auto, sulfur_valid, sulfur_attempt;
    uint16_t sulfur_score;
    uint32_t sulfur_at;
    bool hp_pending, air_tflog_failed, sensor_owned;
    uint32_t air_wait_since;
    bool air_waiting;
    bool air_phased, probe_active, probe_usb;
    uint32_t probe_time, phase_time;
    struct { uint32_t time; reading_t r; uint32_t tvoc, static10, eco2; uint16_t iaq10; uint8_t valid; } history[HISTORY_POINTS];
    unsigned used, next;
    uint32_t now, slide_due, last_air;
    unsigned music;
    char now_playing[144], player_ip[16];
    bool mic_request;
    mic_meter_t meter;
} model_t;

static inline void panel_apply(model_t *m)
{
    uint8_t photo=panel_photo(m->prefs.image,m->prefs.photo);
    m->cover_mode=m->prefs.image;
    m->frame_style=m->prefs.style;
    m->frame_tone=photo<=PHOTO_INK?photo-1u:PRINT_DIFFUSE;
    m->frame_gray=photo==PHOTO_PURE?GRAY_PURE:photo==PHOTO_SMOOTH?GRAY_SMOOTH:GRAY_OFF;
}

#include "air_view.inc"

bool ui_ahead_step(void);
void ui_reader_measure(uint8_t *frame,uint32_t (*us)(void),uint32_t out[7]);
void ui_ahead_stop(void);
void ui_boot(uint8_t *frame,const model_t *m,bool reveal);
enum { GC16_NONE, GC16_PRINT, GC16_COVER, GC16_ONCE=0x23 };
enum { GOPT_FAST, GOPT_BASE, GOPT_COUNT };
void ui_render(uint8_t *frame,const model_t *m);
/* Returns NULL for an ordinary complete 1-bit frame. Release a returned
 * low plane on every exit, including power refusal or SPI failure. */
uint8_t *ui_render_panel(uint8_t *frame,const model_t *m);
struct ink_gc16;
struct ink_gc16 *ui_gc16_plane(uint8_t *low);
void ui_release_plane(uint8_t *low);
bool app_tag_expire(model_t *m);
bool app_compare_tick(model_t *m);
bool app_trial_ok(const model_t *m);
bool app_trial_status(model_t *m);
void app_open_page(model_t *m,page_t page);
void app_input(model_t *m,button_t key,bool can_confirm);
void app_sample(model_t *m,uint32_t now,reading_t env,bool periodic);
void app_photos(model_t *m);
void app_media(model_t *m);
bool app_voice_active(int state);
