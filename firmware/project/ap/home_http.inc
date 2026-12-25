/* Private, local-only InkCard transport. One non-blocking TCP connection
 * per report. No resolver, redirects, account, cookies or access token.
 * The owning worker supplies the clock, random source and cancellation.
 * Both the normal and host builds use mbed TLS. */
#include <mbedtls/gcm.h>
#include <mbedtls/sha256.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

enum { ICW_CHALLENGE=16, ICW_RECEIPT=16, ICW_IV=12, ICW_TAG=16,
       ICW_PLAIN=ICW_RECEIPT+HOME_SAMPLE_SIZE,
       ICW_PACKET=ICW_CHALLENGE+ICW_IV+ICW_PLAIN+ICW_TAG };
_Static_assert(ICW_PACKET==94,"ICW1 wire format");

static bool home_id(const home_target_t *target,uint8_t id[8])
{
    uint8_t digest[32];
    bool ok=!mbedtls_sha256(target->key,HOME_KEY_SIZE,digest,0);
    if(ok)memcpy(id,digest,8);
    ink_wipe(digest,sizeof digest);
    return ok;
}
static bool home_wait(int fd,bool send)
{
    while(home_live()){
        fd_set ready;
        FD_ZERO(&ready);
        FD_SET(fd,&ready);
        struct timeval slice={0,50000};
        int result=lwip_select(fd+1,send?NULL:&ready,send?&ready:NULL,NULL,&slice);
        if(result>0)return home_live();
        if(result<0 && errno!=EINTR)return false;
    }
    return false;
}
static bool home_write(int fd,const void *data,size_t size)
{
    const uint8_t *p=data;
    while(size){
        if(!home_wait(fd,true))return false;
        int n=lwip_send(fd,p,size,0);
        if(n<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR))continue;
        if(n<=0)return false;
        p+=n;size-=(size_t)n;
    }
    return true;
}
static bool home_name(const char *key,const char *end,const char *lower)
{
    for(;key<end && *lower;key++,lower++){
        unsigned c=(uint8_t)*key;
        if(c>='A' && c<='Z')c+='a'-'A';
        if(c!=(unsigned)*lower)return false;
    }
    return key==end && !*lower;
}
/* Accept only a bounded, fixed-length response. A normal HA 200 with no
 * body (missing webhook), a proxy login page or a redirect is not an ACK. */
static bool home_headers(const char *p,unsigned expected)
{
    if(strncmp(p,"HTTP/1.1 200 ",13) && strncmp(p,"HTTP/1.0 200 ",13))return false;
    const char *end=strstr(p,"\r\n");
    if(!end)return false;
    bool length=false;
    for(p=end+2;*p;p=end+2){
        end=strstr(p,"\r\n");
        if(!end)return false;
        if(p==end)return length;
        const char *colon=memchr(p,':',(size_t)(end-p));
        if(!colon || colon==p || *p==' ' || *p=='\t')return false;
        for(const char *q=p;q<colon;q++)if((uint8_t)*q<=32 || (uint8_t)*q>=127)return false;
        if(home_name(p,colon,"transfer-encoding") || home_name(p,colon,"content-encoding"))return false;
        if(!home_name(p,colon,"content-length"))continue;
        if(length)return false;
        const char *v=colon+1;
        while(v<end && (*v==' ' || *v=='\t'))v++;
        unsigned n=0;
        while(v<end && *v>='0' && *v<='9'){
            n=10u*n+(unsigned)(*v++-'0');
            if(n>expected)return false;
        }
        while(v<end && (*v==' ' || *v=='\t'))v++;
        if(v!=end || n!=expected)return false;
        length=true;
    }
    return false;
}
static bool home_read(int fd,uint8_t *body,unsigned size)
{
    char buf[1024+20+1];
    size_t used=0,header=0;
    while(used<sizeof buf-1){
        if(!home_wait(fd,false))return false;
        int n=lwip_recv(fd,buf+used,sizeof buf-1-used,0);
        if(n<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR))continue;
        if(n<=0)return false;
        used+=(size_t)n;
        if(!header){
            buf[used]=0;
            char *end=strstr(buf,"\r\n\r\n");
            if(!end){
                if(used>=1024 || memchr(buf,0,used))return false;
                continue;
            }
            header=(size_t)(end+4-buf);
            if(header>1024 || !home_headers(buf,size))return false;
        }
        if(used>header+size)return false;
        if(used==header+size){
            memcpy(body,buf+header,size);
            return !memcmp(body,"ICW1",4);
        }
    }
    return false;
}
static bool home_encrypt(const home_target_t *dst,const uint8_t sample[HOME_SAMPLE_SIZE],
                         uint8_t packet[ICW_PACKET],uint8_t receipt[ICW_RECEIPT])
{
    uint8_t plain[ICW_PLAIN];
    mbedtls_gcm_context aes;
    mbedtls_gcm_init(&aes);
    uint8_t *iv=packet+ICW_CHALLENGE,*cipher=iv+ICW_IV;
    bool ok=home_random(iv,ICW_IV) && home_random(plain,ICW_RECEIPT);
    if(ok){
        memcpy(receipt,plain,ICW_RECEIPT);
        memcpy(plain+ICW_RECEIPT,sample,HOME_SAMPLE_SIZE);
        ok=!mbedtls_gcm_setkey(&aes,MBEDTLS_CIPHER_ID_AES,dst->key,256) &&
           !mbedtls_gcm_crypt_and_tag(&aes,MBEDTLS_GCM_ENCRYPT,sizeof plain,
                iv,ICW_IV,packet,ICW_CHALLENGE,plain,cipher,ICW_TAG,cipher+ICW_PLAIN);
    }
    mbedtls_gcm_free(&aes);
    ink_wipe(plain,sizeof plain);
    return ok;
}
static home_status_t home_session(int fd,const home_target_t *dst,const uint8_t *sample)
{
    uint8_t id[8];
    if(!home_id(dst,id))return HOME_LOCAL;
    char path[96],msg[350];
    const uint8_t *h=dst->host;
    int n=snprintf(path,sizeof path,
        "/api/webhook/inkcard_%02x%02x%02x%02x%02x%02x%02x%02x HTTP/1.1\r\nHost: %u.%u.%u.%u:%u\r\n",
        id[0],id[1],id[2],id[3],id[4],id[5],id[6],id[7],h[0],h[1],h[2],h[3],dst->port);
    if(n<=0 || (size_t)n>=sizeof path)return HOME_LOCAL;
    n=snprintf(msg,sizeof msg,"GET %sAccept-Encoding: identity\r\nConnection: keep-alive\r\n\r\n",path);
    if(n<=0 || (size_t)n>=sizeof msg)return HOME_LOCAL;
    if(!home_write(fd,msg,(size_t)n))return HOME_NETWORK;
    uint8_t packet[ICW_PACKET],receipt[ICW_RECEIPT],answer[4+ICW_RECEIPT];
    if(!home_read(fd,packet,ICW_CHALLENGE))return HOME_PAIR;
    n=snprintf(msg,sizeof msg,"POST %sAccept-Encoding: identity\r\nConnection: close\r\n"
        "Content-Type: application/octet-stream\r\nContent-Length: %u\r\n\r\n",path,(unsigned)sizeof packet);
    if(n<=0 || (size_t)n+sizeof packet>sizeof msg)return HOME_LOCAL;
    if(!home_encrypt(dst,sample,packet,receipt))return HOME_LOCAL;
    /* Coalesce header and body. Waiting for a delayed TCP ACK here would
     * extend the battery radio window for every report. */
    memcpy(msg+n,packet,sizeof packet);
    home_status_t result=HOME_NETWORK;
    if(home_write(fd,msg,(size_t)n+sizeof packet)){
        result=home_read(fd,answer,sizeof answer) && !memcmp(answer+4,receipt,sizeof receipt)?
            HOME_ACK:HOME_REPLY;
    }
    ink_wipe(receipt,sizeof receipt);
    return result;
}
static home_status_t home_send(const home_target_t *dst,const uint8_t *sample)
{
    if(!home_live())return HOME_NETWORK;
    int fd=lwip_socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if(fd<0)return HOME_NETWORK;
    unsigned long nb=1;
    home_status_t result=HOME_NETWORK;
    struct sockaddr_in addr={0};
    addr.sin_family=AF_INET;
    addr.sin_port=htons(dst->port);
    memcpy(&addr.sin_addr.s_addr,dst->host,4);
    if(lwip_ioctl(fd,FIONBIO,&nb))goto out;
    if(lwip_connect(fd,(struct sockaddr *)&addr,sizeof addr)){
        int error=0;
        socklen_t len=sizeof error;
        if(errno!=EINPROGRESS || !home_wait(fd,true) ||
           lwip_getsockopt(fd,SOL_SOCKET,SO_ERROR,&error,&len) || error)goto out;
    }
    result=home_session(fd,dst,sample);
out:
    lwip_close(fd);
    return result;
}
