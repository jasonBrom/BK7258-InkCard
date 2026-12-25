/* Shared 480 x 800 monochrome primitives. No grey LUT, animated decoration
 * or third-party game graphics. Static marks stay put on partial updates. */
static void hatch(int x,int y,int w,int h)
{
    for(int j=0;j<h;j++)for(int i=0;i<w;i++)
        if(((i+j)&7)<3)badge_pixel(fb,x+i,y+j,true);
}
static void tab(int x,int y,int w,int h,int cut)
{
    box(x,y,w,h);
    for(int i=0;i<cut;i++)white(x+w-i-1,y+h-cut+i,i+1,1);
}
static void crosshair(int x,int y)
{
    box(x-6,y,13,1);box(x,y-6,1,13);
}
static void corners(int x,int y,int w,int h,int n)
{
    for(int i=0;i<4;i++){
        int a=x+(i&1?w:0),b=y+(i&2?h:0);
        box(a-(i&1?n-2:0),b,n,2);
        box(a,b-(i&2?n-2:0),2,n);
    }
}
static void symbol(int x,int y,unsigned id,bool black)
{
    if(id>=COUNT(symbols))return;
    CHECK_BOUNDS(x,y-12,24,24,"symbol");
    ink(x,y-12,symbols[id],24,24,24,24,black);
}
static void eyebrow(int y,const char *label,const char *detail)
{
    box(28,y-11,6,22);
    pair_text(46,452,y,label,24,detail,24,true);
}
static void header(const char *title)
{
    char text[32];
    bool sub=s->view!=ROOT;
    if(!sub){
        box(24,18,64,3);box(24,61,53,3);
        box(24,18,4,46);box(85,18,3,35);
        for(int i=0;i<11;i++)box(84-i,53+i,4,1);
        snprintf(text,sizeof text,"%02u",s->page<=BOOK_PAGE?(unsigned)s->page+1u:5u);
        put(55,40,text,32,1,true);
    }else{
        tab(24,18,64,46,11);
        for(int i=0;i<4;i++){
            for(int j=0;j<=11;j++){
                white(45+i+j,40-j,2,2);
                white(45+i+j,40+j,2,2);
            }
        }
        white(48,39,19,4);
    }
    text_box(104,41,title,32,0,true,187);
    unsigned cv=(s->mv+5u)/10u;
    if(s->mv)snprintf(text,sizeof text,"%u.%02uV",cv/100,cv%100);
    else strcpy(text,"-- V");
    text_box(366,41,text,24,2,true,68);
    bool usb=(s->status&1u)!=0,charging=(s->status&3u)==3;
    /* Draw a power-source symbol, not a guessed state-of-charge.
     * A plug and a lightning bolt have distinct silhouettes on e-paper. */
    box(386,25,63,32);white(389,28,57,26);box(449,34,6,14);
    if(charging){
        for(int j=0;j<12;j++){
            box(417-j,30+j,10,1);
            box(420-j,40+j,10,1);
        }
        box(406,40,24,3);
    }else if(usb){
        box(408,31,4,7);box(420,31,4,7);box(404,37,24,7);
        box(409,44,14,3);box(414,47,4,5);
    }else{
        box(401,40,10,3);box(423,40,11,3);box(427,36,3,11);
    }
    box(24,78,432,2);
    if(sub){box(24,76,64,4);hatch(96,73,25,6);}
    else {
        unsigned pos=s->page<=BOOK_PAGE?(unsigned)s->page:4u;
        box(24+86*pos,75,84,6);
    }
}
static void footer(const char *hint)
{
    box(24,728,432,2);
    tab(24,745,65,38,8);
    put(55,764,"中键",24,1,false);
    if(s->page!=VOICE_PAGE && s->page!=GAME_PAGE && s->view==ROOT && width(hint,24)<=128){
        text_box(101,764,hint,24,0,true,128);
        text_box(455,764,"长按  菜单",22,2,true,220);
        return;
    }
    text_box(104,764,hint,24,0,true,211);
    put(455,764,s->page==VOICE_PAGE && (s->voice==VOICE_DONE || app_voice_active(s->voice))?"长按  返回":"长按  目录",24,2,true);
}
static void hints(const char *a,const char *b)
{
    box(24,728,432,2);
    hatch(24,746,12,32);
    pair_text(48,455,763,a,24,b,24,true);
}
static void row(int y,const char *a,const char *b)
{
    pair_text(28,452,y,a,28,b,28,true);
    if(y<642)box(28,y+39,424,2);
}
static void field_choice(int y,int h,unsigned i,const char *name,const char *info)
{
    bool hi=i==s->focus;
    /* Preserve the three training class IDs and the inference ID even
     * though the two HP actions are displayed first. */
    unsigned order=s->view==SMELL_MENU?(i+2u)%6u:i;
    if(s->view==DIRECTORY)order=menu_position(i);
    char id[16];snprintf(id,sizeof id,"%02u",order+1);
    /* In a confirmed rapid session leave both glyphs and symbols in
     * place. Only a slim bracket, pointer and underline travel. */
    bool outline=s->quick_pages && s->view!=FORGET && s->view!=FORGET_CLIENTS;
    if(s->view==DIRECTORY && i<DIRECTORY_COUNT){
        if(hi && outline){
            box(24,y-16,5,32);box(29,y-16,9,3);box(29,y+13,9,3);
            box(77,y-10,1,20);
            for(int j=0;j<9;j++)box(129+j,y-9+j,1,18-2*j);
            int w=width(name,28);
            box(148,y+16,w-10,3);
            hatch(148+w-6,y+14,15,5);
        }else if(hi){
            tab(24,y-h/2,104,h,11);
            white(30,y-h/2+5,3,h-10);
            white(77,y-10,1,20);
            for(int j=0;j<8;j++)box(131+j,y-8+j,1,16-2*j);
            int w=width(name,28);
            box(148,y+16,w-10,3);
            hatch(148+w-6,y+14,15,5);
        }else box(77,y-10,1,20);
        put(42,y,id,24,0,!hi || outline);
        if(i==DIR_PC){
            bool black=!hi || outline;
            badge_rect(fb,93,y-10,22,16,black);badge_rect(fb,95,y-8,18,12,!black);
            badge_rect(fb,103,y+6,2,3,black);badge_rect(fb,98,y+9,12,2,black);
            for(int k=0;k<3;k++)badge_rect(fb,98+5*k,y-2*k,2,2+2*k,black);
        }else if(i==DIR_ENERGY){
            bool black=!hi || outline;
            badge_rect(fb,92,y-7,22,14,black);badge_rect(fb,94,y-5,18,10,!black);
            badge_rect(fb,114,y-3,2,6,black);
            badge_rect(fb,96,y-3,6,6,black);badge_rect(fb,104,y-3,4,6,black);
        }else if(i==DIR_KEYS || i==DIR_INFO || i==DIR_HA){
            bool black=!hi || outline;
            if(i==DIR_KEYS){
                badge_rect(fb,92,y-7,22,14,black);badge_rect(fb,94,y-5,18,10,!black);
                for(int j=0;j<3;j++)badge_rect(fb,96+6*j,y-2,2,4,black);
            }else if(i==DIR_INFO){
                for(int a=-11;a<=11;a++)for(int b=-11;b<=11;b++){
                    int dot=a*a+b*b;
                    if(dot>=75 && dot<=120)badge_pixel(fb,103+a,y+b,black);
                }
                badge_rect(fb,102,y-6,3,3,black);badge_rect(fb,102,y-1,3,7,black);
            }else{
                for(int j=-11;j<=11;j++)badge_rect(fb,103+j,y-11+abs(j)*4/5,1,3,black);
                badge_rect(fb,95,y-4,2,12,black);badge_rect(fb,110,y-4,2,12,black);
                badge_rect(fb,95,y+7,17,2,black);badge_rect(fb,102,y+1,3,6,black);
            }
        }else symbol(92,y,i,!hi || outline);
        pair_text(148,442,y,name,28,info,24,true);
        return;
    }
    /* Keep the label and value still. Darken the index and underline
     * the name only. Destructive decisions keep the full contrast row. */
    if(s->view!=FORGET && s->view!=FORGET_CLIENTS){
        if(hi){
            int w=width(name,28);
            if(w>168)w=168;
            if(w<18)w=18;
            if(outline){
                box(24,y-16,5,32);box(29,y-16,8,3);box(29,y+13,8,3);
                box(79,y-9,1,18);
            }else{
                tab(24,y-22,56,44,10);
                white(29,y-14,2,28);
            }
            for(int j=0;j<8;j++)box(84+j,y-8+j,1,16-2*j);
            box(103,y+17,w-10,3);
            hatch(103+w-6,y+15,15,5);
        }else box(79,y-9,1,18);
        put(53,y,id,24,1,!hi || outline);
        pair_text(103,440,y,name,28,info,24,true);
        return;
    }
    if(hi){
        tab(24,y-h/2,432,h,17);
        white(30,y-h/2+5,3,h-10);
    }
    put(42,y,id,24,0,!hi);
    if(hi)white(79,y-10,1,20);else box(79,y-10,1,20);
    pair_text(95,434,y,name,28,info,24,!hi);
}
static void choice(int y,unsigned i,const char *name,const char *info)
{
    field_choice(y,72,i,name,info);
}
/* Distinct still pictograms for the audio states. Not a level meter. */
static void signal_badge(int y,unsigned mode)
{
    static const uint8_t bars[4][13]={
        {4,9,16,8,27,41,16,54,31,13,22,9,4},
        {4,4,5,6,7,8,8,8,7,6,5,4,4},
        {3,10,19,30,35,43,48,43,35,30,19,10,3},
        {2,4,5,7,15,19,29,19,15,7,5,4,2}
    };
    int x=240;
    corners(28,y-105,422,208,18);
    for(int j=0;j<13;j++){
        int h=bars[mode%4][j];
        box(x-100+16*j,y-h,8,2*h);
    }
    for(int i=0;i<9;i++){
        int a=44+i*9;
        box(a,y,4,1);box(480-a,y,4,1);
    }
    /* Registration marks anchor an otherwise blank listening area. */
    for(int i=-5;i<=5;i++){
        int h=(i==0?10:4);
        box(x+10*i,y-104,1,h);box(x+10*i,y+104-h,1,h);
    }
    crosshair(70,y-67);crosshair(410,y+67);
}
