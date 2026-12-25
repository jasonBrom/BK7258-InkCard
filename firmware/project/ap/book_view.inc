/* Reader subviews. Selection on a long table of contents only changes the
 * leading marker, keeping the user's title and page number stationary. */
#include "jacket_tone.h"
static void shelf_caption(const char *t,int y);
/* Only the UI task draws a book. Keeping three rows off its RTOS stack
 * costs less than a single spare thumbnail. */
static void jacket_view(int left,int top,unsigned w,unsigned h,const book_card_t *b)
{
    static jacket_filter_t scratch;
    if(!w || !h || w>INK_JACKET_W || h>INK_JACKET_H ||
       !b->width || !b->height || b->width>INK_JACKET_W || b->height>INK_JACKET_H)return;
    jacket_source_t src={b->pixels,b->tone,b->width,b->height,w,h};
    if(gray_target && b->tone && gray_image(gray_target,fb,(unsigned)left,(unsigned)top,w,h,
            NULL,&src,s->cover_mode==COVER_SMOOTH,false))return;
    /* The chooser must not place an old label or a dither pattern
     * underneath the next still. Keep the dark shape registered. */
    bool solid=(s->cover_mode==COVER_INK || s->view==GRAY_PROMPT) && b->tone;
    bool original=w==b->width && h==b->height && !solid;
    for(unsigned y=0;y<h;y++){
        const uint8_t *p=original?b->pixels+y*((w+7u)>>3):jacket_row(&scratch,&src,y,solid);
        for(unsigned x=0;x<w;x++)if(!(p[x>>3]&(128u>>(x&7))))
            badge_pixel(fb,left+(int)x,top+(int)y,true);
    }
}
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
    jacket_view(left,top,w,h,b);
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
static void book_running_head(void)
{
    char title[BOOK_LINE_CAP];
    bool chapter=book_running_title(title);
    box(28,26,4,22);
    text_box(46,37,chapter?title:book_name(),22,0,true,364);
    if(book_marked_here()){
        box(427,20,20,23);
        for(int i=0;i<10;i++){box(427,43+i,10-i,1);box(437+i,43+i,10-i,1);}
    }else{
        box(429,23,16,2);box(429,25,2,21);box(443,25,2,21);
        for(int i=0;i<7;i++){box(429+i,45-i,2,2);box(443-i,45-i,2,2);}
    }
    box(28,65,424,1);
}
static void book_running_foot(const char *pages)
{
    char label[44];
    unsigned progress=book_progress();
    box(28,736,424,1);
    int done=(int)(424ull*book_page()/(book_total()?book_total():1));
    if(done)box(28,734,done,4);
    if(book_error()){text_box(28,766,book_error(),22,0,true,424);return;}
    if(book_parts()>1)snprintf(label,sizeof label,"本段 %u%%",progress);
    else if(book_page()==book_total() && book_total())strcpy(label,"全书完");
    else snprintf(label,sizeof label,"%s   %u%%",book_list_kind(book_choice()),progress);
    pair_text(28,452,766,label,22,pages,22,true);
}
static book_style_t draft_style(void)
{
    return (book_style_t){s->type_size,s->type_space,s->type_margin};
}
static void sample_line(unsigned i,const char *line)
{
    book_style_t style=draft_style();
    prose_row(235+((int)i-1)*(int)book_pitch(style),line,style);
}
static void book_style_view(void)
{
    book_style_t st=draft_style();
    if(st.size<20 || st.size>36 || st.margin>48 || st.space>16){header("阅读排版");return;}
    char t[48];
    header("阅读排版");
    snprintf(t,sizeof t,"每页 %u 行",book_rows(st));
    eyebrow(116,"正文预览",t);
    book_preview_lines(st,sample_line);
    box(24,334,432,2);
    snprintf(t,sizeof t,"%u px",st.size);field_choice(391,62,0,"字号",t);
    snprintf(t,sizeof t,"%u px",st.space);field_choice(480,62,1,"行间留白",t);
    snprintf(t,sizeof t,"%u px",st.margin);field_choice(569,62,2,"左右边距",t);
    center(673,s->focus==2?"按下应用，按书保存":"上下调整，按下进入下一项",24);
    hints(s->focus==2?"中键应用":"中键下一项","长按取消");
}
static void book_info_view(void)
{
    const book_card_t *b=book_card();
    char t[48];
    header("书籍信息");
    eyebrow(116,book_list_kind(book_choice()),book_has_mark()?"已存书签":"尚无书签");
    book_miniature(240,287,282,260,b,book_choice());
    shelf_caption(book_name(),470);
    text_box(240,534,*b->author?b->author:"作者未标注",24,1,true,420);
    box(24,573,432,1);
    snprintf(t,sizeof t,"%u / %u",book_page(),book_total());
    pair_text(28,452,614,book_parts()>1?"本段页码":"页码",24,t,24,true);
    if(book_parts()>1)snprintf(t,sizeof t,"%u / %u",book_part(),book_parts());
    else snprintf(t,sizeof t,"%u KiB",(b->bytes+1023u)/1024u);
    pair_text(28,452,680,book_parts()>1?"文件分段":"文件大小",24,t,24,true);
    if(b->tone){
        static const char *const states[]={"上下切换 · 柔和","上下切换 · 纯黑白",
                                           "上下切换 · 纯四灰","上下切换 · 平滑四灰"};
        hints(s->gray_fault?"灰阶暂不可用":
              (s->gc16_request || s->cover_mode>=COVER_PURE) && (!gray_target || !gray_target->painted)?
              "本次黑白显示":s->gc16_request?(s->gc16_clean?"16 灰 · 深度清屏":"16 灰快显"):states[s->cover_mode],
              s->gray_fault || s->gc16_request?"中键阅读":"下长拨试 16 灰");
    }
    else hints("按下继续阅读","长按返回");
}
static void book_links_view(void)
{
    unsigned n=book_links(),first=s->focus/BOOK_TOC_ROWS*BOOK_TOC_ROWS;
    char t[40],name[BOOK_LINE_CAP];
    header(book_from_publisher()?"原书目录":"原书分页");
    snprintf(t,sizeof t,book_links_cut()?"前 %u 项":"共 %u 项",n);
    eyebrow(116,book_list_kind(book_choice()),t);
    for(unsigned i=first;i<n && i<first+BOOK_TOC_ROWS;i++){
        int y=181+(int)(i-first)*80;
        unsigned part=book_link(i,name);
        bool hi=i==s->focus;
        snprintf(t,sizeof t,"%02u",i+1);
        if(hi)tab(24,y-22,66,46,9);
        put(56,y,t,24,1,!hi);
        text_box(104,y,name,24,0,true,book_parts()>1?262:346);
        if(book_parts()>1){snprintf(t,sizeof t,"%u",part);put(452,y,t,22,2,true);}
    }
    box(24,633,432,1);book_link(s->focus,name);
    text_box(28,680,s->note?s->note:name,24,0,true,424);
    hints("长拨跨六项  按下定位","长按返回");
}
static void book_options_view(const char *pages)
{
    char info[60];unsigned i=0;
    header("阅读工具");
    eyebrow(114,book_name(),pages);
    unsigned count=7u+!!book_sections()+!!book_links();
    int step=500/(int)count;
#define OPTION(name,detail) do {field_choice(162+(int)i*step,step-6,i,name,detail);++i;}while(0)
    snprintf(info,sizeof info,"%u px",book_style().size);
    OPTION("字号与排版",info);
    OPTION("保存书签",book_marked_here()?"已标记":"此页");
    OPTION("跳转书签",book_has_mark()?"定位":"暂无");
    if(book_links()){
        snprintf(info,sizeof info,"%u 项",book_links());
        OPTION(book_from_publisher()?"原书目录":"原书分页",info);
    }
    if(book_sections()){
        snprintf(info,sizeof info,book_partial_index()?"前 %u 项":"%u 项",book_sections());
        OPTION(book_parts()>1?"本段目录":"章节目录",info);
    }
    OPTION(book_parts()>1?"分段与页码":"指定页码","定位");
    OPTION(s->quick_pages?"恢复标准刷新":"短时速刷",s->quick_pages?"关闭":"需确认");
    OPTION("返回书架","退出");
    OPTION("书籍信息",book_list_kind(book_choice()));
#undef OPTION
    if(s->note)center(676,s->note,24);
    else if(book_parts()>1){
        snprintf(info,sizeof info,"分段 %u / %u",book_part(),book_parts());
        center(676,info,24);
    }else if(book_links())center(676,book_from_publisher()?"阅读时长拨跨原书章节":"阅读时长拨跳到分页处",24);
    else center(676,book_sections()?"阅读时长拨可跨章节":"阅读时长拨可翻十页",24);
    hints("上下选择  按下确认","长按返回");
}
