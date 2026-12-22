package dev.inkcard.link;

import java.io.IOException;
import java.util.*;
import static dev.inkcard.link.Card.*;

/** Validate before staging. The controller validates independently on commit. */
final class Media {
    static String validate(int t,byte[] b)throws IOException{
        int n=b.length;
        require((t>=1&&t<=MODEL||original(t))&&n>0&&n<=LIMIT[t],"文件为空或超过设备限制");
        String tag=n>=4?string(b,0,4):"";
        if(original(t)){
            if(t==10||t==16)require(n>=22&&"PK\003\004".equals(tag),"书籍压缩包无效");
            else if(t==11||t==12||t==13||t==19)
                require(n>=94&&("BOOKMOBI".equals(string(b,60,8))||"TEXtREAd".equals(string(b,60,8))),"请选择 MOBI、KF8 或 PalmDOC 书籍");
            else require(n>=2&&!tag.startsWith("PK"),"请选择文本格式的书籍");
            return EXT[t-10]+"  /  "+n+" B";
        }
        switch(t){
            case PHOTO:
                require(n==48012&&tag.equals("BKG1")&&word(b,4)==480&&word(b,6)==800&&
                        crc(b,12,n-12)==get(b,8),"需要 480 × 800 的 BKG1 照片");
                return "480 × 800 / 黑白";
            case BOOK:{
                String book=strict(b,0,n);
                require(!book.trim().isEmpty(),"电子书为空");
                for(int i=0;i<book.length();i++){
                    char c=book.charAt(i);
                    require((c>=32&&c!=127)||c=='\t'||c=='\r'||c=='\n',"请使用 UTF-8 纯文本文件");
                }
                return book.length()+" 字符";
            }
            case COVER:{
                require(n>=28&&tag.equals("ICV1")&&crc(b,8,n-8)==get(b,4),"书封校验失败");
                int w=word(b,20),h=word(b,22),title=u(b,24),author=u(b,25);
                require(w<=384&&h<=400&&(w==0)==(h==0)&&title>0&&title<=120&&author<=72&&word(b,26)==0&&
                    n==28+title+author+(w+7)/8*h,"书封图像或名称无效");
                return strict(b,28,title)+" "+strict(b,28+title,author);
            }
            case GAME:{
                require(n==256&&tag.equals("IGP1")&&crc(b,8,248)==get(b,4),"游戏格式或 CRC 不匹配");
                int w=u(b,8),h=u(b,9),levels=u(b,10),ops=u(b,11),len=u(b,12);
                require(w>=2&&w<=5&&h>=2&&h<=5&&levels>0&&levels<=8&&ops>0&&ops<=16&&len>0&&len<=30&&
                    (b[13]|b[14]|b[15])==0,"游戏规格超出限制");
                String name=strict(b,16,len);
                require(name.trim().equals(name)&&name.matches("[ -~一-鿿]+"),"游戏名称无效");
                for(int i=0;i<levels;i++){
                    int p=48+12*i,a=get(b,p),z=get(b,p+4);
                    require(a!=z&&a>=0&&z>=0&&a<(1<<(w*h))&&z<(1<<(w*h))&&u(b,p+8)<w*h&&
                        (b[p+9]|b[p+10]|b[p+11])==0,"游戏关卡无效");
                }
                for(int i=0;i<ops;i++){
                    int p=144+i*4,code=u(b,p),jump=u(b,p+3);
                    require(code>0&&code<=6&&Math.abs(b[p+1])<=4&&Math.abs(b[p+2])<=4&&
                        ((code==4||code==5)?jump>0&&jump<ops-i:jump==0),"游戏指令错误");
                }
                return name+"    "+levels+" 关";
            }
            case NFC:{
                String s=strict(b,0,n);
                require(!s.matches("(?is)http://.*")&&!s.matches("(?s).*[\\p{Cc}\\p{Cf}\\p{Zl}\\p{Zp}\\x{10000}-\\x{10FFFF}].*"),
                    "请使用单行文字或 HTTPS 地址");
                if(s.startsWith("https://")){
                    String host=s.substring(8).split("[/?#]",-1)[0];
                    require(s.matches("[!-~]+")&&!s.contains("\\"),"请使用英文域名，不带空格");
                    for(String domain:host.split("\\.",-1))require(domain.matches("(?i)[a-z0-9]([a-z0-9-]*[a-z0-9])?"),
                        "请输入完整 HTTPS 域名，不带端口");
                }else require(n<=38,"普通文字最多 38 个 UTF-8 字节");
                return s;
            }
            case MODEL:{
                require((n==2141&&tag.equals("ICM3")&&b[5]==0&&word(b,6)==2001||
                    n==356&&tag.equals("ICL1")&&b[5]==10&&word(b,6)==354)&&b[4]>=2&&b[4]<=4&&
                    crc(b,0,n-4)==get(b,n-4),"需要完整的 ICM3 或 ICL1，请先在电脑端打包");
                List<String> labels=new ArrayList<>();
                for(int i=0;i<4;i++){
                    int start=8+32*i,j=start,end=start+32;while(j<end&&b[j]!=0)j++;
                    require(j<end&&(j>start)==(i<b[4]),"缺少模型标签或结束符");
                    for(int k=j;k<end;k++)require(b[k]==0,"模型保留区非空");
                    if(j==start)continue;
                    String s=strict(b,start,j-start);
                    require(s.equals(s.trim())&&!labels.contains(s)&&s.matches("[ -~一-鿿]{1,10}"),"模型标签无效或重复");
                    labels.add(s);
                }
                return tag+"    "+String.join(" / ",labels);
            }
        }
        throw new IOException("不支持这个文件类型");
    }
    static byte[] photo(byte[] pixels)throws IOException {
        require(pixels.length==48000,"照片像素尺寸不对");
        byte[] b=new byte[48012];copy(b,0,utf("BKG1"));put(b,4,480|(800<<16));
        put(b,8,crc(pixels));copy(b,12,pixels);return b;
    }
    static byte[] jacket(byte[] book,String title,String author,byte[] image,int w,int h)throws IOException{
        byte[] t=utf(title.trim()),a=utf(author.trim());
        require(t.length>0&&t.length<=120&&a.length<=72&&!(title+author).matches("(?s).*\\p{Cc}.*"),"请缩短书名和作者，删除换行");
        byte[] b=new byte[28+t.length+a.length+image.length];copy(b,0,utf("ICV1"));
        put(b,8,book.length);put(b,12,crc(book,0,Math.min(book.length,512)));put(b,16,crc(book));
        put(b,20,w|h<<16);b[24]=(byte)t.length;b[25]=(byte)a.length;
        copy(b,28,t);copy(b,28+t.length,a);copy(b,28+t.length+a.length,image);
        put(b,4,crc(b,8,b.length-8));validate(COVER,b);return b;
    }
    /** Floyd–Steinberg, white padding at the right edge, MSB first. */
    static byte[] bits(int[] argb,int w,int h,boolean dither){
        int stride=(w+7)/8;byte[] result=new byte[stride*h];Arrays.fill(result,(byte)255);
        float[] row=new float[w+2];
        for(int y=0;y<h;y++){
            float[] next=new float[w+2];
            for(int x=0;x<w;x++){
                int rgb=argb[x+y*w];
                float level=((rgb>>16)&255)*.2126f+((rgb>>8)&255)*.7152f+(rgb&255)*.0722f+row[x+1];
                if(level<128)result[y*stride+(x>>3)]&=~(128>>(x&7));
                if(dither){
                    float error=(level-(level<128?0:255))/16;
                    row[x+2]+=error*7;next[x]+=error*3;next[x+1]+=error*5;next[x+2]+=error;
                }
            }
            row=next;
        }
        return result;
    }
}
