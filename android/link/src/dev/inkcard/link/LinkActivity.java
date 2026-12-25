package dev.inkcard.link;

import android.Manifest;
import android.content.*;
import android.content.pm.PackageManager;
import android.graphics.*;
import android.os.*;
import android.text.*;
import android.view.*;
import android.view.inputmethod.*;
import android.widget.*;
import java.io.IOException;
import java.nio.charset.CharacterCodingException;
import java.util.*;
import java.util.concurrent.*;

/** NFC deep links have just one effect: open the same foreground landing page.
 * Each scan, paired session and provisioning request requires explicit input. */
public final class LinkActivity extends Paper {
    private static final int ACCESS=206, HOME=0,SCAN=1,CHOOSE=2,PAIR=3,DASH=4,WIFI=5;
    private int state=HOME,which;
    private final Handler main=new Handler(Looper.getMainLooper());
    private final ExecutorService worker=Executors.newSingleThreadExecutor();
    private boolean asking,granted,simulated,sent,arrived;
    private String note="";
    private TextView accept,pairState;
    private EditText name,pass;
    private long sentAt;
    private LinkPanel panel;
    private Reading sample;
    private Conn current;
    private static long now(){return SystemClock.elapsedRealtime();}
    private final class Conn {
        final GattPort port=new GattPort(LinkActivity.this);
        volatile Session session;
        volatile boolean dead;
        boolean matching;
        void close(){
            dead=true;port.close();
            Session s=session;if(s!=null)s.close();
        }
        boolean valid(){return front&&current==this&&!dead;}
    }
    private interface Work{void go()throws Exception;}
    private void task(Conn c,Work job){
        worker.execute(()->{
            try{if(!c.dead)job.go();}
            catch(Exception error){
                String summary=error instanceof SecurityException?"请先在系统设置允许蓝牙扫描和连接。":
                    error instanceof IOException&&error.getMessage()!=null?error.getMessage():
                    "无法核对卡片数据。请检查固件版本与卡片状态，重新配对。";
                post(c,()->leave(sent?"传输已中断。请先在卡片上查看联网状态。":summary));
            }
        });
    }
    private void post(Conn c,Runnable action){main.post(()->{if(c.valid())action.run();});}
    private void delayed(Conn c,int ms,Runnable action){main.postDelayed(()->{if(c.valid())action.run();},ms);}
    private static boolean entry(Intent i){
        return i!=null&&(Intent.ACTION_VIEW.equals(i.getAction())||
            android.nfc.NfcAdapter.ACTION_NDEF_DISCOVERED.equals(i.getAction()))&&"inkcard://connect".equals(i.getDataString());
    }
    @Override protected void onCreate(Bundle b){
        super.onCreate(b);arrived=entry(getIntent());
        setIntent(new Intent());
        if(Build.VERSION.SDK_INT>=33)registerBack();
    }
    @Override protected void onNewIntent(Intent i){
        super.onNewIntent(i);
        if(state==HOME&&entry(i)){arrived=true;if(front)home();}
    }
    @android.annotation.TargetApi(33)
    private void registerBack(){
        getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
            android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT,this::back);
    }
    @Override public void onBackPressed(){back();}
    private void back(){
        if(state==HOME){finish();return;}
        if(state==WIFI){clearForm();dashboard();return;}
        leave("");
    }
    @Override protected void onResume(){
        super.onResume();front=true;
        if(state==HOME)home();
        useGrant();
    }
    @Override protected void onPause(){
        front=false;
        if(current!=null||simulated)clearSession("已离开前台，本次连接已结束。");
        super.onPause();
    }
    @Override protected void onDestroy(){
        clearSession("");worker.shutdown();super.onDestroy();
    }
    private void clearForm(){
        if(pass!=null){
            InputMethodManager ime=getSystemService(InputMethodManager.class);
            if(ime!=null)ime.hideSoftInputFromWindow(pass.getWindowToken(),0);
            pass.getText().clear();name.getText().clear();name=pass=null;
        }
    }
    private void clearSession(String message){
        main.removeCallbacksAndMessages(null);
        Conn old=current;current=null;
        if(old!=null)old.close();
        clearForm();page.removeAllViews();
        panel=null;accept=pairState=null;sample=null;sentAt=0;which=0;
        state=HOME;simulated=sent=arrived=false;note=message;
    }
    private void leave(String msg){clearSession(msg);if(front)home();}
    private void home(){
        state=HOME;heading("本机工具");
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_SECURE);
        hero("LINK   /   4.1","蓝牙配网","选择卡片和路由器");
        if(arrived)put("已从碰一碰入口打开，请确认卡片后手动扫描。",14,FG,16);
        if(!note.isEmpty())put(note,14,note.startsWith("已")?DIM:RUST,16);
        section("01","蓝牙连接","在卡片上选择「设置 → 连接设备 → Wi-Fi 配网」。保持两台设备靠近。");
        button("扫描附近的卡片",true,this::request);
        button("查看离线演示",false,()->{simulated=true;pair("031 607");});
        section("02","NFC 标签","读取公开内容，核对后写卡，或为 TF 卡准备 NFC.TXT。");
        button("打开 NFC 工具",false,()->{
            arrived=false;
            startActivity(new Intent(this,dev.inkcard.tap.TapActivity.class));
        });
        rule(page,23,LINE);
        put("山岚 4.0    /    通过蓝牙直连卡片",13,DIM,13);
    }
    private String[] needed(){
        return Build.VERSION.SDK_INT>=31?new String[]{Manifest.permission.BLUETOOTH_SCAN,Manifest.permission.BLUETOOTH_CONNECT}:
            new String[]{Manifest.permission.ACCESS_FINE_LOCATION};
    }
    private boolean allowed(){
        for(String s:needed())if(checkSelfPermission(s)!=PackageManager.PERMISSION_GRANTED)return false;
        return true;
    }
    private void request(){
        if(asking||current!=null||state!=HOME)return;
        if(allowed()){startScan();return;}
        asking=true;requestPermissions(needed(),ACCESS);
    }
    @Override public void onRequestPermissionsResult(int code,String[] permissions,int[] grants){
        super.onRequestPermissionsResult(code,permissions,grants);
        if(code!=ACCESS||!asking)return;
        asking=false;
        granted=grants.length>0&&allowed();
        if(!granted){
            note=Build.VERSION.SDK_INT>=31?"未授权附近设备。仍可查看演示或使用 NFC。":
                "此系统扫描蓝牙需要位置权限。应用不读取位置。";
            if(front)home();
        }
        useGrant();
    }
    private void useGrant(){
        if(front&&granted&&state==HOME){granted=false;startScan();}
    }
    private void startScan(){
        if(current!=null||!front||!allowed())return;
        state=SCAN;arrived=false;note="";
        Conn c=new Conn();current=c;
        heading("扫描中");hero("BLE   /   01","寻找卡片","只查找广播山岚服务的设备");
        put("扫描约需 4 秒。请在卡片上保持「Wi-Fi 配网」页面开启。",15,DIM,20);
        button("取消扫描",false,()->leave(""));
        task(c,()->{
            List<GattPort.Choice> found=c.port.scan();post(c,()->choose(c,found));
        });
    }
    private void choose(Conn c,List<GattPort.Choice> list){
        if(list.isEmpty()){
            leave(Build.VERSION.SDK_INT<31?"未找到卡片，请检查卡片配对状态和系统位置服务。":"未找到卡片，请在卡片上重新打开「Wi-Fi 配网」。");
            return;
        }
        state=CHOOSE;heading("等待选择");put("附近的卡片",28,FG,24);
        put("信号强度仅供参考，请以两边显示的号码为准。",14,DIM,10);
        int i=0;
        for(GattPort.Choice d:list){
            if(i==10)break;
            String label=String.format(Locale.ROOT,"InkCard   %02d      /      %d dBm",++i,d.strength);
            button(label,false,()->connect(c,d));
        }
        button("返回",true,()->leave(""));
        delayed(c,60000,()->{if(state==CHOOSE)leave("扫描结果已过期，请重新扫描。");});
    }
    private void connect(Conn c,GattPort.Choice device){
        if(!c.valid()||state!=CHOOSE)return;
        state=PAIR;heading("正在连接");
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        put("正在核对设备",27,FG,20);put("等待两边同时显示六位号码。此时请勿按卡片中键。",15,DIM,13);
        button("断开连接",false,()->leave("已断开连接。"));
        task(c,()->{
            c.port.connect(device);
            Session s=new Session(c.port);c.session=s;
            if(c.dead){s.close();return;}
            String digits=s.begin();
            post(c,()->{pair(digits.substring(0,3)+" "+digits.substring(3));poll(c);});
        });
    }
    private void pair(String code){
        state=PAIR;heading(simulated?"离线演示":"正在配对");put("核对号码",28,FG,22);
        put(simulated?"以下号码用于演示，没有连接实物。":"请逐位核对手机和卡片。两个号码完全相同才可继续。",15,DIM,12);
        TextView key=put(code,43,WHITE,21);key.setGravity(Gravity.CENTER);
        key.setLetterSpacing(.065f);key.setBackgroundColor(FG);key.setPadding(dp(8),dp(22),dp(8),dp(22));
        key.setMaxLines(1);key.setMinHeight(dp(104));
        key.setAutoSizeTextTypeUniformWithConfiguration(19,43,1,android.util.TypedValue.COMPLEX_UNIT_SP);
        pairState=put(simulated?"请点下方按钮模拟卡片按键。":"请在卡片上短按中键确认。",15,FG,18);
        if(simulated){
            TextView mock=button("模拟卡片确认",false,this::matched);
            mock.setBackgroundColor(SIGNAL);
        }
        accept=button("号码一致，继续",true,()->{
            if(simulated){dashboard();return;}
            Conn c=current;
            if(c==null||!c.valid()||c.matching)return;
            enable(accept,false);c.matching=true;
            task(c,()->{c.session.confirm();post(c,()->{dashboard();poll(c);});});
        });
        enable(accept,false);
        button("不一致，取消",false,()->leave("已取消配对。"));
        put(simulated?"演示不会扫描蓝牙或发送网络配置。":"本次授权最长 5 分钟。退出设备配网页或切到后台后断开。",13,DIM,18);
    }
    private void matched(){
        if(pairState!=null)pairState.setText(simulated?"模拟确认完成，请核对号码。":"卡片已确认。请再次核对号码。");
        if(accept!=null)enable(accept,true);
    }
    private void poll(Conn c){
        if(!c.valid())return;
        if(state==PAIR){
            if(c.matching)return;
            task(c,()->{
                boolean ok=c.session.boardReady();
                post(c,()->{
                    if(c.matching||state!=PAIR)return;
                    if(ok)matched();
                    delayed(c,650,()->{if(state==PAIR&&!c.matching)poll(c);});
                });
            });
        }else if(state==DASH||state==WIFI){
            task(c,()->{
                Reading r=c.session.sample();
                post(c,()->{
                    sample=r;
                    if(r.ack&&state==WIFI){clearForm();dashboard();}
                    update();
                    delayed(c,1100,()->poll(c));
                });
            });
        }
    }
    private void update(){
        if(state!=DASH||panel==null)return;
        long t=now();
        if(simulated)sample=LinkPanel.fixture(which,t);
        String msg=!sent?"":sentAt==0?"正在加密发送…":t-sentAt<8000?"已发送，正在等待卡片回执。":
            "尚未收到回执，请查看卡片的联网状态。";
        panel.update(sample,t,sent,msg);
    }
    private final Runnable tick=new Runnable(){
        @Override public void run(){
            if(front&&state==DASH&&!simulated&&current!=null){
                update();main.postDelayed(this,250);
            }
        }
    };
    private void dashboard(){
        state=DASH;
        panel=new LinkPanel(this,simulated,()->{
            if(simulated){which=(which+1)%4;update();scroll.scrollTo(0,0);return;}
            if(sample!=null&&!sent&&!sample.ack)form();
        },()->leave(simulated?"":"已断开连接。"));
        update();
        main.removeCallbacks(tick);
        if(!simulated)main.postDelayed(tick,250);
    }
    private EditText field(String title,boolean secret){
        TextView label=put(title,14,DIM,19);
        EditText x=new EditText(this);quiet(x);
        x.setId(View.generateViewId());label.setLabelFor(x.getId());
        x.setTextColor(FG);x.setTextSize(17);x.setTypeface(face);
        x.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
        x.setSingleLine(true);x.setMinHeight(dp(52));
        x.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS|
            (secret?InputType.TYPE_TEXT_VARIATION_PASSWORD:InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD));
        x.setImeOptions(EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING|EditorInfo.IME_FLAG_NO_EXTRACT_UI|
            (secret?EditorInfo.IME_ACTION_DONE:EditorInfo.IME_ACTION_NEXT));
        x.setFilters(new InputFilter[]{new InputFilter.LengthFilter(128)});
        x.setPadding(dp(13),dp(10),dp(13),dp(10));x.setBackground(solid(WHITE,LINE));
        page.addView(x,fill(6));return x;
    }
    private void form(){
        if(current==null||!current.valid()||simulated)return;
        main.removeCallbacks(tick);panel=null;
        state=WIFI;heading("已核对号码");put("为卡片配网",27,FG,22);
        put("请输入卡片可用的 2.4 GHz Wi-Fi。每次配对只可发送一次。",14,DIM,10);
        name=field("网络名称   /   1–32 字节",false);
        pass=field("密码   /   8–63 字节",true);
        TextView problem=put("",14,RUST,9);problem.setVisibility(View.GONE);
        button("加密发送到卡片",true,()->{
            Conn c=current;
            if(c==null||!c.valid()||state!=WIFI||sent||sample==null||sample.ack)return;
            final byte[] clear;
            try{clear=Pairing.credentials(name.getText(),pass.getText());}
            catch(IllegalArgumentException|CharacterCodingException e){
                problem.setText("请按 UTF-8 字节长度核对名称和密码。");problem.setVisibility(View.VISIBLE);return;
            }
            sent=true;clearForm();dashboard();
            worker.execute(()->{
                try{
                    if(c.dead)return;
                    c.session.submit(clear);
                    post(c,()->{sentAt=now();update();});
                }catch(Exception e){post(c,()->leave("传输已中断，请先在卡片查看联网状态。"));}
                finally{Arrays.fill(clear,(byte)0);}
            });
        });
        button("取消，返回环境",false,this::back);
        put("本应用不保存网络信息。已被卡片接收的联网尝试在断开蓝牙后仍会继续。",13,DIM,18);
    }
}
