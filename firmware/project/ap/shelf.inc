/* Portrait books and real square or landscape dust jackets share a
 * 384x400 stage. The C typesetter owns every bit of live text. */
static void shelf_mark(int x,int y,int h)
{
    box(x,y,1,h+1);
    for(int i=0;i<=20;i++)box(x,y+h*i/20,i%5?4:10,1);
}
static void shelf_cover(int x,int y,const book_card_t *b)
{
    if(b->pixels){
        jacket_view(x,y,b->width,b->height,b);
    }else{
        /* Type jacket for files without artwork. Its rhythm derives from
         * the title, so the same volume keeps its spine on every visit. */
        unsigned seed=0;
        for(const unsigned char *q=(const unsigned char *)b->title;*q;q++)seed=seed*33u+*q;
        box(x+12,y,3,396);box(x+18,y,1,396);
        char format[28];
        snprintf(format,sizeof format,"%s   /   %02u",book_list_kind(book_choice()),book_choice()+1);
        text_box(x+34,y+32,format,22,0,true,178);
        for(int i=0;i<5;i++)box(x+212+7*i,y+23,2+(i%2),17);
        box(x+34,y+58,210,2);
        text_box(x+34,y+106,b->title,36,0,true,210);
        if(*b->author)text_box(x+34,y+146,b->author,22,0,true,210);
        int center_x=70+(int)(seed%132u);
        for(int i=0;i<224;i++){
            int r=i-center_x,sun=32*32-r*r;
            int a=abs(i-47-(int)(seed%37)),c=abs(i-163+(int)(seed%29));
            int high=224+(a*3)/4,near=246+c/2;
            if(high>near)high=near;
            int tx=x+28+i;
            if(sun>0)for(int k=-31;k<=31;k++)
                if(k*k<sun && 213+k<high-3)box(tx,y+213+k,1,1);
            for(int j=high;j<335;j++){
                int left=abs(i-28)*2/5+277;
                int right=abs(i-187)*3/8+286;
                int low=left<right?left:right;
                if(j>=low || j<high+2 || ((i+j)%6<2 && j>=high+6 && j<low-4))
                    box(tx,y+j,1,1);
            }
        }
        box(x+28,y+343,224,2);
        int bar=x+32;
        for(int i=0;i<29;i++){
            box(bar,y+359,2+((seed>>(i%16))&3u),16);
            bar+=6;
        }
        crosshair(x+236,y+367);
    }
}
static void shelf_caption(const char *t,int y)
{
    int centered=s->view==BOOK_INFO,x=centered?240:28;
    if(width(t,32)<=424){put(x,y,t,32,centered,true);return;}
    if(width(t,24)<=424){put(x,y,t,24,centered,true);return;}
    char first[COVER_TITLE+1];
    const char *split=t;int extent=0;
    while(*split){
        const char *at=split;
        unsigned c=rune(&at);
        if(!ink_ignorable(c))extent+=c<128?12:24;
        if(extent>424)break;
        split=at;
    }
    size_t bytes=(size_t)(split-t);
    if(bytes>COVER_TITLE)bytes=COVER_TITLE;
    memcpy(first,t,bytes);first[bytes]=0;
    text_box(x,y-13,first,24,centered,true,424);
    text_box(x,y+17,split,24,centered,true,424);
}
static void shelf_picture(const book_card_t *b)
{
    int w=b->pixels?(int)b->width:264,h=b->pixels?(int)b->height:396;
    /* Use the same physical coordinates in both display modes. Leave room
     * and the offset binding without drawing over any cover pixels. */
    int x=(480-w)/2,y=353-h/2;
    corners(24,140,430,425,12);
    if(w<370){shelf_mark(32,213,280);crosshair(444,353);}
    if(w<310){
        for(int k=0;k<4;k++)box(440,186+k*8,9,4);
        for(int i=0;i<18;i++)box(438,451+3*i,13,1+i%2);
    }
    hatch(x+5,y+h+2,w,6);
    hatch(x+w+2,y+5,6,h+3);
    box(x-2,y-2,w+4,h+4);white(x,y,w,h);
    shelf_cover(x,y,b);
}
static void shelf(void)
{
    const book_card_t *b=book_jacket(book_choice());
    if(!b)b=book_card();
    char id[36];
    header(titles[3]);
    if(!b->bytes || (!book_external() && book_error())){
        eyebrow(115,"TF 卡  /  BOOKS","电子书");
        corners(26,186,425,376,15);
        for(int j=0;j<2;j++){
            int x=168+j*72;
            box(x,252,72,92);white(x+4,256,64,84);
            for(int i=0;i<4;i++)box(x+14,272+13*i,44-8*(i==3),3);
        }
        box(236,342,8,8);
        bool timeout=card_no_reply() && (s->status&8u);
        center(407,timeout?"TF 卡未响应":(b->invalid || book_count())?"文件无法读取":
               !(s->status&8u)?"请插入 TF 卡":"未找到书籍",36);
        center(464,timeout?"请断电后重新插卡":book_error()?book_error():"将书放在根目录或 BOOKS",24);
        center(513,timeout?"按中键重试":"EPUB   MOBI   AZW3   TXT",24);
        footer(book_count()>1?"选择书籍":"重新读取");return;
    }
    if(b->bytes<1024u)snprintf(id,sizeof id,"%u B",b->bytes);
    else snprintf(id,sizeof id,"%u KB",(b->bytes+1023u)/1024u);
    char caption[36];
    snprintf(caption,sizeof caption,"TF 卡  /  %s",book_list_kind(book_choice()));
    if(book_count()>1)snprintf(id,sizeof id,"%u / %u 本",book_choice()+1,book_count());
    eyebrow(115,caption,id);
    shelf_picture(b);
    box(24,587,432,1);
    shelf_caption(b->title,630);
    /* A missing or unsupported jacket may require no further paint.
     * The title card must make sense even if it stays on the glass. */
    const char *by=b->author[0]?b->author:b->pixels?"书籍封面":"电子文本";
    unsigned total=0,page=book_recent_page(book_choice(),&total);
    if(page){
        snprintf(id,sizeof id,"上次 %u / %u 页",page,total);
        box(28,714,(int)(424u*page/total),3);
    }else snprintf(id,sizeof id,"%s",book_list_kind(book_choice()));
    pair_text(28,452,691,by,24,id,24,true);
    if(b->tone && !s->quick_pages){
        const char *effect=s->gray_fault?"灰阶暂不可用":
            (s->gc16_request || s->cover_mode>=COVER_PURE) && (!gray_target || !gray_target->painted)?"本次黑白显示":
            s->gc16_request?(s->gc16_clean?"16 灰 · 深度清屏":"16 灰快显 · 仅本次"):
            s->cover_mode==COVER_PURE?"纯四灰 · 下长拨选择":
            s->cover_mode==COVER_SMOOTH?"平滑四灰 · 下长拨选择":
            s->cover_mode==COVER_INK?"纯黑白 · 下长拨选择":"黑白 · 下长拨选灰阶";
        hints(book_count()>1?"中键选书":"中键阅读",effect);
    }else footer(book_count()>1?"选择书籍":actions[3]);
}
