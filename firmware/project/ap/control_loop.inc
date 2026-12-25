static uint8_t consent[192];
static unsigned confirm_request(model_t *m,const uint8_t *q,bool *redraw)
{
    if(active_reset || m->page!=ENV_PAGE || m->view!=ROOT)return C_BUSY;
    if(!scan_power_ok(m->status&1u,m->mv))return C_POWER;
    if(q[1]==OPTION){
        if(q[2]<1 || q[2]>6)return C_INPUT;
        if(q[2]==1 && (q[3]>63 || (q[3]&ASSIST_DATA)==ASSIST_DATA))return C_INPUT;
        if(q[2]==2)return C_UNSUPPORTED;
        if(q[2]==3 && le(q+4) && (le(q+4)<80000 || le(q+4)>110000))return C_RANGE;
        if(q[2]==4){
            for(unsigned i=0;i<TRIM_COUNT;i++){
                int32_t v=(int32_t)le(q+4+4*i);
                if(v< -trim_limit(i) || v>trim_limit(i))return C_RANGE;
            }
        }
        if(q[2]==5){
            if(q[3]>=PANEL_FIELDS || memcmp(q+8,"ICP1",4))return C_INPUT;
            panel_prefs_t draft=m->prefs;
            unsigned char *field=(unsigned char *)&draft+q[3];
            if(*field!=q[5])return C_CHANGED;
            *field=q[4];
            if(!panel_valid(&draft))return C_RANGE;
            if(m->gray_fault && ((q[3]==PANEL_IMAGE && q[4]>=COVER_PURE) ||
               (q[3]==PANEL_PHOTO && q[4]>=PHOTO_PURE)))return C_UNSUPPORTED;
        }
        if(q[2]==6){
            if(memcmp(q+8,"IHW1",4) || q[3]>1 || q[4]!=(q[3]^1u))return C_INPUT;
            if(!m->home_ready)return C_MISSING;
            if(m->home_toggle || m->home_forget)return C_BUSY;
            if(q[4]!=m->home_enabled)return C_CHANGED;
        }
        reset_mode=q[2]==6?2:q[2]==5?8:q[2];
    }else{
        if(q[2]<1 || q[2]>3 || memcmp(q+16,"CONFIRM",7))return C_INPUT;
        reset_mode=4+q[2];
    }
    memcpy(consent,q,sizeof consent);
    active_reset=rtos_get_time()|1u;
    last_setting=1;
    m->view=REMOTE_CONFIRM;m->remote_action=reset_mode;
    m->remote_value=reset_mode==3?le(q+4):reset_mode==8?q[3]|((unsigned)q[4]<<8):q[3];
    m->remote_accept=false;m->quick_pages=0;
    m->remote_trim=(air_trim_t){0};
    if(reset_mode==4)for(unsigned i=0;i<TRIM_COUNT;i++)m->remote_trim.value[i]=(int32_t)le(q+4+4*i);
    *redraw=true;
    return 0;
}
static bool finish_consent(model_t *m)
{
    if(!active_reset)return false;
    uint32_t age=(rtos_get_time()|1u)-active_reset;
    bool expired=age>=45000u || m->view!=REMOTE_CONFIRM;
    if(!expired && !m->remote_accept)return false;
    bool confirmed=!expired && scan_power_ok(m->status&1u,m->mv) && !job_busy();
    bool ok=false;
    if(confirmed)switch(reset_mode){
    case 1:ok=voice_options_save(consent[3]);break;
    case 2:
        if(consent[2]==6 && consent[4]==m->home_enabled && !m->home_toggle)
            ok=home_push_enable(m,consent[3]!=0);
        break;
    case 3:ok=height_reference(&m->height,le(consent+4)?HEIGHT_QNH:HEIGHT_STANDARD,le(consent+4),rtos_get_time());break;
    case 4:{
        air_trim_t t={0};
        if(monitor_trims(&t)){
            memcpy(t.value,m->remote_trim.value,sizeof t.value);ok=monitor_save_trims(&t);
        }
        break;
    }
    case 5:
        if((m->status&1u) && !transfer.p){bk_reboot();ok=true;}
        break;
    case 6:
        ok=home_push_clear(m);
        ok=voice_options_save(ASSIST_RESTRICTED) && ok;
        ok=monitor_save_trims(&(air_trim_t){.air_only=1}) && ok;
        if(ok)m->air_only=true;
        ok=height_reference(&m->height,HEIGHT_STANDARD,0,rtos_get_time()) && ok;
        m->beacon_target=BEACON_OFF;m->beacon_change=m->beacon!=BEACON_OFF;
        m->energy_target=ENERGY_ECO;m->energy_change=m->energy!=ENERGY_ECO;
        m->prefs=(panel_prefs_t){0};m->panel_change=true;
        ok=panel_store(m) && ok;
        break;
    case 7:if(!transfer.p)ok=forget_management();break;
    case 8:{
        unsigned char *field=(unsigned char *)&m->prefs+consent[3];
        if(*field==consent[5]){
            *field=consent[4];m->panel_change=true;
            ok=panel_store(m);
        }
        break;
    }
    }
    last_setting=ok?2:!confirmed?3:4;
    m->remote_accept=false;m->remote_action=0;active_reset=0;
    memset(consent,0,sizeof consent);
    if(m->view==REMOTE_CONFIRM){m->view=ROOT;m->focus=0;}
    return true;
}
static unsigned action(model_t *m,const uint8_t *q,bool *redraw)
{
    unsigned cmd=q[2],value=q[3];
    switch(cmd){
    case ENV_PAGE:case BOOK_PAGE:case CARD_PAGE:case NOSE_PAGE:
    case GAME_PAGE:case HUB_PAGE:
        app_open_page(m,(page_t)cmd);break;
    case STATUS_PAGE:
        /* A remote status request must not start enrollment. */
        app_open_page(m,STATUS_PAGE);m->view=DEVICE;break;
    case VOICE_PAGE:
        /* Remote navigation must not arm hands-free listening. */
        if(!(voice_options()&ASSIST_PRESS))return C_CONSENT;
        app_open_page(m,VOICE_PAGE);break;
    case 10:app_open_page(m,ENV_PAGE);app_input(m,KEY_OK,false);break;
    case 11:{
        if(value>99)return C_RANGE;
        unsigned index=2;
        while(index<m->photo_count && m->ids[index-2]!=value)index++;
        if(index>=m->photo_count)return C_MISSING;
        app_open_page(m,CARD_PAGE);m->photo=index;m->view=ALBUM;break;
    }
    case 12:case 13:
        if((m->view==ALBUM && m->page==CARD_PAGE) ||
           (m->view==READING && m->page==BOOK_PAGE) || m->view==TREND)
            app_input(m,cmd==12?KEY_PREV:KEY_NEXT,false);
        else return C_INPUT;
        break;
    case 14:m->quick_pages=0;m->clean_request=true;break;
    case 15:app_open_page(m,BOOK_PAGE);app_input(m,KEY_OK,false);break;
    case 16:app_open_page(m,ENV_PAGE);m->view=ALT_VIEW;m->height.imu_due=m->height.baro_due=m->now;break;
    case 17:
        if(m->page!=ENV_PAGE || m->view!=ROOT || !scan_power_ok(m->status&1u,m->mv))return C_BUSY;
        app_open_page(m,NOSE_PAGE);m->view=SMELL_MENU;m->focus=5;app_input(m,KEY_OK,false);break;
    case 19:case 20:case 22:{
        if(transfer.p)return C_BUSY;
        if(cmd==19 && value>=8*(ORIGINAL_END-ORIGINAL))return C_RANGE;
        if(cmd!=19 && !catalog_current(q))return C_CHANGED;
        unsigned i=cmd!=19?value:managed_book(ORIGINAL+value/8,value%8);
        if(i>=book_count())return C_MISSING;
        app_open_page(m,BOOK_PAGE);
        *redraw=true;
        if(cmd==22)return book_show_front(i)?C_OK:C_CHANGED;
        if(!book_select(i)){m->note=book_error();return C_FORMAT;}
        m->view=READING;m->focus=0;
        break;
    }
    case 23:{
        /* 0x23 is a separate single-use consent, not a saved fourth
         * setting. Keep rejecting 3 and all undefined style bitfields. */
        if(value==GC16_ONCE){
            if(!(m->status&1u))return C_POWER;
            if(transfer.p || m->music || m->gc16_request || m->gc16_shown || m->auto_photo)
                return C_BUSY;
            if(m->gray_fault)return C_UNSUPPORTED;
            if(m->page==CARD_PAGE && (m->view==ALBUM || m->view==ROOT || m->view==FRAME_OPTIONS)){
                if(m->photo<2 || m->photo>=m->photo_count)return C_MISSING;
                if(m->ids[m->photo-2]==255 && (!m->projection || m->projection[3]!='4'))return C_MISSING;
                m->view=ALBUM;m->focus=0;
            }else if(m->page==BOOK_PAGE && (m->view==ROOT || m->view==BOOK_INFO)){
                const book_card_t *b=m->view==ROOT?book_jacket(book_choice()):NULL;
                if(!(b?b:book_card())->tone)return C_MISSING;
            }else return C_INPUT;
            m->gc16_base=false;
            m->gc16_request=true;
            break;
        }
        /* Single still transaction. 0..2 changes only the level preference.
         * Bit 4 optionally applies a frame style in the same paint. */
        unsigned level=value&3u,style=(value>>2)&3u;
        bool layout=(value&16u)!=0;
        if(value>=32 || level>=GRAY_COUNT || (layout && !level) ||
           (!layout && style))return C_RANGE;
        if(transfer.p || m->music)return C_BUSY;
        if(level && m->gray_fault)return C_UNSUPPORTED;
        if(m->page==CARD_PAGE && (m->view==ALBUM || m->view==ROOT || m->view==FRAME_OPTIONS)){
            if(layout)m->frame_style=(uint8_t)style;
            m->frame_gray=(uint8_t)level;
            m->auto_photo=false;m->view=ALBUM;m->focus=0;
        }else if(!layout && m->page==BOOK_PAGE && (m->view==ROOT || m->view==BOOK_INFO)){
            const book_card_t *b=m->view==ROOT?book_jacket(book_choice()):NULL;
            if(level && !(b?b:book_card())->tone)return C_MISSING;
            m->cover_mode=level==GRAY_PURE?COVER_PURE:level==GRAY_SMOOTH?COVER_SMOOTH:COVER_SOFT;
        }else return C_INPUT;
        m->quick_pages=0;
        break;
    }
    case 21:{
        unsigned style=value>>4,method=value&15u;
        if(style>=FRAME_COUNT || method>=PRINT_COUNT)return C_RANGE;
        if(m->page!=CARD_PAGE || (m->view!=ALBUM && m->view!=ROOT && m->view!=FRAME_OPTIONS))return C_INPUT;
        m->frame_style=(uint8_t)style;m->frame_tone=(uint8_t)method;m->frame_gray=GRAY_OFF;
        m->auto_photo=false;m->view=ALBUM;m->focus=0;break;
    }
    case 18:if(m->page!=CARD_PAGE)app_open_page(m,CARD_PAGE);app_input(m,KEY_AUTO,false);break;
    default:return C_UNSUPPORTED;
    }
    if(cmd!=23 || value!=GC16_ONCE)m->gc16_request=false;
    *redraw=true;
    return 0;
}
static unsigned perform(model_t *m,bool idle,bool *redraw)
{
    const uint8_t *q=mailbox.request;uint8_t *a=mailbox.answer;
    if(q[1]==SNAPSHOT){snapshot(m,a);return C_OK;}
    if(q[1]==PANEL_GET){
        a[4]=1;memcpy(a+5,&m->prefs,PANEL_FIELDS);
        return C_OK;
    }
    if(q[1]==HOME_WIFI){
        if(!mailbox.wired)return C_UNSUPPORTED;
        if(!(m->status&1u))return C_POWER;
        if(q[2] && (!idle || active_reset || transfer.p || m->view==FORGET ||
                    m->view==FORGET_RESULT || m->view==FORGET_CLIENTS || m->home_toggle || m->home_forget))return C_BUSY;
        unsigned status=home_push_control(m,q,a);
        if(q[2] && m->view==HA_OPTIONS)*redraw=true;
        return status;
    }
    if(q[1]==ENERGY_STATS){
        energy_stats_t p=energy_stats();
        a[4]=1;a[5]=m->energy;a[6]=m->energy_quiet;a[7]=m->paper_idle;
        set32(a+8,p.votes);set32(a+12,p.refused);set32(a+16,p.rtc_events);
        set32(a+20,p.last_ms);set32(a+24,p.longest_ms);
        set32(a+28,(uint32_t)p.voted_ms);set32(a+32,(uint32_t)(p.voted_ms>>32));
        set32(a+36,rtos_get_time());set32(a+40,m->status);
        a[44]=m->energy_rate;a[45]=m->demand.reserve;
        const energy_meter_t *meter=&m->battery_time;
        a[46]=1;a[47]=meter->active?1:meter->have_last?2:0;
        if(a[47]){
            const energy_period_t *b=meter->active?&meter->current:&meter->last;
            for(unsigned i=0;i<10u;i++){
                uint64_t ms=i<E_BUCKETS?b->ms[i]:i==7?b->wifi:i==8?b->drive:b->permitted;
                set32(a+48+i*8,(uint32_t)ms);set32(a+52+i*8,(uint32_t)(ms>>32));
            }
            set32(a+128,b->activations);
        }
        /* Optional, backwards-compatible D17 extension. Only counts, no
         * input sequences. Measure cadence on battery without a USB lead. */
        monitor_timing_t t=monitor_timing();
        memcpy(a+132,"WAK1",4);
        set32(a+136,p.key_irqs);set32(a+140,p.key_actions);
        set32(a+144,p.key_fallback);set32(a+148,p.supply_irqs);
        set32(a+152,t.samples);set32(a+156,t.warnings);set32(a+160,t.max_late_ms);
        set32(a+164,t.battery_samples);set32(a+168,t.battery_warnings);
        set32(a+172,t.battery_max_late_ms);set32(a+176,p.battery_actions);
        return C_OK;
    }
    if(q[1]==HOME_PREVIEW){
        /* Wired self-test only. Build all pages from one fresh report,
         * without changing saved consent, the radio or the screen. */
        if(!mailbox.wired)return C_UNSUPPORTED;
        if(!(m->status&1u))return C_POWER;
        if(m->sensor_owned || m->sulfur_auto || m->hp_pending || job_busy())return C_BUSY;
        env_report_t r={0};
        if(!monitor_get(&r))return C_BUSY;
        uint32_t now=rtos_get_time();
        ink_beacon_config_t cfg=ink_beacon_settings(BEACON_INKCARD,m->mv,m->status,&m->height);
        for(unsigned i=0;i<3;i++){
            if(ink_home_ad(a+16+i*31,&r,now,&cfg,i,(uint8_t)(r.serial*3u+i))!=31)return C_BUSY;
        }
        a[4]=1;a[5]=m->beacon;a[6]=3;a[7]=31;
        set32(a+8,r.serial);set32(a+12,now-r.published);
        return C_OK;
    }
    if(q[1]==PC_SAMPLE){
        /* A separate, explicit view is the only input gate. Never
         * navigate the card, change settings, or queue a late sample. */
        if(m->page!=HUB_PAGE || m->view!=PC_VIEW)return C_CONSENT;
        if(active_reset || transfer.p || m->music || job_busy())return C_BUSY;
        pc_metrics_t next={0};
        if(!pc_decode(q,&next))return C_INPUT;
        pc_panel_t *p=&m->pc;
        if(pc_expire(p,m->now))*redraw=true;
        if(p->live && p->owner!=mailbox.peer)return C_OCCUPIED;
        if(p->live && (uint32_t)(m->now-p->received)<PC_THROTTLE)return C_BUSY;
        if(!p->live || memcmp(&next,&p->data,sizeof next))*redraw=true;
        pc_record(p,&next);
        p->received=m->now;p->data=next;p->owner=mailbox.peer;
        p->live=true;p->disconnected=false;
        memcpy(a+4,q+4,4);
        return C_OK;
    }
    if(q[1]==TF_METER){
        if(!mailbox.wired)return C_UNSUPPORTED;
        if(memcmp(q+4,"TF-RAIL1",8) || q[2]>2 || q[3])return C_INPUT;
        if(q[2]==0)card_meter_stop();
        if(q[2]==1){
            if(!(m->status&1u))return C_POWER;
            if(!idle || m->page!=ENV_PAGE || m->view!=ROOT || m->quick_pages ||
               active_reset || transfer.p || job_busy() || inference_active() ||
               m->hp_pending || card_meter_active())return C_BUSY;
            if(!card_meter_start())return C_POWER;
        }
        uint32_t left=card_meter_poll(true);
        a[4]=left!=0;a[5]=card_present();set32(a+8,left);
        return C_OK;
    }
    if(card_meter_active())return C_BUSY;
    if(q[1]==CLOSE)return file_action(m,q,mailbox.peer,a,redraw);
    bool files=(q[1]>=LIST && q[1]<=REMOVE) || q[1]==CATALOG || q[1]==JACKET || q[1]==FLUSH_BOOK;
    if(!idle || active_reset || m->view==REMOTE_CONFIRM || m->view==FORGET_CLIENTS ||
       m->view==PAIR || m->view==TAG_WRITE || m->view==TRIM_CONFIRM || m->view==FORGET ||
       m->view==MIC_CHECK || m->view==MODULE_PLAY || m->view==SPEED_PROMPT || m->view==GRAY_PROMPT || m->view==PURGE_PROMPT ||
       m->view==ASSIST_PREFS || m->view==ALT_EDIT || m->view==TRIM_EDIT || m->quick_pages ||
       m->height.fix.kind || job_busy() || inference_active() || m->hp_pending)return C_BUSY;
    if(m->view==OWNER_REQUEST){
        /* Only a deliberate Home action from an authenticated client may
         * leave an empty enrollment screen. Never accept/cancel an incoming
         * authorization on behalf of the user. Passive D0 reads do nothing. */
        if((!files && (q[1]!=ACT || q[2]!=ENV_PAGE || q[3])) || m->owner_code)return C_BUSY;
        uint32_t f=rtos_enter_critical();
        bool occupied=enrollment.pending || enrollment.committing;
        if(!occupied && !files)enrollment.accepting=false;
        rtos_exit_critical(f);
        if(occupied)return C_BUSY;
    }
    switch(q[1]){
    case ACT:return action(m,q,redraw);
    case CATALOG:return catalog(q,a);
    case JACKET:return jacket_preview(m,q,mailbox.peer,a,redraw);
    case RESET:case OPTION:return confirm_request(m,q,redraw);
    case LIST:case PUT:case GET:case COMMIT:case REMOVE:case FLUSH_BOOK:
        /* TF operations are serialized here. Only the consent and active
         * task guards above are relevant, not the page being viewed. */
        return file_action(m,q,mailbox.peer,a,redraw);
    default:return C_UNSUPPORTED;
    }
}
static void result(uint8_t *a,unsigned op,unsigned error)
{
    a[0]='D';a[1]=error;a[2]=op;a[3]=1;
}
bool control_pending(void)
{
    return __atomic_load_n(&mailbox.state,__ATOMIC_ACQUIRE)!=IDLE;
}
bool control_media_idle(void)
{
    unsigned state=IDLE;
    if(!__atomic_compare_exchange_n(&mailbox.state,&state,HANDLING,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))
        return false;
    bool idle=!transfer.p;
    __atomic_store_n(&mailbox.state,IDLE,__ATOMIC_RELEASE);
    return idle;
}
bool control_tick(model_t *m,bool idle,bool *redraw)
{
    if(card_meter_active())
        (void)card_meter_poll(idle && (m->status&1u) && m->page==ENV_PAGE && m->view==ROOT);
    bool changed=pairing_tick(m);
    if(m->forget_clients){
        m->forget_clients=false;
        if(m->view==FORGET_CLIENTS && m->focus==1){
            if(transfer.p || job_busy() || active_reset || enrollment.pending ||
               card_meter_active() || inference_active() || m->music)m->note="设备忙，请稍后重试";
            else if(!scan_power_ok(m->status&1u,m->mv))m->note="电量不足";
            else if(!forget_management())m->note="部分配对未清除";
            else{
                m->view=OWNER_REQUEST;m->focus=LINK_BLE;
                m->note="已忘记所有配对设备";
                m->owner_count=0;m->can_join=false;
            }
            changed=true;
        }
    }
    if(finish_consent(m))changed=true;
    if(changed)*redraw=true;
    unsigned state=QUEUED;
    if(!__atomic_compare_exchange_n(&mailbox.state,&state,HANDLING,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)){
        state=IDLE;
        if(__atomic_compare_exchange_n(&mailbox.state,&state,HANDLING,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)){
            if(transfer.p && (uint32_t)(rtos_get_time()-transfer.time)>120000u)release_buffer();
            __atomic_store_n(&mailbox.state,IDLE,__ATOMIC_RELEASE);
        }
        return changed;
    }
    memset(mailbox.answer,0,sizeof mailbox.answer);
    unsigned status=perform(m,idle,redraw);
    result(mailbox.answer,mailbox.request[1],status);
    if(mailbox.request[1]==HOME_WIFI)memset(mailbox.request,0,sizeof mailbox.request);
    state=HANDLING;
    if(!__atomic_compare_exchange_n(&mailbox.state,&state,COMPLETE,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))
        __atomic_store_n(&mailbox.state,IDLE,__ATOMIC_RELEASE);
    return true;
}
void control_request(uint8_t d[192],unsigned peer,bool wired)
{
    unsigned op=d[1],state=IDLE;
    for(int attempt=0;attempt<4;attempt++){
        state=IDLE;
        if(__atomic_compare_exchange_n(&mailbox.state,&state,STREAMING,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))break;
        rtos_delay_milliseconds(2);
    }
    if(state!=IDLE){memset(d,0,192);result(d,op,C_BUSY);return;}
    if(op==APPEND || op==FETCH){
        uint8_t a[192]={0};
        unsigned status=block(d,peer,a);result(a,op,status);
        memcpy(d,a,192);
        __atomic_store_n(&mailbox.state,IDLE,__ATOMIC_RELEASE);
        return;
    }
    mailbox.wired=wired;mailbox.peer=peer;memcpy(mailbox.request,d,192);
    __atomic_store_n(&mailbox.state,QUEUED,__ATOMIC_RELEASE);controls_notify();
    uint32_t start=rtos_get_time();
    for(;;){
        state=__atomic_load_n(&mailbox.state,__ATOMIC_ACQUIRE);
        if(state==COMPLETE){
            memcpy(d,mailbox.answer,192);
            __atomic_store_n(&mailbox.state,IDLE,__ATOMIC_RELEASE);return;
        }
        if((uint32_t)(rtos_get_time()-start)>((op==COMMIT || op==GET || op==JACKET || (op==ACT && (d[2]==19 || d[2]==20 || d[2]==22 || d[2]==15)))?90000u:9000u)){
            if(state!=QUEUED && state!=HANDLING)continue;
            if(!__atomic_compare_exchange_n(&mailbox.state,&state,state==QUEUED?STREAMING:ABANDONED,
                false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))continue;
            if(state==QUEUED){
                memset(mailbox.request,0,sizeof mailbox.request);
                __atomic_store_n(&mailbox.state,IDLE,__ATOMIC_RELEASE);
            }
            memset(d,0,192);result(d,op,C_TIMEOUT);return;
        }
        rtos_delay_milliseconds(4);
    }
}
