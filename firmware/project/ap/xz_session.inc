static cJSON *xget(cJSON *v,const char *key){return v?cJSON_GetObjectItemCaseSensitive(v,key):NULL;}
static const char *xstr(cJSON*v,const char*k){
    cJSON *a=xget(v,k);return cJSON_IsString(a)&&a->valuestring&&a->valuestring[0]?a->valuestring:NULL;
}
static unsigned xbe16(const unsigned char*p){return (p[0]<<8)|p[1];}
static uint32_t xbe32(const unsigned char*p){return ((uint32_t)xbe16(p)<<16)|xbe16(p+2);}
static void xp16(unsigned char*p,unsigned n){p[0]=n>>8;p[1]=n;}
static void xp32(unsigned char*p,uint32_t n){xp16(p,n>>16);xp16(p+2,n);}
static bool xclean(const char*s,size_t cap){
    if(!s||!*s||strlen(s)>=cap)return false;
    for(;*s;s++)if((unsigned char)*s<32||*s==127)return false;
    return true;
}
static bool xauthority(xclient_t*c,const char*s,int port){
    const char *sep=strchr(s,':');size_t n=sep?(size_t)(sep-s):strlen(s);
    if(!n||n>=sizeof c->host)return false;
    if(sep){
        if(!sep[1]||strlen(sep+1)>5||strspn(sep+1,"0123456789")!=strlen(sep+1))return false;
        port=atoi(sep+1);
    }
    if(port<1||port>65535)return false;
    memcpy(c->host,s,n);c->host[n]=0;c->port=port;
    if(strspn(c->host,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.")!=n)return false;
    return (n>13&&!strcasecmp(c->host+n-13,".tenclass.net"))||
           (n>11&&!strcasecmp(c->host+n-11,".xiaozhi.me"))||!strcasecmp(c->host,"xiaozhi.me");
}
static bool xws_open(xclient_t*c,cJSON*ws){
    const char *url=xstr(ws,"url"),*tok=xstr(ws,"token");
    if(!url||strncmp(url,"wss://",6)||!xclean(url,700)||(tok&&!xclean(tok,2048)))return xfail(20);
    const char *path=strchr(url+6,'/');
    char auth[144];
    if(!path||path-url-6>=sizeof auth||strlen(path)>=sizeof c->path||strchr(path,' '))return xfail(20);
    memcpy(auth,url+6,path-url-6);auth[path-url-6]=0;
    if(!xauthority(c,auth,443))return xfail(20);
    cJSON *v=xget(ws,"version");c->protocol=cJSON_IsNumber(v)?v->valueint:1;
    if(c->protocol<1||c->protocol>3)return xfail(20);
    unsigned char key[32],digest[20],encoded[48],rnd[16];char sum[72];size_t len=0;
    if(xrng(NULL,rnd,16)||mbedtls_base64_encode(key,sizeof key,&len,rnd,16))return xfail(21);
    key[len]=0;
    int n=snprintf(sum,sizeof sum,"%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11",key);
    if(mbedtls_sha1((unsigned char*)sum,n,digest)||
       mbedtls_base64_encode(encoded,sizeof encoded,&len,digest,20))return xfail(21);
    encoded[len]=0;
    n=snprintf(c->tx,X_CAP,"GET %s HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
      "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\nProtocol-Version: %u\r\nDevice-Id: %s\r\n"
      "Client-Id: %s\r\n%s%s%s%s\r\n",path,auth,key,c->protocol,c->mac,c->uuid,
      tok?"Authorization: ":"",tok&&!strchr(tok,' ')?"Bearer ":"",tok?tok:"",tok?"\r\n":"");
    if(n<=0||n>=X_CAP||!xopen(&c->t,c->host,c->port)||!xsend(&c->t,c->tx,n))return false;
    if(xhttp(c,(char*)encoded)!=101)return xfail(22);
    return true;
}
static bool xws_send(xclient_t*c,unsigned op,const void *p,unsigned len){
    if(len>X_CAP-12)return false;
    unsigned char *b=(unsigned char*)c->tx;
    unsigned h=len<126?2:4;
    b[0]=128|op;b[1]=128|(len<126?len:126);if(h==4)xp16(b+2,len);
    if(xrng(NULL,b+h,4))return false;
    for(unsigned i=0;i<len;i++)b[h+4+i]=((const unsigned char*)p)[i]^b[h+(i&3)];
    return xsend(&c->t,b,h+4+len);
}
#include "xz_frames.inc"
/* MQTT 3.1.1 control plane, TLS-only. The service automatically routes replies. */
static unsigned xfield(unsigned char*p,const char*s){
    unsigned n=strlen(s);xp16(p,n);memcpy(p+2,s,n);return n+2;
}
static bool xmq_send(xclient_t*c,unsigned type,unsigned len){
    unsigned char h[5]={type};int k=1;
    unsigned n=len;
    do{unsigned r=n%128;n/=128;h[k++]=r|(n?128:0);}while(n&&k<5);
    return xsend(&c->t,h,k)&&xsend(&c->t,c->tx,len);
}
static bool xmq_open(xclient_t*c,cJSON*mq){
    const char*ep=xstr(mq,"endpoint"), *id=xstr(mq,"client_id"),*u=xstr(mq,"username"),
          *pass=xstr(mq,"password"),*topic=xstr(mq,"publish_topic");
    if(!xclean(ep,140)||!xclean(id,1024)||!xclean(u,2048)||!xclean(pass,2048)||
       !xclean(topic,sizeof c->topic)||!xauthority(c,ep,8883))return xfail(25);
    if(!xopen(&c->t,c->host,c->port))return false;
    c->mqtt=true;
    strcpy(c->topic,topic);
    unsigned char *b=(unsigned char*)c->tx;
    unsigned pos=xfield(b,"MQTT");b[pos++]=4;b[pos++]=0xc2;xp16(b+pos,240);pos+=2;
    pos+=xfield(b+pos,id);pos+=xfield(b+pos,u);pos+=xfield(b+pos,pass);
    unsigned n=0;
    if(!xmq_send(c,16,pos)||xmq_read(c,&n,10000)!=3)return xfail(26);
    return true;
}
static bool xtext(xclient_t*c,const char*s){
    if(!c->mqtt)return xws_send(c,1,s,strlen(s));
    unsigned n=xfield((unsigned char*)c->tx,c->topic);
    if(n+strlen(s)>X_CAP)return false;
    memcpy(c->tx+n,s,strlen(s));return xmq_send(c,48,n+strlen(s));
}
static int xreceive(xclient_t*c,unsigned*size,unsigned ms){
    return c->mqtt?xmq_read(c,size,ms):xws_read(c,size,ms);
}
static bool xhex(uint8_t*out,const char*s){
    if(!s||strlen(s)!=32)return false;
    for(int i=0;i<16;i++){
        int a=digit(s[2*i]),b=digit(s[2*i+1]);
        if(a<0||b<0)return false;
        out[i]=16*a+b;
    }
    return true;
}
static bool xudp_open(xclient_t*c,cJSON*u){
    const char *host=xstr(u,"server");cJSON*port=xget(u,"port");
    uint8_t key[16]={0};
    if(!xclean(host,128)||!cJSON_IsNumber(port)||!xhex(c->nonce,xstr(u,"nonce"))||
       !xhex(key,xstr(u,"key")))return xfail(27);
    int rc=mbedtls_aes_setkey_enc(&c->aes,key,128);mbedtls_platform_zeroize(key,sizeof key);
    if(rc)return xfail(27);
    struct sockaddr_in a;
    if(!xresolve(host,port->valueint,&a))return false;
    c->udp=lwip_socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    unsigned long nb=1;
    if(c->udp<0||lwip_connect(c->udp,(struct sockaddr*)&a,sizeof a)||lwip_ioctl(c->udp,FIONBIO,&nb))return xfail(28);
    return true;
}
static bool xxor(xclient_t*c,uint8_t*hdr,const uint8_t*src,uint8_t*dest,unsigned len){
    size_t offset=0;unsigned char nonce[16],stream[16]={0};
    memcpy(nonce,hdr,16);
    return !mbedtls_aes_crypt_ctr(&c->aes,len,&offset,nonce,stream,src,dest);
}
static bool xaudio(xclient_t*c,uint8_t*data,unsigned len){
    uint8_t*b=c->packet;
    if(!len||len>X_AUDIO)return false;
    if(c->mqtt){
        memcpy(b,c->nonce,16);xp16(b+2,len);xp32(b+8,c->seq*60);xp32(b+12,++c->seq);
        return xxor(c,b,data,b+16,len)&&lwip_send(c->udp,b,len+16,0)==(int)(len+16);
    }
    unsigned h=c->protocol==2?16:c->protocol==3?4:0;
    memset(b,0,h);
    if(h==16){xp16(b,2);xp32(b+12,len);}
    if(h==4)xp16(b+2,len);
    memcpy(b+h,data,len);
    return xws_send(c,2,b,len+h);
}
static int xudp_read(xclient_t*c){
    unsigned char*b=c->packet;
    int n=lwip_recv(c->udp,b,sizeof c->packet,0);
    if(n<0 && (errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR))return 0;
    if(n<=16||n>(int)sizeof c->packet||b[0]!=1||xbe16(b+2)!=(unsigned)n-16)return 0;
    uint32_t seq=xbe32(b+12);
    if(seq<=c->remote)return 0;
    if(!xxor(c,b,b+16,(unsigned char*)c->buf,n-16))return -1;
    c->remote=seq;
    return n-16;
}
#include "xz_mcp.inc"
static int xtcp_pending(xclient_t *c,unsigned timeout)
{
    if(c->t.a!=c->t.b || mbedtls_ssl_get_bytes_avail(&c->t.ssl))return 1;
    int fd=c->t.fd;
    if(fd<0)return -1;
    fd_set read_set;FD_ZERO(&read_set);FD_SET(fd,&read_set);
    struct timeval interval={(long)(timeout/1000u),(long)(timeout%1000u)*1000};
    int r=lwip_select(fd+1,&read_set,NULL,NULL,&interval);
    if(r<0)return errno==EINTR?0:-1;
    return r && FD_ISSET(fd,&read_set)?1:0;
}
#include "xz_preflight.inc"

static bool xstart(xclient_t*c,cJSON*ws,cJSON*mq){
    if(ws && xstr(ws,"url") && !strncmp(xstr(ws,"url"),"wss://",6)){
        if(!xws_open(c,ws))return false;
        xstat.flags|=16;
    }else if(mq){
        if(!xmq_open(c,mq))return false;
        xstat.flags|=32;
    }else return xfail(13);
    char hello[288];
    snprintf(hello,sizeof hello,"{\"type\":\"hello\",\"version\":%d,\"transport\":\"%s\","
       "\"features\":{\"mcp\":true,\"mcp_20260728\":true,\"udp_probe\":false},\"audio_params\":{\"format\":\"opus\","
       "\"sample_rate\":16000,\"channels\":1,\"frame_duration\":60}}",
       c->mqtt?3:c->protocol,c->mqtt?"udp":"websocket");
    if(!xtext(c,hello))return xfail(29);
    uint32_t hello_at=rtos_get_time();
    for(int i=0;i<16 && rtos_get_time()-hello_at<12000u;i++){
        unsigned n=0;
        int incoming=xreceive(c,&n,12000);
        if(!incoming)continue;
        if(incoming!=1)return xfail(30);
        cJSON *root=cJSON_Parse(c->buf);
        const char*type=xstr(root,"type");
        if(!type||strcmp(type,"hello")){
            bool ok=!type || strcmp(type,"mcp") || xmcp(c,root);
            cJSON_Delete(root);
            if(!ok)return xfail(30);
            continue;
        }
        const char*sid=xstr(root,"session_id"),*tr=xstr(root,"transport");
        const char*fmt=xstr(xget(root,"audio_params"),"format");
        bool ok=tr&&!strcmp(tr,c->mqtt?"udp":"websocket")&&(!fmt||!strcmp(fmt,"opus"))&&
                xclean(sid,sizeof c->sid)&&!strchr(sid,'"')&&!strchr(sid,'\\');
        if(ok){strcpy(c->sid,sid);if(c->mqtt)ok=xudp_open(c,xget(root,"udp"));}
        cJSON_Delete(root);
        if(ok)xstat.flags|=64;
        return ok||xfail(31);
    }
    return xfail(30);
}

/* Preserve the 1.7 whole-utterance filter for weak microphones. The check
 * path uses only internally generated samples and never enables the ADC. */
static bool xopus(xclient_t *c,bool check,uint8_t *pcm,unsigned len)
{
    /* The SDK's libopus uses the media service callback table even for
     * memset. Register the OS adapter before calling any codec function. */
    static bool registered;
    if(!registered){
        if(bk_audio_osi_funcs_init()!=BK_OK)return xfail(32);
        registered=true;
    }
    int encsz=opus_encoder_get_size(1),decsz=opus_decoder_get_size(1);
    OpusEncoder *enc=psram_malloc(encsz);
    OpusDecoder *dec=check?psram_malloc(decsz):NULL;
    int16_t test[960]={0};
    unsigned char packet[1276];
    bool ok=false;
    if(!enc||opus_encoder_init(enc,16000,1,OPUS_APPLICATION_VOIP)||
       opus_encoder_ctl(enc,OPUS_SET_BITRATE(24000))||opus_encoder_ctl(enc,OPUS_SET_COMPLEXITY(1)))goto done;
    if(check){
        if(!dec||opus_decoder_init(dec,16000,1))goto done;
        for(int i=0;i<960;i++)test[i]=(i%32<16?1:-1)*2000;
        int n=opus_encode(enc,test,960,packet,sizeof packet);
        if(n<=0||opus_decode(dec,packet,n,test,960,0)!=960)goto done;
        for(int i=0;i<960;i++)if(test[i]>500||test[i]<-500){ok=true;break;}
        if(ok)xstat.flags|=128;
    }else{
        for(unsigned pos=0;pos<len;pos+=PCM_BYTES){
            uint32_t when=rtos_get_time();
            if(!xalive())goto done;
            int n=opus_encode(enc,(int16_t*)(pcm+pos),960,packet,sizeof packet);
            if(n<=0||!xaudio(c,packet,n)){xfail(34);goto done;}
            xstat.in_frames++;
            unsigned elapsed=rtos_get_time()-when;
            if(elapsed<10)rtos_delay_milliseconds(10-elapsed);
        }
        ok=true;
    }
done:
    xwipe(enc,encsz);xwipe(dec,decsz);mbedtls_platform_zeroize(packet,sizeof packet);
    mbedtls_platform_zeroize(test,sizeof test);
    return ok||xfail(32);
}
static bool xcmd(xclient_t*c,const char*fields){
    char json[352];
    int n=snprintf(json,sizeof json,"{\"session_id\":\"%s\",%s}",c->sid,fields);
    return n>0&&n<sizeof json&&xtext(c,json);
}
static int xnext(xclient_t*c,unsigned *n){
    if(!c->mqtt){
        int ready=xtcp_pending(c,100);
        return ready>0?xreceive(c,n,5000):ready;
    }
    if(c->t.a!=c->t.b||mbedtls_ssl_get_bytes_avail(&c->t.ssl))return xreceive(c,n,5000);
    int fd=c->t.fd,u=c->udp;
    fd_set both;FD_ZERO(&both);FD_SET(fd,&both);FD_SET(u,&both);
    struct timeval interval={0,50000};
    int r=lwip_select((fd>u?fd:u)+1,&both,NULL,NULL,&interval);
    if(r<0)return errno==EINTR?0:-1;
    if(!r)return 0;
    if(FD_ISSET(u,&both)){
        int k=xudp_read(c);
        if(k<=0)return k;
        *n=k;return 2;
    }
    return xreceive(c,n,5000);
}
#include "xz_speaker.inc"
#include "xz_reply.inc"
