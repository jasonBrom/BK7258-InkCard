/* A stable plate. All motion is driven by the rocker. Only the tile faces,
 * the route and the three counters change between successful moves. */
static void ridge_tile(int x,int y,unsigned rank,bool fresh)
{
    if(!rank || rank>10){
        corners(x,y,98,98,9);
        crosshair(x+49,y+49);
        return;
    }
    bool dark=rank>=6;
    tab(x,y,100,100,12);
    if(!dark){
        white(x+3,y+3,94,94);
        for(int n=0;n<10;n++)box(x+96-n,y+87+n,n+1,1);
    }
    if(fresh)for(int i=0;i<12;i++)box(x+85+i,y+3,1,i+1);
    unsigned digits=rank<4?1:rank<7?2:rank<10?3:4;
    int w=digits==4?21:digits==3?26:digits==2?31:33;
    int h=digits==4?34:digits==3?40:48;
    int left=x+(100-(int)digits*w)/2;
    for(unsigned i=digits,value=1u<<rank;i;i--,value/=10)
        figure(left+(int)(i-1)*w,y+46-h/2,value%10,w,h,!dark);
    badge_rect(fb,x+12,y+82,7*(int)rank,4,!dark);
}
static void ridge_view(const game_vm_t *v)
{
    const ridge_board_t *b=&v->ridge;
    unsigned par=v->image[48+20*v->level+16],peak=0;
    char a[40],c[40];
    bool pick=b->state==RIDGE_PICK,won=b->state==RIDGE_WON,over=b->state==RIDGE_BLOCKED;
    if(pick){
        if(par)snprintf(a,sizeof a,"%02u  /  %u 步挑战",v->level+1,par);
        else snprintf(a,sizeof a,"%02u  /  自由登山",v->level+1);
        eyebrow(119,a,"目标  1024");
    }else{
        snprintf(a,sizeof a,"得分  %u",(unsigned)b->score);
        snprintf(c,sizeof c,"%u 步",(unsigned)b->moves);
        put(28,119,a,28,0,true);
        put(452,119,c,28,2,true);
        if(!won && !over){
            snprintf(c,sizeof c,"下一个  %u",1u<<ridge_next(b->seed));
            put(271,119,c,24,1,true);
        }
    }
    for(unsigned i=0;i<16;i++){
        if(b->tile[i]>peak)peak=b->tile[i];
        ridge_tile(28+108*(int)(i%4),158+108*(int)(i/4),b->tile[i],i==b->spawn);
    }
    /* The steps mark the highest value in play, not the number of moves. */
    for(unsigned i=0;i<10;i++){
        int x=28+43*(int)i;
        if(i+1==peak)box(x,603,37,11);
        else if(i<peak)hatch(x,603,37,11);
        else box(x,612,37,2);
    }
    if(pick){
        center(660,"相同数字合并",28);
        hints("上下选择  中键开始","长按返回");
    }else if(won || over){
        if(won){
            /* Flag on a ridge, drawn only on reaching the summit. */
            line(46,682,81,643);line(81,643,116,682);
            line(99,662,112,650);line(112,650,142,682);
            box(80,625,3,20);tab(83,625,19,12,4);
            put(169,659,par && b->moves<=par?"挑战成功":"登顶  1024",36,0,true);
            hints("中键选关","长按返回");
        }else{
            center(660,"没有可走的方向",32);
            hints(v->undo?"中键撤一步":"中键重选","上下重选");
        }
    }else{
        pair_text(28,452,661,"短拨  上 / 下",24,"长拨  左 / 右",24,true);
        hints(v->undo?"中键撤一步":"相同数字合并","长按返回");
    }
}