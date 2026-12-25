#include "ridge_view.inc"
static void games(void)
{
    const game_library_t *g=&s->games;
    const game_vm_t *v=&g->vm;
    char info[52];
    if(s->view!=MODULE_PLAY){
        header("游戏");
        snprintf(info,sizeof info,"%u / %u",g->count,IGP_SLOTS);
        eyebrow(125,"TF  /  IGP",info);
        if(!g->count){
            corners(40,213,398,332,16);
            for(int i=0;i<9;i++){
                int a=189+i%3*36,b=259+i/3*36;
                box(a,b,29,29);if(!(i&1))white(a+3,b+3,23,23);
            }
            center(410,g->invalid?"文件校验失败":"尚未安装游戏",32);
            center(467,"TF 卡根目录  G00.IGP",24);
        }else{
            unsigned offset=s->focus/6*6;
            for(unsigned i=offset;i<offset+6 && i<g->count;i++){
                snprintf(info,sizeof info,"G%02u",g->slot[i]);
                field_choice(208+76*(i-offset),58,i,g->name[i],info);
            }
        }
        if(s->note || (g->count && g->invalid))center(667,s->note?s->note:"已跳过损坏的文件",24);
        hints(g->count?"上下选择  中键开始":"中键重新读取","长按返回");return;
    }
    header(g->name[s->focus]);
    if(v->image[3]=='2'){ridge_view(v);return;}
    int w=v->image[8],h=v->image[9];
    if(w<2 || h<2 || w>5 || h>5)return;
    snprintf(info,sizeof info,"第 %u / %u 关",v->level+1,v->image[10]);
    eyebrow(125,info,"目标");
    /* Keep the move counter and the board in adjacent regions.
     * Cursor motion changes at most two 80-pixel squares. */
    uint32_t goal=igp_get(v->image+52+12*v->level);
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        unsigned i=(unsigned)(w*y+x);
        int a=240-40*w+x*80,b=380-40*h+y*80;
        box(a+10,b+10,60,60);
        if(!(v->cells&(1u<<i)))white(a+13,b+13,54,54);
        if(v->cursor==i && !v->solved)corners(a+2,b+2,74,74,15);
        box(395-w*11+x*11,125-h*5+y*11,9,9);
        if(!(goal&(1u<<i)))white(396-w*11+x*11,126-h*5+y*11,7,7);
    }
    if(v->solved)center(626,v->level+1==v->image[10]?"全部通过":"本关通过",36);
    else{
        snprintf(info,sizeof info,"%04u 步",v->moves);
        pair_text(42,440,626,info,28,"下长拨重来",24,true);
    }
    center(680,v->solved?"中键继续":"将方块变成右上角图案",24);
    hints(v->solved?"中键继续":"上下移动  中键操作","长按返回");
}
