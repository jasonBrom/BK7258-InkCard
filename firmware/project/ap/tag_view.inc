static const char *tag_kind(unsigned kind)
{
    return kind==TAG_BLANK?"空标签":kind==TAG_TEXT?"文本":kind==TAG_URI?"网址":kind==TAG_BUNDLE?"多条记录":"其他内容";
}
static void tag_show(void)
{
    const tag_ui_t *t=&s->tag;
    const tag_record_t *r=&t->current;
    char a[80],b[48];
    header("NFC 标签");
    if(s->view==TAG_DETAIL){
        unsigned rel=t->page,item=tag_item_at(r,&rel);
        if(r->records>1)snprintf(a,sizeof a,"%s   第 %u / %u 条",tag_kind(r->item[item].kind),item+1,r->records);
        else snprintf(a,sizeof a,"%s  /  %u B",tag_kind(r->kind),r->bytes);
        snprintf(b,sizeof b,"%u / %u",t->page+1,t->pages);
        eyebrow(126,a,b);
        const char *p=r->value+(r->records?r->item[item].offset:0u);
        if(!*p)center(313,r->kind==TAG_BLANK?"当前标签为空":"不支持此记录格式",24);
        for(unsigned i=0;i<(rel+1)*TAG_LINES && tag_line(&p,a);i++){
            if(i>=rel*TAG_LINES)left(36,195+(i%TAG_LINES)*37,a);
        }
        box(28,578,424,1);
        snprintf(a,sizeof a,"%02X %02X %02X %02X %02X %02X %02X",
            s->uid[0],s->uid[1],s->uid[2],s->uid[3],s->uid[4],s->uid[5],s->uid[6]);
        pair_text(28,452,621,"本机 UID",24,a,24,true);
        center(679,t->stale?"信号或供电有变化，移开手机后重读":
            r->records>1?"上下翻页  长拨切换记录":t->pages>1?"上下翻页，长拨跳至首尾":
            "仅在本机显示，网址不会自动打开",24);
        hints("中键重读","长按返回");
        return;
    }
    if(s->view==TAG_WRITE){
        eyebrow(133,t->kind==TAG_BLANK?"清空本机标签":"即将写入本机标签",tag_kind(t->kind));
        corners(28,192,422,154,15);
        if(t->kind==TAG_BLANK)center(266,"将删除当前 NDEF 内容",24);
        else{
            const char *p=t->preview;
            for(unsigned i=0;i<3 && tag_line(&p,a);i++)left(36,239+i*41,a);
        }
        snprintf(a,sizeof a,"%s   %u B",tag_kind(r->kind),r->bytes);
        row(405,"将替换",a);
        row(489,"来源",t->source==1?"环境快照":t->source==2?"TF / NFC.TXT":t->source==3?"碰一碰入口":"本机操作");
        center(582,"移开手机，30 秒内确认",24);
        center(647,t->source==3?"首次连接需核对配对码":"附近手机可读取写入的内容",24);
        hints(t->kind==TAG_BLANK?"中键确认清空":"中键确认覆盖","长按取消");
        return;
    }
    if(s->view==TAG_RESULT){
        static const char *const msg[]={"写入并回读通过","未读到标签","当前记录只读","标签或供电已变化",
            "写入失败，原内容已恢复","未能完成校验","内容已相同","电量不足"};
        unsigned result=t->outcome<COUNT(msg)?t->outcome:TAG_UNCERTAIN;
        eyebrow(138,"操作结果","NDEF");
        center(284,msg[result],32);rule(384);
        if(result==TAG_OK || result==TAG_SAME){
            center(455,t->kind==TAG_BLANK?"标签已清空":"可用手机碰一碰",24);
        }else{
            center(455,"请移开手机后重新读取",24);
            if(result==TAG_UNCERTAIN)center(518,"内容可能已改变，请先核对",24);
        }
        hints("中键重读","长按返回");return;
    }
    eyebrow(120,"FM11NT082C",!r->online?"未读到":t->stale?"需要重读":r->writable?"本机可写":"本机只读");
    field_choice(201,56,0,"查看标签",r->online?tag_kind(r->kind):"重试");
    field_choice(289,56,1,"写入空气快照","");
    field_choice(377,56,2,"写入 NFC.TXT","");
    field_choice(465,56,3,"写入碰一碰入口","安卓");
    field_choice(553,56,4,"清空标签","");
    if(s->note || t->stale)center(665,s->note?s->note:"请移开手机后重读",24);
}
