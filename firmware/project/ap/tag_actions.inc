static void tag_home(model_t *m)
{
    m->view=TAG;m->focus=0;m->note=NULL;
    memset(&m->tag,0,sizeof m->tag);
    m->uid_ok=tag_read(&m->tag.current);
    if(m->uid_ok){
        memcpy(m->uid,m->tag.current.guard,3);memcpy(m->uid+3,m->tag.current.guard+4,4);
    }
}
bool app_tag_expire(model_t *m)
{
    if(m->view!=TAG && m->view!=TAG_DETAIL && m->view!=TAG_WRITE)return false;
    bool changed=m->tag.current.online && m->tag.current.epoch!=nfc_field_epoch();
    if(m->view!=TAG_WRITE){
        /* IRQ is only a hint. No I2C while a phone may be writing. */
        if(changed && !m->tag.stale){m->tag.stale=true;return true;}
        return false;
    }
    if(!changed && !badge_due(m->now,m->tag.expires))return false;
    /* A later press must not apply a proposal left visible when the
     * owner stepped away. There is no background write or RF read. */
    m->view=TAG;
    memset(m->tag.proposal,0,sizeof m->tag.proposal);
    memset(m->tag.preview,0,sizeof m->tag.preview);
    if(changed){
        m->view=TAG_RESULT;m->tag.outcome=TAG_CHANGED;
    }else m->note="确认已超时，请重新选择";
    return true;
}
static bool tag_load_file(tag_ui_t *tag)
{
    char text[TAG_URL_MAX+6]={0};
    storage_read_begin();
    int n=storage_size("NFC.TXT");
    bool ok=n>0 && n<(int)sizeof text && storage_read("NFC.TXT",text,(unsigned)n);
    storage_read_end();
    if(!ok || memchr(text,0,(size_t)n))return false;
    if(n && text[n-1]=='\n')text[--n]=0;
    if(n && text[n-1]=='\r')text[--n]=0;
    const char *p=!strncmp(text,"\xef\xbb\xbf",3)?text+3:text;
    unsigned kind=(!strncmp(p,"https://",8) || !strcmp(p,TAG_CONNECT))?TAG_URI:TAG_TEXT;
    if(!strncmp(p,"http://",7) || !tag_encode(tag->proposal,kind,p))return false;
    tag->kind=kind;
    memcpy(tag->preview,p,strlen(p)+1);
    return true;
}
static bool tag_environment(tag_ui_t *tag)
{
    env_report_t a;
    if(!monitor_get(&a) || a.recovering || !a.env.valid || a.climate!=CLIMATE_OK ||
        a.env.temp_centi< -4500 || a.env.temp_centi>8500 || a.env.rh_centi>10000)return false;
    unsigned temp=(unsigned)(a.env.temp_centi<0?-a.env.temp_centi:a.env.temp_centi);
    unsigned rh=a.env.rh_centi;
    char iaq[12]="--";
    if(iaq_ready(&a.q))snprintf(iaq,sizeof iaq,"%u",(display_iaq(&a)+5)/10);
    int n=snprintf(tag->preview,sizeof tag->preview,"%s%u.%u°C  %u.%u%% RH  IAQ %s",
        a.env.temp_centi<0 && temp>=5?"-":"",(temp+5)/100,(temp+5)/10%10,
        (rh+5)/100,(rh+5)/10%10,iaq);
    tag->kind=TAG_TEXT;
    return n>0 && n<=(int)TAG_TEXT_MAX && tag_encode(tag->proposal,TAG_TEXT,tag->preview);
}
static void tag_input(model_t *m,button_t key,bool can_confirm)
{
    tag_ui_t *tag=&m->tag;
    int dir=key==KEY_PREV||key==KEY_SOUND?-1:key==KEY_NEXT||key==KEY_AUTO?1:0;
    if(!dir && key!=KEY_OK)return;
    if(m->view==TAG_WRITE){
        if(app_tag_expire(m) || key!=KEY_OK || !can_confirm)return;
        if(!scan_power_ok(m->status&1,m->mv))tag->outcome=TAG_POWER;
        else if(tag->current.epoch!=nfc_field_epoch())tag->outcome=TAG_CHANGED;
        else tag->outcome=tag_commit(&tag->current,tag->proposal);
        m->view=TAG_RESULT;
        return;
    }
    if(m->view==TAG_RESULT){if(!dir)tag_home(m);return;}
    if(m->view==TAG_DETAIL && dir){
        if(key==KEY_AUTO || key==KEY_SOUND){
            unsigned rel=tag->page,idx=tag_item_at(&tag->current,&rel);
            unsigned start=tag->page-rel;
            if(dir<0)tag->page=rel?start:idx?start-tag->current.item[idx-1].pages:0u;
            else tag->page=idx+1<tag->current.records?
                start+tag->current.item[idx].pages:tag->pages-1;
            return;
        }
        if(dir<0 && tag->page)tag->page--;
        if(dir>0 && tag->page+1<tag->pages)tag->page++;
        return;
    }
    if(dir){m->focus=cycle(m->focus,dir,6);return;}
    if(!m->focus || m->view==TAG_DETAIL){
        tag_home(m);
        if(!m->uid_ok){m->note="未读到标签，请移开手机再试";return;}
        m->view=TAG_DETAIL;tag->page=0;
        tag->pages=tag_pages(&tag->current);
        return;
    }
    if(m->focus==5){memset(tag,0,sizeof *tag);m->pair_from_tag=true;m->focus=0;start_pair(m);return;}
    if(tag->stale){m->note="先移开手机，选择第一项重读";return;}
    if(!tag->current.writable){m->note="当前布局只读，请在手机端查看";return;}
    if(tag->current.epoch!=nfc_field_epoch()){m->note="射频或供电改变，请重读";return;}
    bool ok;
    if(m->focus==1){
        ok=tag_environment(tag);
        if(!ok)m->note="请等待有效温湿度样本";
    }else if(m->focus==2){
        ok=tag_load_file(tag);
        if(!ok)m->note="检查 NFC.TXT 内容与字节数";
    }else if(m->focus==3){
        tag->kind=TAG_URI;strcpy(tag->preview,TAG_CONNECT);
        ok=tag_encode(tag->proposal,TAG_URI,TAG_CONNECT);
    }else{
        tag->preview[0]=0;tag->kind=TAG_BLANK;
        ok=tag_encode(tag->proposal,TAG_BLANK,"");
    }
    if(ok){tag->source=m->focus;tag->expires=m->now+30000u;m->view=TAG_WRITE;}
}
