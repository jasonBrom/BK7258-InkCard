/* Keep cloud access tied to the same page as the wake gate. The network
 * thread cannot ask the UI task to perform a measurement or start a scan. */
static void offer_sample(bool allow,uint32_t now)
{
    static bool offered;
    static uint32_t due;
    unsigned options=voice_options();
    if(!allow || (options&ASSIST_PRIVATE)){
        if(offered)voice_offer_environment(NULL);
        offered=false;
        return;
    }
    if(offered && !badge_due(now,due))return;
    offered=true;due=now+900u;
    env_report_t a={0};
    bool fresh=monitor_get(&a);
    bool held=app.sensor_owned || (fresh?(a.recovering && !climate_without_gas(&a)):app.hold_air);
    /* Historical values stay on the panel. Never include stale gas with
     * a newer climate timestamp in the assistant's environment payload. */
    if(held)a=(env_report_t){0};
    voice_environment_t data={
        .allow=true,.valid=fresh && !held && a.serial && a.env.valid && a.climate==CLIMATE_OK,.held=held,
        .sampled=a.published,.temp100=a.env.temp_centi,.rh100=a.env.rh_centi,.pa=a.env.pressure_pa,
        .thermal_tail=a.thermal_tail,.iaq=iaq_ready(&a.q),.post_scan=a.post_scan,.index10=display_iaq(&a),.confidence=a.q.accuracy,
        .stationary=static_iaq_ready(&a.q),.static10=a.q.static10,
        .tvoc=tvoc_ready(&a.q),.ppb=display_tvoc(&a),
        .match=app.sulfur_valid,.match_time=app.sulfur_at,.sulfur10=app.sulfur_score
    };
    elevation_t *z=&app.height;
    if(!(options&ASSIST_EXTRA)){
        data.pa=data.static10=data.ppb=data.match_time=data.sulfur10=0u;
        data.stationary=data.tvoc=data.match=false;
    }else if(fresh && !held && data.valid && z->reference_type && !z->reference_old &&
        (uint32_t)(now-z->reference_at)<10800000u){
        /* Preserve the calibrated pressure track, even with the gyro
         * off outside the altitude view. Do not turn a lone point after
         * an interruption or a rejected pressure jump into an answer. */
        if(!z->fix.kind){
            (void)height_sample(z,a.env,a.published,a.serial);
            if(z->tracked>=2u && z->serial==a.serial && z->observed==a.published &&
               height_calibrated(z,now) && z->height10!=INT32_MIN){
                data.height10=z->height10;
                data.altitude_reference=z->reference_at;
                data.altitude=true;
            }
        }
    }
    voice_offer_environment(&data);
}
typedef struct {uint32_t painted,after;bool throttle;} chat_paint_t;
static bool chat_trigger(chat_paint_t *p,int v,uint32_t now,uint32_t revision,uint32_t *delay)
{
    *delay=UINT32_MAX;
    if(app.page!=VOICE_PAGE || app.view!=ROOT || app.music || app.bridge){
        p->throttle=false;
        return false;
    }
    if(v==VOICE_STARTING || v==VOICE_LISTENING || (v==VOICE_THINKING && app.voice!=v)){
        app.reply_page=0;app.reply_pinned=false;
    }
    bool stream=v==VOICE_THINKING || v==VOICE_TEXT || v==VOICE_PLAYING;
    if(!stream)p->throttle=false;
    if(!stream && v!=VOICE_FOLLOW && v!=VOICE_DONE && v!=VOICE_ERROR)return false;
    if(revision==p->painted && v==app.voice)return false;
    if(stream && p->throttle && v==app.voice && !badge_due(now,p->after)){
        *delay=remaining_ms(now,p->after);return false;
    }
    unsigned pages=voice_pages();
    if(pages && (!app.reply_pinned || app.reply_page>=pages))app.reply_page=pages-1;
    return true;
}
static void chat_commit(chat_paint_t *p,uint32_t revision,uint32_t start)
{
    if(app.page!=VOICE_PAGE || app.view!=ROOT)return;
    p->painted=revision;
    p->throttle=app.voice==VOICE_THINKING || app.voice==VOICE_TEXT || app.voice==VOICE_PLAYING;
    /* Coalesce bursty tokens. The actual panel BUSY interval always wins. */
    unsigned interval=app.quick_profile==QUICK_LIGHT?96u:app.quick_profile==QUICK_DEEP?180u:135u;
    p->after=start+(app.quick_pages?interval:1050u);
}
