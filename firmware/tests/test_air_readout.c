/* IAQ table endpoints, source and expiry of the pressure estimate. */
#include "air_readout.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
int main(void)
{
    const char *labels[]={"优","良","中","较差","差","很差","极差"};
    assert(!strcmp(air_label(501),"--") && !strcmp(air_range(501),"--"));
    for(unsigned t=0;t<=5000;t++){
        unsigned i=(t+5u)/10u,lo=600,hi=0;
        unsigned band=(i>50)+(i>100)+(i>150)+(i>200)+(i>250)+(i>350);
        assert(!strcmp(labels[band],air_label(i)));
        assert(sscanf(air_range(i),"%u–%u",&lo,&hi)==2 && lo<=i && i<=hi);
    }
    puts("PASS 5001 IAQ display inputs, seven short labels and exact range membership");
    unsigned count[7]={0};
    for(unsigned i=0;i<=500;i++){
        unsigned expected=(i>50)+(i>100)+(i>150)+(i>200)+(i>250)+(i>350);
        assert(air_grade(i)==expected);++count[air_grade(i)];
    }
    assert(count[0]==51 && count[4]==50 && count[5]==100 && count[6]==150);
    assert(air_grade_gap(true,2104,1774)==-1);
    assert(air_grade_gap(true,2063,1786)==-1);
    assert(air_grade_gap(true,2025,1842)==-1);
    assert(air_grade_gap(true,1999,2005)==1);
    assert(air_grade_gap(true,2004,2000)==0);
    assert(air_grade_gap(true,2307,2345)==0);
    assert(!air_grade_gap(true,5010,100) && !air_grade_gap(false,90,4999));
    reading_t e={.valid=true,.gas=GAS_VALID,.temp_centi=2380,.rh_centi=5123,.pressure_pa=101325};
    elevation_t z={0};
    assert(air_height(&z,e,true,0).ready && !air_height(&z,e,true,0).metres);
    int d=12000;
    for(e.pressure_pa=30000;e.pressure_pa<=110000;e.pressure_pa++){
        air_height_t a=air_height(&z,e,true,0);
        assert(a.ready && a.kind==HEIGHT_STANDARD && a.metres<=d);
        double m=44330.77*(1.0-pow(e.pressure_pa/101325.0,.1902632));
        assert(fabs(a.metres-m)<.56);
        assert(fabs(a.decimetres/10.0-m)<.061);
        d=a.metres;
    }
    assert(!air_height(&z,e,true,0).ready);
    e.pressure_pa=29999;assert(!air_height(&z,e,true,0).ready);
    e.pressure_pa=101745;assert(air_height(&z,e,true,0).metres==-35);
    e.valid=false;assert(!air_height(&z,e,true,0).ready);e.valid=true;
    uint32_t n=UINT32_MAX-1234u;
    height_reset(&z);assert(height_reference(&z,HEIGHT_QNH,102345,n));
    air_height_t a=air_height(&z,e,true,n+10799999u);
    assert(a.ready && !a.expired && a.kind==HEIGHT_QNH && a.metres>0);
    a=air_height(&z,e,false,n+10800000u);
    assert(a.expired && a.kind==HEIGHT_QNH && a.metres>0);
    z.reference_old=true;a=air_height(&z,e,true,n+1u);
    assert(a.expired && a.kind==HEIGHT_QNH);
    z.reference_old=false;z.reference_type=HEIGHT_LOCAL;z.local_pa=101745;
    for(int32_t h=-5000;h<=90000;h++){
        z.local_height10=h;
        a=air_height(&z,e,false,n);
        assert(a.ready && !a.expired && a.kind==HEIGHT_LOCAL);
        assert(a.metres==(h+(h<0?-5:5))/10 && a.decimetres==h);
    }
    z.local_pa=0;
    a=air_height(&z,e,true,n);
    assert(a.kind==HEIGHT_STANDARD && a.metres==-35);
    z.reference_type=HEIGHT_QNH;z.reference=0;
    assert(air_height(&z,e,true,n).kind==HEIGHT_STANDARD);
    puts("PASS home IAQ 501 values, standard 80001 Pa inputs, 95001 local references, expired reference, wrap and missing pressure");
}
