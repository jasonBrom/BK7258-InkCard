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
static void game_input(model_t *m,button_t k)
{
    game_library_t *g=&m->games;
    int dir=k==KEY_PREV?-1:k==KEY_NEXT?1:0;
    if(m->view==MODULE_PLAY){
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
