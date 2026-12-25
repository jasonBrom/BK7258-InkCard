package dev.inkcard.link;

import android.graphics.*;
import android.view.*;
import android.widget.*;
import java.util.function.IntConsumer;
import static dev.inkcard.link.Paper.*;

/** Offline play on the phone. This panel never opens a transport or writes a file. */
final class SummitGame {
    private final ManagerActivity a;
    private final byte[] module;
    private final Ridge[] games,previous;
    private final IntConsumer select;
    private int mode;
    private final TextView[] routes=new TextView[2],ways=new TextView[4];
    private TextView totals,back;
    private Board board;
    SummitGame(ManagerActivity app,byte[] bytes,Ridge[] games,Ridge[] previous,int mode,IntConsumer select){
        a=app;module=bytes;this.games=games;this.previous=previous;this.mode=mode;this.select=select;
    }
    private void reset(){
        games[mode]=new Ridge(module,mode,(int)System.nanoTime());
        previous[mode]=null;draw();
    }
    private void go(int way){
        Ridge b=games[mode],after=b.slide(way);
        if(b==after)return;
        previous[mode]=b;games[mode]=after;draw();
        if(after.state!=Ridge.PLAY)totals.announceForAccessibility(totals.getText());
    }
    private void pick(int n){
        mode=n;select.accept(n);
        if(games[n]==null)reset();else draw();
    }
    private TextView add(LinearLayout line,String name,int color,int ink,Runnable fn){
        if(line.getChildCount()>0)line.addView(new Space(a),new LinearLayout.LayoutParams(a.dp(5),0));
        TextView t=a.action(name,color,ink,fn);
        t.setTextSize(14);t.setMinHeight(a.dp(45));t.setPadding(a.dp(2),a.dp(6),a.dp(2),a.dp(6));
        line.addView(t,a.weighted());return t;
    }
    void show(LinearLayout p){
        LinearLayout modes=a.stack(false);p.addView(modes,a.fill(12));
        routes[0]=add(modes,"自由登山",WHITE,FG,()->pick(0));
        routes[1]=add(modes,"最后三步",WHITE,FG,()->pick(1));
        totals=a.text("",15,FG,true);totals.setGravity(Gravity.CENTER);
        p.addView(totals,a.fill(10));
        board=new Board();p.addView(board,a.fill(10));
        LinearLayout moves=a.stack(false);p.addView(moves,a.fill(6));
        for(int d:new int[]{3,0,2,1}){
            ways[d]=add(moves,new String[]{"↑","→","↓","←"}[d],FG,WHITE,()->go(d));
            ways[d].setTextSize(22);
            ways[d].setContentDescription(new String[]{"向上","向右","向下","向左"}[d]);
        }
        LinearLayout play=a.stack(false);p.addView(play,a.fill(6));
        back=add(play,"撤一步",WHITE,FG,()->{
            if(previous[mode]!=null){games[mode]=previous[mode];previous[mode]=null;draw();}
        });
        add(play,"重新开始",WHITE,FG,()->{
            if(games[mode].moves==0||games[mode].state!=Ridge.PLAY)reset();
            else a.confirm("重新开始？","当前这局的进度会清空。","重新开始",this::reset);
        });
        pick(mode);
    }
    private void draw(){
        Ridge b=games[mode];
        String info=b.state==Ridge.WON?"登顶 1024":b.state==Ridge.BLOCKED?"无路可走":"下一个  "+(1<<b.next());
        totals.setText(b.score+" 分     /     "+b.moves+" 步     /     "+info);
        for(int i=0;i<2;i++){
            routes[i].setSelected(i==mode);
            routes[i].setBackgroundColor(i==mode?SIGNAL:BG);
        }
        a.enable(back,previous[mode]!=null);
        for(TextView t:ways)a.enable(t,b.state==Ridge.PLAY);
        StringBuilder alt=new StringBuilder("滑动棋盘");
        for(int i=0;i<16;i++)alt.append(i%4==0?"。第"+(i/4+1)+"行 ":"，").append(b.cells[i]==0?"空":String.valueOf(1<<b.cells[i]));
        board.setContentDescription(alt);board.invalidate();
    }

    private final class Board extends View {
        private final Paint ink=new Paint(Paint.ANTI_ALIAS_FLAG);
        private float startX,startY;
        private int pointer=-1;
        Board(){
            super(a);a.quiet(this);
            ink.setTextAlign(Paint.Align.CENTER);ink.setTypeface(a.strong);
            setFocusable(true);
        }
        @Override protected void onMeasure(int w,int h){
            int width=MeasureSpec.getSize(w);
            setMeasuredDimension(width,Math.min(width,a.dp(396)));
        }
        @Override protected void onDraw(Canvas c){
            Ridge b=games[mode];
            float size=getHeight(),gap=size/57,pitch=(size-gap)/4,side=pitch-gap;
            c.translate((getWidth()-size)/2f,0);
            ink.setColor(BG);c.drawRect(0,0,size,size,ink);
            for(int i=0;i<16;i++){
                int n=b.cells[i];
                float x=gap+(i%4)*pitch,y=gap+(i/4)*pitch;
                if(n==0){
                    ink.setColor(LINE);
                    float mid=side/2,arm=side/15;
                    c.drawRect(x+mid-1,y+mid-arm,x+mid+1,y+mid+arm,ink);
                    c.drawRect(x+mid-arm,y+mid-1,x+mid+arm,y+mid+1,ink);
                    continue;
                }
                ink.setColor(n>=9?SIGNAL:n>=6?FG:n>=4?0xffc6ccd3:WHITE);
                c.drawRect(x,y,x+side,y+side,ink);
                ink.setColor(n>=6&&n<9?WHITE:FG);
                ink.setTextSize(side*(n==10?.325f:n>=7?.41f:.49f));
                c.drawText(Integer.toString(1<<n),x+side/2,y+side*.47f-(ink.ascent()+ink.descent())/2,ink);
                c.drawRect(x+side*.1f,y+side*.85f,x+side*(.1f+n*.08f),y+side*.89f,ink);
                if(b.spawn==i){
                    ink.setColor(FG);c.drawCircle(x+side*.87f,y+side*.13f,side/23,ink);
                }
            }
        }
        @Override public boolean onTouchEvent(MotionEvent e){
            switch(e.getActionMasked()){
            case MotionEvent.ACTION_DOWN:
                startX=e.getX();startY=e.getY();pointer=e.getPointerId(0);
                if(Math.abs(startX-getWidth()/2f)>getHeight()/2f)return false;
                getParent().requestDisallowInterceptTouchEvent(true);return true;
            case MotionEvent.ACTION_POINTER_DOWN:
            case MotionEvent.ACTION_CANCEL:
                pointer=-1;getParent().requestDisallowInterceptTouchEvent(false);break;
            case MotionEvent.ACTION_UP:
                getParent().requestDisallowInterceptTouchEvent(false);
                if(pointer!=e.getPointerId(0))break;
                pointer=-1;
                float dx=e.getX()-startX,dy=e.getY()-startY;
                if(Math.max(Math.abs(dx),Math.abs(dy))>=a.dp(16))
                    go(Math.abs(dx)>Math.abs(dy)?dx>0?1:3:dy>0?2:0);
                break;
            }
            return true;
        }
    }
}