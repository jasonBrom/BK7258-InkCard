package dev.inkcard.link;

import android.app.*;
import android.graphics.*;
import android.media.ExifInterface;
import android.text.InputType;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.util.*;
import static dev.inkcard.link.Card.*;
import static dev.inkcard.link.ManagerActivity.*;

/** All destinations are numeric device slots. Android document names are
 * display hints only. Photos and cover art are processed on this phone. */
final class Library {
    private final ManagerActivity a;
    int page;
    byte[] book;
    String title="",author="";
    Art cover;
    private int first;
    private Index displayed;
    private List<Entry> rows=Collections.emptyList();
    Library(ManagerActivity app){a=app;}
    void clear(){book=null;cover=null;title=author="";page=0;displayed=null;rows=Collections.emptyList();first=0;}
    static String size(int n){return n<1024?n+" B":n<1048576?fmt("%.1f KiB",n/1024.0):fmt("%.2f MiB",n/1048576.0);}
    void list(){
        if(!a.needDevice())return;
        Card c=a.device;
        final int offset=first;
        final boolean books=page==1;
        final List<Entry> items=new ArrayList<>();
        a.run("正在读取 TF 目录",()->{
            Index index=c.list();
            if(books&&index.catalog()){
                int at=offset<index.books()?offset:0;
                for(int i=at;i<Math.min(index.books(),at+6);i+=3)
                    Collections.addAll(items,c.shelf(index,i));
            }
            return index;
        },index->{
            if(c!=a.device)return;
            a.catalog=index;displayed=books?index:null;
            if(offset>=index.books())first=0;
            rows=items;a.select(a.tab);
        });
    }
    void show(){
        a.headingPage("TF 文件","STORAGE  /  03");
        LinearLayout choose=a.stack(false);
        String[] pages={"相册","电子书","游戏","其他"};
        for(int i=0;i<4;i++){
            final int k=i;
            TextView t=a.action(pages[i],page==i?FG:WHITE,page==i?LIME:FG,()->{if(!a.busy){page=k;a.select(FILES);if(k==1&&!a.simulated&&!a.stale)list();}});
            t.setTextSize(14);t.setPadding(a.dp(3),a.dp(10),a.dp(3),a.dp(10));t.setMinHeight(a.dp(44));
            t.setSelected(page==i);choose.addView(t,a.weighted());
        }
        a.page.addView(choose,a.fill(14));
        if(page==0){
            LinearLayout images=a.panel(12);a.title(images,"转成黑白相片","480 × 800");
            a.label(images,"保留整张图或居中裁切。先看黑白效果，再保存文件或写到卡片。",9);
            a.both(images,"选择图片",()->image(false,-1),"打开相框",()->a.command(1,0));
            a.row(images,"导入已转换的照片","BKG1",()->chooseRaw(PHOTO,-1));
        }else if(page==1)bookPage();
        else if(page==2){
            LinearLayout games=a.panel(12);a.title(games,"游戏模块","IGP1");
            a.label(games,"每个模块 256 字节，最多 16 个。游戏由卡片的三个按键控制，操作一次刷新一次。",10);
            a.both(games,"检查模块",()->chooseRaw(GAME,-1),"设备游戏页",()->a.command(6,0));
        }else{
            LinearLayout p=a.panel(12);a.title(p,"标签与记录","DATA");
            a.row(p,"NFC 标签工具","手机读写",a::openTag);
            a.row(p,"将标签内容发到 TF","NFC.TXT",this::tag);
            a.row(p,"管理气体模型","导入和导出",()->a.select(LAB));
        }
        LinearLayout files=a.panel(12);a.title(files,"卡片文件","TF");
        if(a.simulated||a.catalog==null){
            a.label(files,a.simulated?"连接后可查看实机文件。本地图片转换、书封制作和文件校验无需连接。":"尚未读取目录。大文件推荐通过 Wi-Fi 传输。",12);
            a.btn(files,a.simulated?"连接卡片":"读取文件目录",true,()->{if(a.simulated)a.select(CONNECT);else list();});return;
        }
        a.btn(files,"刷新目录",false,this::list);
        int count=0;
        if(page==1&&a.catalog.originals()){
            Index source=a.catalog;
            if(source.cut())a.label(files,"只列出部分书籍。书架最多显示 128 本。",10);
            if(source.catalog()){
                if(source!=displayed){a.label(files,"刷新目录以读取书架。",12);return;}
                for(Entry item:rows){
                    String kind=item.type==BOOK?"TXT":EXT[item.type-10];
                    a.row(files,item.title,kind+" · "+size(item.size),()->bookActions(source,item));
                    count++;
                }
                if(source.books()>6){
                    a.label(files,(first+1)+" – "+Math.min(first+6,source.books())+"  /  "+source.books(),10);
                    a.both(files,"上一组",()->{if(first>=6&&!a.busy){first-=6;list();}},
                        "下一组",()->{if(first+6<source.books()&&!a.busy){first+=6;list();}});
                }
            }else{
                for(int code=10;code<10+EXT.length;code++)for(int i=0;i<8;i++){
                    if(!source.has(code,i))continue;
                    final int t=code,id=i;
                    a.row(files,file(t,id),EXT[t-10],()->actions(t,id));count++;
                }
            }
        }
        for(int t:new int[][]{{PHOTO},{BOOK,COVER},{GAME},{NFC,MODEL,AIR,CLIMATE}}[page]){
            for(int slot=0;slot<slots(t);slot++){
                if(!a.catalog.has(t,slot)||(t==BOOK&&a.catalog.catalog()))continue;
                final int id=slot;int n=t==PHOTO?LIMIT[PHOTO]:t==GAME?LIMIT[GAME]:a.catalog.size(t);
                a.row(files,file(t,slot),size(n),()->actions(t,id));count++;
            }
        }
        if(count==0)a.label(files,new String[]{"TF 中没有照片。相框内置两张示例。","书架为空。请在上方导入书籍。","没有安装游戏模块。","暂时没有可管理的文件。"}[page],12);
    }
    private void bookActions(Index index,Entry item){
        boolean managed=item.slot!=255;
        a.choices(item.title,managed?new String[]{"在卡片上阅读","下载到手机","移除文件"}:new String[]{"在卡片上阅读"},option->{
            if(option==1&&managed)download(item.type,item.slot,false);
            else if(option==2&&managed)remove(item.type,item.slot);
            else if(option==0&&a.needDevice()){
                Card c=a.device;
                a.run("卡片正在解析和分页",()->{
                    c.openBook(index,item.index);return c.air();
                },s->{
                    if(c!=a.device)return;
                    a.sample(s,System.currentTimeMillis());a.refreshView.run();
                    a.tell("已打开 "+item.title+"  ·  "+get(s.raw,116)+" 页");
                    if(a.tab==FILES&&page==1)list();
                });
            }
        });
    }
    void actions(int type,int id){
        List<String> names=new ArrayList<>();List<Runnable> jobs=new ArrayList<>();
        if(type==PHOTO){names.add("在卡片上显示");jobs.add(()->a.command(11,id));}
        if(original(type)){names.add("在卡片上阅读");jobs.add(()->a.command(19,(type-10)*8+id));}
        if(type==BOOK){names.add("在卡片上阅读");jobs.add(()->a.command(15,0));}
        names.add("下载到手机");jobs.add(()->download(type,id,false));
        if(type<=MODEL){names.add("读回并预览");jobs.add(()->download(type,id,true));}
        if(type==PHOTO){names.add("用图片替换");jobs.add(()->image(false,id));}
        if(type<=MODEL){names.add("从文件替换");jobs.add(()->chooseRaw(type,id));}
        if(type<MODEL||original(type)){names.add("移除文件");jobs.add(()->remove(type,id));}
        a.choices(file(type,id),names.toArray(new String[0]),i->jobs.get(i).run());
    }
    void remove(int t,int i){
        if(!a.requireHome())return;
        Card c=a.device;
        a.confirm("移除 "+file(t,i),"此文件将移出卡片的可用目录。如需保留，请先下载到手机。","移除",()->
            a.run("正在移除文件",()->c.transfer(t,i,null,true,false,a::progress),ok->{a.tell("已移除");list();}));
    }
    void download(int t,int i,boolean preview){
        if(!a.needDevice())return;
        Card c=a.device;
        a.transfer("读取 "+file(t,i),()->c.transfer(t,i,null,false,false,a::progress),data->{
            if(!preview){a.save(file(t,i),t==BOOK||t==NFC?"text/plain":t==AIR||t==CLIMATE?"text/csv":"application/octet-stream",data);return;}
            try{
                String summary=Media.validate(t,data);
                if(t==PHOTO)artDialog(new Art(480,800,Arrays.copyOfRange(data,12,data.length)),file(t,i));
                else if(t==COVER&&word(data,20)>0)artDialog(new Art(word(data,20),word(data,22),
                    Arrays.copyOfRange(data,28+u(data,24)+u(data,25),data.length)),summary);
                else a.alert(file(t,i),t==BOOK?string(data,0,Math.min(720,data.length)):summary+"\n"+size(data.length));
            }catch(Exception e){a.alert("无法预览",a.reason(e));}
        });
    }
    void chooseRaw(int type,int slot){
        a.open("*/*",LIMIT[type],(data,name)->{
            String detail=Media.validate(type,data);
            String message=detail+"\n"+size(data.length)+"    CRC  "+fmt("%08X",crc(data));
            a.confirm("校验通过",message,"选择写入位置",()->upload(type,slot,data,null));
        });
    }
    void upload(int t,int slot,byte[] data,byte[] jacket){
        if(!a.requireHome())return;
        Card c=a.device;
        a.run("核对卡片目录",c::list,index->{
            a.catalog=index;int id=slot<0?index.free(t):slot;
            if(original(t)){
                if(!index.originals()){a.alert("请先升级","原书直读需要 4.0.3 或更高版本。");return;}
                if(id<0||index.cut()||index.books()>=128||index.has(t,id)){
                    a.alert("书架没有空位","每种格式最多 8 个传输位置。可用读卡器拷入 BOOKS 文件夹，卡片最多列出 128 本。");return;
                }
            }
            if(id<0){a.alert("没有空位","请先从目录中选择要替换的文件。");return;}
            boolean overwrite=index.has(t,id),replaceArt=jacket!=null&&index.has(COVER,0);
            int bytes=data.length+(jacket==null?0:jacket.length);
            String prompt=(overwrite?"将替换 ":"将写入 ")+file(t,id)+(jacket!=null?(replaceArt?"，并替换":"，并写入")+" BOOK.ICV":"")
                +"，共 "+size(bytes)+"。传输时请停留在卡片空气主页。";
            if(t==MODEL)prompt+="\n建议先下载原模型备份。";
            if(jacket!=null)prompt+="\n正文和封面分别提交。若第二步中断，可单独重传封面。";
            a.confirm("确认写入 TF",prompt,overwrite||replaceArt?"确认替换":"开始写入",()->
                a.transfer("正在写入 "+file(t,id),()->{
                    c.transfer(t,id,data,false,overwrite,a::progress);
                    if(jacket!=null){
                        try{
                            a.progressCaption("正在写入 BOOK.ICV");
                            c.transfer(COVER,0,jacket,false,replaceArt,a::progress);
                        }catch(Exception e){throw new IOException("正文已保存，封面未完成。请单独重传 BOOK.ICV。",e);}
                    }
                    return true;
                },ok->{
                    a.tell("已写入 "+file(t,id));a.catalog=null;
                    if(a.tab==FILES)list();else a.poll();
                }));
        });
    }
    void tag(){
        LinearLayout p=a.stack(true);p.setPadding(a.dp(22),0,a.dp(22),0);
        EditText value=a.field(p,"HTTPS 地址或短文字","inkcard://connect",InputType.TYPE_CLASS_TEXT,48);
        a.label(p,"仅传至 TF。请在卡片「功能 → NFC 标签」中选择写入并确认。",10);
        new AlertDialog.Builder(a).setTitle("准备 NFC.TXT").setView(p).setNegativeButton("取消",null)
            .setPositiveButton("继续",(d,i)->{
                try{
                    byte[] b=utf(value.getText().toString().trim());Media.validate(NFC,b);upload(NFC,0,b,null);
                }catch(IOException e){a.alert("无法使用该内容",a.reason(e));}
            }).show();
    }


    void bookPage(){
        LinearLayout docs=a.panel(12);a.title(docs,"导入原书","EPUB / MOBI / AZW3");
        a.label(docs,"支持无加密的文字书，也可导入 AZW、PRC、PDB、HTML、FB2、DOCX、MD 和 TXT。",10);
        a.btn(docs,"选择原书  ·  4 MiB 以内",true,()->a.open("*/*",LIMIT[10],(data,name)->{
            int type=format(name);Media.validate(type,data);
            if(a.simulated)a.alert(name,"文件头符合 "+EXT[type-10]+" 格式。连接设备后可将原件放入空位。");
            else upload(type,-1,data,null);
        }));
        a.label(docs,"较大的书请用读卡器拷到 TF 卡根目录或 BOOKS 文件夹。单本最大 128 MiB，解析后正文不超过 4 MiB。",10);
        if(!a.simulated){
            TextView info=a.label(docs,"",10);
            LinearLayout flip=a.stack(false);
            TextView prev=a.action("上一页",WHITE,FG,()->a.command(12,0));
            TextView next=a.action("下一页",WHITE,FG,()->a.command(13,0));
            flip.addView(prev,a.weighted());flip.addView(next,a.weighted());
            docs.addView(flip,a.fill(9));
            a.refresh(()->{
                Air s=a.state;
                boolean reading=s!=null&&!a.stale&&s.page==3&&s.view==3&&get(s.raw,116)>0;
                flip.setVisibility(reading?View.VISIBLE:View.GONE);
                if(s==null||a.stale){info.setText("等待读取设备状态");return;}
                int n=get(s.raw,112),total=get(s.raw,116),sections=get(s.raw,184);
                prev.setEnabled(n>1);next.setEnabled(n<total);
                prev.setAlpha(n>1?1f:0.4f);next.setAlpha(n<total?1f:0.4f);
                info.setText(reading?"第 "+n+" / "+total+" 页"+(sections>0?"   ·   "+sections+" 章":""):
                    s.firmware>=0x40003?"已发现 "+u(s.raw,182)+" 本书":"更新固件后可浏览多本原书");
            });
            a.both(docs,"卡片书架",()->a.command(15,0),"返回主页",()->a.command(0,0));
        }
        LinearLayout p=a.panel(12);a.title(p,"TXT 自定义书封","UTF-8");
        a.label(p,"可选一个 2 MiB 以内的文本作为 BOOK.TXT，封面按原比例缩放。",10);
        a.both(p,"选择 TXT",()->a.open("*/*",LIMIT[BOOK],(data,name)->{
            Media.validate(BOOK,data);book=data;title=name.replaceFirst("(?i)\\.txt$","");author="";cover=null;
            a.select(FILES);
        }),"打开阅读器",()->a.command(3,0));
        if(book==null)return;
        a.label(p,"书名 · "+size(book.length),14);
        EditText name=a.field(p,"书名",title,InputType.TYPE_CLASS_TEXT,120),by=a.field(p,"作者（选填）",author,InputType.TYPE_CLASS_TEXT,72);
        Runnable remember=()->{title=name.getText().toString().trim();author=by.getText().toString().trim();};
        if(cover!=null)p.addView(imageView(cover,144),a.fill(10));
        a.both(p,cover==null?"添加封面":"更换封面",()->{remember.run();image(true,0);},"预览正文",()->a.alert("正文开头",string(book,0,Math.min(book.length,720))));
        if(cover!=null)a.row(p,"去掉插图","使用纯文字",()->{remember.run();cover=null;a.select(FILES);});
        for(boolean export:new boolean[]{true,false}){
            a.btn(p,export?"导出 BOOK.ICV":"写入电子书和封面",!export,()->{
                remember.run();
                try{
                    byte[] b=Media.jacket(book,title,author,cover==null?new byte[0]:cover.bits,cover==null?0:cover.w,cover==null?0:cover.h);
                    if(export)a.save("BOOK.ICV","application/octet-stream",b);else upload(BOOK,0,book,b);
                }catch(IOException e){a.alert("封面信息不完整",a.reason(e));}
            });
        }
    }
    static final class Art {
        final int w,h;
        final byte[] bits;
        Art(int width,int height,byte[] pix){w=width;h=height;bits=pix;}
        Bitmap bitmap(){
            int[] pixels=new int[w*h];
            for(int i=0;i<h;i++)for(int j=0;j<w;j++){
                boolean white=(bits[i*((w+7)/8)+(j>>3)]&(128>>(j&7)))!=0;
                pixels[i*w+j]=white?Color.WHITE:Color.BLACK;
            }
            return Bitmap.createBitmap(pixels,w,h,Bitmap.Config.ARGB_8888);
        }
    }
    static Art convert(byte[] data,boolean cover,boolean crop,boolean scatter)throws IOException{
        int ww=cover?384:480,hh=cover?400:800;
        BitmapFactory.Options info=new BitmapFactory.Options();info.inJustDecodeBounds=true;
        BitmapFactory.decodeByteArray(data,0,data.length,info);
        require(info.outWidth>0&&info.outHeight>0&&info.outWidth<=32000&&info.outHeight<=32000,"无法读取图像尺寸");
        info.inJustDecodeBounds=false;info.inSampleSize=1;
        while((long)info.outWidth*info.outHeight/(info.inSampleSize*info.inSampleSize)>4600000L)info.inSampleSize*=2;
        Bitmap source=BitmapFactory.decodeByteArray(data,0,data.length,info);
        require(source!=null,"图片解码失败");
        int orientation=1;
        try{orientation=new ExifInterface(new ByteArrayInputStream(data)).getAttributeInt(ExifInterface.TAG_ORIENTATION,1);}
        catch(IOException ignored){}
        if(orientation>=2&&orientation<=8){
            Matrix m=new Matrix();
            switch(orientation){
                case 2:m.setScale(-1,1);break;
                case 3:m.setRotate(180);break;
                case 4:m.setScale(1,-1);break;
                case 5:m.setRotate(90);m.postScale(-1,1);break;
                case 6:m.setRotate(90);break;
                case 7:m.setRotate(-90);m.postScale(-1,1);break;
                case 8:m.setRotate(-90);break;
            }
            Bitmap rotated=Bitmap.createBitmap(source,0,0,source.getWidth(),source.getHeight(),m,true);
            if(source!=rotated)source.recycle();source=rotated;
        }
        float sx=ww/(float)source.getWidth(),sy=hh/(float)source.getHeight();
        float factor=crop&&!cover?Math.max(sx,sy):Math.min(sx,sy);
        int w=Math.max(1,Math.round(source.getWidth()*factor)),h=Math.max(1,Math.round(source.getHeight()*factor));
        if(cover){ww=w;hh=h;}
        Bitmap out=Bitmap.createBitmap(ww,hh,Bitmap.Config.ARGB_8888);
        Canvas canvas=new Canvas(out);canvas.drawColor(Color.WHITE);
        int x=(ww-w)/2,y=(hh-h)/2;
        canvas.drawBitmap(source,null,new Rect(x,y,x+w,y+h),new Paint(Paint.FILTER_BITMAP_FLAG));
        source.recycle();
        int[] argb=new int[ww*hh];out.getPixels(argb,0,ww,0,0,ww,hh);out.recycle();
        return new Art(ww,hh,Media.bits(argb,ww,hh,scatter));
    }
    ImageView imageView(Art art,int h){
        ImageView preview=new ImageView(a);preview.setScaleType(ImageView.ScaleType.FIT_CENTER);
        preview.setImageBitmap(art.bitmap());preview.setMinimumHeight(a.dp(h));preview.setMaxHeight(a.dp(h));
        preview.setAdjustViewBounds(true);preview.setContentDescription("已转换的黑白图 "+art.w+" × "+art.h);
        preview.setBackgroundColor(SOFT);return preview;
    }
    void image(boolean isCover,int slot){
        a.open("image/*",18*1024*1024,(data,name)->{
            String[] options=isCover?new String[]{"完整封面 · 扩散抖动","完整封面 · 纯黑白"}:
                new String[]{"完整照片 · 扩散抖动","完整照片 · 纯黑白","居中裁切 · 扩散抖动","居中裁切 · 纯黑白"};
            a.choices("选择处理方式",options,mode->a.run("转换黑白图像",()->convert(data,isCover,mode>=2,mode%2==0),art->{
                if(isCover){cover=art;a.select(FILES);}
                else{
                    if(!a.front)return;
                    byte[] encoded;
                    try{encoded=Media.photo(art.bits);}catch(Exception e){a.alert("无法转换",a.reason(e));return;}
                    new AlertDialog.Builder(a).setTitle("照片预览    480 × 800").setView(imageView(art,314))
                        .setNegativeButton("取消",null)
                        .setNeutralButton("导出",(d,v)->a.save(file(PHOTO,Math.max(0,slot)),"application/octet-stream",encoded))
                        .setPositiveButton("写入卡片",(d,v)->upload(PHOTO,slot,encoded,null)).show();
                }
            }));
        });
    }
    void artDialog(Art art,String title){
        new AlertDialog.Builder(a).setTitle(title).setView(imageView(art,302)).setPositiveButton("关闭",null).show();
    }
}
