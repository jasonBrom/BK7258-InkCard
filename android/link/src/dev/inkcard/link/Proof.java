package dev.inkcard.link;

import android.app.*;
import android.graphics.*;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.util.function.IntConsumer;
import static dev.inkcard.link.Paper.*;

/** Local proofs of the firmware layout. Never requests a TF listing or a transfer. */
final class Proof {
    final ManagerActivity a;
    Proof(ManagerActivity app){a=app;}
    static byte[] asset(ManagerActivity a,String name)throws IOException{
        try(InputStream in=a.getAssets().open(name);ByteArrayOutputStream out=new ByteArrayOutputStream()){
            byte[] b=new byte[4096];int count;
            while((count=in.read(b))!=-1){
                if(out.size()+count>524288)throw new IOException("示例文件过大");
                out.write(b,0,count);
            }
            return out.toByteArray();
        }
    }
    private void show(ImageView image,String name){
        try(InputStream in=a.getAssets().open(name+".png")){
            image.setImageBitmap(BitmapFactory.decodeStream(in));
        }catch(IOException e){image.setImageDrawable(null);}
    }
    private ImageView image(String name,String description){
        ImageView view=new ImageView(a);a.quiet(view);
        view.setScaleType(ImageView.ScaleType.FIT_CENTER);
        view.setContentDescription(description);
        if(name!=null)show(view,name);
        return view;
    }
    LinearLayout feature(String tag,String title,String hint,String art,int height){
        LinearLayout row=a.stack(false);row.setBackground(new Ink(a,Ink.Shape.FIELD,FG));
        int p=a.dp(12);row.setPadding(p,p,p,p);
        ImageView picture=image(art,title);
        int edge=a.dp(2);picture.setPadding(edge,edge,edge,edge);picture.setBackgroundColor(WHITE);
        boolean compact=a.getResources().getConfiguration().screenWidthDp/a.getResources().getConfiguration().fontScale<236;
        if(compact)height=108;
        int width=a.dp((int)(height*.66f));
        row.addView(picture,new LinearLayout.LayoutParams(width,a.dp(height)));
        LinearLayout info=a.stack(true);info.setPadding(p,0,0,0);
        if(!compact){
            TextView head=a.text(tag,11,SIGNAL,true);head.setTypeface(Typeface.MONOSPACE);
            info.addView(head,a.fill(0));
        }
        TextView name=a.text(title,21,WHITE,true);name.setMaxLines(1);
        name.setAutoSizeTextTypeUniformWithConfiguration(12,21,1,android.util.TypedValue.COMPLEX_UNIT_SP);
        info.addView(name,a.fill(7));
        info.addView(a.text(compact?"本地示例":hint,13,LIGHT,false),a.fill(7));
        row.addView(info,a.weighted());return row;
    }
    void landscape(LinearLayout parent,Runnable edit){
        LinearLayout info=feature("FRAME / 01","越过雪线","测试渐变、线条与暗部","ridgeline",112);
        info.setOnClickListener(v->edit.run());info.setFocusable(true);
        info.setContentDescription("用示例图试效果");
        parent.addView(info,a.fill(12));
        a.row(parent,"用示例图试效果","本地预览",edit);
    }
    TextView[] layouts(LinearLayout parent,IntConsumer pick){
        String[] names={"08album","frame_matte","frame_print","frame_reverse"};
        LinearLayout row=a.stack(false);TextView[] labels=new TextView[4];
        for(int k=0;k<4;k++){
            if(k!=0)row.addView(new Space(a),new LinearLayout.LayoutParams(a.dp(6),0));
            LinearLayout tile=a.stack(true);tile.setBackgroundColor(ManagerActivity.SOFT);
            int id=k,p=a.dp(4);ImageView picture=image(names[k],null);
            picture.setPadding(p,p,p,p);
            tile.addView(picture,new LinearLayout.LayoutParams(-1,a.dp(84)));
            TextView label=a.text(Halftone.STYLE[k],13,FG,true);labels[k]=label;
            label.setMaxLines(1);label.setAutoSizeTextTypeUniformWithConfiguration(10,13,1,android.util.TypedValue.COMPLEX_UNIT_SP);
            label.setPadding(0,p,0,p);label.setGravity(Gravity.CENTER);tile.addView(label,a.fill(0));
            tile.setContentDescription("选择"+Halftone.STYLE[k]);tile.setFocusable(true);
            tile.setOnClickListener(v->{if(a.front&&!a.busy)pick.accept(id);});row.addView(tile,a.weighted());
        }
        parent.addView(row,a.fill(12));return labels;
    }
    void reader(){
        LinearLayout info=feature("READER / 01","雾线以北","山岚手记  /  EPUB\n三章 · 本地示例","folio",152);
        info.setOnClickListener(v->open(1));info.setFocusable(true);info.setContentDescription("查看示例书封");
        a.page.addView(info,a.fill(12));
        a.both(a.page,"保存 EPUB",()->a.run("保存示例",()->asset(a,"lighthouse.epub"),
            b->a.save("雾线以北.epub","application/epub+zip",b)),"试读样书",()->open(2));
    }
    private void open(int start){
        if(!a.front||a.busy)return;
        String[] frames={"lighthouse_list","lighthouse","lighthouse_first","lighthouse_next","lighthouse_end"};
        String[] labels={"书架","封面","1 / 3","2 / 3","3 / 3"};
        Dialog dialog=new Dialog(a);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        LinearLayout sheet=a.stack(true);sheet.setBackgroundColor(BG);int pad=a.dp(12);sheet.setPadding(pad,pad,pad,pad);
        LinearLayout title=a.stack(false);title.addView(a.text("雾线以北",18,FG,true),a.weighted());
        TextView done=a.action("关闭",WHITE,FG,dialog::dismiss);done.setMinHeight(a.dp(42));done.setTextSize(14);
        title.addView(done);sheet.addView(title,a.fill(0));
        ImageView surface=image(null,"试读样书");
        surface.setPadding(0,pad,0,pad);sheet.addView(surface,new LinearLayout.LayoutParams(-1,0,1));
        LinearLayout nav=a.stack(false);int[] pos={start};
        TextView center=a.text("",14,FG,false);center.setGravity(Gravity.CENTER);
        Runnable[] draw=new Runnable[1];
        TextView prev=a.action("上页",WHITE,FG,()->{if(pos[0]>0){--pos[0];draw[0].run();}});
        TextView next=a.action("下页",SIGNAL,FG,()->{if(pos[0]+1<frames.length){++pos[0];draw[0].run();}});
        for(TextView view:new TextView[]{prev,center,next}){
            view.setMaxLines(1);
            view.setPadding(a.dp(4),a.dp(8),a.dp(4),a.dp(8));
            view.setAutoSizeTextTypeUniformWithConfiguration(10,15,1,android.util.TypedValue.COMPLEX_UNIT_SP);
            nav.addView(view,a.weighted());
        }
        sheet.addView(nav,a.fill(0));
        draw[0]=()->{
            int n=pos[0];show(surface,frames[n]);center.setText(labels[n]);
            surface.setContentDescription("卡片排版 · "+labels[n]);
            a.enable(prev,n>0);a.enable(next,n<frames.length-1);
        };
        draw[0].run();
        dialog.setContentView(sheet);
        dialog.show();
        dialog.getWindow().setLayout(Math.min(a.dp(620),a.getResources().getDisplayMetrics().widthPixels),-1);
    }
}
