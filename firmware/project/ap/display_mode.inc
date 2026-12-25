static bool end_trial(void)
{
    bool active=app.quick_pages!=0;
    app.quick_pages=0;
    return active;
}
/* A user must choose a profile and approve every bounded session. Never
 * enable the one-, two- or three-pulse game LUT for text or pictures. */
static unsigned quick_mode(bool text)
{
    unsigned base=EPD_BURST|EPD_RAPID;
    if(app.quick_profile==QUICK_LIGHT)return base|(text?EPD_LIGHT:EPD_STREAM);
    if(app.quick_profile==QUICK_DEEP)return base|EPD_DEPTH;
    return base|(text?EPD_STREAM:0u);
}
/* End an experiment once on entry to an approval or binding screen.
 * The user should see the standard contrast before granting access or
 * altering a record. Ordinary menu transitions stay on one waveform. */
static bool approval_screen(void)
{
    return app.view==DIRECT_OPTIONS || app.view==REMOTE_CONFIRM || app.view==ENERGY_OPTIONS || app.view==HA_OPTIONS || app.view==OWNER_REQUEST || app.view==PAIR || app.view==FORGET || app.view==TAG_WRITE ||
        app.view==TRIM_CONFIRM || app.view==MIC_CHECK || app.view==SPEED_PROMPT || app.view==GRAY_PROMPT || app.view==PURGE_PROMPT ||
        (app.view==ASSIST_PREFS && app.focus==PREF_SAVE) ||
        (app.page==VOICE_PAGE && app.view==ROOT && app.voice==VOICE_BIND);
}
/* Wi-Fi already holds this loop to <=150 ms while connected. Only
 * borrow that awake interval for a battery reader or a text stream.
 * Never retain across an approval, power edge or another client's use. */
static inline unsigned awake_mode(bool online)
{
    if(!online || (app.status&1u) || app.music || app.hp_pending ||
       app.sensor_owned || app.sulfur_auto || !scan_power_ok(false,app.mv))return 0;
    if(app.page==BOOK_PAGE && (app.view==READING || app.view==BOOK_MENU ||
        app.view==BOOK_CONTENTS || app.view==BOOK_SEEK || app.view==BOOK_STYLE ||
        app.view==BOOK_LINKS || app.view==BOOK_INFO))return EPD_AWAKE_READ;
    if(app.page==VOICE_PAGE && app.view==ROOT && !app.bridge &&
       (app.voice==VOICE_THINKING || app.voice==VOICE_TEXT || app.voice==VOICE_PLAYING))
        return EPD_AWAKE_CHAT;
    return 0;
}
/* Only passive sensor displays share the glass-rest interval. Requests
 * triggered by a key, a scan or a power transition still bypass it. */
static inline bool passive_sensor_page(void)
{
    return !app.music && ((app.page==ENV_PAGE && (app.view==ROOT || app.view==TREND)) ||
        (app.page==NOSE_PAGE && app.view==ROOT));
}
/* Attach the role to the final, power-checked request. A directory
 * or an audio overlay can temporarily cover the gallery page. */
static inline unsigned photo_role(void)
{
    if(app.page!=CARD_PAGE || app.music)return 0;
    if(app.view==ROOT)return EPD_PHOTO_INDEX;
    return app.view==ALBUM?EPD_PHOTO_FULL:0;
}
static unsigned paint_mode(bool interactive)
{
    if(app.clean_request)return EPD_CLEAN;
    if(app.page==GAME_PAGE)return EPD_BURST;
    if(app.music || app.hp_pending || app.sensor_owned || app.sulfur_auto)return 0;
    bool book=app.page==BOOK_PAGE && (app.view==READING || app.view==BOOK_CONTENTS ||
        app.view==BOOK_SEEK || app.view==BOOK_MENU || app.view==BOOK_STYLE ||
        app.view==BOOK_LINKS || app.view==BOOK_INFO);
    if(book && (app.status&1u))
        return EPD_USB_CACHE|EPD_USB_READ|(app.quick_pages?quick_mode(true):EPD_BURST);
    if(app.quick_pages && !approval_screen()){
        bool text=book || app.view==DIRECTORY || app.view==KEY_GUIDE ||
             app.view==DISPLAY_OPTIONS || app.view==TRIM_LIST || app.view==TRIM_COMPARE ||
             app.view==TRIM_EDIT || app.view==ALT_MENU || app.view==ALT_EDIT || app.view==ALT_VIEW ||
             app.view==TAG || app.view==TAG_DETAIL || app.view==TAG_RESULT || app.view==SMELL_MENU ||
             app.view==ASSIST_PREFS || app.view==SETTINGS || app.view==DEVICE || app.view==TRANSCRIBE ||
             (app.page==VOICE_PAGE && app.view==ROOT && !app.bridge &&
               (app.voice==VOICE_THINKING || app.voice==VOICE_TEXT || app.voice==VOICE_PLAYING ||
                app.voice==VOICE_FOLLOW || app.voice==VOICE_DONE || app.voice==VOICE_ERROR));
        /* A pause at a submenu should not evict a whole 96 kB pair.
         * Only large balanced page turns on USB qualify for 800 ms. */
        unsigned cache=(app.status&1u)?EPD_USB_CACHE:0u;
        if(text || app.view==ROOT || app.view==TREND || app.view==ALBUM ||
            app.view==SMELL_RESULT || app.view==AXES || app.view==HP_RESULT ||
            app.view==FORGET_RESULT)return quick_mode(text)|cache;
    }
    /* Allow time to inspect a cover or pick a title before opening it.
     * The short USB lease holds digital RAM only. No idle stripe writes
     * or long reading lease on the shelf. Leave trials unchanged. */
    bool shelf=!app.quick_pages && (app.status&8u) && app.page==BOOK_PAGE &&
        (app.view==ROOT || app.view==BOOK_LIST);
    if((app.status&1u) &&
       (shelf || photo_role() || (app.page==ENV_PAGE && (app.view==ROOT || app.view==TREND || app.view==TRIM_COMPARE)) ||
        (app.page==NOSE_PAGE && app.view==ROOT) || app.view==ALT_VIEW || app.view==PC_VIEW))
        return EPD_BURST|EPD_USB_CACHE;
    return interactive?EPD_BURST:0;
}
