/* Reader subviews. Selection on a long table of contents only changes the
 * leading marker, keeping the user's title and page number stationary. */
static void shelf_caption(const char *t,int y);
static void book_miniature(int x,int y,unsigned max_w,unsigned max_h,
                           const book_card_t *b,unsigned i)
{
    if(!b || !b->pixels || !b->width || !b->height){
        /* A typeset spine for text-only volumes, never a guessed cover. */
        int h=(int)max_h,w=h*2/3;
        if(w>(int)max_w){w=(int)max_w;h=w*3/2;}
        int left=x-w/2,top=y-h/2;
        box(left,top,w,h);white(left+2,top+2,w-4,h-4);
        box(left+9,top+2,2,h-4);
        text_box(x+5,top+h/5,book_list_kind(i),22,1,true,w-17);
        box(left+18,top+h/3,w-26,2);
        char id[16];snprintf(id,sizeof id,"%02u",i+1);
        text_box(x+5,top+h*11/20,id,36,1,true,w-18);
        if(i%2u)hatch(left+18,top+h*3/4,w-26,h/8);
        else box(left+18,top+h*3/4,w-26,h/8);
        return;
    }
    unsigned w=max_w,h=max_h;
    if(b->width*h>b->height*w)h=(b->height*w+b->width/2)/b->width;
    else w=(b->width*h+b->height/2)/b->height;
    if(!h)h=1;
    if(!w)w=1;
    int left=x-(int)w/2,top=y-(int)h/2;
    box(left-1,top-1,(int)w+2,(int)h+2);white(left,top,(int)w,(int)h);
    /* Count ink coverage over each footprint instead of subsampling the
     * full-size dither. This avoids checkerboard cancellation in the list. */
    static const uint8_t pattern[4]={1,5,7,3};
    unsigned pitch=(b->width+7u)/8u;
    for(unsigned row=0;row<h;row++){
        unsigned t=row*b->height/h,bot=(row+1)*b->height/h;
        if(bot==t)bot=t+1;
        for(unsigned col=0;col<w;col++){
            unsigned start=col*b->width/w,end=(col+1)*b->width/w,black=0;
            if(end==start)end=start+1;
            for(unsigned j=t;j<bot;j++){
                const uint8_t *p=b->pixels+j*pitch;
                for(unsigned k=start;k<end;k++)black+=!(p[k>>3]&(128u>>(k&7)));
            }
            if(8*black>pattern[2*(row&1)+(col&1)]*(end-start)*(bot-t))
                badge_pixel(fb,left+(int)col,top+(int)row,true);
        }
    }
}
static void library_view(void)
{
    unsigned n=book_count(),selected=s->focus<n?s->focus:0;
    unsigned first=selected/BOOK_TOC_ROWS*BOOK_TOC_ROWS;
    char text[40],label[64];
    header("我的书架");
    snprintf(text,sizeof text,"%u / %u",n?selected+1:0,n);
    eyebrow(112,book_list_cut()?"仅显示部分书籍":"TF 卡  /  书籍",text);
    unsigned count=n-first;
    if(count>BOOK_TOC_ROWS)count=BOOK_TOC_ROWS;
    unsigned columns=count<3?count:3;
    /* The selected book only moves corner ticks and the lower caption.
     * Keep the other five images fixed, even during a long dial press. */
    for(unsigned item=0;item<count;item++){
        unsigned i=first+item,col=item%columns,line=item/columns;
        const book_card_t *b=book_jacket(i);
        int step=432/(int)columns;
        int x=24+step/2+(int)col*step;
        int h=count>3?156:count==3?188:count==2?252:328;
        int w=count==1?280:step-28;
        int y=count>3?222+(int)line*221:339;
        book_miniature(x,y,(unsigned)w,(unsigned)h,b,i);
        if(i==selected){
            corners(x-w/2-10,y-h/2-9,w+18,h+16,14);
            box(x-16,y+h/2+6,32,5);
        }
        unsigned total=0,p=book_recent_page(i,&total);
        if(p && total)box(x-w/2,y+h/2+53,(int)(w*p/total)+1,3);
        text_box(x,y+h/2+31,b && *b->title?b->title:book_list_title(i),22,1,true,step-10);
    }
    if(n){
        box(24,584,432,1);
        const book_card_t *b=book_jacket(selected);
        shelf_caption(b && *b->title?b->title:book_list_title(selected),626);
        unsigned total=0,page=book_recent_page(selected,&total),bytes=book_list_bytes(selected);
        if(page)snprintf(text,sizeof text,"%u / %u 页",page,total);
        else if(bytes>=1048576){
            unsigned mb10=bytes/104858u;
            snprintf(text,sizeof text,"%u.%u MiB",mb10/10,mb10%10);
        }else snprintf(text,sizeof text,"%u KiB",(bytes+1023u)/1024u);
        snprintf(label,sizeof label,"%.12s  /  %s",book_list_kind(selected),text);
        if(b && *b->author)pair_text(28,452,690,b->author,24,label,22,true);
        else text_box(28,690,label,24,0,true,424);
    }else center(342,"请重新读取书籍",28);
    hints("长拨跨六本  按下阅读","长按返回");
}
static void book_contents_view(void)
{
    char caption[48],page[32],id[16],line[BOOK_LINE_CAP];
    unsigned n=book_sections(),start=s->focus?(s->focus-1)/BOOK_TOC_ROWS*BOOK_TOC_ROWS:0;
    header("章节目录");
    snprintf(caption,sizeof caption,book_partial_index()?"前 %u 项":"共 %u 项",n);
    snprintf(page,sizeof page,"%u / %u",book_page(),book_total());
    eyebrow(112,caption,page);
    if(!s->focus)tab(24,141,432,58,12);
    symbol(45,170,3,s->focus!=0);
    pair_text(94,434,170,"指定页码",24,"直接定位",24,s->focus!=0);
    box(24,208,432,1);
    for(unsigned row=0;row<BOOK_TOC_ROWS && start+row<n;row++){
        unsigned i=start+row,dest=book_section(i,line);
        bool hi=s->focus==i+1u;
        int y=250+74*(int)row;
        snprintf(page,sizeof page,"%u",dest);
        snprintf(id,sizeof id,"%02u",i+1u);
        if(hi){
            tab(24,y-24,70,48,10);
            for(int j=0;j<7;j++)box(98+j,y-7+j,1,14-2*j);
        }
        put(57,y,id,24,1,!hi);
        text_box(115,y,line,24,0,true,255);
        put(452,y,page,24,2,true);
    }
    if(s->focus){
        book_section(s->focus-1u,line);
        box(24,656,432,1);
        text_box(28,688,line,24,0,true,424);
    }else center(685,book_partial_index()?"目录未收全，可直接定位页码":"上下选择章节，长拨跨六项",24);
    hints("长拨跨六项  按下定位","长按返回");
}
static void book_seek_view(void)
{
    char t[48],one[2]={0,0};
    unsigned total=s->part_pick?book_parts():book_total(),slots=1,base=1;
    while(base<=total/10u){base*=10u;slots++;}
    header(s->part_pick?"定位分段":"定位页码");
    snprintf(t,sizeof t,s->part_pick?"第 %u 段":"第 %u 页",s->part_pick?book_part():book_page());
    eyebrow(120,"当前进度",t);
    snprintf(t,sizeof t,s->part_pick?"分段  1 至 %u":"目标页  1 至 %u",total);
    center(201,t,24);
    int x=240-(int)(slots-1)*34;
    for(unsigned scale=base;scale;scale/=10u,x+=68){
        bool hi=scale==s->place;
        if(hi)tab(x-29,246,58,92,12);
        else box(x-25,336,50,2);
        one[0]=(char)('0'+(s->page_pick/scale)%10u);
        put(x,290,one,40,1,!hi);
        if(hi)for(int k=0;k<8;k++)box(x-k,347+k,2*k+1,1);
    }
    bool valid=s->page_pick && s->page_pick<=total;
    center(397,s->note?s->note:!valid?"请填入有效页码":s->place==1?(s->part_pick?"按下中键，定位页码":"按下中键，前往此页"):"按下中键，输入下一位",24);
    row(488,"短拨","向上加一  向下减一");
    row(565,"向上长拨",s->part_pick?"选中首段":"选中首页");
    row(642,"向下长拨",s->part_pick?"选中末段":"选中末页");
    hints(s->place==1?"中键确认":"中键下一位","长按取消");
}
static void book_options_view(const char *pages)
{
    char info[60];
    header("阅读工具");
    eyebrow(117,book_name(),pages);
    unsigned extra=book_sections()?1u:0u;
    int step=extra?69:80,ht=extra?62:72,y=184;
    field_choice(y,ht,0,book_large()?"切换标准字":"切换大字","字号");
    field_choice(y+step,ht,1,"保存书签","此页");
    field_choice(y+2*step,ht,2,"跳转书签","定位");
    if(extra){
        snprintf(info,sizeof info,book_partial_index()?"前 %u 项":"%u 项",book_sections());
        field_choice(y+3*step,ht,3,"章节目录",info);
    }
    field_choice(y+(3+extra)*step,ht,3+extra,book_parts()>1?"分段与页码":"指定页码","定位");
    field_choice(y+(4+extra)*step,ht,4+extra,s->quick_pages?"恢复标准刷新":"短时速刷",s->quick_pages?"关闭":"需确认");
    field_choice(y+(5+extra)*step,ht,5+extra,"返回书架","退出");
    if(book_parts()>1 && !s->note){
        snprintf(info,sizeof info,"分段 %u / %u",book_part(),book_parts());
        center(678,info,24);
    }else if(book_extra_count() && !s->note){
        snprintf(info,sizeof info,"已补 %u 字  %s",book_extra_count(),extra?"长拨跨章节":"长拨翻十页");
        center(678,info,24);
    }else center(678,s->note?s->note:extra?"阅读时长拨可跨章节":"阅读时长拨可翻十页",24);
    hints("上下选择  按下确认","长按返回");
}
