package dev.inkcard.link;

import android.Manifest;
import android.app.AlertDialog;
import android.content.pm.PackageManager;
import android.location.*;
import android.os.*;
import android.widget.EditText;
import android.widget.LinearLayout;
import java.io.IOException;
import java.math.BigDecimal;
import static dev.inkcard.link.Card.*;

/** A foreground, user-started measurement. No coordinates leave this object. */
final class HeightAssist implements LocationListener {
    static final int REQUEST=65;
    private final ManagerActivity app;
    private LocationManager gps;
    private AlertDialog dialog;
    private Altimeter.Run run;
    private Card device;
    private double known;
    private boolean permission,continuing,converting;
    private OnNmeaMessageListener nmea;
    private String gga;
    private Location last;
    private final Runnable timeout=()->fail("75 秒内没有得到稳定读数。可到开阔处重试，或填写已知海拔。");
    HeightAssist(ManagerActivity app){this.app=app;}

    void layout(LinearLayout panel){
        app.label(panel,"把手机和卡片静置在同一高度。户外可用手机定位，室内优先填写已知海拔。",8);
        EditText height=app.field(panel,"已知海拔 / m","",android.text.InputType.TYPE_CLASS_NUMBER|
            android.text.InputType.TYPE_NUMBER_FLAG_SIGNED|android.text.InputType.TYPE_NUMBER_FLAG_DECIMAL,7);
        app.both(panel,"按已知高度",()->{
            try{
                int dm=new BigDecimal(height.getText().toString().trim()).movePointRight(1).intValueExact();
                if(dm< -5000||dm>90000)throw new NumberFormatException();
                start(dm/10.0);
            }catch(NumberFormatException|ArithmeticException ex){
                height.setError("请输入 −500 至 9000 米，最多一位小数");height.requestFocus();
            }
        },"手机辅助校准",this::request);
        app.label(panel,"也可直接输入当地海平面气压，范围 800–1100 hPa。",14);
    }
    private boolean allowed(){
        return app.checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION)==PackageManager.PERMISSION_GRANTED;
    }
    private void request(){
        if(!app.requireHome())return;
        app.confirm("用手机海拔校准","仅在本次测量中使用精确定位，最长 75 秒。高度在本机换算，卡片只接收基准气压。请保持静止，勿在车内或电梯中校准。","开始测量",()->{
            if(allowed())start(Double.NaN);
            else{
                permission=true;
                app.requestPermissions(new String[]{Manifest.permission.ACCESS_COARSE_LOCATION,
                    Manifest.permission.ACCESS_FINE_LOCATION},REQUEST);
            }
        });
    }
    void grant(){
        if(!permission)return;
        permission=false;
        continuing=true;
        resume();
    }
    void resume(){
        if(!continuing||!app.front)return;
        continuing=false;
        if(app.destroyed||app.tab!=ManagerActivity.TOOLS)return;
        if(allowed())start(Double.NaN);
        else app.alert("需要精确定位","可以继续使用已知海拔或海平面气压校准。");
    }
    void pause(){
        // A permission request pauses us. No position updates run in the background.
        if(!permission)cancel();
    }
    private boolean active(){
        return run!=null&&app.front&&!app.destroyed&&!app.stale&&device!=null&&device==app.device
            &&app.tab==ManagerActivity.TOOLS&&!app.busy&&!app.simulated;
    }
    private void start(double value){
        if(app.simulated&&Double.isFinite(value)){
            preview(get(app.state.raw,36),value,"模拟气压",true);return;
        }
        if(!app.requireHome())return;
        if(!Altimeter.ready(app.state)){
            app.alert("气压暂不可用","请等待空气主页显示新气压再试。");return;
        }
        cancel();known=value;device=app.device;
        run=new Altimeter.Run(SystemClock.elapsedRealtime(),app.state);
        dialog=new AlertDialog.Builder(app).setTitle("保持静止").setMessage("等待卡片气压…")
            .setNegativeButton("取消",null).create();
        dialog.setOnDismissListener(d->{if(d==dialog)cancel();});
        dialog.show();
        app.main.postDelayed(timeout,75000);
        if(Double.isFinite(known))return;
        gps=app.getSystemService(LocationManager.class);
        try{
            if(!allowed()||gps==null||!gps.isProviderEnabled(LocationManager.GPS_PROVIDER)){
                fail("请开启精确定位与卫星定位，或改用已知海拔。");return;
            }
            if(Build.VERSION.SDK_INT<34){
                nmea=(msg,t)->{
                    if(active()&&msg!=null&&msg.length()<=256&&msg.startsWith("GGA,",3)){
                        gga=msg;legacyFix();
                    }
                };
                if(!gps.addNmeaListener(nmea,app.main)){
                    fail("手机没有提供 GGA 海拔报文，请用已知海拔。");return;
                }
            }
            gps.requestLocationUpdates(LocationManager.GPS_PROVIDER,1000,0,this,Looper.getMainLooper());
        }catch(SecurityException|IllegalArgumentException ex){fail("无法取得卫星定位权限或服务。");}
    }
    @Override public void onLocationChanged(Location fix){
        if(!active()||fix==null||fix.isFromMockProvider()||!fix.hasAccuracy()||
            !(fix.getAccuracy()>0&&fix.getAccuracy()<=25)||!fix.hasVerticalAccuracy()||
            !(fix.getVerticalAccuracyMeters()>0&&fix.getVerticalAccuracyMeters()<=Altimeter.MAX_ERROR))return;
        long observed=fix.getElapsedRealtimeNanos()/1000000L;
        if(observed<run.start||SystemClock.elapsedRealtime()-observed>3500)return;
        if(Build.VERSION.SDK_INT<34){
            last=new Location(fix);legacyFix();return;
        }
        if(converting)return;
        final Location local=new Location(fix);
        final Altimeter.Run current=run;
        converting=true;
        app.worker.execute(()->{
            double[] result=Modern.msl(app,local);
            app.main.post(()->{
                if(run!=current)return;
                converting=false;
                if(!active())return;
                if(result!=null)accept(observed,result[0],result[1],"系统海平面高度");
            });
        });
    }
    @android.annotation.TargetApi(34)
    private static final class Modern {
        static double[] msl(ManagerActivity app,Location loc){
            if(!loc.hasMslAltitude()||!loc.hasMslAltitudeAccuracy()){
                if(!loc.hasAltitude()||!Double.isFinite(loc.getAltitude()))return null;
                try{
                    new android.location.altitude.AltitudeConverter().addMslAltitudeToLocation(app,loc);
                }catch(IOException|IllegalArgumentException ex){return null;}
            }
            return loc.hasMslAltitude()&&loc.hasMslAltitudeAccuracy()?
                new double[]{loc.getMslAltitudeMeters(),loc.getMslAltitudeAccuracyMeters()}:null;
        }
    }
    private void legacyFix(){
        if(last==null||gga==null)return;
        double h=Altimeter.gga(gga,last.getTime());
        if(!Double.isFinite(h))return;
        long t=last.getElapsedRealtimeNanos()/1000000L;
        double accuracy=last.getVerticalAccuracyMeters();
        last=null;gga=null;
        accept(t,h,accuracy,"卫星 GGA 高度");
    }
    private void accept(long observed,double h,double error,String source){
        run.fix(SystemClock.elapsedRealtime(),observed,h,error,source);
        check();
    }
    @Override public void onProviderDisabled(String provider){
        if(active())fail("卫星定位已关闭。");
    }
    @Override public void onProviderEnabled(String provider){}
    @Override public void onStatusChanged(String provider,int status,Bundle extras){}

    void sample(){
        if(run==null)return;
        if(!active()||!run.sample(SystemClock.elapsedRealtime(),app.state)){
            fail("卡片读数失效或设备状态改变，请回到空气主页后重试。");return;
        }
        check();
    }
    private void check(){
        long now=SystemClock.elapsedRealtime();
        boolean manual=Double.isFinite(known);
        double pressure=run.stablePressure(now),h=manual?known:run.stableHeight(now);
        if(!Double.isFinite(pressure)||!Double.isFinite(h)){
            dialog.setMessage("卡片气压   "+run.pressure.count()+" / 3"+
                (manual?"":"\n卫星海拔   "+run.height.count()+" / 5")+
                "\n\n"+(manual?"等待连续稳定的气压。":"请站在开阔处，等气压和海拔都稳定。")+
                "\n剩余 "+Math.max(0,75-(now-run.start)/1000)+" 秒");
            return;
        }
        String src=manual?"已知海拔":run.source()+fmt(" · 垂直精度估值 %.1f m",run.error);
        cancel();preview(pressure,h,src,false);
    }
    private void preview(double pressure,double h,String source,boolean demo){
        final int base=Altimeter.forCard(pressure,h);
        if(base==0){app.alert("无法计算基准","换算的基准气压超出 800–1100 hPa，请核对高度和测量位置。");return;}
        String summary=source+fmt("\n校准高度    %.1f m\n卡片气压    %.2f hPa\n新基准       %.2f hPa",h,pressure/100,base/100.0);
        double standard=Altimeter.altitude(101325,pressure);
        String compare=fmt("\n标准气压估算    %.1f m",standard);
        summary+=compare;
        if(demo){app.alert("海拔试算",summary+"\n\n仅演示计算，不写入设备。");return;}
        final Card original=app.device;
        final long boot=Card.unsigned(get(app.state.raw,60));
        final long until=SystemClock.elapsedRealtime()+30000;
        dialog=new AlertDialog.Builder(app).setTitle("核对海拔基准").setMessage(summary+
            "\n\n将替换当前基准。发送后请在 45 秒内短按卡片中键确认。")
            .setNegativeButton("取消",null).setPositiveButton("发送申请",(d,i)->{
                if(!app.front||app.tab!=ManagerActivity.TOOLS||original!=app.device||!app.requireHome())return;
                app.run("核对气压并发送申请",()->{
                    Air air=original.air();
                    if(!Altimeter.ready(air)||Card.unsigned(get(air.raw,60))<boot||SystemClock.elapsedRealtime()>until||
                       Math.abs(get(air.raw,36)-pressure)>Altimeter.RANGE)
                        throw new IOException("气压已变化或校准结果过期，请重新测量。");
                    original.setting(3,base);
                    return true;
                },ok->app.settingSent());
            }).create();
        dialog.setOnDismissListener(d->{if(d==dialog)dialog=null;});
        dialog.show();
    }
    private void fail(String reason){
        cancel();app.alert("海拔校准未完成",reason);
    }
    void cancel(){
        permission=continuing=false;
        run=null;last=null;gga=null;device=null;converting=false;
        app.main.removeCallbacks(timeout);
        if(gps!=null){
            try{gps.removeUpdates(this);}catch(SecurityException ignored){}
            if(nmea!=null)try{gps.removeNmeaListener(nmea);}catch(SecurityException ignored){}
            gps=null;nmea=null;
        }
        AlertDialog old=dialog;dialog=null;
        if(old!=null)old.dismiss();
    }
}
