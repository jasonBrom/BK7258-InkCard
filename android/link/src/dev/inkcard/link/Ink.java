package dev.inkcard.link;

import android.graphics.*;
import android.graphics.drawable.Drawable;
import static dev.inkcard.link.Paper.*;

/** Resolution-independent strokes for a panel, a page number and the IAQ field. */
final class Ink extends Drawable {
    enum Shape { PANEL, FIELD, TAG, TAB, NUMBER, STRIPES }
    final Shape shape;
    final float unit;
    final int fill;
    final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
    final Path path=new Path();
    Ink(Paper activity,Shape shape,int color){
        this.shape=shape;fill=color;unit=activity.getResources().getDisplayMetrics().density;
    }
    @Override public void setAlpha(int value){paint.setAlpha(value);invalidateSelf();}
    @Override public void setColorFilter(ColorFilter f){paint.setColorFilter(f);invalidateSelf();}
    @Override public int getOpacity(){return PixelFormat.TRANSLUCENT;}
    @Override public void draw(Canvas c){
        Rect b=getBounds();
        if(b.isEmpty())return;
        int save=c.save();c.translate(b.left,b.top);c.scale(unit,unit);
        float w=b.width()/unit,h=b.height()/unit;
        paint.setStyle(Paint.Style.FILL);paint.setColor(fill);
        switch(shape){
            case PANEL:
                c.drawRect(0,0,w,h,paint);
                paint.setStyle(Paint.Style.STROKE);paint.setColor(LIGHT);
                paint.setStrokeWidth(.85f);c.drawRect(.45f,.45f,w-.45f,h-.45f,paint);
                paint.setStyle(Paint.Style.FILL);paint.setColor(FG);c.drawRect(0,0,w,1.6f,paint);
                break;
            case FIELD:
                c.drawRect(0,0,w,h,paint);
                c.clipRect(0,0,w,h);
                c.scale(w/470,h/220);
                paint.setStyle(Paint.Style.STROKE);paint.setStrokeWidth(.9f);paint.setColor(0x32d5dce7);
                path.reset();path.moveTo(-80,240);path.cubicTo(44,120,127,212,170,126);
                path.cubicTo(205,51,258,112,268,23);path.cubicTo(276,-62,361,9,496,-67);
                for(int j=0;j<21;j++){
                    c.drawPath(path,paint);c.translate(11,10);
                }
                break;
            case STRIPES:
                c.clipRect(0,0,w,h);
                paint.setStrokeWidth(2.4f);
                for(float j=0;j<w+h;j+=5)c.drawLine(j,0,j-h,h,paint);
                break;
            default:
                float d=Math.min(8,Math.min(h*.24f,w*.25f));
                path.reset();path.moveTo(0,0);path.lineTo(w,0);path.lineTo(w,h-d);
                path.lineTo(w-d,h);path.lineTo(0,h);
                if(shape==Shape.TAB){path.lineTo(0,h*.72f);path.lineTo(2,h*.72f);path.lineTo(2,h*.28f);path.lineTo(0,h*.28f);}
                path.close();c.drawPath(path,paint);
                if(shape==Shape.NUMBER){paint.setColor(SIGNAL);c.drawRect(0,0,3,h,paint);}
        }
        c.restoreToCount(save);
    }
}
