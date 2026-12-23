package dev.inkcard.link;

import android.app.*;
import android.content.*;
import android.graphics.*;
import android.hardware.usb.*;
import android.net.Uri;
import android.nfc.NfcAdapter;
import android.os.*;
import android.text.InputType;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.net.*;
import java.security.*;
import java.util.*;
import java.util.concurrent.*;
import static dev.inkcard.link.Card.*;

/** One foreground controller. The worker owns the wire and all operations
 * sharing it, including complete transfers and the subsequent commit. */
public final class ManagerActivity extends Paper {
    static final int HOME=0,REMOTE=1,FILES=2,LAB=3,TOOLS=4,CONNECT=5,UPDATE=6;
    static final int USB=41,BLE=42,OPEN=43,SAVE=44;
    static final int SOFT=0xffe7eaee,INFO=0xff14546f;
    static final String[] NAMES={"概览","遥控","文件","实验","设置","连接设备","固件升级"};
    final Handler main=new Handler(Looper.getMainLooper());
    final ExecutorService worker=Executors.newSingleThreadExecutor();
    final ArrayList<Air> history=new ArrayList<>();
    final ArrayList<Long> received=new ArrayList<>();
    int tab=HOME,method,chosen,attempt,failures;
    boolean busy,polling,stale,simulated=true,enroll;
    volatile boolean canceled,locked,destroyed;
    String channel="",note="",busyText="",lastHost="";
    Identity identity;
    volatile Channel connection;
    volatile GattPort scanning;
    Card device;
    Air state;
    Index catalog;
    Capture.State job;
    final Overview overview=new Overview(this);
    final Library library=new Library(this);
    final Tools tools=new Tools(this);
    final HeightAssist altitude=new HeightAssist(this);
    final Laboratory lab=new Laboratory(this);
    TextView badge,status,banner;
    boolean pendingTap;
    private Dialog progressDialog;
    private TextView progressText;
    private ProgressBar progress;
    private UsbDevice pendingUsb;
    private Intent usbGrant;
    private boolean pendingBle;
    private String permissionAction;
    private OpenResult importer;
    interface Source {void ready(Uri uri,String name);}
    private Source original;
    void chooseOriginal(Source after){
        if(busy||importer!=null||export!=null||original!=null)return;
        original=after;
        try{startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT)
            .addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"),OPEN);}
        catch(ActivityNotFoundException e){original=null;alert("无法打开文件","需要系统文件选择器。");}
    }
    private int maxBytes;
    private byte[] export;
    Runnable refreshView=()->{};
    interface Work<T>{T run()throws Exception;}
    interface Done<T>{void accept(T value);}
    interface OpenResult{void ready(byte[] bytes,String displayName)throws Exception;}
    void refresh(Runnable fn){refreshView=fn;}
    void tell(String message){if(front&&!destroyed)Toast.makeText(this,message,Toast.LENGTH_SHORT).show();}
    void alert(String title,String message){
        if(!front||destroyed)return;
        new AlertDialog.Builder(this).setTitle(title).setMessage(message).setPositiveButton("知道了",null).show();
    }
    void confirm(String title,String body,String button,Runnable yes){
        if(!front||destroyed||busy)return;
        new AlertDialog.Builder(this).setTitle(title).setMessage(body).setNegativeButton("取消",null)
            .setPositiveButton(button,(d,n)->{if(front&&!busy)yes.run();}).show();
    }
    void choices(String title,String[] texts,Done<Integer> apply){
        if(!front||destroyed||busy)return;
        new AlertDialog.Builder(this).setTitle(title).setItems(texts,(d,n)->{if(front&&!busy)apply.accept(n);})
            .setNegativeButton("取消",null).show();
    }
    LinearLayout panel(int gap){
        LinearLayout p=stack(true);p.setBackground(new Ink(this,Ink.Shape.PANEL,WHITE));
        p.setPadding(dp(15),dp(15),dp(15),dp(15));page.addView(p,fill(gap));return p;
    }
    TextView label(LinearLayout p,String s,int gap){
        TextView t=text(s,14,DIM,false);p.addView(t,fill(gap));return t;
    }
    void title(LinearLayout p,String title,String id){
        LinearLayout r=stack(false);TextView tag=text(id,11,DIM,false);tag.setTypeface(Typeface.MONOSPACE);
        View slash=new View(this);slash.setBackground(new Ink(this,Ink.Shape.STRIPES,FG));
        LinearLayout.LayoutParams slot=new LinearLayout.LayoutParams(dp(10),dp(13));
        slot.rightMargin=dp(8);r.addView(slash,slot);tag.setMaxWidth(dp(108));
        r.addView(text(title,17,FG,true),weighted());
        if(getResources().getConfiguration().fontScale<=1.5f||getResources().getConfiguration().screenWidthDp>470)r.addView(tag);
        p.addView(r,fill(0));
    }
    EditText field(LinearLayout p,String hint,String value,int input,int limit){
        EditText t=new EditText(this);quiet(t);
        t.setTextSize(16);t.setTextColor(FG);t.setHintTextColor(DIM);t.setSingleLine();t.setHint(hint);
        t.setInputType(input);t.setText(value);t.setContentDescription(hint);
        t.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(limit)});
        t.setMinHeight(dp(48));t.setBackground(solid(BG,LINE));t.setPadding(dp(11),0,dp(11),0);
        p.addView(t,fill(7));return t;
    }
    TextView btn(LinearLayout p,String s,boolean primary,Runnable fn){
        TextView t=action(s,primary?SIGNAL:WHITE,FG,fn);
        p.addView(t,fill(11));return t;
    }
    void both(LinearLayout p,String a,Runnable fn,String b,Runnable gn){
        LinearLayout r=stack(false);TextView l=action(a,WHITE,FG,fn),t=action(b,SIGNAL,FG,gn);
        for(TextView item:new TextView[]{l,t}){
            item.setTextSize(14);item.setPadding(dp(6),dp(10),dp(6),dp(10));
            item.setMaxLines(1);
            item.setAutoSizeTextTypeUniformWithConfiguration(9,14,1,android.util.TypedValue.COMPLEX_UNIT_SP);
        }
        r.addView(l,weighted());r.addView(new Space(this),new LinearLayout.LayoutParams(dp(8),0));r.addView(t,weighted());
        p.addView(r,fill(10));
    }
    void row(LinearLayout p,String s,String caption,Runnable fn){
        rule(p,10,SOFT);
        LinearLayout r=stack(false);r.setMinimumHeight(dp(48));TextView t=text(s,15,FG,true);
        if(getResources().getConfiguration().fontScale>1.45f){
            r.setOrientation(LinearLayout.VERTICAL);r.setGravity(Gravity.START);r.addView(t,fill(6));
        }else r.addView(t,weighted());
        TextView v=text(caption+"  ›",13,DIM,false);v.setGravity(Gravity.END|Gravity.CENTER_VERTICAL);
        if(r.getOrientation()==LinearLayout.VERTICAL)r.addView(v,fill(2));
        else{v.setMaxWidth(dp(151));r.addView(v);}
        r.setOnClickListener(q->{if(front&&!busy)fn.run();});r.setFocusable(true);
        r.setBackground(new android.graphics.drawable.RippleDrawable(android.content.res.ColorStateList.valueOf(0x2617191d),null,solid(FG,0)));
        p.addView(r,fill(5));
    }
    void headingPage(String title,String over){
        LinearLayout r=stack(false);
        TextView code=text(Card.fmt("%02d",tab+1),13,WHITE,true);
        code.setPadding(dp(10),dp(4),dp(8),dp(4));code.setBackground(new Ink(this,Ink.Shape.NUMBER,FG));
        code.setTypeface(Typeface.MONOSPACE,Typeface.BOLD);r.addView(code);
        TextView heading=text(title,23,FG,true);heading.setPadding(dp(10),0,0,0);
        r.addView(heading,weighted());
        if(Build.VERSION.SDK_INT>=28)heading.setAccessibilityHeading(true);
        if(getResources().getConfiguration().screenWidthDp>334 && getResources().getConfiguration().fontScale<=1.3f){
            TextView t=text(over.split(" */ *")[0].trim(),11,DIM,false);
            t.setTypeface(Typeface.MONOSPACE);t.setLetterSpacing(.11f);r.addView(t);
        }
        page.addView(r,fill(0));
    }
    void nav(){
        header.removeAllViews();dock.removeAllViews();
        header.setBackgroundColor(WHITE);dock.setBackgroundColor(WHITE);
        LinearLayout top=stack(false);top.setPadding(dp(17),dp(6),dp(15),dp(6));
        if(tab>=CONNECT){
            TextView back=action("‹  返回",WHITE,FG,()->select(tab==UPDATE?TOOLS:HOME));
            back.setTextSize(15);back.setGravity(Gravity.START|Gravity.CENTER_VERTICAL);
            back.setPadding(0,0,0,0);back.setBackgroundColor(WHITE);top.addView(back,weighted());
        }else{
            top.addView(new Drawing.Mark(this,-1),new LinearLayout.LayoutParams(dp(32),dp(32)));
            if(getResources().getConfiguration().fontScale<=1.4f||getResources().getConfiguration().screenWidthDp>=410)
                top.addView(text("  山岚",19,FG,true));
            badge=text("",12,DIM,false);badge.setGravity(Gravity.CENTER);badge.setPadding(dp(6),dp(3),dp(6),dp(3));
            badge.setBackgroundColor(SOFT);
            LinearLayout.LayoutParams info=new LinearLayout.LayoutParams(-2,-2);info.leftMargin=dp(10);
            badge.setMaxWidth(dp(115));top.addView(badge,info);
            top.addView(new Space(this),weighted());
        }
        status=action("",SIGNAL,FG,()->select(CONNECT));status.setTextSize(14);
        status.setMaxWidth(dp(132));
        status.setMaxLines(1);
        status.setAutoSizeTextTypeUniformWithConfiguration(10,14,1,android.util.TypedValue.COMPLEX_UNIT_SP);
        status.setMinHeight(dp(44));status.setPadding(dp(12),dp(8),dp(12),dp(8));
        if(tab==CONNECT){
            boolean small=getResources().getConfiguration().screenWidthDp/getResources().getConfiguration().fontScale<278;
            TextView brand=text(small?"LINK":"INKCARD   /   LINK",12,DIM,false);
            brand.setTypeface(Typeface.MONOSPACE);top.addView(brand);
        }else top.addView(status);
        header.addView(top,fill(0));rule(header,0,LIGHT);
        banner=text("",13,FG,false);banner.setBackgroundColor(SIGNAL);banner.setPadding(dp(17),dp(8),dp(17),dp(8));
        banner.setOnClickListener(v->{
            if(busy)return;
            if(!simulated&&!stale&&note.isEmpty()&&state!=null&&state.view==37){
                if(state.mayLeavePairing())command(0,0);
                else alert("请核对卡片",state.ownerStatus());
            }else select(CONNECT);
        });header.addView(banner,fill(0));
        LinearLayout tabs=stack(false);rule(dock,0,LIGHT);
        for(int i=0;i<=TOOLS;i++){
            final int k=i;
            LinearLayout group=stack(true);group.setGravity(Gravity.CENTER_HORIZONTAL);
            View line=new View(this);line.setBackgroundColor(k==tab?SIGNAL:WHITE);
            group.addView(line,new LinearLayout.LayoutParams(dp(48),dp(4)));
            Drawing.Mark icon=new Drawing.Mark(this,k);icon.active=k==tab;
            group.addView(icon,new LinearLayout.LayoutParams(dp(32),dp(32)));
            TextView title=text(NAMES[i],13,k==tab?FG:DIM,k==tab);title.setGravity(Gravity.CENTER);
            group.addView(title);group.setPadding(0,0,0,dp(8));group.setFocusable(true);
            group.setContentDescription(NAMES[i]);group.setSelected(k==tab);group.setOnClickListener(v->select(k));
            tabs.addView(group,weighted());
        }
        dock.addView(tabs,fill(0));updateHeader();
    }
    void updateHeader(){
        if(destroyed||status==null)return;
        if(badge!=null){
            badge.setText(simulated?"模拟预览":stale?"读数过期":channel+"  ·  "+(chosen+1));
            boolean compact=getResources().getConfiguration().screenWidthDp<355||getResources().getConfiguration().fontScale>1.22f;
            if(compact)badge.setText(simulated?"模拟":stale?"过期":channel);
            badge.setTextSize(compact?11:12);
        }
        status.setText(simulated?"连接设备":stale?"重连":"管理连接");
        status.setContentDescription(status.getText());
        enable(status,tab!=CONNECT&&!busy);
        String text=busy?busyText:note;
        if(text.isEmpty()&&stale)text="读数已暂停，点此检查连接";
        if(text.isEmpty()&&!simulated&&state!=null&&state.view==37)text=state.ownerStatus();
        banner.setText(text);banner.setVisibility(text.isEmpty()?View.GONE:View.VISIBLE);
    }
    void select(int id){
        if(busy||destroyed)return;
        altitude.cancel();tab=id;note="";refreshView=()->{};
        page.removeAllViews();page.setPadding(dp(16),dp(16),dp(16),dp(30));
        nav();scroll.scrollTo(0,0);
        switch(id){
            case HOME:overview.show();break;
            case REMOTE:overview.remote();break;
            case FILES:library.show();break;
            case LAB:lab.show();break;
            case TOOLS:tools.show();break;
            case CONNECT:connectPanel();break;
            case UPDATE:tools.updater();break;
            default:throw new IllegalArgumentException();
        }
        refreshView.run();
    }
    @Override protected void onCreate(Bundle b){
        super.onCreate(b);
        identity=new Identity(this);lastHost=identity.host();enroll=identity.slot()<0;chosen=Math.max(0,identity.slot());
        permissionAction=getPackageName()+".USB_ACCESS";
        IntentFilter filter=new IntentFilter(permissionAction);
        if(Build.VERSION.SDK_INT>=33)registerReceiver(permission,filter,Context.RECEIVER_NOT_EXPORTED);
        else registerReceiver(permission,filter);
        demo();select(HOME);entry(getIntent());
    }
    private void demo(){
        simulated=true;stale=false;job=null;catalog=null;channel="";history.clear();received.clear();
        long now=System.currentTimeMillis();
        for(int i=0;i<100;i++)sample(Overview.demo(i),now-(99-i)*3000L);
    }
    void sample(Air a,long time){
        if(!history.isEmpty()&&(unsigned(a.seq)<unsigned(state.seq)||unsigned(get(a.raw,60))<unsigned(get(state.raw,60)))){
            history.clear();received.clear();
        }
        if(history.isEmpty()||state.seq!=a.seq){
            history.add(a);received.add(time);
            if(history.size()>1200){history.remove(0);received.remove(0);}
        }
        state=a;stale=false;failures=0;altitude.sample();
    }
    @Override protected void onNewIntent(Intent i){super.onNewIntent(i);entry(i);}
    void entry(Intent i){
        if(i==null||busy||!"inkcard://connect".equals(i.getDataString()))return;
        boolean fromTag=NfcAdapter.ACTION_NDEF_DISCOVERED.equals(i.getAction());
        if(!fromTag&&!Intent.ACTION_VIEW.equals(i.getAction()))return;
        method=0;select(CONNECT);
        pendingTap=fromTag&&simulated&&identity.slot()>=0&&allowed();
        note=pendingTap?"已感应卡片，正在准备蓝牙重连":"已从碰一碰入口打开。请在卡片上开启设备管理";updateHeader();
        if(front)handleGrant();
    }
    @Override protected void onResume(){
        super.onResume();front=true;main.removeCallbacks(tick);main.postDelayed(tick,450);
        handleGrant();altitude.resume();
    }
    @Override protected void onPause(){
        front=false;altitude.pause();main.removeCallbacks(tick);super.onPause();
    }
    @Override protected void onDestroy(){
        destroyed=true;unregisterReceiver(permission);main.removeCallbacksAndMessages(null);
        if(progressDialog!=null)progressDialog.dismiss();
        closeChannel();worker.shutdownNow();super.onDestroy();
    }
    @Override public void onBackPressed(){
        if(busy){tell("请先等待操作完成");return;}
        if(tab==UPDATE)select(TOOLS);else if(tab!=HOME)select(HOME);else super.onBackPressed();
    }
    void closeChannel(){
        altitude.cancel();attempt++;
        Channel c=connection;connection=null;device=null;
        if(c!=null)c.close();
        GattPort g=scanning;scanning=null;if(g!=null)g.close();
    }
    void disconnect(){closeChannel();library.clear();tools.clear();demo();select(HOME);}
    private void handleGrant(){
        if(!front||busy||destroyed)return;
        if(pendingTap){pendingTap=false;enroll=false;chosen=identity.slot();beginBluetooth();}
        if(pendingBle){
            pendingBle=false;
            if(allowed())beginBluetooth();else alert("未开启蓝牙权限","允许扫描和连接附近的设备后可重试。");
        }
        if(usbGrant!=null){
            usbGrant=null;UsbManager manager=getSystemService(UsbManager.class);
            UsbDevice d=pendingUsb;pendingUsb=null;
            if(d!=null&&manager!=null&&manager.hasPermission(d))
                beginUsb(manager,d);
            else alert("USB 授权未完成","请检查 OTG 和 USB 数据线，再重新连接。");
        }
    }


    private final Runnable tick=new Runnable(){
        public void run(){
            if(!front||destroyed)return;
            if(!simulated&&!busy&&!polling)poll();
            main.postDelayed(this,3000);
        }
    };
    void poll(){
        if(polling||busy||simulated||device==null||destroyed)return;
        final int id=attempt;final Card c=device;final boolean checkJob=tab==LAB;
        polling=true;
        worker.execute(()->{
            try{
                Air air=c.air();Capture.State current=null;
                if(checkJob)try{current=new Capture(c).status();}catch(Exception ignored){}
                final Capture.State task=current;
                main.post(()->{
                    polling=false;if(destroyed||id!=attempt)return;
                    int before=u(state.raw,79);
                    sample(air,System.currentTimeMillis());if(task!=null)job=task;
                    int result=u(air.raw,79);
                    if(before==1&&result!=1){
                        // Replace the previous values, including switches that
                        // the owner declined, with the actual new snapshot.
                        if(tab==TOOLS&&!busy)select(TOOLS);
                        note=result==2?"设备已确认设置":result==3?"已取消或确认超时":"设备没有保存设置，请重新核对";
                    }
                    else if(result==1)note="请核对墨水屏提示，在卡片上短按中键确认";
                    updateHeader();refreshView.run();
                });
            }catch(Exception e){
                main.post(()->{
                    polling=false;if(destroyed||id!=attempt)return;
                    stale=true;failures++;updateHeader();refreshView.run();
                    if(failures>=3){
                        closeChannel();note="多次读取失败，已断开。点此重新连接";updateHeader();
                    }
                });
            }
        });
    }
    String reason(Exception e){
        if(e instanceof SecurityException)return "权限不足，请在系统设置中检查权限。";
        if(e instanceof GeneralSecurityException)return "无法验证卡片或本机密钥。请核对槽位、卡片和配对状态。";
        if(e instanceof SocketTimeoutException||e instanceof ConnectException||e instanceof NoRouteToHostException)
            return "卡片未响应，请核对地址、同一局域网和设备管理状态。";
        if(e instanceof java.nio.charset.CharacterCodingException)return "请将文件保存为 UTF-8 编码。";
        if(e instanceof EOFException)return "设备已结束连接，请核对设备管理状态与授权槽位。";
        if(e instanceof InterruptedException)return "操作已取消。";
        return e instanceof IOException&&e.getMessage()!=null?e.getMessage():"操作失败，请检查所选文件或设备状态。";
    }
    private void showProgress(boolean canCancel){
        LinearLayout body=stack(true);body.setPadding(dp(24),dp(16),dp(24),dp(20));
        progressText=text(busyText,16,FG,true);body.addView(progressText,fill(2));
        progress=new ProgressBar(this,null,android.R.attr.progressBarStyleHorizontal);progress.setIndeterminate(true);
        progress.setMax(1000);body.addView(progress,fill(17));
        if(canCancel){
            TextView cancel=btn(body,"取消传输",false,()->{
                if(locked)return;
                canceled=true;progressText.setText("正在结束暂存会话…");
            });
            cancel.setContentDescription("取消传输");
        }
        progressDialog=new AlertDialog.Builder(this).setView(body).setCancelable(false).show();
    }
    void progress(int done,int total)throws Exception{
        if(canceled||destroyed||Thread.currentThread().isInterrupted())throw new InterruptedException();
        long instant=SystemClock.elapsedRealtime();
        if(done>0&&done<total&&instant-lastProgress<130)return;
        lastProgress=instant;
        String msg=busyText;
        main.post(()->{
            if(!busy||progress==null||canceled||destroyed)return;
            progressText.setText(msg+"\n"+(done*100L/Math.max(total,1))+"%    "+done+" / "+total);
            progress.setIndeterminate(false);progress.setProgress((int)(done*1000L/Math.max(total,1)));
        });
    }
    long lastProgress;
    void progressCaption(String caption){
        main.post(()->{
            if(!busy||destroyed)return;
            busyText=caption;updateHeader();
            if(progressText!=null)progressText.setText(caption);
        });
    }
    <T> void run(String msg,Work<T> work,Done<T> success){execute(msg,false,false,work,success);}
    <T> void transfer(String msg,Work<T> work,Done<T> success){execute(msg,true,true,work,success);}
    <T> void execute(String msg,boolean dialog,boolean canCancel,Work<T> work,Done<T> success){
        if(busy||destroyed)return;
        canceled=false;busy=true;locked=!canCancel;busyText=msg;note="";lastProgress=0;
        updateHeader();if(dialog&&front)showProgress(canCancel);
        worker.execute(()->{
            try{
                T value=work.run();
                main.post(()->{
                    if(destroyed)return;
                    finishOp();success.accept(value);
                    // On a slow cover or book transfer an earlier failed poll
                    // can be much older than the visible result. Only clear its
                    // stale indicator when a real status response arrives.
                    if(stale&&!simulated&&front&&device!=null)poll();
                });
            }catch(Exception failure){
                main.post(()->{
                    if(destroyed)return;
                    finishOp();
                    note=reason(failure);updateHeader();
                    if(!canceled)alert("操作未完成",note);
                });
            }
        });
    }
    private void finishOp(){
        if(progressDialog!=null)progressDialog.dismiss();
        progressDialog=null;progress=null;progressText=null;
        busy=false;locked=false;busyText="";updateHeader();
    }
    boolean needDevice(){
        if(busy)return false;
        if(device!=null&&!simulated&&!stale)return true;
        confirm("连接卡片","当前没有可用的实机连接。演示数据只用于预览。","去连接",()->select(CONNECT));return false;
    }
    boolean requireFiles(){
        if(!needDevice())return false;
        return state.modernFiles()||requireHome();
    }
    boolean requireHome(){
        if(!needDevice())return false;
        if(state.page==0&&state.view==0&&!state.paused&&(state.flags&128)==0)return true;
        if(state.view==37&&!state.mayLeavePairing())alert("请核对卡片",state.ownerStatus());
        else if(state.paused||(state.flags&128)!=0)alert("传感器正在使用","请等采集或恢复结束后再操作。");
        else confirm("请回到空气主页","当前操作需要从空气主页开始。","返回主页",()->command(0,0));
        return false;
    }
    void command(int event,int value){
        if(busy)return;
        if(simulated){
            if(event==17){needDevice();return;}
            state=Overview.turn(state,event,value);
            note="已切换预览，未操作实机";updateHeader();refreshView.run();return;
        }
        if(!needDevice())return;
        Card c=device;
        run("正在切换设备画面",()->{c.action(event,value);return c.air();},air->{
            sample(air,System.currentTimeMillis());refreshView.run();updateHeader();tell("已发送至卡片");
        });
    }
    void settingSent(){
        state.raw[79]=1;note="等待卡片确认，请在屏幕上核对操作";updateHeader();poll();
    }
    void setting(int kind,String name,int...values){
        if(!requireHome())return;
        String action=kind>4?"设备需要再次确认。TF 文件和模型保留。":"请在 45 秒内到卡片上核对内容并短按中键确认。";
        confirm(name,action,"发送申请",()->{
            Card c=device;
            run("发送设置请求",()->{c.setting(kind,values);return true;},ok->settingSent());
        });
    }
    private final BroadcastReceiver permission=new BroadcastReceiver(){
        @Override public void onReceive(Context context,Intent i){
            if(i!=null&&permissionAction.equals(i.getAction())&&pendingUsb!=null){
                usbGrant=i;handleGrant();
            }
        }
    };
    private String[] permissions(){
        return Build.VERSION.SDK_INT>=31?new String[]{android.Manifest.permission.BLUETOOTH_SCAN,android.Manifest.permission.BLUETOOTH_CONNECT}:
            new String[]{android.Manifest.permission.ACCESS_FINE_LOCATION};
    }
    private boolean allowed(){
        for(String name:permissions())if(checkSelfPermission(name)!=android.content.pm.PackageManager.PERMISSION_GRANTED)return false;
        return true;
    }
    @Override public void onRequestPermissionsResult(int id,String[] names,int[] result){
        super.onRequestPermissionsResult(id,names,result);
        if(id==BLE){pendingBle=true;handleGrant();}
        if(id==HeightAssist.REQUEST)altitude.grant();
    }
    void connectPanel(){
        headingPage("连接设备","INKCARD  /  LINK");
        if(device!=null){
            LinearLayout p=panel(15);title(p,channel+" 已连接","SLOT 0"+(chosen+1));
            label(p,ver(state.firmware)+"    "+state.supply(),10);
            if(!state.ip.isEmpty())label(p,((state.flags&8192)!=0?"临时直连    ":"局域网地址    ")+state.ip,7);
            btn(p,"断开连接",true,this::disconnect);return;
        }
        LinearLayout p=panel(15);title(p,"传输方式","01");
        String[] names={"蓝牙","Wi-Fi","USB"};
        LinearLayout ways=stack(false);
        for(int j=0;j<3;j++){
            final int i=j;
            TextView t=action(names[j],method==i?FG:WHITE,method==i?SIGNAL:FG,()->{method=i;select(CONNECT);});
            t.setTextSize(14);t.setMaxLines(1);
            t.setAutoSizeTextTypeUniformWithConfiguration(9,14,1,android.util.TypedValue.COMPLEX_UNIT_SP);
            t.setSelected(method==i);ways.addView(t,weighted());
        }
        p.addView(ways,fill(13));
        label(p,new String[]{"在卡片的「设置 → 设备管理」开启蓝牙通道。两台设备保持靠近。",
            "手机与卡片接入同一路由器。也可以在卡片的「设置 → 临时直连」开热点，手机手动加入屏幕上的网络，选择保持连接。",
            "用 OTG 数据线连接卡片，选择允许访问 USB 串口。"}[method],13);
        final EditText host=method==1?field(p,"设备 IPv4 地址",lastHost,InputType.TYPE_CLASS_PHONE,15):null;
        if(host!=null){
            String saved=identity.host();
            Runnable direct=()->{host.setText(DIRECT);host.setSelection(DIRECT.length());};
            if(saved.isEmpty())row(p,"填入临时直连地址",DIRECT,direct);
            else both(p,"上次局域网",()->{host.setText(saved);host.setSelection(saved.length());},"填入直连地址",direct);
        }
        LinearLayout a=panel(12);title(a,"本机授权","02");
        if(identity.exists()){
            row(a,enroll?"首次配对 / 重新授权":"使用已保存的配对","切换",()->{
                if(host!=null)lastHost=host.getText().toString().trim();enroll=!enroll;select(CONNECT);
            });
            if(!enroll)row(a,"授权槽位","0"+(chosen+1),()->choices("选择卡片显示的槽位",new String[]{"01","02","03","04"},i->{
                if(host!=null)lastHost=host.getText().toString().trim();chosen=i;select(CONNECT);
            }));
        }
        if(enroll)label(a,"首次连接时，打开「设置 → 设备管理」或停在临时直连密码页。两端六位码一致后，在卡片上按中键。",12);
        btn(a,enroll?"开始配对":"连接卡片",true,()->{
            if(busy)return;
            if(method==0){if(!allowed())requestPermissions(permissions(),BLE);else beginBluetooth();}
            else if(method==1){lastHost=host.getText().toString().trim();connect(null,lastHost);}
            else requestUsb();
        });
        LinearLayout more=panel(12);title(more,"其他方式","03");
        row(more,"为卡片配置 Wi-Fi","蓝牙配网",this::provision);
        row(more,"制作碰一碰入口","NFC 标签",this::openTag);
        if(identity.exists())row(more,"移除本机配对","仅本机",()->
            confirm("移除本机配对","本机将无法继续使用当前授权。此操作不会释放卡片上的授权槽位。","移除",()->
                run("移除本机密钥",()->{identity.forget();return true;},v->{enroll=true;chosen=0;lastHost="";select(CONNECT);})));
    }

    void provision(){
        if(device!=null){alert("请先断开管理连接","蓝牙配网需要单独打开卡片上的「无线与设备 → 连接手机」。");return;}
        startActivity(new Intent(this,LinkActivity.class));
    }
    void openTag(){startActivity(new Intent(this,dev.inkcard.tap.TapActivity.class));}
    private void requestUsb(){
        UsbManager m=getSystemService(UsbManager.class);UsbDevice found=null;
        if(m!=null)for(UsbDevice d:m.getDeviceList().values()){
            if(!Radio.matches(d))continue;
            if(found!=null){alert("检测到多台设备","请仅连接要管理的那一台卡片。");return;}
            found=d;
        }
        if(m==null||found==null){alert("未发现卡片","请确认手机支持 OTG，并使用 USB 数据线连接。");return;}
        if(m.hasPermission(found)){beginUsb(m,found);return;}
        pendingUsb=found;
        int flags=PendingIntent.FLAG_IMMUTABLE|PendingIntent.FLAG_UPDATE_CURRENT;
        m.requestPermission(found,PendingIntent.getBroadcast(this,USB,new Intent(permissionAction).setPackage(getPackageName()),flags));
    }
    void beginUsb(UsbManager m,UsbDevice d){connect(()->new Radio.Cable(m,d),null);}
    void beginBluetooth(){
        if(busy||device!=null)return;
        final GattPort port=new GattPort(this);scanning=port;
        run("正在扫描附近的 InkCard…",()->{
            try{
                List<GattPort.Choice> list=port.scan();
                require(!list.isEmpty(),"没有发现卡片，请先在卡片上进入「设置 → 设备管理」");return list;
            }catch(Exception e){port.close();throw e;}
        },list->{
            if(!front||destroyed){port.close();return;}
            Done<Integer> choose=i->connect(()->{
                try{port.connect(list.get(i));return new BleWire(port);}
                catch(Exception e){port.close();throw e;}
            },null);
            if(list.size()==1){choose.accept(0);return;}
            String[] options=new String[list.size()];
            for(int i=0;i<options.length;i++)options[i]="InkCard "+(i+1)+"    "+list.get(i).strength+" dBm";
            choices("选择卡片，信号强度仅供参考",options,choose);
        });
    }
    static final String DIRECT=Channel.DIRECT;
    // A local-only hotspot may not become Android's default network. Choose
    // a socket on the already joined Wi-Fi with a matching on-link route.
    // Do not change the system network or bind the process to a network.
    @SuppressWarnings("deprecation")
    private Channel.Lan openLan(InetAddress destination)throws IOException{
        if(DIRECT.equals(destination.getHostAddress())){
            android.net.ConnectivityManager cm=getSystemService(android.net.ConnectivityManager.class);
            if(cm!=null){
                android.net.Network current=cm.getActiveNetwork();
                android.net.NetworkCapabilities active=current==null?null:cm.getNetworkCapabilities(current);
                if(active==null||!active.hasTransport(android.net.NetworkCapabilities.TRANSPORT_VPN)){
                    for(android.net.Network entry:cm.getAllNetworks()){
                        android.net.NetworkCapabilities cap=cm.getNetworkCapabilities(entry);
                        if(cap==null||!cap.hasTransport(android.net.NetworkCapabilities.TRANSPORT_WIFI))continue;
                        android.net.LinkProperties props=cm.getLinkProperties(entry);
                        if(props==null)continue;
                        for(android.net.RouteInfo r:props.getRoutes()){
                            if(!r.isDefaultRoute()&&r.matches(destination)&&r.getDestination().getPrefixLength()>=16)
                                return new Channel.Lan(destination,7259,entry.getSocketFactory().createSocket());
                        }
                    }
                }
            }
        }
        return new Channel.Lan(destination);
    }
    private void connect(Work<Channel.Wire> open,String host){
        final boolean fresh=enroll;
        final int slot=chosen;
        final String name=new String[]{"蓝牙","Wi-Fi","USB"}[method];
        final int id=++attempt;
        execute("正在连接 "+name,true,false,()->{
            InetAddress addr=host==null?null:Channel.local(host);
            KeyPair keys=identity.keys(fresh);
            Channel.Wire wire=open==null?null:open.run();
            Channel link=new Channel(keys,slot,wire,addr==null?null:()->openLan(addr));
            connection=link;
            try{
                require(!destroyed&&id==attempt,"连接已过期");
                if(fresh){
                    progressCaption("等待卡片显示授权码…");
                    int saved=link.pair(pin->progressCaption("请在卡片上核对\n\n"+pin.substring(0,3)+"  "+pin.substring(3)+"\n\n两端相同时按中键，长按可拒绝。"));
                    identity.remember(saved,null);
                }
                progressCaption("正在核对版本与传感器");
                Air a=new Card(link).air();
                identity.remember(link.slot,Channel.routerCandidate(host,a.ip,(a.flags&8192)!=0));
                return a;
            }catch(Exception e){link.close();if(connection==link)connection=null;throw e;}
        },a->{
            if(id!=attempt||connection==null)return;
            channel=name;chosen=connection.slot;lastHost=identity.host();device=new Card(connection);
            enroll=simulated=stale=false;history.clear();received.clear();job=null;catalog=null;
            sample(a,System.currentTimeMillis());select(HOME);
        });
    }
    void open(String mime,int max,OpenResult after){
        if(busy||importer!=null||export!=null)return;
        importer=after;maxBytes=max;
        try{
            startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType(mime),OPEN);
        }catch(ActivityNotFoundException e){importer=null;alert("无法打开文件","需要系统文件选择器。");}
    }
    void save(String name,String mime,byte[] bytes){
        if(busy||importer!=null||export!=null)return;
        export=bytes;
        try{
            startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                .setType(mime).putExtra(Intent.EXTRA_TITLE,name),SAVE);
        }catch(ActivityNotFoundException e){export=null;alert("无法保存文件","需要系统文件选择器。");}
    }
    private byte[] bytes(Uri uri,int max)throws Exception{
        try(InputStream in=getContentResolver().openInputStream(uri)){
            require(in!=null,"没有读取权限");
            ByteArrayOutputStream data=new ByteArrayOutputStream();byte[] buf=new byte[16384];
            for(int n;(n=in.read(buf))!=-1;){require(n>0&&n+data.size()<=max,"文件过大或读取异常");data.write(buf,0,n);}
            require(data.size()>0,"文件为空");return data.toByteArray();
        }
    }
    private String filename(Uri uri){
        try(android.database.Cursor c=getContentResolver().query(uri,new String[]{android.provider.OpenableColumns.DISPLAY_NAME},null,null,null)){
            if(c!=null&&c.moveToFirst()&&!c.isNull(0))return c.getString(0);
        }catch(RuntimeException ignored){}
        return "InkCard";
    }
    @Override protected void onActivityResult(int request,int result,Intent data){
        super.onActivityResult(request,result,data);
        if(request!=OPEN&&request!=SAVE)return;
        Source book=original;original=null;
        OpenResult handler=importer;byte[] out=export;export=null;importer=null;
        Uri uri=result==RESULT_OK&&data!=null?data.getData():null;
        if(uri==null||!"content".equals(uri.getScheme()))return;
        final int limit=maxBytes;
        if(request==OPEN&&book!=null){
            run("正在读取书名",()->filename(uri),name->book.ready(uri,name));
        }else if(request==SAVE&&out!=null){
            run("正在导出文件",()->{
                try(OutputStream stream=getContentResolver().openOutputStream(uri,"wt")){
                    require(stream!=null,"未获得保存权限");stream.write(out);stream.flush();
                }
                return true;
            },v->tell("文件已导出"));
        }else if(request==OPEN&&handler!=null){
            run("正在读取文件",()->new Object[]{bytes(uri,limit),filename(uri)},pair->{
                Runnable deliver=()->{
                    try{handler.ready((byte[])pair[0],(String)pair[1]);}
                    catch(Exception e){alert("无法使用该文件",reason(e));}
                };
                if(front)deliver.run();else main.postDelayed(deliver,180);
            });
        }
    }
}
