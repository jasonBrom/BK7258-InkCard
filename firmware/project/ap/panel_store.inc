/* Written by the foreground task, once per confirmed change. The old
 * record stays valid across brown-outs or a failed readback. */
typedef struct { uint32_t tag,serial; panel_prefs_t prefs; uint32_t crc; } panel_record_t;
static panel_record_t panel_saved;
static int panel_slot;

static const char *panel_key(unsigned i){return i?"ink.ui1":"ink.ui0";}

static bool panel_read(unsigned i,panel_record_t *v)
{
    return bk_get_env_enhance(panel_key(i),v,sizeof *v)==(int)sizeof *v &&
        v->tag==0x31495549u && panel_valid(&v->prefs) &&
        v->crc==badge_crc32(v,offsetof(panel_record_t,crc));
}

static void panel_install(model_t *m)
{
    m->prefs=panel_saved.prefs;
    panel_apply(m);
    controls_profile(m->prefs.reverse,panel_hold_ms(m->prefs.hold));
}

static void panel_load(model_t *m)
{
    panel_slot=-1;
    panel_saved=(panel_record_t){.tag=0x31495549u};
    for(int i=0;i<2;i++){
        panel_record_t v;
        if(panel_read(i,&v) && (panel_slot<0 || (int32_t)(v.serial-panel_saved.serial)>0)){
            panel_slot=i;panel_saved=v;
        }
    }
    m->panel_change=false;
    panel_install(m);
}

bool panel_store(model_t *m)
{
    if(!m->panel_change)return true;
    m->panel_change=false;
    bool ok=true;
    if(memcmp(&m->prefs,&panel_saved.prefs,sizeof m->prefs)){
        int next=panel_slot==0?1:0;
        panel_record_t record=panel_saved,check={0};
        record.serial++;record.prefs=m->prefs;
        record.crc=badge_crc32(&record,offsetof(panel_record_t,crc));
        bool powered=scan_power_ok(m->status&1u,m->mv);
        ok=powered && panel_valid(&m->prefs) &&
           bk_set_env_enhance(panel_key(next),&record,sizeof record)==EF_NO_ERR &&
           panel_read(next,&check) && !memcmp(&record,&check,sizeof check);
        if(ok){panel_slot=next;panel_saved=record;}
        else m->note=powered?"未能保存设置":"电量不足，未保存";
    }
    panel_install(m);
    return ok;
}
