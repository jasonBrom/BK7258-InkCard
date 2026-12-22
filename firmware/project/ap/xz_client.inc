/* Device-facing configuration only. Firmware downloads are deliberately ignored. */
static bool xchallenge;
static uint32_t xissued;
static int xpost(xclient_t*c,bool activate)
{
    if(!xopen(&c->t,XZ_HOST,443))return 0;
    int b=snprintf(c->buf,X_CAP,"{\"version\":2,\"language\":\"zh-CN\",\"flash_size\":8388608,"
        "\"mac_address\":\"%s\",\"uuid\":\"%s\",\"chip_model_name\":\"bk7258\","
        "\"chip_info\":{\"cores\":2},\"application\":{\"name\":\"InkCard\",\"version\":\"" XZ_VERSION "\"},"
        "\"display\":{\"monochrome\":true,\"width\":480,\"height\":800},"
        "\"board\":{\"type\":\"inkcard-bk7258\",\"name\":\"inkcard-bk7258\",\"mac\":\"%s\"},"
        "\"protocol\":{\"features\":{\"mcp\":true,\"mcp_20260728\":true,\"udp_probe\":false,\"aec\":false,\"glyph_push\":false}}}",
        c->mac,c->uuid,c->mac);
    if(activate){strcpy(c->buf,"{}");b=2;}
    int n=snprintf(c->tx,X_CAP,"POST /xiaozhi/ota/%s HTTP/1.1\r\nHost: " XZ_HOST "\r\n"
        "Device-Id: %s\r\nClient-Id: %s\r\nActivation-Version: 1\r\nUser-Agent: inkcard-bk7258/" XZ_VERSION
        "\r\nAccept-Language: zh-CN\r\nContent-Type: application/json\r\nContent-Length: %d\r\n"
        "Accept-Encoding: identity\r\nConnection: close\r\n\r\n%s",activate?"activate":"",c->mac,c->uuid,b,c->buf);
    if(n<1||n>=X_CAP||!xsend(&c->t,c->tx,n))return 0;
    int status=xhttp(c,NULL);
    xclose(&c->t);
    return status;
}
static int xconfig(xclient_t*c)
{
    if(xchallenge && rtos_get_time()-xissued<120000){
        int rc=xpost(c,true);
        if(rc==202 && xstat.code[0])return VOICE_BIND;
        if(!rc)return VOICE_ERROR;
        xchallenge=false;
    }
    xchallenge=false;
    if(xpost(c,false)!=200){xfail(10);return VOICE_ERROR;}
    cJSON *root=cJSON_Parse(c->buf);
    if(!root){xfail(11);return VOICE_ERROR;}
    cJSON *act=xget(root,"activation"),*ws=xget(root,"websocket"),*mq=xget(root,"mqtt");
    cJSON *stamp=xget(xget(root,"server_time"),"timestamp");
    if(cJSON_IsNumber(stamp)&&stamp->valuedouble>=1797552000000.0&&stamp->valuedouble<4102444800000.0)
        xday=xepoch_day((uint32_t)(stamp->valuedouble/1000));
    int result=VOICE_ERROR;
    xstat.flags=(xstat.flags&128)|(ws?1:0)|(mq?2:0)|(act?4:0)|(xday?8:0);
    if(act){
        const char *code=xstr(act,"code");
        if(code && strlen(code)==6 && strspn(code,"0123456789")==6){
            memcpy(xstat.code,code,7);xissued=rtos_get_time();
            xchallenge=xstr(act,"challenge")!=NULL;
            result=VOICE_BIND;
        }else xfail(12);
    }else{
        memset(xstat.code,0,sizeof xstat.code);
        if(xstart(c,ws,mq))result=VOICE_READY;
        else xfail(13);
    }
    cJSON_Delete(root);
    mbedtls_platform_zeroize(c->buf,sizeof c->buf);
    mbedtls_platform_zeroize(c->tx,sizeof c->tx);
    return result;
}
#include "dialog.inc"
static int xturn(void)
{
    bool probe=xprobe||(!xknown&&!woke);
    round_count=elapsed_first=elapsed_encode=0;
    xclear_story();
    xstat.text_lines=xstat.heard_lines=0;
    bk_pm_module_vote_cpu_freq(PM_DEV_ID_DECODER, PM_CPU_FRQ_480M);
    xstat.played=xstat.play_samples=xstat.play_fault=0;
    xstat.flags=xstat.http=xstat.error=xstat.in_frames=xstat.out_frames=0;xstat.tls=0;
    xprogress(CHAT_LINK);xphase(X_CONNECT);
    publish(VOICE_THINKING);
    xclient_t *c=psram_zalloc(sizeof(*c));
    int result=VOICE_ERROR;
    if(!c){xfail(14);goto finish;}
    c->t.fd=c->udp=-1;
    mbedtls_aes_init(&c->aes);
    if(!xid(c)||((probe||!xknown)&&!xopus(c,true,NULL,0)))goto finish;
    if(probe)BK_LOGI("ink","XZ codec self-check passed\r\n");
    if(probe){
        result=xconfig(c);
        xknown=result==VOICE_READY;
    }else if(!cancelled())result=xdialog(c);
    if(xalive()&&c->mqtt&&c->sid[0])xcmd(c,"\"type\":\"goodbye\"");
finish:
    if(c){
        if(c->udp>=0)lwip_close(c->udp);
        xclose(&c->t);
        mbedtls_aes_free(&c->aes);
        xwipe(c,sizeof(*c));
    }
    bk_pm_module_vote_cpu_freq(PM_DEV_ID_DECODER, PM_CPU_FRQ_DEFAULT);
    if(cancelled()){xphase(X_IDLE);return VOICE_IDLE;}
    if(result==VOICE_ERROR){
        char why[56];
        snprintf(why,sizeof why,"X%02u  HTTP %u",xstat.error,xstat.http);
        set_answer(why);xphase(X_ERROR);
    }else if(result==VOICE_BIND){set_answer(xstat.code);xphase(X_BIND);}
    else if(result==VOICE_READY)xphase(X_READY);
    else if(result==VOICE_QUIET)xphase(X_QUIET);
    else {
        xstat.heard_lines=heard?heard->lines:0;
        xstat.text_lines=story?story->lines:0;
        BK_LOGI("ink","XZ text rows=%u sent=%u rx=%u queued=%u audio_error=%u\r\n",xstat.text_lines,xstat.in_frames,xstat.out_frames,xstat.played,xstat.play_fault);
        xphase(X_DONE);
    }
    BK_LOGI("ink","XZ state=%u status=%u stage=%u tls=%d capabilities=%u\r\n",
            xstat.phase,xstat.http,xstat.error,xstat.tls,xstat.flags);
    return result;
}
