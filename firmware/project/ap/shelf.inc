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
        unsigned pitch=(b->width+7u)>>3;
        for(unsigned j=0;j<b->height;j++){
            const uint8_t *row=b->pixels+j*pitch;
            for(unsigned i=0;i<b->width;i++)if(!(row[i>>3]&(128u>>(i&7u))))
                badge_pixel(fb,x+(int)i,y+(int)j,true);
        }
    }else{
        tab(x,y,264,396,20);
        char format[28];
        snprintf(format,sizeof format,"TF   /   %s",book_list_kind(book_choice()));
        put(x+20,y+31,format,24,0,false);
        for(int j=0;j<7;j++)white(x+205+6*j,y+20,2+j%3,20);
        white(x+19,y+57,226,1);
        text_box(x+19,y+109,b->title,40,0,false,226);
        if(b->author[0])text_box(x+19,y+162,b->author,24,0,false,226);
        for(int i=0;i<14;i++){
            for(int j=0;j<216;j++){
                int a=abs(j-55),c=abs(j-151),h=a/2+26;
                if(h>c*3/4)h=c*3/4;
                white(x+23+j,y+202+h+i*8,1,2);
            }
        }
        white(x+20,y+371,214,2);
    }
}
static void shelf_caption(const char *t,int y)
{
    if(width(t,32)<=424){put(28,y,t,32,0,true);return;}
    if(width(t,24)<=424){put(28,y,t,24,0,true);return;}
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
    text_box(28,y-13,first,24,0,true,424);
    text_box(28,y+17,split,24,0,true,424);
}
static void shelf(void)
{
    const book_card_t *b=book_card();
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
        center(407,(b->invalid || book_count())?"文件无法读取":s->tf<0?"请插入 TF 卡":"未找到书籍",36);
        center(464,book_error()?book_error():"将书放在根目录或 BOOKS",24);
        center(513,"EPUB   MOBI   AZW3   TXT",24);
        footer(book_count()>1?"选择书籍":"重新读取");return;
    }
    if(b->bytes<1024u)snprintf(id,sizeof id,"%u B",b->bytes);
    else snprintf(id,sizeof id,"%u KB",(b->bytes+1023u)/1024u);
    char caption[36];
    snprintf(caption,sizeof caption,"TF 卡  /  %s",book_list_kind(book_choice()));
    if(book_count()>1)snprintf(id,sizeof id,"%u / %u 本",book_choice()+1,book_count());
    eyebrow(115,caption,id);
    int w=b->pixels?(int)b->width:264,h=b->pixels?(int)b->height:396;
    /* Native cover starts on a byte boundary. Leave room for all edges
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
    box(24,587,432,1);
    shelf_caption(b->title,630);
    const char *by=b->author[0]?b->author:b->pixels?"自选封面":"电子文本";
    pair_text(28,452,691,by,24,book_list_kind(book_choice()),24,true);
    footer(book_count()>1?"选择书籍":actions[3]);
}
