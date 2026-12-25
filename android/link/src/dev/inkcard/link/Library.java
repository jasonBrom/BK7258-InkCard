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
    private final Ridge[] summits=new Ridge[2],undo=new Ridge[2];
    private int summitMode;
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
            TextView t=a.action(pages[i],page==i?FG:WHITE,page==i?SIGNAL:FG,()->{if(!a.busy){page=k;a.select(FILES);if(k==1&&!a.simulated&&!a.stale&&!a.state.withoutCard())list();}});
            t.setTextSize(14);t.setPadding(a.dp(3),a.dp(10),a.dp(3),a.dp(10));t.setMinHeight(a.dp(44));
            t.setMaxLines(1);
            t.setAutoSizeTextTypeUniformWithConfiguration(9,14,1,android.util.TypedValue.COMPLEX_UNIT_SP);
            t.setSelected(page==i);choose.addView(t,a.weighted());
        }
        choose.setBaselineAligned(false);
        a.page.addView(choose,a.fill(14));
        if(page==0){
            LinearLayout images=a.panel(12);a.title(images,"转成黑白相片","480 × 800");
            if(a.simulated){
                new Proof(a).landscape(images,()->a.run("正在读取示例",()->Proof.asset(a,"ridgeline.png"),data->
                    a.run("正在制作黑白相片",()->decode(data,false,false),pic->new PrintEditor(data,-1,pic).open())));
            }else a.label(images,"可以保留整图，也可以居中裁切。",9);
            a.both(images,"选择图片",()->image(false,-1),"打开相框",()->a.command(1,0));
            a.row(images,"导入已转换的照片",a.state.canPrint()?"BKG1 / BKG4":"BKG1",()->chooseRaw(PHOTO,-1));
            if(a.state.canPrint()){
                LinearLayout frame=a.panel(12);a.title(frame,"卡片上的画框","FRAME / 04");
                if(a.state.firmware>=0x40100){
                    a.tools.readPanel(prefs->{
                        TextView[] choices=new Proof(a).layouts(frame,i->a.tools.change(5,i,prefs[5]));
                        for(int i=0;i<choices.length;i++){
                            choices[i].setBackgroundColor(i==prefs[5]?SIGNAL:SOFT);
                            choices[i].setSelected(i==prefs[5]);
                        }
                        a.tools.preference(frame,6,prefs);
                        if(prefs[6]==0)a.label(frame,"跟随系统 · "+VALUES[2][prefs[2]],4);
                        else if(prefs[6]==1)a.label(frame,"使用照片保存的处理方式",4);
                        else if(prefs[6]>=6)a.label(frame,"四灰全刷，使用原图明暗",4);
                    });
                    grayTrial(frame,false);
                }else{
                    TextView[] examples=new Proof(a).layouts(frame,this::editFrame);
                    TextView summary=a.label(frame,"",8);
                    a.btn(frame,"调整画框",true,()->editFrame(-1));
                    grayTrial(frame,false);
                    a.label(frame,a.state.canGray()?"BKG4、JPG 和 PNG 能显示四灰。内置图和 BKG1 用平滑四灰时只处理边缘。":
                        "可调图和 PHOTOS 目录下的 JPG、PNG 可以切换处理方式。固定黑白图只改变版式。",8);
                    a.refresh(()->{
                        Air now=a.state;
                        if(now.canPrint()){
                            int index=u(now.raw,133);
                            String effect=now.frameGray()==0?Halftone.METHOD[u(now.raw,134)]:Halftone.PROOFS[now.frameGray()];
                            if(now.page==1&&now.view==2&&now.frameGray()!=0&&!now.grayShown())effect+=" · 上一帧黑白";
                            summary.setText(Halftone.STYLE[index]+"    /    "+effect);
                            for(int i=0;i<examples.length;i++){
                                examples[i].setBackgroundColor(i==index?SIGNAL:SOFT);examples[i].setSelected(i==index);
                            }
                        }
                    });
                }
            }
        }else if(page==1){
            if(!a.simulated){filePanel();bookPage();return;}
            bookPage();
        }
        else if(page==2){
            LinearLayout games=a.panel(12);a.title(games,"叠峰 1024","IGP2");
            try{
                byte[] bundled=Proof.asset(a,"G01.IGP");
                Media.validate(GAME,bundled);
                new SummitGame(a,bundled,summits,undo,summitMode,i->summitMode=i).show(games);
                if(!a.simulated&&!a.state.withoutCard()){
                    if(a.state.firmware>=0x40104)
                        a.btn(games,"安装到卡片",true,()->upload(GAME,-1,bundled,null));
                    else a.label(games,"手机可以直接玩。安装到卡片需要固件 4.1.4。",10);
                }
            }catch(IOException e){a.label(games,"无法读取示例游戏",8);}
            a.row(games,"导入游戏文件","IGP",()->chooseRaw(GAME,-1));
            if(!a.simulated)a.row(games,"打开卡片游戏页","功能",()->a.command(6,0));
        }else{
            LinearLayout p=a.panel(12);a.title(p,"标签与记录","DATA");
            a.row(p,"NFC 标签工具","手机读写",a::openTag);
            a.row(p,"将标签内容发到 TF","NFC.TXT",this::tag);
            a.row(p,"管理气体模型","导入和导出",()->a.select(LAB));
        }
        filePanel();
    }
    private void filePanel(){
        if(!a.simulated&&a.state.withoutCard()){
            LinearLayout empty=a.panel(12);
            a.title(empty,"未插入 TF 卡","RAM");
            a.label(empty,page==0?"可以临时投屏一张照片，设备重启后清除。":"保存文件需要 TF 卡。请完全断电后再插卡。",10);
            return;
        }
        boolean shelf=page==1&&!a.simulated&&a.catalog!=null&&a.catalog.catalog();
        LinearLayout files=a.panel(12);
        a.title(files,shelf?"我的书架":"卡片文件",shelf?"TF / "+a.catalog.books()+" 本":"TF");
        if(a.simulated||a.catalog==null){
            a.label(files,a.simulated?"连接后可查看实机文件。本地图片转换、书封制作和文件校验无需连接。":"尚未读取目录。大文件推荐通过 Wi-Fi 传输。",12);
            a.btn(files,a.simulated?"连接设备":"读取文件目录",true,()->{if(a.simulated)a.select(CONNECT);else list();});
            return;
        }
        a.btn(files,"刷新目录",false,()->{
            if(page==1&&a.device!=null)a.device.forgetJackets();
            list();
        });
        int count=0;
        if(page==1&&a.catalog.originals()){
            Index source=a.catalog;
            if(source.cut())a.label(files,"只列出部分书籍。书架最多显示 128 本。",10);
            if(source.catalog()){
                if(source!=displayed){a.label(files,"刷新目录以读取书架。",12);return;}
                for(Entry item:rows){
                    bookRow(files,source,item);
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
                final int id=slot;
                // The photo mask only tells us that this slot exists, not whether it is BKG1 or BKG4.
                String note=t==PHOTO?"相片":size(t==GAME?LIMIT[GAME]:a.catalog.size(t));
                a.row(files,file(t,slot),note,()->actions(t,id));count++;
            }
        }
        if(count==0)a.label(files,new String[]{"TF 中没有照片。相框内置两张示例。","书架为空。可以导入原书，也可以直接复制到 TF 卡。","没有安装游戏模块。","暂时没有可管理的文件。"}[page],12);
    }
    private void bookRow(LinearLayout parent,Index source,Entry item){
        a.rule(parent,10,SOFT);
        LinearLayout row=a.stack(false);
        boolean compact=a.getResources().getConfiguration().screenWidthDp/
                a.getResources().getConfiguration().fontScale<240;
        int w=compact?48:58,h=compact?72:86,p=a.dp(12);
        LinearLayout art=a.stack(true);
        art.setGravity(Gravity.CENTER);
        row.addView(art,new LinearLayout.LayoutParams(a.dp(w),a.dp(h)));
        LinearLayout details=a.stack(true);details.setPadding(p,0,0,0);
        row.addView(details,a.weighted());
        String kind=item.type==BOOK?"TXT":EXT[item.type-10];
        Runnable paint=()->{
            Jacket cached=a.device==null?null:a.device.preview(source,item);
            art.removeAllViews();
            art.setBackground(a.solid(WHITE,LINE));
            if(cached!=null&&cached.width>0){
                ImageView thumb=new ImageView(a);a.quiet(thumb);
                thumb.setScaleType(ImageView.ScaleType.FIT_CENTER);
                thumb.setImageBitmap(new Art(cached.width,cached.height,cached.pixels).bitmap());
                art.addView(thumb,new LinearLayout.LayoutParams(-1,-1));
            }else{
                art.setBackground(new Ink(a,Ink.Shape.FIELD,FG));
                TextView id=a.text(fmt("%02d",item.index+1),20,WHITE,true);
                id.setGravity(Gravity.CENTER);
                id.setTypeface(Typeface.MONOSPACE,Typeface.BOLD);
                id.setMaxLines(1);
                id.setAutoSizeTextTypeUniformWithConfiguration(8,20,1,android.util.TypedValue.COMPLEX_UNIT_SP);
                art.addView(id,new LinearLayout.LayoutParams(-1,a.dp(34)));
                View stripe=new View(a);stripe.setBackgroundColor(SIGNAL);
                art.addView(stripe,new LinearLayout.LayoutParams(a.dp(w/2),a.dp(3)));
            }
            String name=cached!=null?cached.title:item.title;
            if(name.isEmpty())name=kind;
            details.removeAllViews();
            TextView title=a.text(name,16,FG,true);
            title.setEllipsize(android.text.TextUtils.TruncateAt.END);
            title.setMaxLines(2);details.addView(title,a.fill(0));
            if(cached!=null&&!cached.author.isEmpty()){
                TextView by=a.text(cached.author,13,DIM,false);
                by.setSingleLine();by.setEllipsize(android.text.TextUtils.TruncateAt.END);
                details.addView(by,a.fill(3));
            }
            String label=kind+"  /  "+size(item.size);
            if(source.jackets())label+=cached==null?"  ·  看封面":cached.width==0?"  ·  无封面":"";
            details.addView(a.text(label,12,DIM,false),a.fill(4));
            if(source.jackets())art.setContentDescription("预览《"+name+"》封面");
        };
        paint.run();
        if(source.jackets()){
            art.setFocusable(true);
            art.setOnClickListener(v->{if(!a.busy&&a.front)previewJacket(source,item,paint);});
        }
        details.setFocusable(true);
        details.setOnClickListener(v->{if(!a.busy&&a.front)bookActions(source,item,paint);});
        details.setBackground(new android.graphics.drawable.RippleDrawable(
            android.content.res.ColorStateList.valueOf(0x2617191d),null,a.solid(FG,0)));
        parent.addView(row,a.fill(10));
    }
    private void bookActions(Index index,Entry item,Runnable paint){
        List<String> names=new ArrayList<>();List<Runnable> jobs=new ArrayList<>();
        names.add("在卡片上阅读");jobs.add(()->openBook(index,item,false));
        if(index.jackets()){
            names.add("预览封面");jobs.add(()->previewJacket(index,item,paint));
            names.add("在卡片看封面");jobs.add(()->openBook(index,item,true));
        }
        if(item.slot!=255){
            names.add("下载到手机");jobs.add(()->download(item.type,item.slot,false));
            names.add("移除文件");jobs.add(()->remove(item.type,item.slot));
        }
        a.choices(item.title,names.toArray(new String[0]),i->jobs.get(i).run());
    }
    private void openBook(Index index,Entry item,boolean front){
        if(!a.needDevice())return;
        Card c=a.device;
        a.run(front?"在卡片显示封面":"卡片正在解析和分页",()->{
            if(front)c.showJacket(index,item.index);else c.openBook(index,item.index);
            return c.air();
        },s->{
            if(c!=a.device)return;
            a.sample(s,System.currentTimeMillis());a.refreshView.run();
            a.tell(front?"封面已显示在卡片上":"已打开 "+item.title+"  ·  "+get(s.raw,116)+" 页");
            if(a.tab==FILES&&page==1)list();
        });
    }
    private void previewJacket(Index index,Entry item,Runnable paint){
        if(!a.needDevice())return;
        if(a.catalog!=index){a.tell("书架内容已变化，请刷新目录");return;}
        Card c=a.device;
        ManagerActivity.Done<Jacket> show=j->{
            if(c!=a.device||!a.front||a.catalog!=index)return;
            c.remember(index,item,j);
            paint.run();
            // Android's three-button alert can hide the third action with large fonts.
            // Keep just Close outside the scroll area. Title, art and both device
            // actions then remain reachable even on a short landscape display.
            LinearLayout sheet=editor();
            android.content.res.Configuration cfg=a.getResources().getConfiguration();
            boolean compact=cfg.screenWidthDp/cfg.fontScale<300;
            sheet.addView(a.text(j.title,20,FG,true),a.fill(10));
            int height=Math.max(132,Math.min(compact?186:296,cfg.screenHeightDp/3));
            if(j.width>0)sheet.addView(imageView(new Art(j.width,j.height,j.pixels),height),a.fill(12));
            else a.label(sheet,"这本书没有内嵌封面",6);
            if(!j.author.isEmpty())a.label(sheet,j.author,8);
            a.label(sheet,(item.type==BOOK?"TXT":EXT[item.type-10])+"  /  "+size(item.size),6);
            AlertDialog dialog=new AlertDialog.Builder(a).setView(scrolling(sheet))
                .setNegativeButton("关闭",null).create();
            Runnable front=()->{dialog.dismiss();if(c==a.device)openBook(index,item,true);};
            Runnable read=()->{dialog.dismiss();if(c==a.device)openBook(index,item,false);};
            if(compact){
                a.btn(sheet,"在卡片看封面",false,front);
                a.btn(sheet,"阅读",true,read);
            }else a.both(sheet,"在卡片看封面",front,"阅读",read);
            dialog.show();
        };
        Jacket hit=c.preview(index,item);
        if(hit!=null)show.accept(hit);
        else a.transfer("从卡片读取封面",()->c.jacket(index,item,a::progress),show);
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
        if(!a.requireFiles())return;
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
                if(t==PHOTO&&data.length==Halftone.PACKED)new PrintEditor(data,i).open();
                else if(t==PHOTO)artDialog(new Art(480,800,Halftone.preview(data)),file(t,i));
                else if(t==COVER&&word(data,20)>0)artDialog(new Art(word(data,20),word(data,22),
                    Arrays.copyOfRange(data,28+u(data,24)+u(data,25),data.length)),summary);
                else a.alert(file(t,i),t==BOOK?string(data,0,Math.min(720,data.length)):summary+"\n"+size(data.length));
            }catch(Exception e){a.alert("无法预览",a.reason(e));}
        });
    }
    void chooseRaw(int type,int slot){
        a.open("*/*",LIMIT[type],(data,name)->{
            String detail=Media.validate(type,data);
            if(type==PHOTO&&data.length==Halftone.PACKED){
                new PrintEditor(data,slot).open();return;
            }
            String message=detail+"\n"+size(data.length)+"    CRC  "+fmt("%08X",crc(data));
            a.confirm("校验通过",message,"选择写入位置",()->upload(type,slot,data,null));
        });
    }
    void project(byte[] data){
        if(!a.requireFiles())return;
        Card c=a.device;
        a.confirm("临时投屏","发送 "+size(data.length)+" 到相框。只保留最近一张临时照片，重启后清除，不写入 TF。","立即显示",()->
            a.transfer("正在投屏",()->{c.project(data,a::progress);return true;},done->{
                a.tell("已显示在相框，未保存到 TF");a.poll();
            }));
    }
    void upload(int t,int slot,byte[] data,byte[] jacket){
        if(!a.requireFiles())return;
        if(t==GAME&&data.length>=4&&data[3]=='2'&&a.state.firmware<0x40104){
            a.alert("需要卡片 4.1.4","当前固件仅支持 IGP1 游戏。");return;
        }
        if(t==PHOTO&&a.state.withoutCard()){project(data);return;}
        if(t==PHOTO&&data.length==Halftone.PACKED&&!a.state.canPrint()){
            a.alert("需要卡片 4.0.5","更新固件，或选择固定黑白格式再写入。");return;
        }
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
                +"，共 "+size(bytes)+(a.state.modernFiles()?"。传输时请勿拔卡。":"。旧版固件需要停留在空气主页。");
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


    void chooseLargeBook(android.net.Uri uri,String name){
        if(!a.requireFiles())return;
        Card c=a.device;
        a.run("正在校验原书",()->{
            try(InputStream in=a.getContentResolver().openInputStream(uri)){
                return Original.inspect(in,format(name));
            }
        },book->a.run("正在核对书架",c::list,index->{
            int slot=index.free(book.type);
            if(slot<0||index.cut()||index.books()>=128){
                a.alert("书架没有空位","每种格式最多 8 个传输位置。也可用读卡器拷入 BOOKS 文件夹。");return;
            }
            a.confirm("传送原书",name+"\n"+size(book.size)+"   →   "+file(book.type,slot)
                +"\n请保持应用在前台。大文件建议使用 Wi-Fi。","传到 TF 卡",()->
                a.transfer("分块写入 "+file(book.type,slot),()->{
                    try(InputStream in=a.getContentResolver().openInputStream(uri)){
                        c.uploadBook(in,book,slot,a::progress);
                    }
                    return true;
                },ok->{a.tell("原书已保存");a.catalog=null;if(a.tab==FILES)list();}));
        }));
    }
    void bookPage(){
        if(a.simulated)new Proof(a).reader();
        LinearLayout docs=a.panel(12);a.title(docs,"导入原书","EPUB / KINDLE");
        a.label(docs,"可导入未加密的 EPUB、MOBI、AZW3、AZW、PRC、PDB、HTML、FB2、DOCX、MD 和 TXT 文字书。",10);
        boolean fast=!a.simulated&&a.state.modernFiles()&&a.device!=null&&a.device.canPush();
        if(fast)a.btn(docs,"选择原书  ·  分块传输",true,()->a.chooseOriginal(this::chooseLargeBook));
        else a.btn(docs,"选择原书  ·  4 MiB 以内",true,()->a.open("*/*",LIMIT[10],(data,name)->{
            int type=format(name);Media.validate(type,data);
            if(a.simulated)a.alert(name,"文件头符合 "+EXT[type-10]+" 格式。连接设备后可将原件放入空位。");
            else upload(type,-1,data,null);
        }));
        a.label(docs,fast?"原书上限 512 MiB。长篇优先选 UTF-8 文本或分章 EPUB，其他格式仍有解码限制。":"大书请连接 4.0.15 以上固件，也可用读卡器复制到 BOOKS。",10);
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
            if(a.state.firmware>=0x40100){
                a.row(docs,"书封显示","跟随显示设置",()->a.select(TOOLS));
                grayTrial(docs,true);
            }else if(a.state.canGray()){
                TextView levels=a.action("封面灰阶",FG,SIGNAL,()->{
                    Air now=a.state;
                    if(!now.grayCover())return;
                    new AlertDialog.Builder(a).setTitle("封面灰阶 · 全刷")
                        .setSingleChoiceItems(Halftone.GRAY,now.bookGray()==3?-1:now.bookGray(),(dialog,which)->{
                            dialog.dismiss();
                            if(a.front&&!a.busy&&a.state.grayCover())a.command(23,which);
                        }).setNegativeButton("取消",null).show();
                });
                docs.addView(levels,a.fill(9));
                grayTrial(docs,true);
                a.refresh(()->{
                    Air now=a.state;
                    levels.setVisibility(now.grayCover()?View.VISIBLE:View.GONE);
                    levels.setText("封面灰阶  /  "+Halftone.PROOFS[now.bookGray()]);
                });
            }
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
        Picture p=decode(data,cover,crop);
        return new Art(p.w,p.h,Media.bits(p.argb,p.w,p.h,scatter));
    }
    static final class Picture {
        final int w,h;
        final int[] argb;
        Picture(int width,int height,int[] pixels){w=width;h=height;argb=pixels;}
    }
    static Picture decode(byte[] data,boolean cover,boolean crop)throws IOException{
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
        int k=source.getWidth()>=2*w&&source.getHeight()>=2*h?2:1;
        Bitmap out=Bitmap.createBitmap(ww*k,hh*k,Bitmap.Config.ARGB_8888);
        Canvas canvas=new Canvas(out);canvas.drawColor(Color.WHITE);
        int x=Math.round((ww-w)/2f),y=Math.round((hh-h)/2f);
        canvas.drawBitmap(source,null,new Rect(k*x,k*y,k*(x+w),k*(y+h)),new Paint(Paint.FILTER_BITMAP_FLAG));
        source.recycle();
        int[] argb=new int[ww*hh];
        if(k==1)out.getPixels(argb,0,ww,0,0,ww,hh);
        else{
            int[] pair=new int[4*ww];
            for(int j=0;j<hh;j++){
                out.getPixels(pair,0,2*ww,0,2*j,2*ww,2);
                Halftone.quarters(pair,argb,ww,j*ww);
            }
        }
        out.recycle();
        return new Picture(ww,hh,argb);
    }
    ImageView imageView(Art art,int h){
        ImageView preview=new ImageView(a);preview.setScaleType(ImageView.ScaleType.FIT_CENTER);
        preview.setImageBitmap(art.bitmap());preview.setMinimumHeight(a.dp(h));preview.setMaxHeight(a.dp(h));
        preview.setAdjustViewBounds(true);preview.setContentDescription("已转换的黑白图 "+art.w+" × "+art.h);
        preview.setBackgroundColor(SOFT);return preview;
    }
    void image(boolean isCover,int slot){
        a.open("image/*",18*1024*1024,(data,name)->{
            if(isCover){
                a.choices("封面效果",new String[]{"细腻扩散","黑白线稿"},
                    mode->a.run("制作书封",()->convert(data,true,false,mode==0),art->{cover=art;a.select(FILES);}));
                return;
            }
            a.run("正在读取图片",()->decode(data,false,false),pic->new PrintEditor(data,slot,pic).open());
        });
    }
    Spinner picker(LinearLayout panel,String name,String[] choices,int selected){
        LinearLayout line=a.stack(false);
        line.addView(a.text(name,14,FG,true),a.weighted());
        Spinner spinner=new Spinner(a);
        spinner.setContentDescription(name);
        spinner.setMinimumHeight(a.dp(48));
        spinner.setAdapter(new ArrayAdapter<>(a,android.R.layout.simple_spinner_dropdown_item,choices));
        spinner.setSelection(selected,false);
        if(a.getResources().getConfiguration().screenWidthDp<=360||a.getResources().getConfiguration().fontScale>1.12){
            TextView label=(TextView)line.getChildAt(0);
            line.removeView(label);
            panel.addView(label,a.fill(7));
            line.addView(spinner,new LinearLayout.LayoutParams(-1,-2));
        }else line.addView(spinner,new LinearLayout.LayoutParams(a.dp(184),-2));
        panel.addView(line,a.fill(3));
        return spinner;
    }
    LinearLayout editor(){
        LinearLayout ui=a.stack(true);int x=a.dp(20);
        ui.setPadding(x,a.dp(8),x,a.dp(12));
        return ui;
    }
    ScrollView scrolling(LinearLayout ui){
        ScrollView pane=new ScrollView(a);pane.addView(ui);return pane;
    }
    void grayTrial(LinearLayout pane,boolean book){
        if(a.simulated||!a.state.can16())return;
        TextView trial=a.action("试一次 16 灰",FG,SOFT,()->{
            Air seen=a.state;
            if(!a.needDevice()||!seen.trialReady())return;
            Card card=a.device;
            a.confirm(seen.fast16()?"仅试一次 16 灰快显":"仅预览一次 16 灰",
                (book?"当前封面":"当前照片")+"将使用实验波形多次全刷，可能产生残影或损伤屏幕。请在常温下保持 USB 供电，等画面稳定后再操作。不会改变日常设置。"+
                    (seen.fast16()?"如需先清屏，请改在卡片上选择。":""),
                "接受风险并预览",()->{
                    if(!a.front||a.busy||a.device!=card||!a.needDevice())return;
                    a.run("正在显示 16 灰，请保持 USB 供电",()->card.preview16(seen,Thread::sleep),last->{
                        if(a.device!=card)return;
                        a.sample(last,System.currentTimeMillis());a.refreshView.run();a.updateHeader();
                        a.tell(last.fast16()?"卡片已完成 16 灰快显":"卡片已完成一次 16 灰刷新");
                    });
                });
        });
        pane.addView(trial,a.fill(9));
        a.refresh(()->{
            Air now=a.state;
            boolean show=now.can16()&&(book?now.grayCover()&&now.bookGray()!=3:
                now.printPage()&&u(now.raw,76)>=2&&u(now.raw,76)<u(now.raw,77)&&now.frameGray()!=3);
            trial.setVisibility(show?View.VISIBLE:View.GONE);
            trial.setEnabled(now.trialReady());
            trial.setText(now.power?(book?"封面试一次 16 灰":"当前照片试一次 16 灰"):"16 灰需要 USB 供电");
        });
    }
    void editFrame(int chosen){
        Air air=a.state;
        if(!air.canPrint())return;
        if(a.simulated&&!air.printPage())a.command(1,0);
        else if(!air.printPage()){
            a.confirm("请先打开相框","调整会作用在当前照片上。","打开相框",()->a.command(1,0));return;
        }
        LinearLayout ui=editor();
        Spinner layout=picker(ui,"版式",Halftone.STYLE,chosen>=0?chosen:u(air.raw,133));
        Spinner gray=air.canGray()?picker(ui,"屏幕灰阶",Halftone.GRAY,air.frameGray()==3?0:air.frameGray()):null;
        Spinner mode=picker(ui,"黑白处理",Halftone.METHOD,u(air.raw,134));
        TextView note=a.label(ui,"应用后停止轮播，保留 TF 卡原图。",9);
        if(gray!=null){
            mode.setEnabled(air.frameGray()==0||air.frameGray()==3);
            gray.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){
                public void onItemSelected(AdapterView<?> parent,View view,int index,long id){
                    mode.setEnabled(index==0);
                    note.setText(index==0?"应用后停止轮播，保留 TF 卡原图。":
                        index==1?"适合插画和文字，渐变会分层。应用后全刷一次。":
                        "适合照片，平滑边缘，渐变保留细点。应用后全刷一次。");
                }
                public void onNothingSelected(AdapterView<?> parent){}
            });
        }
        new AlertDialog.Builder(a).setTitle("卡片上的画框").setView(scrolling(ui))
            .setNegativeButton("取消",null).setPositiveButton("应用",(d,n)->{
                if(!a.front||a.busy||!a.state.canPrint()||!a.state.printPage())return;
                int frame=layout.getSelectedItemPosition(),g=gray==null?0:gray.getSelectedItemPosition();
                if(g==0)a.command(21,frame*16+mode.getSelectedItemPosition());
                else if(a.state.canGray())a.command(23,16|(frame<<2)|g);
            }).show();
    }
    /** Decode on the I/O worker, coalesce slider changes and never export
     * a preview made with a previous selection. No Android network APIs. */
    final class PrintEditor {
        final byte[] data;
        final int index;
        final Picture[] sources=new Picture[2];
        int request;
        boolean visible;
        byte[] fileBytes,sourceTones;
        ImageView preview;
        TextView status,proof,export,send;
        SeekBar contrast;
        Spinner fit,method,storage,previewGray;
        AlertDialog dialog;
        final Runnable redraw=this::render;
        final byte[] masterTones;
        PrintEditor(byte[] bytes,int slot,Picture initial){
            data=bytes;index=slot;sources[0]=initial;masterTones=null;
        }
        // Both callers have validated the file and CRC. Preserve the original
        // quantised tones across successive edits on an already cropped print.
        PrintEditor(byte[] bytes,int slot)throws IOException{
            data=bytes;index=slot;masterTones=Halftone.unpack(bytes);
        }
        void open(){
            if(!a.front)return;
            LinearLayout ui=editor();
            preview=new ImageView(a);preview.setContentDescription("转换后的黑白照片");
            preview.setScaleType(ImageView.ScaleType.FIT_CENTER);preview.setBackgroundColor(SOFT);
            ui.addView(preview,new LinearLayout.LayoutParams(-1,a.dp(
                a.getResources().getConfiguration().screenHeightDp<735?164:214)));
            status=a.label(ui,"",8);
            proof=a.btn(ui,"对比效果",false,this::compare);
            fit=picker(ui,"取景",masterTones==null?new String[]{"完整照片","居中裁切"}:new String[]{"已固定画幅"},0);
            fit.setEnabled(masterTones==null);
            method=picker(ui,"黑白处理",Arrays.copyOfRange(Halftone.METHOD,1,5),masterTones==null?0:data[12]-1);
            storage=picker(ui,"格式",new String[]{"可调 · BKG4 · 188 KiB","快速 · BKG1 · 47 KiB"},masterTones!=null&&a.state.canPrint()?0:1);
            storage.setEnabled(a.state.canPrint());
            if(a.state.canPrint()){
                previewGray=picker(ui,"本地预览",Halftone.PROOFS,0);
                a.label(ui,"选「可调」可在本机预览四灰和 16 灰。预览用目标亮度，实际层次以屏幕为准。",7);
            }
            TextView caption=a.label(ui,"对比度  100%",6);
            contrast=new SeekBar(a);contrast.setMax(30);contrast.setProgress(10);
            contrast.setContentDescription("对比度");contrast.setMinimumHeight(a.dp(40));
            ui.addView(contrast,a.fill(2));
            export=a.btn(ui,"导出 BIN",false,()->{
                if(fileBytes!=null){
                    dialog.dismiss();
                    a.save(file(PHOTO,Math.max(0,index)),"application/octet-stream",fileBytes);
                }
            });
            if(!a.simulated&&a.state.modernFiles()&&!a.state.withoutCard())
                a.btn(ui,"仅投屏 · 不保存",false,()->{
                    if(fileBytes!=null){dialog.dismiss();project(fileBytes);}
                });
            if(!a.simulated)send=a.btn(ui,a.state.withoutCard()?"临时投屏":"保存到 TF 卡",true,()->{
                if(fileBytes!=null){dialog.dismiss();upload(PHOTO,index,fileBytes,null);}
            });
            dialog=new AlertDialog.Builder(a).setTitle("相片预览").setView(scrolling(ui))
                .setNegativeButton("取消",null).create();
            dialog.setOnDismissListener(d->{visible=false;request++;a.main.removeCallbacks(redraw);});
            dialog.show();visible=true;
            AdapterView.OnItemSelectedListener listener=new AdapterView.OnItemSelectedListener(){
                public void onItemSelected(AdapterView<?> host,View v,int pos,long id){schedule();}
                public void onNothingSelected(AdapterView<?> host){}
            };
            fit.setOnItemSelectedListener(listener);method.setOnItemSelectedListener(listener);
            storage.setOnItemSelectedListener(listener);
            if(previewGray!=null)previewGray.setOnItemSelectedListener(listener);
            contrast.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener(){
                public void onProgressChanged(SeekBar bar,int pos,boolean user){
                    caption.setText("对比度  "+(50+5*pos)+"%");schedule();
                }
                public void onStartTrackingTouch(SeekBar bar){}
                public void onStopTrackingTouch(SeekBar bar){}
            });
            schedule();
        }
        Bitmap proofBitmap(byte[] dots,int availableW,int availableH){
            double scale=Math.min(1,Math.min(availableW/480.,availableH/800.));
            int width=Math.max(1,(int)Math.round(scale*480)),height=Math.max(1,(int)Math.round(scale*800));
            return Bitmap.createBitmap(Halftone.previewPixels(dots,width,height),width,height,Bitmap.Config.ARGB_8888);
        }
        void compare(){
            if(!visible||sourceTones==null||!a.front)return;
            final byte[] master=sourceTones;
            final int pending=request;
            a.enable(proof,false);
            proof.setText("正在准备四种效果…");
            a.worker.submit(()->{
                Bitmap[] frames=new Bitmap[4];
                try{
                    for(int k=0;k<frames.length;k++){
                        byte[] data=Halftone.raster(master,480,800,k+1);
                        frames[k]=proofBitmap(data,240,400);
                    }
                }catch(Exception e){
                    a.main.post(()->{
                        if(visible&&!a.destroyed&&pending==request){ready(true);a.tell(a.reason(e));}
                    });
                    return;
                }
                a.main.post(()->{
                    if(!visible||a.destroyed||pending!=request||!a.front){
                        for(Bitmap bmp:frames)bmp.recycle();
                        if(visible&&!a.destroyed&&pending==request)ready(true);
                        return;
                    }
                    ready(true);chooseProof(frames);
                });
            });
        }
        void chooseProof(Bitmap[] frames){
            LinearLayout ui=editor();
            AlertDialog picker=new AlertDialog.Builder(a).setTitle("四种黑白效果")
                .setView(scrolling(ui)).setNegativeButton("返回",null).create();
            int gap=a.dp(5),selected=method.getSelectedItemPosition();
            int height=Math.max(116,Math.min(212,a.getResources().getConfiguration().screenHeightDp/4));
            for(int y=0;y<2;y++){
                LinearLayout row=a.stack(false);row.setBaselineAligned(false);
                for(int x=0;x<2;x++){
                    final int k=2*y+x;
                    if(x!=0)row.addView(new Space(a),new LinearLayout.LayoutParams(2*gap,0));
                    LinearLayout tile=a.stack(true);
                    tile.setPadding(gap,gap,gap,gap);
                    tile.setBackground(a.solid(k==selected?SIGNAL:SOFT,k==selected?FG:LINE));
                    ImageView picture=new ImageView(a);a.quiet(picture);
                    picture.setScaleType(ImageView.ScaleType.FIT_CENTER);
                    picture.setImageBitmap(frames[k]);
                    tile.addView(picture,new LinearLayout.LayoutParams(-1,a.dp(height)));
                    String caption=Halftone.METHOD[k+1];
                    TextView label=a.text(caption,14,FG,true);label.setGravity(Gravity.CENTER);
                    label.setMinHeight(a.dp(28));
                    tile.addView(label,a.fill(3));
                    tile.setContentDescription("选用"+caption);
                    tile.setSelected(k==selected);tile.setFocusable(true);
                    tile.setOnClickListener(v->{
                        if(!a.front||!visible)return;
                        picker.dismiss();
                        if(previewGray!=null)previewGray.setSelection(0);
                        if(selected!=k){method.setSelection(k);schedule();}
                    });
                    row.addView(tile,a.weighted());
                }
                ui.addView(row,a.fill(9));
            }
            picker.show();
        }
        void ready(boolean yes){
            proof.setText("对比效果");
            a.enable(export,yes);a.enable(proof,yes);
            if(send!=null)a.enable(send,yes);
        }
        void schedule(){
            if(!visible||a.destroyed)return;
            if(previewGray!=null){
                boolean useGray=storage.getSelectedItemPosition()==0;
                previewGray.setEnabled(useGray);
                if(!useGray)previewGray.setSelection(0);
            }
            request++;ready(false);fileBytes=sourceTones=null;status.setText("正在转换…");
            a.main.removeCallbacks(redraw);
            a.main.postDelayed(redraw,90);
        }
        void render(){
            if(!visible||a.destroyed)return;
            final int id=request,which=fit.getSelectedItemPosition(),m=1+method.getSelectedItemPosition();
            final int value=50+5*contrast.getProgress();
            final boolean packed=storage.getSelectedItemPosition()==0;
            final int level=packed&&previewGray!=null?Math.max(0,previewGray.getSelectedItemPosition()):0;
            final int pw=preview.getWidth()>0?preview.getWidth():480;
            final int ph=preview.getHeight()>0?preview.getHeight():preview.getLayoutParams().height;
            a.worker.submit(()->{
                try{
                    byte[] tones;
                    if(masterTones!=null)tones=Halftone.adjust(masterTones,value);
                    else{
                        if(sources[which]==null)sources[which]=decode(data,false,which!=0);
                        tones=Halftone.luma(sources[which].argb,value);
                    }
                    byte[] encoded=packed?Halftone.pack(tones,m):Media.photo(Halftone.raster(tones,480,800,m));
                    byte[] master=packed?Halftone.unpack(encoded):tones;
                    Bitmap bitmap=proofBitmap(level==0?Halftone.preview(encoded):Halftone.grayProof(master,level),pw,ph);
                    a.main.post(()->{
                        if(!visible||a.destroyed||id!=request){bitmap.recycle();return;}
                        preview.setImageBitmap(bitmap);fileBytes=encoded;sourceTones=master;
                        preview.setContentDescription("本地预览 · "+Halftone.PROOFS[level]);
                        status.setText(Halftone.PROOFS[level]+"  /  480 × 800  /  "+size(encoded.length));ready(true);
                    });
                }catch(Exception e){
                    a.main.post(()->{if(visible&&id==request&&!a.destroyed)status.setText(a.reason(e));});
                }
            });
        }
    }
    void artDialog(Art art,String title){
        new AlertDialog.Builder(a).setTitle(title).setView(imageView(art,302)).setPositiveButton("关闭",null).show();
    }
}
