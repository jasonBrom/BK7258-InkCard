/* A cold boot draws an original two-peak sign. The second stock pass
 * extends the sign to the right. No timer loop or custom waveform. */
void ui_boot(uint8_t *frame,const model_t *model,bool reveal)
{
    fb=frame;s=model;
    memset(frame,255,BADGE_FB_SIZE);
    corners(25,26,428,744,16);
    box(42,50,28,4);box(42,59,14,3);
    for(int i=0;i<94;i++){
        int h=i<45?i*2:(93-i)*2;
        if(h>0)box(67+i,419-h,1,h);
    }
    for(int i=0;i<63;i++){
        int h=i<32?i*2:(62-i)*2;
        if(h>0){white(121+i,412-h,1,h+7);box(121+i,419-h,1,h);}
    }
    box(69,431,115,5);
    if(reveal){
        put(218,368,"山岚",64,0,true);
        put(220,426,"I N K C A R D",24,0,true);
        for(int i=0;i<7;i++)box(380+i*7,728,3,18);
    }
    box(46,730,reveal?308:138,4);
}
