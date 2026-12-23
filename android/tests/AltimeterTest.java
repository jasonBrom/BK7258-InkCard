package dev.inkcard.link;

import java.util.Locale;
import static dev.inkcard.link.Card.*;

public final class AltimeterTest {
    static Air air(int n,int age,int p)throws Exception{
        byte[] b=new byte[192];
        put(b,4,0x04000d);put(b,8,n);put(b,12,age);
        put(b,16,1);put(b,36,p);put(b,60,5000+n*3000);
        return new Air(b);
    }
    static String nmea(String s){
        int sum=0;
        for(int i=0;i<s.length();i++)sum^=s.charAt(i);
        return "$"+s+String.format(Locale.ROOT,"*%02X",sum);
    }
    public static void main(String[] args)throws Exception{
        int checks=0;
        double max=0;
        for(int p0=95000;p0<=105000;p0+=250){
            for(int p=32000;p<=107000;p+=211){
                double h=Altimeter.altitude(p0,p);
                if(h< -500||h>9000)continue;
                assert Math.abs(Altimeter.reference(p,h)-p0)<1e-6;
                int card=Altimeter.forCard(p,h);
                assert card>=80000&&card<=110000;
                double diff=Math.abs(44330.77*(1-Math.pow(p/(double)card,.1902632))-h);
                max=Math.max(max,diff);
                assert diff<.05;
                checks++;
            }
        }
        assert Altimeter.forCard(101325,0)==101325;
        assert Altimeter.forCard(1013.25,0)==0;
        assert Altimeter.forCard(101325,2000)==0;
        assert Altimeter.forCard(98012,Double.NaN)==0;
        assert !Altimeter.ready(air(1,8001,98000));
        Air sample=air(1,0,98000);sample.raw[79]=1;
        assert !Altimeter.ready(sample);
        Altimeter.Run r=new Altimeter.Run(1000,air(1,100,98000));
        assert r.sample(4100,air(2,100,98001));
        assert r.sample(5000,air(2,1000,98001));
        assert r.sample(7100,air(3,100,98004));
        assert Double.isNaN(r.stablePressure(7100));
        assert r.sample(10100,air(4,100,98003));
        assert r.stablePressure(10200)==98003;
        assert r.sample(13100,air(5,100,98020));
        assert Double.isNaN(r.stablePressure(13200));
        assert !r.sample(16100,air(1,100,98001));
        assert !r.sample(78000,air(7,100,98001));
        r.fix(1000,1000,44,11,"gps");r.fix(5100,1000,30,2,"gps");
        assert r.height.count()==0;
        for(int i=0;i<5;i++)r.fix(8100+i*1000,8000+i*1000,30+i,3,"gps");
        assert r.stableHeight(12100)==32&&Double.isNaN(r.stableHeight(17000));
        r.fix(13100,13000,56,3,"gps");assert Double.isNaN(r.stableHeight(13100));
        String body="GNGGA,000000.1,3000.000,N,10000.000,E,1,08,0.9,38.5,M,-19.0,M,,";
        assert Altimeter.gga(nmea(body),86399999L)==38.5;
        assert Double.isNaN(Altimeter.gga(nmea(body),86404000L));
        assert Double.isNaN(Altimeter.gga(nmea(body).replace("38.5","38.6"),86400000L));
        assert Double.isNaN(Altimeter.gga(nmea(body.replace(",1,08",",0,08")),86400000L));
        assert Double.isNaN(Altimeter.gga(nmea(body.replace(",M,",",F,")),86400000L));
        System.out.printf(Locale.ROOT,"PASS altitude %d reference pairs, max curve rounding %.4f m, GPS/GGA and sample gates%n",checks,max);
    }
}
