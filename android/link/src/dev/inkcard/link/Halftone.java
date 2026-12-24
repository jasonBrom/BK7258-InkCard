package dev.inkcard.link;

import java.io.IOException;
import java.util.Arrays;
import static dev.inkcard.link.Card.*;

/** Same integer kernels and BKG4 nibble order as the firmware.
 * Does not depend on Android. Unit tests compare the whole 480×800 panel. */
final class Halftone {
    static final int PACKED=192016;
    static final String[] GRAY={"黑白","纯四灰","平滑四灰"};
    static final String[] PROOFS={GRAY[0],GRAY[1],GRAY[2],"实验 16 灰"};
    static final String[] STYLE={"满屏","留白","题签","负片"};
    static final String[] METHOD={"随文件","细腻扩散","有序网点","柔和颗粒","黑白线稿"};
    private static final int[] GRID={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};

    private static int paper(int p){
        int y=(54*((p>>16)&255)+183*((p>>8)&255)+19*(p&255)+128)>>8;
        return 255-((255-y)*(p>>>24)+127)/255;
    }
    // One pair of 2x-wide rows, consumed immediately. Preserve a
    // full-resolution master, not an array of 1,536,000 ARGB ints.
    static void quarters(int[] pair,int[] master,int width,int offset){
        if(width<=0||width>480||pair.length!=width*4||offset<0||offset>master.length-width)
            throw new IllegalArgumentException("四倍采样尺寸错误");
        for(int x=0;x<width;x++){
            int i=x*2,j=i+2*width;
            int v=(paper(pair[i])+paper(pair[i+1])+paper(pair[j])+paper(pair[j+1])+2)>>2;
            master[offset+x]=0xff000000|v*0x010101;
        }
    }
    static byte[] luma(int[] argb,int contrast){
        byte[] result=new byte[argb.length];
        for(int i=0;i<argb.length;i++){
            int l=paper(argb[i]);
            result[i]=(byte)Math.max(0,Math.min(255,Math.round((l-128)*contrast/100.0)+128));
        }
        return result;
    }

    static byte[] adjust(byte[] master,int contrast){
        if(contrast<50||contrast>200||master.length!=480*800)throw new IllegalArgumentException("参数不在相册范围内");
        if(contrast==100)return master;
        byte[] tones=new byte[master.length];
        for(int i=0;i<master.length;i++)
            tones[i]=(byte)Math.max(0,Math.min(255,Math.round((u(master,i)-128)*contrast/100.0)+128));
        return tones;
    }

    // Match the firmware tone bands and signed fixed-point rounding.
    private static final int[] TAPS={
        9,3,1,4,8,6,1,4,8,6,1,4,6,4,1,4,
        6,7,2,4,7,5,0,4,5,5,1,8,7,7,1,4,
        6,7,2,8,6,3,0,8,5,4,1,13,6,5,0,4,
        7,4,0,4,8,4,0,4,6,5,0,4,6,4,1,28
    };

    static byte[] raster(byte[] tones,int w,int h,int mode){
        return render(tones,w,h,mode,0);
    }

    // Keep these two or four display planes separate from the BKG4 file. Use the
    // exact quantised master that the card will receive, full bleed.
    static byte[] grayProof(byte[] master,int level){
        if(master.length!=480*800 || (level<1||level>3))
            throw new IllegalArgumentException("需要可调图和灰阶显示模式");
        byte[] light=master.clone();
        for(int i=0;i<light.length;i++){
            int v=u(master,i);
            int left=i-i%480,right=left+480,lo=i,hi=i,sum=v,n=1;
            while(lo>left&&i-lo<8&&Math.abs(v-u(master,lo-1))<=17){sum+=u(master,--lo);n++;}
            while(hi+1<right&&n<17&&Math.abs(v-u(master,hi+1))<=17){sum+=u(master,++hi);n++;}
            while(lo>left&&n<17&&Math.abs(v-u(master,lo-1))<=17){sum+=u(master,--lo);n++;}
            light[i]=(byte)((sum+n/2)/n);
        }
        return render(light,480,800,1,level);
    }

    private static int edge(byte[] light,int i){
        int c=u(light,i),dx=Math.abs(u(light,i-1)-c)>Math.abs(u(light,i+1)-c)?-1:1;
        int a=u(light,i+dx);
        if(Math.abs(c-a)<96||Math.abs(c-u(light,i-dx))>38)return c;
        int dy=Math.abs(u(light,i+480)-c)>Math.abs(u(light,i-480)-c)?480:-480;
        int b=u(light,i+dy);
        if(Math.abs(c-b)<96||Math.abs(c-u(light,i-dy))>38||(a<c)!=(b<c))return c;
        if(Math.abs(u(light,i+dy-dx)-c)>64&&Math.abs(u(light,i-dy+dx)-c)>64)return c;
        return (6*c+a+b+4)>>3;
    }
    private static void dot(byte[] bits,int index,int mask,int value){
        if((value&2)==0)bits[index]&=~mask;
        if((value&1)==0)bits[index+48000]&=~mask;
    }
    private static byte[] render(byte[] tones,int w,int h,int mode,int levels){
        if(w<1||h<1||w>480||h>800||tones.length!=w*h||mode<1||mode>4)
            throw new IllegalArgumentException("无效的相片参数");
        int pitch=(w+7)/8;
        byte[] result=new byte[pitch*h*(levels==3?4:levels==0?1:2)];
        Arrays.fill(result,(byte)255);
        short[][] row=new short[3][w+4];
        boolean flow=mode==1||mode==3;
        for(int y=0;y<h;y++){
            short[] r=row[y%3],next=row[(y+1)%3],last=row[(y+2)%3];
            int step=flow&&(y&1)!=0?-1:1;
            int phase=0x9e3779b9*(y+1);
            for(int j=0;j<w;j++){
                int x=step>0?j:w-j-1,k=x+2;
                int c=u(tones,y*w+x),base=0;
                if(levels!=0){
                    int v=x>0&&x+1<w&&y>0&&y+1<h?edge(tones,y*w+x):c;
                    if(levels==3){
                        int digit=(v+8)/17,index=y*pitch+(x>>3),mask=128>>(x&7);
                        dot(result,index,mask,digit>>2);
                        dot(result,index+96000,mask,digit);
                        continue;
                    }
                    int residual=v%85;
                    if(levels==1||v!=c||residual==0){
                        dot(result,y*pitch+(x>>3),128>>(x&7),(v+42)/85);
                        continue;
                    }
                    base=v/85;
                    c=residual*3;
                }
                if(mode==1){
                    boolean black=c==0;
                    if(c!=0&&c!=255||r[k]!=0){
                        int i=(Math.min(c,255-c)>>3)*4,spread=TAPS[i+3];
                        phase^=phase<<13;phase^=phase>>>17;phase^=phase<<5;
                        int pivot=128-spread+(((phase>>>24)*spread)>>>7);
                        int q=c*16+r[k];
                        if(c!=0&&c!=255)black=q<16*pivot;
                        int e=Math.max(-2656,Math.min(2656,q-(black?0:4080)));
                        int front=(e*TAPS[i]+8)>>4,back=(e*TAPS[i+1]+8)>>4,ahead=(e*TAPS[i+2]+8)>>4;
                        r[k+step]+=front;
                        next[k-step]+=back;next[k]+=e-front-back-ahead;next[k+step]+=ahead;
                    }
                    if(levels!=0)dot(result,y*pitch+(x>>3),128>>(x&7),base+(black?0:1));
                    else if(black)result[y*pitch+(x>>3)]&=~(128>>(x&7));
                    continue;
                }
                int v=c+r[k]/16;
                int pivot=mode==2?8+16*GRID[y%4*4+x%4]:128;
                if(v<pivot)result[y*pitch+(x>>3)]&=~(128>>(x&7));
                if(!flow)continue;
                int error=v-(v>=128?255:0);
                r[k+step]+=2*error;r[k+2*step]+=2*error;
                next[k-step]+=2*error;next[k]+=2*error;next[k+step]+=2*error;
                last[k]+=2*error;
            }
            Arrays.fill(r,(short)0);
        }
        return result;
    }

    // Integrate the actual ink coverage. Sampling individual pixels while
    // shrinking an ordered screen creates low-frequency interference.
    static int[] previewPixels(byte[] bits,int width,int height){
        final int w=480,h=800,planes=bits.length==192000?4:bits.length==96000?2:1;
        final int second=planes>1?48000:0,unit=planes==4?17:85;
        if(width<1||height<1||width>w||height>h||bits.length!=w*h/8*planes)
            throw new IllegalArgumentException("无效的预览大小");
        int[] pixels=new int[width*height];
        for(int y=0;y<height;y++)for(int x=0;x<width;x++){
            int top=y*h,bottom=top+h,left=x*w,right=left+w,white=0;
            for(int row=top/height;row*height<bottom;row++){
                int weight=Math.min(bottom,(row+1)*height)-Math.max(top,row*height);
                for(int col=left/width;col*width<right;col++){
                    int i=row*(w/8)+(col>>3),mask=128>>(col&7);
                    int level=((bits[i]&mask)!=0?2:0)+((bits[i+second]&mask)!=0?1:0);
                    if(planes==4)level=level*4+((bits[i+96000]&mask)!=0?2:0)+((bits[i+144000]&mask)!=0?1:0);
                    white+=level*weight*(Math.min(right,(col+1)*width)-Math.max(left,col*width));
                }
            }
            int gray=(unit*white+w*h/2)/(w*h);
            pixels[y*width+x]=0xff000000|(gray*0x010101);
        }
        return pixels;
    }

    static byte[] pack(byte[] tones,int method)throws IOException{
        require(tones.length==480*800&&method>=1&&method<=4,"BKG4 转换参数无效");
        byte[] b=new byte[PACKED];
        copy(b,0,utf("BKG4"));put(b,4,480|(800<<16));b[12]=(byte)method;
        // Match print.ts. Keep one editable master and an exact line-art split.
        for(int y=0;y<800;y++){
            int carry=(((y+1)*0x9e3779b9>>>16)*17)>>>16;
            for(int j=0;j<480;j++){
                int i=y*480+((y&1)!=0?479-j:j);
                int v=u(tones,i),a=v+carry,level=a/17;
                carry=a-level*17;
                int q=v>119&&v<136?(v+8)/17:level;
                b[16+(i>>1)]|=(byte)(q<<((i&1)!=0?0:4));
            }
        }
        put(b,8,crc(b,12,b.length-12));
        return b;
    }

    static byte[] preview(byte[] data)throws IOException{
        Media.validate(PHOTO,data);
        if(data.length!=PACKED)return Arrays.copyOfRange(data,12,data.length);
        return raster(unpack(data),480,800,data[12]);
    }
    static byte[] unpack(byte[] data)throws IOException{
        require(data.length==PACKED,"仅 BKG4 包含可调明暗数据");
        byte[] tones=new byte[480*800];
        for(int i=16,k=0;i<data.length;i++){
            tones[k++]=(byte)((u(data,i)>>4)*17);
            tones[k++]=(byte)((data[i]&15)*17);
        }
        return tones;
    }
    private Halftone(){}
}
