/* Status labels are local UI strings. They never display chain of thought,
 * untrusted action names, JSON arguments or tool responses. */
static const char *chat_hint(unsigned activity)
{
    switch(activity){
    case CHAT_LINK:return "正在连接";
    case CHAT_SENDING:return "正在发送";
    case CHAT_WAIT:return "等待语音识别";
    case CHAT_REASON:return "正在思考";
    case CHAT_WEATHER:return "正在查询天气";
    case CHAT_SEARCH:return "正在检索";
    case CHAT_TOOLS:return "正在调用工具";
    case CHAT_ENV:return "正在读取本机环境";
    case CHAT_AUDIO:return "正在播放语音";
    case CHAT_REPLY:return "正在接收回答";
    default:return "等待回答";
    }
}
static void chat_state_mark(int x,int y,unsigned stage,int size,int right_edge)
{
    unsigned id;
    switch(stage){
    case CHAT_LINK:id=5;break;
    case CHAT_WAIT:id=2;break;
    case CHAT_REASON:id=SYMBOL_BULB;break;
    case CHAT_WEATHER:id=SYMBOL_PARTIAL;break;
    case CHAT_SEARCH:id=SYMBOL_SEARCH;break;
    case CHAT_TOOLS:id=8;break;
    case CHAT_ENV:id=0;break;
    default:id=UINT32_MAX;break;
    }
    if(id<COUNT(symbols))symbol(x,y,id,true);
    else hatch(x+2,y-8,20,16);
    text_box(x+34,y,chat_hint(stage),size,0,true,right_edge-x-34);
}
/* This is device-side evidence of a successful send, not text from the model.
 * Keep all answer lines; only use the larger strip in spare space. */
static void chat_receipt(const voice_receipt_t *a,bool compact)
{
    char temperature[16],humidity[16],index[16],label[72];
    unsigned t=(unsigned)(a->temp10<0?-a->temp10:a->temp10);
    snprintf(temperature,sizeof temperature,"%s%u.%u",a->temp10<0?"-":"",t/10,t%10);
    snprintf(humidity,sizeof humidity,"%u.%u",a->rh10/10,a->rh10%10);
    if(a->index10==UINT16_MAX)snprintf(index,sizeof index,"--");
    else snprintf(index,sizeof index,"%u.%u",a->index10/10,a->index10%10);
    if(compact){
        snprintf(label,sizeof label,"%s  %s°C  %s%%  IAQ %s",a->held?"上次值":"本机已发",temperature,humidity,index);
        text_box(28,694,label,24,0,true,424);
        return;
    }
    box(28,544,424,2);
    tab(28,544,133,34,9);
    put(93,561,"本机已发送",24,1,false);
    snprintf(label,sizeof label,a->held?"沿用 %u 秒前读数":"采样后 %u 秒发出",(unsigned)a->age_s);
    text_box(452,563,label,24,2,true,280);
    box(166,596,1,62);box(313,596,1,62);
    put(95,605,"温度 °C",24,1,true);
    put(240,605,"湿度 %",24,1,true);
    put(385,605,a->smoothed?"IAQ 平滑":"IAQ",24,1,true);
    text_box(95,642,temperature,32,1,true,132);
    text_box(240,642,humidity,32,1,true,132);
    text_box(385,642,index,32,1,true,132);
}
static void text_answer(unsigned pages,int v)
{
    char linebuf[REPLY_BYTES],label[56];
    unsigned page=s->reply_page<pages?s->reply_page:0;
    bool ongoing=v==VOICE_TEXT || v==VOICE_THINKING || v==VOICE_PLAYING,cut=false;
    unsigned heard=voice_heard_rows(), top=page*REPLY_LINES;
    unsigned split=heard?heard:1, first=reply_start_row(heard);
    unsigned progress=voice_progress();
    voice_turn_t turn=voice_turn_info();
    tab(28,101,141,40,10);
    put(97,121,top<split?"小智听到":"小智回答",24,1,false);
    snprintf(label,sizeof label,"%s    %u / %u",voice_speaker_enabled()?"有声":"静音",page+1,pages);
    text_box(452,121,label,24,2,true,252);
    box(28,156,424,2);
    bool inline_status=false,compact=false;
    unsigned occupied=0;
    for(unsigned i=0;i<REPLY_LINES;i++){
        unsigned row_no=top+i;
        int y=187+36*i;
        if(row_no<first)occupied=i+1;
        if(row_no<split){
            if(heard){
                voice_heard_line(row_no,linebuf,sizeof linebuf);
                left(36,y,linebuf);
            }else left(36,y,ongoing?"等待识别原文":"云端未返回识别文字");
        }else if(row_no<first){
            if(i+1<REPLY_LINES){
                box(28,y-9,6,18);
                put(46,y,"小智回答",24,0,true);
                if(turn.tools){
                    char marks[48]="";
                    if(turn.tools&(1u<<CHAT_WEATHER))strcat(marks,"天气");
                    if(turn.tools&(1u<<CHAT_SEARCH))strcat(marks,"  检索");
                    if(turn.tools&(1u<<CHAT_ENV))strcat(marks,"  本机");
                    if(!marks[0] && (turn.tools&(1u<<CHAT_TOOLS)))strcat(marks,"工具");
                    const char *p=marks+strspn(marks," ");
                    box(158,y,279-width(p,24),2);put(452,y,p,24,2,true);
                }else box(158,y,294,2);
            }
        }else{
            cut=voice_text_line(row_no-first,linebuf,sizeof linebuf);
            if(linebuf[0] || row_no==first)occupied=i+1;
            if(linebuf[0])left(36,y,linebuf);
            else if(row_no==first && v==VOICE_ERROR)left(36,y,"暂未收到回答");
            else if(row_no==first && ongoing){
                chat_state_mark(36,y,progress,24,452);
                inline_status=true;
            }else if(row_no==first)left(36,y,"未收到文字回答");
        }
    }
    voice_receipt_t sent;
    if(page+1==pages && voice_receipt(&sent)){
        if(occupied<=10)chat_receipt(&sent,false);
        else if(!ongoing && v!=VOICE_ERROR && !cut){chat_receipt(&sent,true);compact=true;}
    }
    if((v==VOICE_DONE || v==VOICE_FOLLOW) && turn.first && !compact && !cut){
        /* Measured from the end of the upload to public text. This does
         * not include panel latency or local ASR heard-line previews. */
        unsigned tenths=turn.first_ms/100u+(turn.first_ms%100u>=50u);
        if(!tenths)snprintf(label,sizeof label,"首段文字不足 0.1 秒");
        else if(tenths>999u)snprintf(label,sizeof label,"首段文字等待超过 99 秒");
        else snprintf(label,sizeof label,"发送后 %u.%u 秒收到首段",tenths/10,tenths%10);
        pair_text(28,452,694,label,24,pages>1?(page?"长下看原文":"长下到末页"):"",24,true);
    }
    if(ongoing){
        if(!inline_status)chat_state_mark(28,694,progress,24,288);
        if(pages>1)put(452,694,s->reply_pinned?"已停留":"跟随更新",24,2,true);
        hints(pages>1?"上下翻页  长下首尾":"长按返回","中键取消");
    }else if(v==VOICE_ERROR){
        pair_text(28,452,694,cut?"回答中断，已保留收到的文字":"连接中断，识别原文已保留",24,"",24,true);
        hints(pages>1?"上下翻页  长下首尾":"长按返回","中键重试");
    }else if(v==VOICE_FOLLOW)hints(pages>1?"上下翻页  绿灯追问":"绿灯可追问","中键结束");
    else {
        if(cut&&page+1==pages)right(696,"回答未完整接收");
        hints(pages>1?"上下翻页  长下首尾":"长按返回","中键再问");
    }
}
