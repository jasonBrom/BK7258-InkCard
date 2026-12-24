package dev.inkcard.link;
import java.util.*;
import static dev.inkcard.link.Card.*;

public final class TrendTest {
    static Air temp(int centi)throws Exception{
        byte[] p=new byte[192];
        put(p,4,0x40012);put(p,16,centi==0?0:1);put(p,28,centi);
        return new Air(p);
    }
    public static void main(String[] args)throws Exception{
        Air gap=temp(0),low=temp(2100),high=temp(2250);
        assert new Trend(Arrays.asList(gap),Arrays.asList(100L),1).points.isEmpty();
        Trend t=new Trend(Arrays.asList(gap,low,gap),Arrays.asList(0L,100000L,103000L),1);
        assert t.points.size()==1&&t.x(t.points.get(0))==.5f&&t.dot(0);
        assert Math.abs(t.y(t.points.get(0))-.5f)<.01f;
        t=new Trend(Arrays.asList(low,gap,low,high,gap,high,low,gap),
          Arrays.asList(0L,23000L,280000L,283000L,286000L,289000L,310000L,313000L),1);
        assert t.points.size()==4&&t.start==280000&&t.end==310000;
        assert t.x(t.points.get(0))==0&&t.x(t.points.get(1))==.1f&&t.x(t.points.get(3))==1;
        assert !t.points.get(0).join&&t.points.get(1).join&&!t.points.get(2).join&&!t.points.get(3).join;
        assert t.y(t.points.get(0))>t.y(t.points.get(1));
        t=new Trend(Arrays.asList(high,low),Arrays.asList(5L,5L),1);
        assert !t.points.get(1).join&&t.x(t.points.get(1))==.5f;
        List<Air> all=new ArrayList<>();
        List<Long> dates=new ArrayList<>();
        for(int j=0;j<100;j++){all.add(j==55||j==57?gap:low);dates.add(3000L*j);}
        t=new Trend(all,dates,1);
        assert t.dot(55)&&!t.dot(54)&&t.dot(t.points.size()-1);
        System.out.println("PASS chart: adaptive 5 min, outages, singletons, metric precision");
    }
}
