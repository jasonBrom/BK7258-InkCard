#include "compare_actions.inc"
static void trim_open(model_t *m)
{
    m->view=TRIM_LIST;m->focus=(m->status&1u)?TRIM_USB:TRIM_BAT;
    m->trim_draft=(air_trim_t){0};
    m->trim_ready=monitor_trims(&m->trim_draft);
    m->trim_saved=m->trim_draft;m->compare_edit=false;
}

static void trim_apply(model_t *m)
{
    m->view=TRIM_LIST;
    m->compare_edit=false;
    if(!memcmp(&m->trim_saved,&m->trim_draft,sizeof m->trim_saved))return;
    air_trim_t before=m->trim_saved;
    if(!scan_power_ok(m->status&1,m->mv))m->note="电量不足，未保存";
    else if(monitor_save_trims(&m->trim_draft)){
        m->air_only=m->trim_draft.air_only!=0;
        m->trim_saved=m->trim_draft;
        if(before.value[TRIM_PA]!=m->trim_draft.value[TRIM_PA])height_reset(&m->height);
        if(memcmp(before.value,m->trim_draft.value,sizeof before.value)){
            m->previous_air=(env_report_t){0};m->hold_air=m->hold_gas=false;
            m->air=(env_report_t){0};m->env=(reading_t){0};
        }
        return;
    }else m->note="未能保存设置";
    m->trim_draft=m->trim_saved;
}
static void trim_input(model_t *m,button_t key,bool can_confirm)
{
    unsigned i=m->focus;
    int dir=key==KEY_SOUND||key==KEY_PREV?-1:key==KEY_AUTO||key==KEY_NEXT?1:0;
    if(m->view==TRIM_COMPARE){
        if(dir || key==KEY_OK)compare_select(m,dir);
        return;
    }
    if(m->view==TRIM_EDIT){
        if(m->compare_edit && app_compare_tick(m))return;
        if(i==ENV_STRATEGY){
            if(dir)m->trim_draft.air_only^=1u;
            else if(key==KEY_OK)trim_apply(m);
            return;
        }
        if(i>=TRIM_COUNT){trim_open(m);return;}
        if(dir){
            bool coarse=key==KEY_SOUND||key==KEY_AUTO;
            int step=coarse?100:i==TRIM_PA?1:10;
            int value=m->trim_draft.value[i]-dir*step;
            int limit=trim_limit(i);
            if(m->compare_edit && (value< -limit || value>limit || !compare_target_valid(m,i,value))){
                m->note="超出本项可调范围";return;
            }
            m->trim_draft.value[i]=(int16_t)(value< -limit?-limit:value>limit?limit:value);
        }else if(key==KEY_OK){
            if(m->compare_edit)m->focus=ENV_COMPARE;
            trim_apply(m);
        }
        return;
    }
    if(m->view==TRIM_CONFIRM){
        if(key!=KEY_OK || !can_confirm)return;
        memset(m->trim_draft.value,0,sizeof m->trim_draft.value);
        trim_apply(m);
        return;
    }
    if(dir){m->focus=cycle(i,dir,ENV_OPTIONS);return;}
    if(key!=KEY_OK || !m->trim_ready)return;
    if(i<TRIM_COUNT){
        m->view=TRIM_EDIT;
        m->trim_before=m->trim_draft.value[i];
    }else if(i==ENV_STRATEGY){
        m->view=TRIM_EDIT;m->trim_before=(int16_t)m->trim_draft.air_only;
    }else if(i==ENV_COMPARE){
        m->view=TRIM_COMPARE;m->focus=0;m->compare_edit=false;(void)compare_read(m);
    }else if(i==ENV_RESET)m->view=TRIM_CONFIRM;
}
