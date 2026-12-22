package dev.inkcard.tap;

import android.app.Activity;
import android.content.Intent;
import android.content.res.ColorStateList;
import android.graphics.*;
import android.graphics.drawable.*;
import android.os.*;
import android.text.*;
import android.view.*;
import android.view.inputmethod.InputMethodManager;
import android.widget.*;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

/** Local UI. A draft is transient unless the user chooses a document in
 * Android's own picker. There is no browser, network access or tag log. */
public final class TapActivity extends Activity {
    private static final int FG=0xff17191d, DIM=0xff535c68, BG=0xffebedef,
        SIGNAL=0xfffff100, GRAY=0xffd1d5dc, WHITE=0xffffffff, RUST=0xffab301f;
    private static final int HOME=0, SCAN=1, REVIEW=2, RESULT=3, SAVE=712;
    private Typeface face;
    private TapRadio radio;
    private ScrollView scroll;
    private LinearLayout body;
    private final Handler handler=new Handler(Looper.getMainLooper());
    private final Runnable expired=()->expire();
    private int tab=0,stage=HOME,kind=TagFlow.TEXT;
    private boolean demo,owner,overwrite,foreground,saving;
    private String memo="",url="",notice="";
    private byte[] file;
    private TagFlow.Review review;
    private TagFlow.Value shown;
    private int dp(float v){return (int)(getResources().getDisplayMetrics().density*v+.5f);}
    private void quiet(View v){
        v.setSoundEffectsEnabled(false);
        v.setHapticFeedbackEnabled(false);
        v.setSaveEnabled(false);
    }
    private LinearLayout linear(boolean column){
        LinearLayout p=new LinearLayout(this);quiet(p);
        p.setOrientation(column?LinearLayout.VERTICAL:LinearLayout.HORIZONTAL);
        p.setGravity(column?Gravity.START:Gravity.CENTER_VERTICAL);
        return p;
    }
    private LinearLayout.LayoutParams spec(View view,int top,float weight){
        LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(
            weight>0?0:ViewGroup.LayoutParams.MATCH_PARENT,ViewGroup.LayoutParams.WRAP_CONTENT,weight);
        lp.topMargin=dp(top);return lp;
    }
    private void insert(LinearLayout p,View v,int top){
        p.addView(v,spec(v,top,0));
    }
    private TextView label(String text,int size,int color,boolean bold){
        TextView v=new TextView(this);quiet(v);
        v.setText(text);v.setTextSize(size);v.setTextColor(color);v.setTypeface(face);
        v.setIncludeFontPadding(false);v.setLineSpacing(dp(2),1.05f);
        v.getPaint().setFakeBoldText(bold);v.setGravity(Gravity.CENTER_VERTICAL|Gravity.START);
        return v;
    }
    private TextView add(String text,int size,int color,int gap){
        TextView v=label(text,size,color,size>=20);
        insert(body,v,gap);return v;
    }
    private Drawable fill(int color,int border){
        GradientDrawable d=new GradientDrawable();
        d.setColor(color);
        if(border!=0)d.setStroke(dp(1),border);
        return d;
    }
    private TextView button(String title,int bg,int ink,Runnable action){
        TextView v=label(title,15,ink,true);
        v.setContentDescription(title);
        v.setMinHeight(dp(49));v.setGravity(Gravity.CENTER);
        v.setPadding(dp(9),dp(10),dp(9),dp(10));
        v.setFocusable(true);v.setClickable(true);
        v.setAccessibilityDelegate(new View.AccessibilityDelegate(){
            @Override public void onInitializeAccessibilityNodeInfo(View host,android.view.accessibility.AccessibilityNodeInfo info){
                super.onInitializeAccessibilityNodeInfo(host,info);info.setClassName(Button.class.getName());
            }
        });
        v.setBackground(new RippleDrawable(ColorStateList.valueOf(0x3517191d),
            fill(bg,bg==WHITE?GRAY:0),null));
        v.setOnClickListener(b->{if(foreground)action.run();});
        return v;
    }
    private TextView cta(String text,Runnable onTap){
        TextView v=button(text,FG,WHITE,onTap);
        v.setMinHeight(dp(55));insert(body,v,18);return v;
    }
    private TextView ghost(String text,Runnable onTap){
        TextView v=button(text,WHITE,FG,onTap);insert(body,v,9);return v;
    }
    private void enabled(View v,boolean yes){
        v.setEnabled(yes);v.setAlpha(yes?1f:.42f);
    }
    private void divider(int gap){
        View v=new View(this);v.setBackgroundColor(GRAY);
        LinearLayout.LayoutParams p=spec(v,gap,0);p.height=dp(1);body.addView(v,p);
    }
    private void tabs(String[] names,int active,java.util.function.IntConsumer pick,int top){
        LinearLayout row=linear(false);
        for(int i=0;i<names.length;i++){
            final int position=i;
            TextView v=button(names[i],i==active?FG:WHITE,i==active?SIGNAL:FG,()->pick.accept(position));
            if(i==active)v.setSelected(true);
            v.setPadding(dp(2),dp(10),dp(2),dp(10));
            LinearLayout.LayoutParams p=spec(v,0,1);
            p.height=ViewGroup.LayoutParams.MATCH_PARENT;
            if(i>0)p.leftMargin=dp(3);
            row.addView(v,p);
        }
        insert(body,row,top);
    }
    private void hideKeyboard(){
        View v=getCurrentFocus();
        if(v!=null){
            InputMethodManager input=getSystemService(InputMethodManager.class);
            if(input!=null)input.hideSoftInputFromWindow(v.getWindowToken(),0);
            v.clearFocus();
        }
    }
    private void start(String heading){
        hideKeyboard();
        body.removeAllViews();
        LinearLayout top=linear(false);
        TextView mark=label("08",14,SIGNAL,true);mark.setBackgroundColor(FG);mark.setGravity(Gravity.CENTER);
        top.addView(mark,new LinearLayout.LayoutParams(dp(37),dp(33)));
        TextView brand=label("山岚  /  NFC",17,FG,true);
        LinearLayout.LayoutParams br=spec(brand,0,1);br.leftMargin=dp(11);
        top.addView(brand,br);
        String toggle=demo?"退出模拟":"模拟标签";
        if(stage==HOME){
            TextView change=button(toggle,demo?SIGNAL:WHITE,FG,()->{
                demo=!demo;owner=overwrite=false;tab=0;notice="";home();
            });
            change.setTextSize(13);change.setMinHeight(dp(43));
            top.addView(change,new LinearLayout.LayoutParams(-2,-2));
        }else top.addView(label(demo?"模拟中":"NDEF",13,DIM,false),new LinearLayout.LayoutParams(-2,-2));
        insert(body,top,0);divider(12);
        if(demo){
            TextView tag=add("模拟标签   /   不接触真实 NFC",13,FG,12);
            tag.setBackgroundColor(SIGNAL);tag.setPadding(dp(11),dp(8),dp(11),dp(8));
        }
        if(stage==HOME)tabs(new String[]{"读卡","写卡","使用说明"},tab,i->{
            if(i!=tab){tab=i;notice="";owner=overwrite=false;home();}
        },16);
        if(!heading.isEmpty())add(heading,26,FG,21);
        scroll.post(()->scroll.scrollTo(0,0));
    }
    private void hero(String large,String small){
        LinearLayout row=linear(false);
        row.setPadding(dp(19),dp(24),dp(13),dp(24));row.setBackgroundColor(FG);
        LinearLayout labels=linear(true);
        TextView kicker=label(demo?"NDEF   /   DEMO":"INKCARD   /   NFC",11,SIGNAL,true);
        kicker.setLetterSpacing(.095f);
        insert(labels,kicker,0);insert(labels,label(large,25,WHITE,true),10);insert(labels,label(small,13,0xffd5d9df,false),10);
        row.addView(labels,spec(labels,0,1));
        ImageView icon=new ImageView(this);icon.setImageResource(R.drawable.icon);
        row.addView(icon,new LinearLayout.LayoutParams(dp(100),dp(100)));insert(body,row,19);
    }
    private void section(String i,String title,String desc){
        TextView top=add(i+"    /    "+title,17,FG,22);top.getPaint().setFakeBoldText(true);
        add(desc,14,DIM,8);
    }
    private void panel(String head,String content){
        LinearLayout pad=linear(true);pad.setBackground(fill(WHITE,GRAY));
        pad.setPadding(dp(16),dp(15),dp(16),dp(15));
        insert(pad,label(head,13,DIM,false),0);
        TextView data=label(content,18,FG,false);
        data.setTextDirection(View.TEXT_DIRECTION_FIRST_STRONG_LTR);
        data.setBreakStrategy(Layout.BREAK_STRATEGY_SIMPLE);
        insert(pad,data,12);insert(body,pad,14);
    }
    private String status(){
        if(demo)return "使用内存中的示例标签";
        return radio.available()?"请将手机背部靠近标签":radio.adapter==null?"当前设备没有 NFC":"请先在系统设置打开 NFC";
    }
    private void home(){
        stage=HOME;review=null;shown=null;handler.removeCallbacks(expired);
        start("");
        if(!notice.isEmpty())add(notice,14,notice.startsWith("已导出")?FG:RUST,14);
        if(tab==0)readPage();
        else if(tab==1)editor();
        else info();
        divider(25);
        add("INKCARD   /   04        NFC LAB",11,DIM,13);
    }
    private void readPage(){
        boolean ok=demo||radio.available();
        hero(ok?"读取标签":"NFC 未就绪",status());
        TextView read=cta(demo?"开始模拟读取":"开始读取",()->scan(TapRadio.READ,null));
        enabled(read,ok);
        add(ok?"每次只读取一张普通 NDEF 标签。网址只显示，不会自动打开。":
            "可选择右上角的模拟标签体验读写，也可以在写卡页导出 NFC.TXT。",14,DIM,13);
        divider(23);
        section("01","读山岚卡片","将手机感应区贴近卡片的天线。可查看文字、网址、连接入口或已写入的空气快照。");
        section("02","读其他标签","请仅操作你有权使用的普通 NDEF 标签。应用不处理门禁卡或支付卡。");
    }
    private CheckBox consent(String title,boolean checked){
        CheckBox v=new CheckBox(this);quiet(v);v.setText(title);v.setChecked(checked);
        v.setTypeface(face);v.setTextColor(FG);v.setTextSize(14);v.setMinHeight(dp(44));
        v.setButtonTintList(ColorStateList.valueOf(FG));v.setPadding(dp(7),0,0,0);
        insert(body,v,4);return v;
    }
    private String value(){return kind==TagFlow.TEXT?memo:kind==TagFlow.URL?url:TagFlow.CONNECT;}
    private void editor(){
        add("制作标签",25,FG,18);
        tabs(new String[]{"文字","HTTPS","伴侣入口"},kind-1,i->{kind=i+1;notice="";overwrite=false;home();},12);
        EditText edit=new EditText(this);quiet(edit);
        if(kind!=TagFlow.LINK){
            edit.setTypeface(face);edit.setTextSize(17);edit.setTextColor(FG);edit.setHintTextColor(DIM);
            edit.setHint(kind==TagFlow.URL?"https://example.com/":"输入单行文字");
            edit.setText(value());edit.setSelection(edit.length());
            edit.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_MULTI_LINE|
                InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS|(kind==TagFlow.URL?InputType.TYPE_TEXT_VARIATION_URI:0));
            edit.setFilters(new InputFilter[]{new InputFilter.LengthFilter(900)});
            edit.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS);
            edit.setImeOptions(android.view.inputmethod.EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING);
            edit.setBackground(fill(WHITE,GRAY));edit.setGravity(Gravity.TOP|Gravity.START);
            edit.setPadding(dp(14),dp(14),dp(14),dp(14));edit.setMinLines(3);edit.setMaxLines(6);
            insert(body,edit,12);
        }else panel("打开 InkCard 安卓伴侣",TagFlow.CONNECT);
        TextView bytes=add("",13,DIM,9);
        TextView help=add("",14,DIM,9);
        TextView export=ghost("导出 NFC.TXT",this::save);
        divider(18);
        CheckBox own=consent(demo?"我了解这是模拟标签":"这是我有权改写的普通 NDEF 标签",owner);
        CheckBox replace=consent("允许替换已有记录",overwrite);
        TextView probe=cta(demo?"检查模拟标签":"先检查标签",()->{
            try{scan(TapRadio.PROBE,TagFlow.draft(kind,value()));}
            catch(TagFlow.Stop e){notice=e.getMessage();home();}
        });
        add(demo?"第一次模拟感应仅读取，确认后再模拟写入。":
            radio.available()?"先读原内容，确认后再贴同一张标签。写入过程请勿移开。":"手机 NFC 不可用，仍可导出 TF 文件。",13,DIM,11);
        Runnable refresh=()->{
            try{
                TagFlow.Draft d=TagFlow.draft(kind,value());
                bytes.setText(String.format(Locale.ROOT,"内容 %d B    /    NDEF %d B",d.bytes,d.message.length));
                help.setText(kind==TagFlow.LINK?"仅打开已安装的 InkCard 安卓伴侣。配对仍需在卡片上确认。":
                    d.tf?"可导出至 TF 卡根目录，再在山岚卡片上确认写入。":"此内容仅支持手机直接写入，需检查标签容量。");
                help.setTextColor(DIM);enabled(export,d.tf && !saving);
                enabled(probe,owner && (demo || radio.available()) && !saving);
            }catch(TagFlow.Stop e){
                bytes.setText("内容 "+value().getBytes(StandardCharsets.UTF_8).length+" B    /    UTF-8");
                help.setText(value().isEmpty()?"TF 文件支持 38 字节文字或 48 字节 HTTPS 地址。":e.getMessage());
                help.setTextColor(value().isEmpty()?DIM:RUST);
                enabled(export,false);enabled(probe,false);
            }
        };
        edit.addTextChangedListener(new TextWatcher(){
            public void beforeTextChanged(CharSequence s,int start,int count,int after){}
            public void onTextChanged(CharSequence s,int start,int before,int count){}
            public void afterTextChanged(Editable s){
                if(kind==TagFlow.TEXT)memo=s.toString();
                else if(kind==TagFlow.URL)url=s.toString();
                if(replace.isChecked())replace.setChecked(false);
                refresh.run();
            }
        });
        own.setOnCheckedChangeListener((v,b)->{owner=b;refresh.run();});
        replace.setOnCheckedChangeListener((v,b)->{overwrite=b;refresh.run();});
        refresh.run();
    }
    private void info(){
        add("先读取，再决定",24,FG,22);
        section("01","写入自己的标签","在写卡页编辑内容。第一次贴近只检查原内容和容量。移开手机，核对两份内容，确认后在 30 秒内再次贴近同一标签。");
        section("02","让卡片显示内容","手机写入山岚卡片后，移开手机。在卡片上进入「功能 → NFC 标签」，选择「重读并查看」。");
        section("03","不用手机感应也能制作文件","在写卡页导出 NFC.TXT，放入 TF 卡根目录。卡片进入「NFC 标签」后选择「写入 NFC.TXT」，按屏幕提示操作。");
        section("04","识别范围","山岚是双接口标签。读写其他标签需要手机。本工具支持单条文字、HTTPS 网址和伴侣入口，不格式化、不锁卡。");
        section("05","数据留在本机","读写标签在本地进行。两次感应时临时比对标识和内容，不保存卡号或操作历史。导出的文件会保存在你选定的位置。");
        section("06","关于","山岚随行 4.0    /    NFC 标签工具");
    }
    private void cancel(String detail){
        boolean pending=radio.writing();
        radio.stop();handler.removeCallbacks(expired);
        review=null;owner=overwrite=false;
        notice=pending?"操作已中断，请重新读取并核对标签。":detail;
        home();
    }
    private void expire(){
        if(stage==REVIEW)cancel("确认已过期，未写入。");
    }
    private void scan(int op,TagFlow.Draft draft){
        if(!foreground || radio.busy())return;
        final boolean write=op==TapRadio.WRITE;
        if(write && review==null)return;
        handler.removeCallbacks(expired);notice="";
        stage=SCAN;
        start(op==TapRadio.READ?"等待标签":op==TapRadio.PROBE?"检查原内容":"再次贴近同一标签");
        hero(write?"写入并回读":"只读一次",demo?"点击下方模拟感应":write?"保持贴近，直到校验完成":"将手机背部靠近标签");
        if(write)panel("将写入",review.next.text);
        add(write?"仅处理刚才核对过的标签。若感应中断，请先重读，避免重复写入。":
            "此次不会改写标签。30 秒内没有读到标签会自动停止。",14,DIM,17);
        if(demo)cta(write?"模拟再次贴卡":"模拟贴卡",radio::simulate);
        ghost("取消",()->cancel("已停止感应。"));
        radio.listen(op,demo,draft,review,owner,overwrite,(read,permit,error)->{
            review=null;
            if(error!=null){failure(error);return;}
            if(permit!=null){review=permit;confirm();return;}
            result(read,write);
        });
    }
    private void failure(String why){
        stage=RESULT;
        start(demo?"模拟未完成":"操作未完成");
        add(why,17,RUST,19);
        cta("重新读取",()->{tab=0;cancel("");});
        ghost("返回编辑",()->{tab=1;cancel("");});
    }
    private void confirm(){
        stage=REVIEW;
        start("核对写入内容");
        TagFlow.Review p=review;
        add("请移开手机，核对后再贴近同一标签。",15,DIM,11);
        panel("原内容   /   "+p.old.value.label()+"    "+p.old.n+" B",p.old.value.text);
        panel("将写入   /   "+p.next.label()+"    "+p.next.message.length+" B",p.next.text);
        add("容量 "+p.old.room+" B    ·    30 秒内有效",13,DIM,11);
        add(p.old.value.kind==TagFlow.EMPTY?"附近手机可以读取写入内容。":"确认后将覆盖原内容，无法撤销。",15,RUST,13);
        cta(demo?"确认模拟写入":"确认写入",()->scan(TapRadio.WRITE,null));
        ghost("取消",()->cancel("已取消，未写入。"));
        handler.postDelayed(expired,Math.max(0,p.until-SystemClock.elapsedRealtime()));
    }
    private void result(TagFlow.Snapshot snapshot,boolean written){
        stage=RESULT;owner=overwrite=false;shown=snapshot.value;
        start(written?(demo?"模拟写入已核对":"写入并回读通过"):(demo?"模拟读取完成":"读取完成"));
        String head=shown.label()+"    /    "+snapshot.n+" B";
        panel(head,shown.text);
        add((snapshot.writable?"标签可写":"只读标签")+"    ·    容量 "+snapshot.room+" B",14,DIM,13);
        if(shown.kind==TagFlow.LINK)
            add("该入口用于已安装的 InkCard 伴侣。配网仍需设备端确认。",14,DIM,10);
        else if(shown.kind==TagFlow.TEXT && shown.text.contains("°C") && shown.text.contains("IAQ "))
            add("这是标签中保存的快照，不能反映当前读数。",14,DIM,10);
        if(!written && (shown.kind==TagFlow.TEXT || shown.kind==TagFlow.LINK ||
                        (shown.kind==TagFlow.URL && shown.text.startsWith("https://")))){
            cta("用作草稿",()->{
                kind=shown.kind;tab=1;
                if(kind==TagFlow.TEXT)memo=shown.text;
                else if(kind==TagFlow.URL)url=shown.text;
                home();
            });
        }
        ghost("回到读卡",()->{tab=0;home();});
        ghost("编辑新内容",()->{tab=1;home();});
    }
    private void save(){
        if(saving)return;
        try{
            TagFlow.Draft d=TagFlow.draft(kind,value());
            if(!d.tf)return;
            file=d.text.getBytes(StandardCharsets.UTF_8);
            Intent i=new Intent(Intent.ACTION_CREATE_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("text/plain");i.putExtra(Intent.EXTRA_TITLE,"NFC.TXT");
            saving=true;startActivityForResult(i,SAVE);
        }catch(Exception e){file=null;saving=false;notice="无法打开文档选择器。";home();}
    }
    @Override protected void onActivityResult(int req,int result,Intent data){
        super.onActivityResult(req,result,data);
        if(req!=SAVE)return;
        saving=false;
        final byte[] pending=file;file=null;
        if(result!=RESULT_OK || pending==null || data==null || data.getData()==null){home();return;}
        final android.net.Uri uri=data.getData();
        saving=true;
        new Thread(()->{
            boolean ok=false;
            try(OutputStream s=getContentResolver().openOutputStream(uri,"w")){
                if(s==null)throw new java.io.IOException();
                s.write(pending);s.flush();ok=true;
            }catch(Exception e){ok=false;}
            final boolean saved=ok;
            handler.post(()->{
                saving=false;
                if(isDestroyed()||isFinishing())return;
                notice=saved?"已导出，请在 TF 卡根目录保留名称 NFC.TXT。":"文件未成功保存。";
                if(stage==HOME)home();
            });
        },"ink-save").start();
    }
    @Override protected void onCreate(Bundle b){
        super.onCreate(b);
        face=Typeface.create("sans-serif",Typeface.NORMAL);
        radio=new TapRadio(this);
        FrameLayout root=new FrameLayout(this);quiet(root);root.setBackgroundColor(BG);
        scroll=new ScrollView(this);quiet(scroll);scroll.setOverScrollMode(View.OVER_SCROLL_NEVER);
        body=linear(true);body.setPadding(dp(21),dp(15),dp(21),dp(38));
        scroll.addView(body,new ScrollView.LayoutParams(-1,-2));
        root.addView(scroll,new FrameLayout.LayoutParams(-1,-1,Gravity.CENTER_HORIZONTAL));
        root.addOnLayoutChangeListener((v,l,t,r,bottom,ol,ot,or,ob)->{
            int w=Math.min(r-l,dp(624));
            if(w>0 && w!=scroll.getLayoutParams().width){
                ViewGroup.LayoutParams p=scroll.getLayoutParams();p.width=w;scroll.setLayoutParams(p);
            }
        });
        if(Build.VERSION.SDK_INT>=30){
            getWindow().setDecorFitsSystemWindows(false);
            root.setOnApplyWindowInsetsListener((v,insets)->{
                Insets in=insets.getInsets(WindowInsets.Type.systemBars()|
                    WindowInsets.Type.displayCutout()|WindowInsets.Type.ime());
                v.setPadding(in.left,in.top,in.right,in.bottom);
                return insets;
            });
        }
        setContentView(root);
        if(Build.VERSION.SDK_INT>=33)registerBack();
    }
    @android.annotation.TargetApi(33)
    private void registerBack(){
        getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
            android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT,this::back);
    }
    private void back(){
        if(stage!=HOME){cancel("");return;}
        if(tab!=0){tab=0;notice="";owner=overwrite=false;home();return;}
        finish();
    }
    @Override public void onBackPressed(){back();}
    @Override protected void onResume(){
        super.onResume();foreground=true;
        if(stage==HOME)home();
    }
    @Override protected void onPause(){
        foreground=false;
        if(stage==SCAN || stage==REVIEW)cancel("已离开前台，感应与确认均已取消。");
        if(stage==RESULT){stage=HOME;shown=null;body.removeAllViews();}
        owner=overwrite=false;
        super.onPause();
    }
    @Override protected void onDestroy(){
        handler.removeCallbacksAndMessages(null);
        radio.destroy();file=null;review=null;shown=null;
        super.onDestroy();
    }
}
