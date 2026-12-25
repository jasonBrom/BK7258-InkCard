package dev.inkcard.link;

import android.graphics.*;
import android.view.*;
import java.io.*;
import java.util.*;
import static dev.inkcard.link.Paper.*;
import static dev.inkcard.link.Card.*;

/** Small single-stroke symbols, a gap-aware chart and an interactive
 * perspective projection. Page bitmaps are reference renders, never captures. */
final class Drawing {
    static final class Mark extends View {
        final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
        final int id;
        boolean active;
        Mark(Paper ui,int id){super(ui);this.id=id;ui.quiet(this);setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);}
        void line(Canvas c,float...points){
            for(int i=2;i<points.length;i+=2)c.drawLine(points[i-2],points[i-1],points[i],points[i+1],p);
        }
        @Override protected void onDraw(Canvas c){
            c.scale(getWidth()/32f,getHeight()/32f);
            p.setColor(active||id<0?FG:DIM);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(1.8f);
            p.setStrokeCap(Paint.Cap.ROUND);p.setStrokeJoin(Paint.Join.ROUND);
            if(active){
                p.setStyle(Paint.Style.FILL);p.setColor(SIGNAL);
                c.drawRect(11,12,28,25,p);p.setColor(FG);p.setStyle(Paint.Style.STROKE);
            }
            switch(id){
                case -1:
                    c.scale(32f/56f,32f/56f);
                    Path tile=new Path();tile.moveTo(0,0);tile.lineTo(56,0);tile.lineTo(56,44);
                    tile.lineTo(44,56);tile.lineTo(0,56);tile.close();p.setStyle(Paint.Style.FILL);
                    p.setColor(SIGNAL);c.drawPath(tile,p);p.setColor(FG);tile.reset();
                    tile.moveTo(5,39);tile.lineTo(21,7);tile.lineTo(29.5f,24);tile.lineTo(22,39);tile.close();
                    tile.moveTo(26,39);tile.lineTo(38,15);tile.lineTo(50,39);tile.close();
                    tile.moveTo(5,43);tile.lineTo(41,43);tile.lineTo(39,47);tile.lineTo(5,47);tile.close();
                    tile.moveTo(44,43);tile.lineTo(49,43);tile.lineTo(47,47);tile.lineTo(42,47);tile.close();c.drawPath(tile,p);
                    break;
                case 0:
                    c.drawRect(7,8,14,17,p);c.drawRect(18,15,25,24,p);
                    c.drawRect(7,21,14,24,p);c.drawRect(18,8,25,11,p);break;
                case 1:c.drawRoundRect(10,5,22,26,2,2,p);line(c,14,22,18,22);c.drawCircle(16,12,2.5f,p);break;
                case 2:line(c,6,9,13,9,16,12,26,12,26,23,6,23,6,9);line(c,6,15,26,15);break;
                case 3:line(c,12,6,20,6);line(c,14,6,14,14,7,24,25,24,18,14,18,6);line(c,12,18,20,18);break;
                case 4:
                    for(int j=0;j<3;j++){
                        int x=j==1?20:12,y=9+j*7;line(c,7,y,x-2,y);line(c,x+2,y,25,y);c.drawCircle(x,y,2,p);
                    }break;
            }
        }
    }
    static final class Probe extends View {
        final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
        final Path path=new Path();
        final int key;
        Probe(Paper app,int k){
            super(app);key=k;app.quiet(this);setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
            p.setColor(DIM);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(1.75f);
            p.setStrokeCap(Paint.Cap.ROUND);p.setStrokeJoin(Paint.Join.ROUND);
        }
        @Override protected void onDraw(Canvas c){
            c.scale(getWidth()/24f,getHeight()/24f);path.reset();
            switch(key){
                case 1:
                    path.moveTo(9,13);path.lineTo(9,5);path.cubicTo(9,1,15,1,15,5);path.lineTo(15,13);
                    path.arcTo(7,12,17,22,-53,286,false);c.drawPath(path,p);
                    c.drawLine(12,9,12,17,p);c.drawCircle(12,17,1.4f,p);break;
                case 2:
                    path.moveTo(12,2);path.cubicTo(14,7,20,10,20,15);path.cubicTo(20,24,4,24,4,15);
                    path.cubicTo(4,10,10,7,12,2);c.drawPath(path,p);c.drawArc(8,11,16,19,100,75,false,p);break;
                case 3:
                    c.drawArc(2,4,22,24,150,240,false,p);c.drawLine(3.5f,19,20.5f,19,p);
                    c.drawLine(12,14,17,9,p);c.drawCircle(12,14,1.2f,p);break;
                case 4:
                    path.moveTo(2,20);path.lineTo(9,4);path.lineTo(14,12);path.lineTo(17,8);
                    path.lineTo(22,20);path.close();c.drawPath(path,p);c.drawLine(7,10,11,10,p);break;
                case 5:
                    path.moveTo(3,8);path.lineTo(12,8);path.cubicTo(18,8,17,1,13,4);
                    path.moveTo(1,12);path.lineTo(18,12);path.cubicTo(23,12,23,6,19,7);
                    path.moveTo(4,16);path.lineTo(14,16);path.cubicTo(19,16,17,23,13,20);c.drawPath(path,p);break;
                default:
                    path.moveTo(7,19);path.cubicTo(0,19,1,10,6,10);path.cubicTo(7,2,17,3,18,10);
                    path.cubicTo(23,10,24,19,18,19);path.close();c.drawPath(path,p);break;
            }
        }
    }
    static final class Plot extends View {
        final ManagerActivity app;final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
        Trend series;
        Plot(ManagerActivity a){super(a);app=a;app.quiet(this);}
        @Override protected void onDraw(Canvas c){
            p.setTextSize(app.dp(11));p.setColor(DIM);p.setTextAlign(Paint.Align.LEFT);
            if(series==null||series.points.isEmpty()){c.drawText("等待有效读数",0,getHeight()/2f,p);return;}
            String pattern="%."+series.digits+"f";
            float left=Math.max(app.dp(48),app.dp(7)+Math.max(p.measureText(fmt(pattern,series.top)),
                    p.measureText(fmt(pattern,series.bottom))));
            float right=getWidth()-app.dp(8),top=app.dp(13),base=getHeight()-app.dp(24);
            if(right<=left||base<=top)return;
            p.setStrokeWidth(1.5f);
            for(int i=0;i<3;i++){
                float y=top+(base-top)*i/2;
                p.setColor(LIGHT);c.drawLine(left,y,right,y,p);p.setColor(DIM);
                p.setTextAlign(Paint.Align.RIGHT);
                c.drawText(fmt(pattern,series.top-i*(series.top-series.bottom)/2),left-app.dp(6),y+app.dp(4),p);
            }
            boolean single=series.start==series.end;
            String clock=!single&&series.end-series.start<1000?"HH:mm:ss.SSS":"HH:mm:ss";
            java.text.SimpleDateFormat time=new java.text.SimpleDateFormat(clock,Locale.ROOT);
            float baseline=getHeight()-app.dp(3);
            String start=time.format(new Date(series.start)),end=time.format(new Date(series.end));
            if(single){
                p.setTextAlign(Paint.Align.CENTER);c.drawText(start,(left+right)/2,baseline,p);
            }else{
                if(p.measureText(start)+p.measureText(end)+app.dp(6)<right-left){
                    p.setTextAlign(Paint.Align.LEFT);c.drawText(start,left,baseline,p);
                }
                p.setTextAlign(Paint.Align.RIGHT);c.drawText(end,right,baseline,p);
            }
            Path stroke=new Path(),shade=new Path();
            int count=series.points.size();
            float first=0;
            for(int i=0;i<count;i++){
                Trend.Point pt=series.points.get(i);
                float x=left+(right-left)*series.x(pt),y=top+(base-top)*series.y(pt);
                if(pt.join){stroke.lineTo(x,y);shade.lineTo(x,y);}
                else{stroke.moveTo(x,y);shade.moveTo(x,y);first=x;}
                if(i==count-1||!series.points.get(i+1).join){
                    shade.lineTo(x,base);shade.lineTo(first,base);shade.close();
                }
            }
            p.setStyle(Paint.Style.FILL);
            p.setShader(new LinearGradient(0,top,0,base,0xbafff100,0x06fff100,Shader.TileMode.CLAMP));
            c.drawPath(shade,p);p.setShader(null);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(app.dp(1.7f));p.setColor(FG);
            c.drawPath(stroke,p);p.setStyle(Paint.Style.FILL);
            for(int i=0;i<count;i++)if(series.dot(i)){
                Trend.Point pt=series.points.get(i);
                float x=left+(right-left)*series.x(pt),y=top+(base-top)*series.y(pt);
                c.drawCircle(x,y,app.dp(i==count-1?5:3),p);
                if(i==count-1){p.setColor(SIGNAL);c.drawCircle(x,y,app.dp(3),p);}
            }
        }
    }
    static final class Model extends View {
        final ManagerActivity app;
        final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG|Paint.FILTER_BITMAP_FLAG);
        float yaw=-.35f,pitch=.09f,x0,y0,dx;
        final Matrix matrix=new Matrix();
        final float[] front=new float[8],back=new float[8];
        final String[] frames={"air_ready","02photo","03voice","book_absent","05nose","06link","game_empty","hub_functions","alt_calibrated","07history",
            "gallery_orbit","orbit_matte","orbit_print","orbit_reverse",
            "08album","frame_matte","frame_print","frame_reverse",
            "lighthouse","lighthouse_list","lighthouse_first","directory","settings","refresh_options","guide",
            "ha_wifi_setup","ha_wifi","link","forget_clients","pc_wait","purge_confirm","voice_settings","alt_menu",
            "17settings","tag_menu","21status","hub_settings","10offline","wake_button","chat_silent","wake_key_silent"};
        int last=-1;Bitmap frame,cover;
        final RectF body=new RectF(-18,-15,750,1265);
        final ColorFilter side=new LightingColorFilter(0xff777777,0xff000000);
        Model(ManagerActivity a){super(a);app=a;a.quiet(this);setClickable(true);setFocusable(true);
            try(InputStream stream=a.getAssets().open("id62r.webp")){
                cover=BitmapFactory.decodeStream(stream);
            }catch(IOException ignored){}
            setContentDescription("卡片外观，拖动旋转，轻点复位");}
        @Override public boolean performClick(){super.performClick();yaw=-.35f;pitch=.09f;invalidate();return true;}
        @Override public boolean onTouchEvent(MotionEvent e){
            float x=e.getX(),y=e.getY();
            switch(e.getActionMasked()){
                case MotionEvent.ACTION_DOWN:x0=x;y0=y;dx=0;return true;
                case MotionEvent.ACTION_MOVE:
                    dx+=Math.abs(x-x0)+Math.abs(y-y0);
                    if(dx>app.dp(5))getParent().requestDisallowInterceptTouchEvent(true);
                    yaw=Math.max(-1.21f,Math.min(1.21f,yaw+(x-x0)*3/getWidth()));
                    pitch=Math.max(-.53f,Math.min(.53f,pitch-(y-y0)*2/getHeight()));
                    x0=x;y0=y;invalidate();return true;
                case MotionEvent.ACTION_UP:if(dx<app.dp(6))performClick();return true;
                default:return true;
            }
        }
        void project(float[] out,float z){
            double ca=Math.cos(yaw),sa=Math.sin(yaw),cb=Math.cos(pitch),sb=Math.sin(pitch);
            for(int i=0;i<4;i++){
                double x=i==1||i==2?36.6:-36.6,y=i>=2?62.5:-62.5;
                double xr=x*ca+z*sa,zr=z*ca-x*sa,yr=y*cb-zr*sb,depth=y*sb+zr*cb;
                double f=Math.min(getWidth()/128.0,getHeight()/153.0)*340/(340-depth);
                out[i*2]=(float)(getWidth()*.5f+xr*f);out[i*2+1]=(float)(getHeight()*.49f+yr*f);
            }
        }
        void surface(Canvas c,float[] pts,boolean front){
            matrix.reset();matrix.setPolyToPoly(new float[]{0,0,732,0,732,1250,0,1250},0,pts,0,4);
            c.save();c.concat(matrix);
            if(cover==null){
                p.setColor(0xff36383b);c.drawRoundRect(0,0,732,1250,48,48,p);
            }else{
                if(!front)p.setColorFilter(side);
                p.setAlpha(255);c.drawBitmap(cover,null,body,p);p.setColorFilter(null);
            }
            c.restore();
        }
        int screen(Air a){
            if(a.view==0){
                if(a.page==7&&u(a.raw,66)==1)return 36;
                if(a.page==2){
                    if(!app.simulated&&(a.flags&256)==0)return 37;
                    switch(a.voice&9){
                        case 1:return 38;
                        case 8:return 39;
                        case 9:return 40;
                    }
                }
            }
            switch(a.view){
                case 1:return 9;
                case 7:return 33;
                case 9:return 34;
                case 19:
                    switch(u(a.raw,66)){
                        case 5:case 8:case 10:case 11:case 12:case 13:case 14:case 16:return 22;
                        default:return 21;
                    }
                case 20:return 23;
                case 21:return 24;
                case 25:return 8;
                case 26:return 32;
                case 34:return 31;
                case 36:return (a.flags&(1<<29))==0?25:26;
                case 10:return 35;
                case 37:return 27;
                case 39:return 28;
                case 42:return 29;
                case 48:return 30;
                default:return a.page>=0&&a.page<=7?a.page:0;
            }
        }
        void label(Canvas c,String text,int x,int y,int size,int width,int color){
            p.setColor(color);p.setTextSize(size);p.setTextScaleX(1f);
            float measured=p.measureText(text);
            if(measured>width)p.setTextScaleX(width/measured);
            c.drawText(text,x,y,p);p.setTextScaleX(1);
        }
        void overlay(Canvas c,Air a,int screen){
            c.save();c.translate(44,106);c.scale(612f/480,1036f/800);
            p.setTextAlign(Paint.Align.LEFT);p.setTypeface(Typeface.create("sans-serif-condensed",Typeface.BOLD));
            p.setColor(Color.WHITE);c.drawRect(275,15,468,65,p);
            label(c,a.supply(),290,46,23,162,Color.BLACK);
            if(screen==0){
                int grade=app.stale?-1:Overview.grade(a);
                p.setColor(Color.WHITE);c.drawRect(21,136,465,290,p);
                label(c,app.overview.reading(0),27,230,108,222,Color.BLACK);
                p.setColor(Color.BLACK);c.drawRect(259,144,452,146,p);c.drawRect(259,144,264,204,p);
                c.drawRect(259,202,452,204,p);
                if(grade<0)label(c,"等待样本",292,185,26,149,Color.BLACK);
                else{
                    label(c,Overview.GRADES[grade],grade<=2?287:271,185,29,67,Color.BLACK);
                    c.drawRect(343,160,345,188,p);
                    label(c,Overview.RANGES[grade],354,183,21,94,Color.BLACK);
                }
                label(c,"校准 "+(app.stale?"—":u(a.raw,67))+" / 3",301,239,24,150,Color.BLACK);
                for(int i=0;i<7;i++)c.drawRect(28+i*61,i==grade?262:271,84+i*61,274,p);
                int[] order={1,2,3,5,4,6};
                for(int i=0;i<6;i++){
                    int x=i%2==0?26:263,y=343+(i/2)*120;
                    p.setColor(Color.WHITE);c.drawRect(x,y,x+195,y+45,p);
                    label(c,app.overview.reading(order[i]),x,y+39,44,185,Color.BLACK);
                }
                p.setColor(Color.WHITE);c.drawRect(20,654,462,712,p);
                label(c,a.paused?"正在恢复":"气体电阻",28,695,26,240,Color.BLACK);
                label(c,app.overview.reading(7)+" kΩ",291,695,25,156,Color.BLACK);
            }else{
                p.setColor(Color.WHITE);c.drawRect(18,92,466,716,p);
                label(c,"估算海拔",28,137,25,200,Color.BLACK);
                label(c,app.overview.reading(4)+" m",28,251,96,420,Color.BLACK);
                label(c,"气压",28,369,27,120,Color.BLACK);label(c,app.overview.reading(3)+" hPa",238,369,28,214,Color.BLACK);
                label(c,"海平面基准",28,450,27,195,Color.BLACK);
                label(c,app.stale||a.qnh<=0?"—":fmt("%.2f hPa",a.qnh/100.0),238,450,28,214,Color.BLACK);
                for(int y=306;y<485;y+=81)c.drawRect(28,y,452,y+2,p);
                label(c,a.raw[70]==1?"本地校准":a.raw[70]==2?"海平面气压":"标准气压",28,564,25,362,Color.BLACK);
            }
            c.restore();
        }
        @Override protected void onDraw(Canvas c){
            c.drawColor(0xffe7eaee);p.setColor(0xffb9c1cb);int pitchPx=app.dp(14);
            for(int x=app.dp(8);x<getWidth();x+=pitchPx)for(int y=app.dp(8);y<getHeight();y+=pitchPx)c.drawCircle(x,y,1.5f,p);
            p.setColor(0x2017191d);c.drawOval(getWidth()*.27f,getHeight()*.89f,getWidth()*.74f,getHeight()*.965f,p);
            project(front,4.25f);project(back,-4.25f);
            float[] pts=new float[8];
            for(int k=0;k<5;k++){
                for(int i=0;i<8;i++)pts[i]=back[i]+(front[i]-back[i])*k/5;
                surface(c,pts,false);
            }
            surface(c,front,true);c.save();c.concat(matrix);
            // Active ink area is 55.68 × 92.8 mm at the ID62R aperture.
            c.translate(84.61f,207.94f);c.scale(556.8f/612f,928f/1036f);c.translate(-44,-106);
            Air a=app.state;int idx=screen(a);
            if(a.page==1&&a.view==2&&u(a.raw,76)<2)
                idx=10+u(a.raw,76)*4+(a.canPrint()?u(a.raw,133):0);
            if(a.page==3&&a.view!=19&&app.simulated&&(a.view==0||a.view==3||a.view==40))
                idx=a.view==40?19:a.view==3?20:18;
            if(last!=idx){
                try(InputStream in=app.getAssets().open(frames[idx]+".png")){
                    frame=BitmapFactory.decodeStream(in);last=idx;
                }catch(IOException ignored){frame=null;}
            }
            if(frame!=null){
                c.drawBitmap(frame,null,new RectF(44,106,656,1142),p);
                if(idx==0||idx==8)overlay(c,a,idx);
                if(idx==3&&u(a.raw,182)>0){
                    // State packets carry a page and count. Never fetch a personal
                    // cover or title while painting the model.
                    p.setColor(Color.WHITE);c.drawRect(44,213,656,1031,p);
                    p.setColor(FG);c.drawRect(170,333,531,826,p);
                    p.setColor(WHITE);c.drawRect(175,338,526,821,p);
                    p.setColor(FG);c.drawRect(193,338,198,821,p);
                    p.setTextAlign(Paint.Align.CENTER);
                    label(c,"我的书架   /   "+u(a.raw,182),350,286,37,470,FG);
                    label(c,fmt("%02d",u(a.raw,183)),350,608,94,279,FG);
                    if(get(a.raw,116)>0)label(c,"第 "+get(a.raw,112)+" / "+get(a.raw,116)+" 页",350,930,42,450,FG);
                }
                p.setColor(0x13a2b0bf);c.drawRect(44,106,656,1142,p);
            }
            c.restore();
            p.setTextAlign(Paint.Align.LEFT);p.setTextSize(app.dp(10));p.setTypeface(Typeface.MONOSPACE);
            p.setColor(DIM);c.drawText("PA12  /  ID62R",app.dp(12),app.dp(22),p);
            p.setTextAlign(Paint.Align.RIGHT);c.drawText("BK7258",getWidth()-app.dp(12),getHeight()-app.dp(12),p);
        }
    }
}
