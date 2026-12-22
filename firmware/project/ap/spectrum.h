/* 16 kHz, three consecutive 512-point Hann windows per report.
 * Each bar is the stronger bin of a pair, averaged in linear power.
 * Levels are relative to digital full scale, not acoustic SPL. */
#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>
enum { FFT_N=512, FFT_BARS=128, FFT_PACKET=144 };
typedef struct {
    float re[FFT_N],im[FFT_N],window[FFT_N],tw[FFT_N/2],ti[FFT_N/2],p[FFT_N/2+1];
    unsigned fill,windows,clipped;
    float total,peak,dc;
} spectrum_t;
static void spectrum_init(spectrum_t *v)
{
    memset(v,0,sizeof(*v));
    for(unsigned i=0;i<FFT_N;i++){
        float a=6.28318530718f*i/FFT_N;
        float c=cosf(a);
        v->window[i]=0.5f-0.5f*c;
        if(i<FFT_N/2){v->tw[i]=c;v->ti[i]=-sinf(a);}
    }
}
static float level_db(float power)
{
    return power<=1e-12f ? -120.0f:power>=1?0:10.0f*log10f(power);
}
static void fft_block(spectrum_t *v)
{
    float mean=0;
    for(unsigned i=0;i<FFT_N;i++)mean+=v->re[i];
    mean/=FFT_N;
    v->dc+=mean;
    for(unsigned i=0;i<FFT_N;i++){
        float x=v->re[i]-mean;
        v->total+=x*x;
        if(fabsf(x)>v->peak)v->peak=fabsf(x);
        v->re[i]=x*v->window[i];
        v->im[i]=0;
    }
    for(unsigned i=1,j=0;i<FFT_N;i++){
        unsigned bit=FFT_N/2;
        while(j&bit){j^=bit;bit>>=1;}
        j^=bit;
        if(i<j){float t=v->re[i];v->re[i]=v->re[j];v->re[j]=t;}
    }
    for(unsigned span=2;span<=FFT_N;span*=2){
        unsigned h=span/2,step=FFT_N/span;
        for(unsigned i=0;i<FFT_N;i+=span){
            for(unsigned j=0;j<h;j++){
                unsigned x=i+j,y=x+h,k=j*step;
                float re=v->re[y]*v->tw[k]-v->im[y]*v->ti[k];
                float im=v->re[y]*v->ti[k]+v->im[y]*v->tw[k];
                v->re[y]=v->re[x]-re;v->im[y]=v->im[x]-im;
                v->re[x]+=re;v->im[x]+=im;
            }
        }
    }
    for(unsigned i=1;i<=FFT_N/2;i++){
        float power=v->re[i]*v->re[i]+v->im[i]*v->im[i];
        v->p[i]+=i==FFT_N/2?power*0.25f:power;
    }
}
static void spec16(uint8_t *out,int x)
{ unsigned y=(uint16_t)x;out[0]=(uint8_t)(y>>8);out[1]=(uint8_t)y; }
static int spectrum_push(spectrum_t *v,int16_t sample,uint8_t *out)
{
    v->re[v->fill++]=(float)sample;
    if(sample<=-32767||sample==32767)v->clipped++;
    if(v->fill<FFT_N)return 0;
    v->fill=0;
    fft_block(v);
    if(++v->windows<3)return 0;
    unsigned best=0;
    for(unsigned k=1;k<=FFT_N/2;k++)if(v->p[k]>v->p[best])best=k;
    const float scale=1.0f/(32768.f*32768.f);
    const float norm=scale/(3.0f*128.0f*128.0f);
    spec16(out,(int)(level_db(v->total*(scale/(3*FFT_N)))*100));
    spec16(out+2,(int)(level_db(v->peak*v->peak*scale)*100));
    spec16(out+4,best);spec16(out+6,v->clipped);
    spec16(out+8,(int)(v->dc/3));spec16(out+10,(int)(level_db(v->p[best]*norm)*100));
    for(unsigned i=0;i<FFT_BARS;i++){
        float a=v->p[2*i+1],b=v->p[2*i+2];
        out[16+i]=(uint8_t)(0.5f-level_db((a>b?a:b)*norm));
    }
    memset(v->p,0,sizeof(v->p));
    v->windows=v->clipped=0;v->total=v->peak=v->dc=0;
    return 1;
}
