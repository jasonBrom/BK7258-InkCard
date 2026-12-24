#include <assert.h>
#include <stdio.h>
#include "trend_plot.h"

int main(void)
{
    const uint32_t step=300000u;
    for(unsigned count=1;count<=288;count++){
        trend_extent_t t={0};
        const uint32_t start=UINT32_MAX-12141u,now=start+step*(count-1)+2113;
        for(unsigned j=0;j<count;j++)
            trend_include(&t,now-(start+step*j),(int32_t)j-10);
        assert(t.oldest==step*(count-1)+2113 && t.latest==2113 && t.count==count);
        int last=-1;
        for(unsigned j=0;j<count;j++){
            int x=trend_x(&t,now-(start+step*j),40,440);
            assert(x>last && x>=40 && x<=440);
            if(count==1)assert(x==240);
            else{
                if(!j)assert(x==40);
                if(j==count-1)assert(x==440);
                if(j)assert(x-last>=400/(int)(count-1));
            }
            last=x;
        }
    }
    assert(!trend_join(1234,1234,step) && !trend_join(1234,1235,step));
    assert(trend_join(449999,0,step) && !trend_join(450000,0,step));
    trend_extent_t t={0};
    trend_include(&t,1200000,-1);trend_include(&t,900000,-1);
    assert(trend_y(&t,-1,50,365,136)==365);
    trend_include(&t,0,1);
    assert(trend_x(&t,900000,40,440)==140);
    assert(trend_y(&t,-1,50,365,136)==370 && trend_y(&t,1,50,365,136)==360);
    assert(t.low==-1 && t.high==1);
    trend_include(&t,0,INT32_MAX);trend_include(&t,0,INT32_MIN);
    assert(trend_y(&t,INT32_MIN,1,365,136)==501 && trend_y(&t,INT32_MAX,1,365,136)==229);
    puts("PASS trend: 1..288, gaps, bounds, true extrema, wrapping ticks");
}
