/* Freeze one locally measured median only while the reference is being
 * keyed in. No sample or proposed correction is ever saved here. */
static unsigned compare_channel(unsigned i)
{
    return i==TRIM_PA?REF_PA:i==TRIM_RH?REF_RH:REF_TEMP;
}
static bool compare_read(model_t *m)
{
    reference_t a;
    monitor_reference(&a);
    bool usb=(m->status&1u)!=0;
    if(a.why>=REF_FILL && a.usb!=usb)a=(reference_t){.why=REF_POWER,.usb=usb};
    reference_t *b=&m->comparison;
    bool changed=a.why!=b->why || a.count!=b->count || a.ready!=b->ready || a.usb!=b->usb ||
        memcmp(a.median,b->median,sizeof a.median) || memcmp(a.spread,b->spread,sizeof a.spread);
    *b=a;
    m->compare_due=m->now+(usb?6000u:15000u);
    return changed;
}
static void compare_cancel(model_t *m)
{
    if(m->focus<TRIM_COUNT)m->trim_draft.value[m->focus]=m->trim_before;
    m->focus=compare_channel(m->focus);
    m->compare_edit=false;m->view=TRIM_COMPARE;
    (void)compare_read(m);
}
bool app_compare_tick(model_t *m)
{
    if(m->view==TRIM_EDIT && m->compare_edit){
        bool power=((m->status&1u)!=0)!=m->comparison.usb;
        if(!power && !badge_due(m->now,m->compare_due))return false;
        compare_cancel(m);
        m->note=power?"供电已改变，本项已取消":"已超过三分钟，请重新比对";
        return true;
    }
    if(m->view!=TRIM_COMPARE || (!badge_due(m->now,m->compare_due) &&
        (m->comparison.why<REF_FILL || m->comparison.usb==((m->status&1u)!=0))))return false;
    if(!compare_read(m))return false;
    m->note=NULL;
    return true;
}
static bool compare_target_valid(const model_t *m,unsigned i,int draft)
{
    unsigned k=compare_channel(i);
    int target=reference_round(m->comparison.median[k],k)+draft-m->trim_saved.value[i];
    if(k==REF_RH)return target>=0 && target<=10000;
    if(k==REF_PA)return target>=30000 && target<=110000;
    return target>=-4000 && target<=8500;
}


static void compare_select(model_t *m,int dir)
{
    if(dir){m->focus=cycle(m->focus,dir,REF_CHANNELS);return;}
    unsigned channel=m->focus;
    (void)compare_read(m);
    if(channel>=REF_CHANNELS || m->comparison.why!=REF_READY ||
       !(m->comparison.ready&(1u<<channel))){
        m->note="等读数稳定后再输入参考值";
        return;
    }
    unsigned power=m->comparison.usb?TRIM_USB:TRIM_BAT;
    if(channel==REF_RH && m->trim_draft.value[power]!=m->trim_saved.value[power]){
        m->note="先保存温度修正，稳定后校湿度";
        return;
    }
    unsigned i=channel==REF_RH?TRIM_RH:channel==REF_PA?TRIM_PA:power;
    m->focus=i;m->trim_before=m->trim_draft.value[i];
    if(!compare_target_valid(m,i,m->trim_before))m->trim_draft.value[i]=m->trim_saved.value[i];
    m->view=TRIM_EDIT;m->compare_edit=true;
    m->compare_due=m->now+180000u;
}
