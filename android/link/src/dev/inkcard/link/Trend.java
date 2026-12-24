package dev.inkcard.link;

import java.util.ArrayList;
import java.util.List;

/** Coordinates use the first and last valid points inside the last five
 * minutes. Missing observations separate runs, including isolated points. */
final class Trend {
    static final class Point {
        final long at;
        final float value;
        final boolean join;
        Point(long at,float value,boolean join){this.at=at;this.value=value;this.join=join;}
    }
    final ArrayList<Point> points=new ArrayList<>();
    final int digits;
    long start=Long.MAX_VALUE,end=Long.MIN_VALUE;
    float bottom,top;

    Trend(List<Card.Air> readings,List<Long> stamps,int metric){
        digits=(metric>=1&&metric<=4||metric==7)?1:0;
        int n=readings.size(),from=n;
        if(n==0)return;
        long cutoff=stamps.get(n-1)-300000,previous=0;
        while(from>0&&stamps.get(from-1)>=cutoff)from--;
        float low=Float.POSITIVE_INFINITY,high=-low;
        boolean active=false;
        for(int i=from;i<n;i++){
            String raw=readings.get(i).metric(metric);
            if("—".equals(raw)){active=false;continue;}
            float value=Float.parseFloat(raw);
            long at=stamps.get(i);
            points.add(new Point(at,value,active&&at>previous&&at-previous<=14000));
            start=Math.min(start,at);end=Math.max(end,at);
            low=Math.min(low,value);high=Math.max(high,value);
            previous=at;active=true;
        }
        if(points.isEmpty())return;
        float center=(high+low)/2,span=Math.max((high-low)*.65f,digits==1?.2f:2);
        float factor=digits==1?10:1;
        top=(float)Math.ceil((center+span)*factor)/factor;
        bottom=(float)Math.floor((center-span)*factor)/factor;
    }
    float x(Point p){return start==end?.5f:(float)(p.at-start)/(end-start);}
    float y(Point p){return (top-p.value)/(top-bottom);}
    boolean dot(int i){
        return points.size()<=12||i==points.size()-1||(!points.get(i).join&&!points.get(i+1).join);
    }
}
