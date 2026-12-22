/* IMU warm-up and data-ready polling are nonblocking. Only the height view
 * powers the gyro. The BME remains exclusively owned by the LP worker. */
static bool height_page(view_t view)
{
    return view==ALT_VIEW || view==ALT_MENU || view==ALT_EDIT;
}
static void height_motion(elevation_t *z,uint32_t now)
{
    if(!z->running || !badge_due(now,z->imu_due))return;
    int16_t axis[6];
    int got=imu_stream_next(axis);
    if(got>0){
        height_axes(z,axis,now);z->imu_errors=0;
    }else{
        z->imu_errors+=got<0?5:1;
        if(z->imu_errors>=15){
            height_axes(z,NULL,now);(void)imu_stream_end();
            z->running=false;
        }
    }
    z->imu_due=now+(z->running?42u:10000u);
}
/* Do not lose nearly a second of angular motion during a factory
 * refresh. Only poll a live stream. No display, monitor or file calls. */
static void height_busy(uint32_t now)
{
    if(app.view==ALT_VIEW)height_motion(&app.height,now);
}
static bool height_poll(model_t *m,uint32_t now,bool enabled)
{
    elevation_t *z=&m->height;
    bool page=height_page(m->view),visible=m->view==ALT_VIEW && enabled;
    if(z->reference_type && now-z->reference_at>=10800000u)z->reference_old=true;
    bool notify=height_fix_tick(z,now);
    if(z->fix.kind && m->view!=ALT_VIEW)height_fix_cancel(z,now);
    if(!visible){
        if(z->running){
            bool off=imu_stream_end();
            z->running=false;
            z->imu_mode=off?IMU_IDLE:IMU_LOST;
        }
        z->quiet_frames=z->imu_errors=0;
        z->imu_due=now+300u;
        z->has_imu=z->had_motion=z->force_motion=z->offset_still=false;
        if(!page)return false;
    }else if(z->imu_mode==IMU_IDLE || badge_due(now,z->imu_due)){
        if(!z->running){
            if(imu_stream_begin()){
                z->running=true;z->imu_errors=0;
                z->imu_mode=IMU_SEARCH;z->imu_due=now+310u;
            }else{
                height_axes(z,NULL,now);z->imu_due=now+10000u;
            }
        }else{
            height_motion(z,now);
        }
    }
    if(!badge_due(now,z->baro_due))return notify && m->view==ALT_VIEW;
    z->baro_due=now+300u;
    env_report_t a={0};
    if(!monitor_get(&a) || a.recovering || !a.env.valid){
        bool redraw=z->sampled && !height_fresh(z,now);
        if(redraw)z->sampled=false;
        return (notify || redraw) && m->view==ALT_VIEW;
    }
    if(a.serial==z->serial && z->sampled)return notify && m->view==ALT_VIEW;
    m->env=a.env;m->air=a;
    reading_t r=a.env;
    if(a.climate!=CLIMATE_OK){r.temp_centi=INT16_MIN;r.rh_centi=0;}
    bool changed=height_sample(z,r,a.published,a.serial);
    return (notify || changed) && m->view==ALT_VIEW;
}
static uint32_t height_timeout(const model_t *m,uint32_t now)
{
    const elevation_t *z=&m->height;
    if(!height_page(m->view))return UINT32_MAX;
    uint32_t n=remaining_ms(now,z->baro_due);
    if(m->view==ALT_VIEW && (z->running || z->imu_mode==IMU_LOST)){
        uint32_t k=remaining_ms(now,z->imu_due);
        if(k<n)n=k;
    }
    return n;
}
