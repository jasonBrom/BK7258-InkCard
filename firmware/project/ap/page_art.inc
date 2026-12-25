#include "page_icons.inc"

/* Native 1-bit spans. The caller owns the white background. */
static void draw_mark(int x,int y,const uint8_t *p,unsigned h)
{
    while(h--){
        for(unsigned n=*p++;n;n--){
            int left=p[0],right=p[1];
            p+=2;
            box(x+left,y,right-left+1,1);
        }
        y++;
    }
}
static void visor(int x,int y,int w,int h,int r,bool black)
{
    int d=0;
    for(int i=0;i<r;i++){
        int a=r-1-i;
        while(d<r && (d+1)*(d+1)+a*a<=r*r)d++;
        int pad=r-d;
        badge_rect(fb,x+pad,y+i,w-2*pad,1,black);
        badge_rect(fb,x+pad,y+h-i-1,w-2*pad,1,black);
    }
    if(h>2*r)badge_rect(fb,x,y+r,w,h-2*r,black);
}

enum face_state { FACE_WAKE, FACE_KEY, FACE_OFF, FACE_HEAR, FACE_WAIT, FACE_FAULT };
/* A single ink contour with interchangeable facial expressions. Nothing
 * runs on a timer. Each state change uses the normal page refresh. */
static void companion(enum face_state mood)
{
    corners(26,120,426,300,18);
    draw_mark(122,144,mark_bean,236);
    const uint8_t *face=mood==FACE_OFF?mark_sleep:mood==FACE_FAULT?mark_oops:
                        mood==FACE_WAIT?mark_ponder:mood==FACE_HEAR?mark_listen:mark_smile;
    draw_mark(160,190,face,144);
    for(int side=-1;side<=1;side+=2){
        if(mood==FACE_WAKE || mood==FACE_HEAR){
            for(int k=0;k<(mood==FACE_HEAR?3:2);k++){
                int h=16+k*11;
                int reach=148+20*k;
                int tip=237+side*(reach-h*h/(2*h+4));
                for(int j=-h;j<=h;j++)
                    box(237+side*(reach-j*j/(2*h+4)),262+j,7,1);
                visor(tip,259-h,7,7,3,true);
                visor(tip,259+h,7,7,3,true);
            }
        }else if(mood==FACE_KEY || mood==FACE_WAIT){
            for(int i=0;i<2;i++)visor(237+side*(146+17*i),259,7,7,3,true);
        }
    }
    box(200,397,80,3);box(184,397,9,3);box(287,397,9,3);
}
static void wake_footer(void)
{
    bool sound=voice_speaker_enabled();
    rule(702);
    for(int x=-18;x<=18;x++)for(int y=0;y<=19;y++){
        int d=x*x+y*y;
        if(abs(x)<=y*5/4 && ((d>=16*16 && d<20*20) ||
           (d>=9*9 && d<13*13) || d<=5*5))badge_pixel(fb,53+x,755-y,true);
    }
    box(51,752,5,4);
    put(86,747,"Wi-Fi",24,0,true);
    box(239,734,2,26);
    if(s->bridge){
        box(332,735,32,20);white(335,738,26,14);
        box(346,755,4,5);box(338,759,20,3);
        put(391,747,"电脑",24,0,true);
        return;
    }
    box(333,741,7,12);
    for(int i=0;i<10;i++)box(339+i,741-i,1,12+2*i);
    if(sound){
        for(int i=-12;i<=12;i++){
            box(361-i*i/22,747+i,3,1);
            if(abs(i)<7)box(355-i*i/15,747+i,3,1);
        }
    }else{
        line(353,742,363,752);line(363,742,353,752);
    }
    put(391,747,sound?"有声":"静音",24,0,true);
}

static void wake_face(bool press)
{
    companion(press?FACE_KEY:FACE_WAKE);
    box(86,490,68,2);box(326,490,68,2);
    center(490,press?"按键唤醒":"唤醒词",28);
    center(580,press?"中键":"小智小智",64);
    if(voice_options_fault())center(662,"设置读取失败",24);
    wake_footer();
}
