static bool module_read(unsigned slot,uint8_t *bytes)
{
    char path[12];
    snprintf(path,sizeof path,"G%02u.IGP",slot%IGP_SLOTS);
    return storage_head(path,bytes,IGP_BYTES)==IGP_BYTES && igp_check(bytes,IGP_BYTES);
}
static void game_list(model_t *m)
{
    game_library_t *g=&m->games;
    g->count=g->invalid=0;m->focus=0;
    storage_read_begin();
    for(unsigned i=0;i<IGP_SLOTS;i++){
        uint8_t p[IGP_BYTES];char path[12];
        snprintf(path,sizeof path,"G%02u.IGP",i);
        int n=storage_head(path,p,sizeof p);
        if(n<0)continue;
        if(!igp_check(p,(unsigned)n)){g->invalid++;continue;}
        unsigned k=g->count++;
        memcpy(g->name[k],p+16,p[12]);g->name[k][p[12]]=0;
        g->slot[k]=(uint8_t)i;
    }
    storage_read_end();
}
static void ridge_input(game_vm_t *v,button_t k,uint32_t now)
{
    ridge_board_t *b=&v->ridge;
    if(b->state==RIDGE_PICK){
        if(k==KEY_PREV || k==KEY_NEXT)
            igp_level(v,cycle(v->level,k==KEY_PREV?-1:1,v->image[10]));
        else if(k==KEY_OK){
            const uint8_t *room=v->image+48+20*v->level;
            /* A challenge can be retried with exactly the same arrivals. */
            ridge_init(b,room,room[16]?413u:now^igp_get(v->image+4));
            v->undo=false;
        }
        return;
    }
    if(k==KEY_OK){
        if(b->state==RIDGE_WON || (b->state==RIDGE_BLOCKED && !v->undo))igp_level(v,v->level);
        else if(v->undo){*b=v->previous;v->undo=false;}
        return;
    }
    if(b->state==RIDGE_BLOCKED){
        if(k==KEY_NEXT || k==KEY_PREV)igp_level(v,v->level);
        return;
    }
    unsigned dir;
    switch(k){
    case KEY_PREV:dir=RIDGE_UP;break;
    case KEY_NEXT:dir=RIDGE_DOWN;break;
    case KEY_SOUND:dir=RIDGE_LEFT;break;
    case KEY_AUTO:dir=RIDGE_RIGHT;break;
    default:return;
    }
    ridge_board_t old=*b;
    if(ridge_slide(b,dir)){v->previous=old;v->undo=true;}
}
static void game_input(model_t *m,button_t k)
{
    game_library_t *g=&m->games;
    int dir=k==KEY_PREV?-1:k==KEY_NEXT?1:0;
    if(m->view==MODULE_PLAY){
        if(g->vm.image[3]=='2'){ridge_input(&g->vm,k,m->now);return;}
        if(k==KEY_AUTO)igp_level(&g->vm,g->vm.level);
        else if(k==KEY_SOUND)g->vm.cursor=g->vm.cursor/g->vm.image[8]*g->vm.image[8];
        else if(k==KEY_OK || dir)igp_press(&g->vm,dir);
        return;
    }
    if(dir && g->count)m->focus=cycle(m->focus,dir,g->count);
    else if(k==KEY_OK){
        uint8_t p[IGP_BYTES];
        if(m->focus>=g->count){game_list(m);return;}
        if(!module_read(g->slot[m->focus],p) || !igp_load(&g->vm,p,sizeof p)){
            game_list(m);m->note="游戏文件已变更";return;
        }
        memcpy(g->name[m->focus],p+16,p[12]);g->name[m->focus][p[12]]=0;
        m->view=MODULE_PLAY;
    }
}
