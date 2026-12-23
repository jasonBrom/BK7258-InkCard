package dev.inkcard.link;

import java.util.Arrays;
import java.util.Locale;

/** Pressures are always Pa here. A known height is orthometric (MSL) metres. */
final class Altimeter {
    private Altimeter(){}
    static final double MAX_ERROR=10.0;
    static final int RANGE=8;

    static double altitude(double p0,double p){
        if(!(p0>=80000&&p0<=110000&&p>=30000&&p<=110000))return Double.NaN;
        return 44330.0*(1-Math.pow(p/p0,1.0/5.255));
    }
    static double reference(double p,double metres){
        if(!(p>=30000&&p<=110000&&metres>=-500&&metres<=9000))return Double.NaN;
        return p/Math.pow(1-metres/44330.0,5.255);
    }
    // Invert the card's exact standard-atmosphere curve, so existing 4.x
    // firmware agrees with the entered height even at high elevations.
    static int forCard(double p,double metres){
        if(!Double.isFinite(reference(p,metres)))return 0;
        double value=p/Math.pow(1-metres/44330.77,1/.1902632);
        return value>=80000&&value<=110000?(int)Math.round(value):0;
    }
    static boolean ready(Card.Air s){
        return s!=null&&s.page==0&&s.view==0&&(s.flags&193)==1&&s.raw[79]!=1
            &&Card.unsigned(Card.get(s.raw,12))<=8000&&Card.get(s.raw,36)>=30000
            &&Card.get(s.raw,36)<=110000;
    }
    // One short time window per observation type. Don't count duplicate
    // polls, old fixes or a single spike as a new reference.
    static final class Window {
        private final long[] stamp;
        private final double[] v;
        private final long minSpan,maxSpan;
        private final double limit;
        private int size;
        Window(int count,long minSpan,long maxSpan,double limit){
            stamp=new long[count];v=new double[count];
            this.minSpan=minSpan;this.maxSpan=maxSpan;this.limit=limit;
        }
        void add(long t,double x){
            if(!Double.isFinite(x)||t<0||(size>0&&t<=stamp[size-1]))return;
            if(size==v.length){
                System.arraycopy(stamp,1,stamp,0,--size);
                System.arraycopy(v,1,v,0,size);
            }
            stamp[size]=t;v[size++]=x;
        }
        double median(long now){
            if(size!=v.length||now<stamp[size-1]||now-stamp[0]>maxSpan||
                stamp[size-1]-stamp[0]<minSpan)return Double.NaN;
            double[] copy=v.clone();Arrays.sort(copy);
            return copy[size-1]-copy[0]<=limit?copy[size/2]:Double.NaN;
        }
        int count(){return size;}
        long last(){return size==0?-1:stamp[size-1];}
    }
    static final class Run {
        final Window pressure=new Window(3,4300,20000,RANGE);
        final Window height=new Window(5,3000,16000,6);
        final long start;
        private long seq,boot;
        private String source;
        double error;
        Run(long now,Card.Air initial){
            start=now;seq=Card.unsigned(initial.seq);boot=Card.unsigned(Card.get(initial.raw,60));
        }
        boolean sample(long now,Card.Air s){
            if(!ready(s)||now<start||now-start>75000)return false;
            long next=Card.unsigned(s.seq),up=Card.unsigned(Card.get(s.raw,60));
            if(next<seq||up<boot)return false;
            if(next!=seq){
                long time=now-Card.unsigned(Card.get(s.raw,12));
                if(time>=start)pressure.add(time,Card.get(s.raw,36));
                seq=next;
            }
            boot=up;return true;
        }
        void fix(long now,long observed,double metres,double uncertainty,String kind){
            if(observed<start||now<observed||now-observed>3500||now-start>75000||
                !(metres>=-500&&metres<=9000&&uncertainty>0&&uncertainty<=MAX_ERROR))return;
            if(source!=null&&!source.equals(kind))return;
            source=kind;
            if(observed-height.last()<850&&height.count()>0)return;
            height.add(observed,metres);error=Math.max(error,uncertainty);
        }
        double stablePressure(long now){
            return now-pressure.last()<=8000?pressure.median(now):Double.NaN;
        }
        double stableHeight(long now){
            return now-height.last()<=3500?height.median(now):Double.NaN;
        }
        String source(){return source;}
    }
    // Pre-Android 14: standard GGA field 9 is MSL height. Accept only
    // checksum-verified fixes with matching UTC and explicit metre units.
    static double gga(String line,long utc){
        if(line==null||line.length()>256||utc<=0)return Double.NaN;
        String s=line.trim();int end=s.indexOf('*');
        if(end<7||end!=s.length()-3||s.charAt(0)!='$'||!s.startsWith("GGA,",3))return Double.NaN;
        int check=0;
        for(int i=1;i<end;i++)check^=s.charAt(i);
        if(!String.format(Locale.ROOT,"%02X",check).equalsIgnoreCase(s.substring(end+1)))return Double.NaN;
        String[] f=s.substring(1,end).split(",",-1);
        if(f.length<13||!f[0].matches("G[PNALBQ]GGA")||!f[1].matches("[0-9]{6}(\\.[0-9]+)?")
            ||!f[6].matches("[1245]")||!"M".equals(f[10])||!"M".equals(f[12])
            ||!f[9].matches("-?[0-9]+(\\.[0-9]+)?")||!f[11].matches("-?[0-9]+(\\.[0-9]+)?"))return Double.NaN;
        try{
            int hr=Integer.parseInt(f[1].substring(0,2)),min=Integer.parseInt(f[1].substring(2,4));
            double sec=Double.parseDouble(f[1].substring(4));
            if(hr>23||min>59||sec>=60)return Double.NaN;
            long ms=(hr*60L+min)*60000L+Math.round(sec*1000),gap=Math.abs(utc%86400000L-ms);
            if(Math.min(gap,86400000L-gap)>1500)return Double.NaN;
            double h=Double.parseDouble(f[9]);
            return h>=-500&&h<=9000?h:Double.NaN;
        }catch(NumberFormatException ex){return Double.NaN;}
    }
}
