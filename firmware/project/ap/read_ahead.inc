/* Render one adjacent page into private PSRAM while the controller
 * scans the current page or the reader is idle. Only the UI task enters
 * this code. Header, battery, page number and errors are drawn live.
 * There are no TF accesses, confirmations, event consumption or writes. */
enum { AHEAD_FIRST=80*60,AHEAD_USED=(720-80)*60 };
static struct {
    uint8_t *page;
    book_plan_t next;
    uint32_t crc;
    bool ready,building,failed;
} ahead;

void ui_ahead_stop(void)
{
    if(!ahead.page && !ahead.failed)return;
    if(ahead.page){
        memset(ahead.page+AHEAD_FIRST,0,AHEAD_USED);
#ifdef BOOK_HOST_TEST
        free(ahead.page);
#else
        psram_free(ahead.page);
#endif
    }
    memset(&ahead,0,sizeof ahead);
}
static bool copy_body(const uint8_t *body,uint32_t expected)
{
    /* Read PSRAM once. Validate the actual destination in SRAM.
     * Restore the blank paper before falling back to direct rendering. */
    memcpy(fb+AHEAD_FIRST,body,AHEAD_USED);
    if(badge_crc32(fb+AHEAD_FIRST,AHEAD_USED)==expected)return true;
    memset(fb+AHEAD_FIRST,255,AHEAD_USED);
    return false;
}
static bool ahead_copy(void)
{
    if(!ahead.ready || !ahead.page || ahead.next.generation!=book_generation() ||
       ahead.next.target!=book_page())return false;
    ahead.ready=false;
    return copy_body(ahead.page+AHEAD_FIRST,ahead.crc);
}
static void ahead_plan(void)
{
#if !defined(INK_NO_CACHE) && !defined(INK_LAYOUT_TEST)
    book_plan_t p;
    if(ahead.failed)return;
    if(!book_plan(&p)){ui_ahead_stop();return;}
    if((ahead.ready || ahead.building) && ahead.next.target==p.target &&
       ahead.next.generation==p.generation)return;
    if(!ahead.page){
#ifdef BOOK_HOST_TEST
        ahead.page=malloc(BADGE_FB_SIZE);
#else
        ahead.page=psram_malloc(BADGE_FB_SIZE);
#endif
        if(!ahead.page){ahead.failed=true;return;}
    }
    memset(ahead.page+AHEAD_FIRST,255,AHEAD_USED);
    ahead.next=p;ahead.ready=false;ahead.building=true;
#endif
}
bool ui_ahead_step(void)
{
    if(!ahead.building)return false;
    char text[BOOK_LINE_CAP];
    unsigned row=ahead.next.row;
    if(!book_plan_line(&ahead.next,text)){
        ui_ahead_stop();return false;
    }
    uint8_t *saved=fb;
    fb=ahead.page;
    draw_book_line(ahead.next.target,row,text);
    fb=saved;
    if(ahead.next.at==ahead.next.end){
        ahead.crc=badge_crc32(ahead.page+AHEAD_FIRST,AHEAD_USED);
        ahead.ready=true;ahead.building=false;
    }
    return ahead.building;
}

/* Timed, silent diagnostic, requested over the paired AUX operation.
 * The deterministic text below is not read from any card or conversation.
 * Draw 16 x 17 ordinary 24 px glyphs. Leave the header and footer intact
 * and restore the display's SRAM before returning to the event loop. */
void ui_reader_measure(uint8_t *frame,uint32_t (*us)(void),uint32_t out[7])
{
    memset(out,0,7*sizeof(*out));
    if(!frame || !us || reading_body || book_total() || ahead.page)return;
#ifdef BOOK_HOST_TEST
    uint8_t *stage=malloc(BADGE_FB_SIZE+AHEAD_USED);
#else
    uint8_t *stage=psram_malloc(BADGE_FB_SIZE+AHEAD_USED);
#endif
    if(!stage)return;
    uint8_t *save=stage+BADGE_FB_SIZE,*prior=fb;
    memcpy(save,frame+AHEAD_FIRST,AHEAD_USED);
    uint32_t begin=us();
    out[0]=3; /* hard deadline, including consideration of late calls */
    for(unsigned pass=0;pass<2;pass++){
        fb=pass?stage:frame;
        memset(sets,0,sizeof sets);
        memset(fb+AHEAD_FIRST,255,AHEAD_USED);
        uint32_t seed=911u,start=us();
        for(unsigned row=0;row<16;row++){
            char line[52];
            for(unsigned j=0;j<17;j++){
                seed=seed*1664525u+1013904223u;
                unsigned cp=0x4e00u+(((seed>>8)&0xffffu)%1700u);
                line[3*j]=(char)(224u|(cp>>12));
                line[3*j+1]=(char)(128u|((cp>>6)&63u));
                line[3*j+2]=(char)(128u|(cp&63u));
            }
            line[51]=0;
            uint32_t t=us();
            draw_book_line(2,row,line);
            uint32_t end=us();
            if(end-t>out[4])out[4]=end-t;
            if(end-begin>=240000u)goto finish;
        }
        out[pass+1]=us()-start;
        out[pass+5]=badge_crc32(fb+AHEAD_FIRST,AHEAD_USED);
        if(pass)out[2]=us()-start;
    }
    fb=frame;
    memset(fb+AHEAD_FIRST,255,AHEAD_USED);
    uint32_t from=us();
    bool same=copy_body(stage+AHEAD_FIRST,out[6]);
    out[3]=us()-from;
    out[0]=same && out[5]==out[6]?1:2;
finish:
    memcpy(frame+AHEAD_FIRST,save,AHEAD_USED);
    memset(save,0,AHEAD_USED);
    fb=prior;
#ifdef BOOK_HOST_TEST
    free(stage);
#else
    psram_free(stage);
#endif
}
