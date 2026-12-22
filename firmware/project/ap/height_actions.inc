static void height_open(model_t *m)
{
    m->view=ALT_VIEW;m->focus=0;
    elevation_t *z=&m->height;
    z->chart=false;
    if(!z->reference)height_reset(z);
    z->baro_due=z->imu_due=m->now;
}
static void height_input(model_t *m,button_t key)
{
    elevation_t *z=&m->height;
    int dir=key==KEY_PREV||key==KEY_SOUND?-1:key==KEY_NEXT||key==KEY_AUTO?1:0;
    if(!dir && key!=KEY_OK)return;
    if(m->view==ALT_VIEW){
        if(z->fix.kind){
            if(key==KEY_OK)height_fix_cancel(z,m->now);
            return;
        }
        z->fix.status=FIX_READY;
        if(dir)z->chart=!z->chart;
        else{m->view=ALT_MENU;m->focus=0;}
        return;
    }
    if(m->view==ALT_EDIT){
        bool qnh=m->focus==2;
        if(dir){
            /* Adjust the increment independently of the target. QNH
             * uses integer Pa, so starting at 1013.25 no longer forces
             * every reachable pressure to end in a five. */
            if(key==KEY_SOUND || key==KEY_AUTO){
                if(key==KEY_SOUND && z->step_index<HEIGHT_STEPS-1)z->step_index++;
                if(key==KEY_AUTO && z->step_index)z->step_index--;
                return;
            }
            static const uint16_t scale[HEIGHT_STEPS]={1,10,100,1000,10000};
            int step=scale[z->step_index<HEIGHT_STEPS?z->step_index:0];
            int32_t low=qnh?80000:-5000,high=qnh?110000:90000;
            int32_t val=z->edit_value-dir*step;
            z->edit_value=val<low?low:val>high?high:val;
        }else if(qnh?height_reference(z,HEIGHT_QNH,z->edit_value,m->now):
                      height_fix_begin(z,FIX_LOCAL,z->edit_value,m->now)){
            m->view=ALT_VIEW;m->focus=0;z->chart=false;
        }else m->note="请核对参考值和气压";
        return;
    }
    if(dir){m->focus=cycle(m->focus,dir,5);return;}
    if(!m->focus){
        if(!height_fresh(z,m->now) || z->suspect ||
           !height_fix_begin(z,FIX_ZERO,0,m->now)){m->note="请等待气压稳定";return;}
    }else if(m->focus<=2){
        if(m->focus==1 && (!height_fresh(z,m->now)||z->suspect)){
            m->note="请等待气压稳定";return;
        }
        int32_t h=z->height10;
        z->edit_value=m->focus==2?(int32_t)(z->reference+.5f):h< -5000?-5000:h>90000?90000:h;
        z->step_index=1; /* 1 m or 0.10 hPa. */
        m->view=ALT_EDIT;return;
    }else if(m->focus==3)(void)height_reference(z,HEIGHT_STANDARD,0,m->now);
    m->view=ALT_VIEW;m->focus=0;z->chart=false;
}
