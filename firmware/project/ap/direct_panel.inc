/* Invoked by the UI thread before ticking pairing and after deciding
 * consent. No remote command can request DIRECT_STARTING. */
static bool direct_panel(model_t *m,bool allow_start)
{
    bool redraw=false;
    if(m->direct_end){
        m->direct_end=false;
        net_direct_stop();
    }
    if(m->direct_begin){
        m->direct_begin=false;
        if(m->view==DIRECT_OPTIONS && (!allow_start || !net_direct_start())){
            m->note="设备使用中，请稍后重试";
            redraw=true;
        }
    }
    direct_state_t phase=net_direct_view(NULL);
    if(phase!=m->direct){
        m->direct=phase;
        redraw=true;
        if(m->view==DIRECT_OPTIONS && phase==DIRECT_ON){
            m->view=OWNER_REQUEST;
            m->via_direct=true;
            m->manage_open=true;
            m->note=NULL;
        }
    }
    if(m->via_direct && phase!=DIRECT_ON){
        m->owner_deny=true;m->via_direct=false;
        m->view=DIRECT_OPTIONS;m->page=HUB_PAGE;m->note="直连已关闭";
        m->clean_request=true;redraw=true;
    }
    return redraw;
}
static bool direct_paint(model_t *m)
{
    bool show=m->via_direct && m->view==OWNER_REQUEST && !m->owner_code && m->direct==DIRECT_ON;
    if(show && !m->hotspot.ssid[0])return net_direct_view(&m->hotspot)==DIRECT_ON;
    if(!show && m->hotspot.ssid[0]){
        memset(&m->hotspot,0,sizeof m->hotspot);
        m->clean_request=true;
        return true;
    }
    return false;
}
