package dev.inkcard.link;

import android.app.Activity;
import android.content.res.ColorStateList;
import android.graphics.*;
import android.graphics.drawable.*;
import android.os.*;
import android.text.*;
import android.view.*;
import android.widget.*;

/** Native measurements, focus order and accessible text. Keep labels as native
 * text. Symbols and the seven grade marks scale with screen density. */
abstract class Paper extends Activity {
    static final int FG=0xff17191d, BG=0xffebedef, DIM=0xff555e69, LINE=0xffb5bbc5,
        WHITE=0xffffffff, LIGHT=0xffd5d9df, SIGNAL=0xfffff100, RUST=0xffab301f;
    Typeface face,strong,number;
    ScrollView scroll;
    LinearLayout page,header,dock;
    boolean front;
    int dp(float n){return Math.round(n*getResources().getDisplayMetrics().density);}
    void quiet(View v){
        v.setSoundEffectsEnabled(false);v.setHapticFeedbackEnabled(false);
        v.setSaveEnabled(false);v.setSaveFromParentEnabled(false);
    }
    LinearLayout stack(boolean vertical){
        LinearLayout v=new LinearLayout(this);quiet(v);
        v.setOrientation(vertical?LinearLayout.VERTICAL:LinearLayout.HORIZONTAL);
        v.setGravity(vertical?Gravity.START:Gravity.CENTER_VERTICAL);
        return v;
    }
    LinearLayout.LayoutParams fill(int gap){
        LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(-1,-2);lp.topMargin=dp(gap);return lp;
    }
    LinearLayout.LayoutParams weighted(){return new LinearLayout.LayoutParams(0,-2,1);}
    TextView text(String s,int sp,int color,boolean bold){
        TextView v=new TextView(this);quiet(v);v.setText(s);v.setTextSize(sp);v.setTextColor(color);
        v.setTypeface(bold?strong:face);
        v.setIncludeFontPadding(false);v.setLineSpacing(dp(2),1.04f);
        v.setBreakStrategy(Layout.BREAK_STRATEGY_SIMPLE);
        v.setGravity(Gravity.CENTER_VERTICAL|Gravity.START);
        return v;
    }
    TextView put(String s,int sp,int color,int gap){
        TextView v=text(s,sp,color,sp>=18);page.addView(v,fill(gap));return v;
    }
    GradientDrawable solid(int bg,int line){
        GradientDrawable d=new GradientDrawable();d.setColor(bg);
        if(line!=0)d.setStroke(dp(1),line);
        return d;
    }
    void rule(LinearLayout parent,int gap,int color){
        View v=new View(this);v.setBackgroundColor(color);
        LinearLayout.LayoutParams p=fill(gap);p.height=dp(1);parent.addView(v,p);
    }
    TextView action(String title,int color,int ink,Runnable fn){
        TextView t=text(title,16,ink,true);t.setContentDescription(title);
        t.setFocusable(true);t.setClickable(true);t.setGravity(Gravity.CENTER);
        t.setPadding(dp(12),dp(12),dp(12),dp(12));t.setMinHeight(dp(52));
        t.setAccessibilityDelegate(new View.AccessibilityDelegate(){
            @Override public void onInitializeAccessibilityNodeInfo(View v,android.view.accessibility.AccessibilityNodeInfo info){
                super.onInitializeAccessibilityNodeInfo(v,info);info.setClassName(Button.class.getName());
            }
        });
        Drawable surface=color==WHITE?solid(WHITE,LINE):new Ink(this,Ink.Shape.TAG,color);
        t.setBackground(new RippleDrawable(ColorStateList.valueOf(color==FG?0x43ffffff:0x3517191d),surface,null));
        t.setOnClickListener(v->{if(front&&v.isAttachedToWindow()&&v.isEnabled())fn.run();});
        return t;
    }
    TextView button(String title,boolean primary,Runnable fn){
        TextView v=action(title,primary?SIGNAL:WHITE,FG,fn);
        page.addView(v,fill(primary?18:10));return v;
    }
    void enable(View v,boolean value){v.setEnabled(value);v.setAlpha(value?1f:.45f);}
    void heading(String state){
        page.removeAllViews();
        LinearLayout row=stack(false);
        TextView id=text("06",15,WHITE,true);id.setPadding(dp(10),dp(4),dp(10),dp(4));
        id.setBackgroundColor(FG);row.addView(id);
        TextView product=text("  山岚 / InkCard",15,FG,true);
        row.addView(product,weighted());
        TextView right=text(state,12,DIM,false);right.setGravity(Gravity.END);
        row.addView(right);page.addView(row,fill(0));
        rule(page,14,FG);
        scroll.post(()->scroll.scrollTo(0,0));
    }
    /** Decorative contour lines inside the connection cover. */
    final class Contours extends View {
        final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
        final Path line=new Path();
        Contours(){super(Paper.this);quiet(this);setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);}
        @Override protected void onDraw(Canvas c){
            float sx=getWidth()/116f,sy=getHeight()/113f;c.save();c.scale(sx,sy);
            p.setColor(SIGNAL);p.setStyle(Paint.Style.FILL);
            c.drawCircle(80,21,13,p);
            p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(1.15f);p.setStrokeJoin(Paint.Join.ROUND);
            for(int j=0;j<10;j++){
                line.reset();line.moveTo(2,64+4*j);line.lineTo(33-j*.7f,36+6*j);
                line.lineTo(44,45+5*j);line.lineTo(60+j*.8f,26+7*j);
                line.lineTo(88,52+5*j);line.lineTo(104,40+6*j);line.lineTo(116,53+5*j);c.drawPath(line,p);
            }
            p.setColor(LIGHT);c.drawLine(9,16,9,26,p);c.drawLine(4,21,14,21,p);
            c.drawLine(103,8,103,14,p);c.drawLine(100,11,106,11,p);
            c.restore();
        }
    }
    void hero(String over,String title,String subtitle){
        LinearLayout row=stack(false);row.setBackground(new Ink(this,Ink.Shape.FIELD,FG));row.setPadding(dp(17),dp(19),dp(10),dp(22));
        LinearLayout left=stack(true);TextView head=text(over,12,SIGNAL,true);head.setLetterSpacing(.08f);
        left.addView(head,fill(0));left.addView(text(title,27,WHITE,true),fill(12));
        left.addView(text(subtitle,13,LIGHT,false),fill(11));
        row.addView(left,weighted());
        if(getResources().getConfiguration().fontScale<=1.35)
            row.addView(new Contours(),new LinearLayout.LayoutParams(dp(103),dp(103)));
        page.addView(row,fill(20));
    }
    void section(String number,String title,String caption){
        LinearLayout row=stack(false);TextView num=text(number,13,FG,true);
        num.setPadding(dp(6),dp(3),dp(6),dp(3));num.setBackgroundColor(SIGNAL);row.addView(num);
        TextView h=text(title,17,FG,true);h.setPadding(dp(9),0,0,0);row.addView(h,weighted());
        page.addView(row,fill(20));put(caption,14,DIM,8);
    }
    void pair(LinearLayout box,TextView a,TextView b,int gap){
        LinearLayout row=stack(false);row.addView(a,weighted());b.setGravity(Gravity.END|Gravity.CENTER_VERTICAL);
        row.addView(b,weighted());box.addView(row,fill(gap));
    }
    @Override protected void onCreate(Bundle b){
        super.onCreate(b);
        face=Typeface.create("sans-serif",Typeface.NORMAL);
        strong=Build.VERSION.SDK_INT>=28?Typeface.create(face,600,false):Typeface.create(face,Typeface.BOLD);
        number=Typeface.create("sans-serif-condensed",Typeface.BOLD);
        FrameLayout root=new FrameLayout(this);quiet(root);root.setBackgroundColor(BG);
        root.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS);
        scroll=new ScrollView(this);quiet(scroll);scroll.setOverScrollMode(View.OVER_SCROLL_NEVER);
        page=stack(true);page.setPadding(dp(21),dp(16),dp(21),dp(36));
        scroll.addView(page,new ScrollView.LayoutParams(-1,-2));
        LinearLayout surface=stack(true);
        header=stack(true);dock=stack(true);
        surface.addView(header,fill(0));
        surface.addView(scroll,new LinearLayout.LayoutParams(-1,0,1));
        surface.addView(dock,fill(0));
        root.addView(surface,new FrameLayout.LayoutParams(-1,-1,Gravity.CENTER_HORIZONTAL));
        root.addOnLayoutChangeListener((v,l,t,r,bottom,ol,ot,or,ob)->{
            int w=Math.min(r-l-v.getPaddingLeft()-v.getPaddingRight(),dp(640));
            if(w>0&&w!=surface.getLayoutParams().width){
                ViewGroup.LayoutParams p=surface.getLayoutParams();p.width=w;surface.setLayoutParams(p);
            }
        });
        if(Build.VERSION.SDK_INT>=30){
            getWindow().setDecorFitsSystemWindows(false);
            root.setOnApplyWindowInsetsListener((v,insets)->{
                Insets padding=insets.getInsets(WindowInsets.Type.systemBars()|
                    WindowInsets.Type.displayCutout()|WindowInsets.Type.ime());
                v.setPadding(padding.left,padding.top,padding.right,padding.bottom);return insets;
            });
        }
        setContentView(root);
    }
}
