/* Authoritative STT and public answer text, read only in the active route. */
static bool xresetting;
static reply_text_t *story,*heard;
static void xclear_story(void){
    unsigned f=rtos_enter_critical();xresetting=true;xsent=(voice_receipt_t){0};xsummary=(voice_turn_t){0};rtos_exit_critical(f);
    if(heard)mbedtls_platform_zeroize(heard,sizeof(*heard));
    if(story)mbedtls_platform_zeroize(story,sizeof(*story));
    f=rtos_enter_critical();xresetting=false;rtos_exit_critical(f);
    xrevision_bump();
}
static void xcopy_text(reply_text_t *dst,const char *text,bool replace)
{
    char part[121];
    while(*text){
        size_t k=utf8_prefix(text,sizeof part-1);
        if(!k)break;
        memcpy(part,text,k);part[k]=0;text+=k;
        unsigned f=rtos_enter_critical();
        if(replace){
            dst->used=dst->cols=dst->lines=0;
            dst->clipped=dst->newline=false;
            replace=false;
        }
        reply_append(dst,part);
        rtos_exit_critical(f);
        if(dst->clipped)break;
    }
    mbedtls_platform_zeroize(part,sizeof part);
}
#include "xz_stream.inc"
static bool xlisten_reply(xclient_t*c)
{
    xspeaker_t speaker={0};
    xstream_t *stream=psram_zalloc(sizeof *stream);
    if(!stream)return xfail(14);
    c->answer_window=true;
    xprogress(CHAT_WAIT);
    bool stop=false,failed=false,audio=false;
    uint32_t stop_time=0;
    uint32_t start=rtos_get_time(),last=start;
    while(xalive() && rtos_get_time()-start<120000 && rtos_get_time()-last<25000){
        /* In MQTT mode the separate UDP stream can trail the stop event. */
        if(stop&&(!c->mqtt||rtos_get_time()-stop_time>=350))break;
        /* A text-only gateway may end with an explicit llm/done. Leave
         * a grace interval for the first TTS message or audio packet. */
        if(stream->text_ended && !stream->saw_start &&
           (uint32_t)(rtos_get_time()-stream->ended_at)>=2400u){stop=true;break;}
        unsigned n=0;
        int type=xnext(c,&n);
        if(type<0)break;
        if(!type)continue;
        last=rtos_get_time();
        if(type==2){
            stream->saw_start=true;audio=true;xstat.out_frames++;xspeaker_feed(&speaker,c,n);
            if(!story->lines && voice_state()==VOICE_PLAYING)xprogress(CHAT_AUDIO);
            continue;
        }
        cJSON *root=cJSON_Parse(c->buf);
        if(root)failed=!xprocess_message(stream,c,root,&stop);
        cJSON_Delete(root);
        if(failed)break;
        if(stop&&!stop_time)stop_time=last;
    }
    c->answer_window=false;
    if(!failed && stream->text_ended && !stream->saw_start)stop=true;
    xwipe(stream,sizeof *stream);
    xspeaker_close(&speaker,stop&&!failed);
    if(failed){
        unsigned f=rtos_enter_critical();
        if(story->lines)story->clipped=true;
        rtos_exit_critical(f);
        return xfail(39);
    }
    if(cancelled())return false;
    if(!story->lines){
        if(xstat.played)xcopy_text(story,"仅收到语音回复",false);
        else if(stop && audio && !voice_speaker_enabled())xcopy_text(story,"本轮已静音，云端未返回文字回答",false);
        else return xfail(stop?40:38);
    }
    if(!stop){
        unsigned f=rtos_enter_critical();story->clipped=true;rtos_exit_critical(f);
    }
    xrevision_bump();
    return true;
}
static bool can_view_dialog(int v)
{
    return !xresetting && route==XIAOZHI && !bridge.address.sin_port &&
        (v==VOICE_THINKING || v==VOICE_TEXT || v==VOICE_PLAYING || v==VOICE_FOLLOW || v==VOICE_DONE ||
         (v==VOICE_ERROR && (xsent.valid || (heard&&heard->lines) || (story&&story->lines))));
}
voice_turn_t voice_turn_info(void)
{
    unsigned f=rtos_enter_critical();
    voice_turn_t out=can_view_dialog(voice_state())?xsummary:(voice_turn_t){0};
    rtos_exit_critical(f);
    return out;
}
bool voice_receipt(voice_receipt_t *out)
{
    if(!out)return false;
    unsigned f=rtos_enter_critical();
    *out=can_view_dialog(voice_state())?xsent:(voice_receipt_t){0};
    rtos_exit_critical(f);
    return out->valid;
}
unsigned voice_pages(void){
    unsigned f=rtos_enter_critical();
    int v=voice_state();
    unsigned result=can_view_dialog(v)?
        reply_combined_pages(heard?heard->lines:0,story&&story->lines?story->lines:(v==VOICE_THINKING || v==VOICE_ERROR || v==VOICE_PLAYING || xsent.valid || (heard && heard->lines))?1:0):0;
    rtos_exit_critical(f);
    return result;
}
unsigned voice_heard_rows(void){
    unsigned f=rtos_enter_critical();
    int v=voice_state();
    unsigned n=heard && can_view_dialog(v)?heard->lines:0;
    rtos_exit_critical(f);
    return n;
}
void voice_heard_line(unsigned index,char *out,size_t size){
    if(!out||!size)return;
    unsigned f=rtos_enter_critical();
    int v=voice_state();
    bool readable=heard&&can_view_dialog(v);
    const char *line=readable&&index<heard->lines?heard->row[index]:"";
    size_t n=utf8_prefix(line,size-1);
    memcpy(out,line,n);out[n]=0;
    rtos_exit_critical(f);
}
bool voice_text_line(unsigned index,char *out,size_t size){
    if(!out||!size)return false;
    unsigned f=rtos_enter_critical();
    int v=voice_state();
    bool readable=story&&can_view_dialog(v);
    const char *line=readable&&index<story->lines?story->row[index]:"";
    size_t n=utf8_prefix(line,size-1);
    memcpy(out,line,n);out[n]=0;
    bool clipped=readable&&story->clipped;
    rtos_exit_critical(f);
    return clipped;
}
