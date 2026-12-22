/* HTTPS, WSS and MQTT/TLS use the same bounded, cancellable transport.
 * No unverified TLS or plaintext fallback. Do not log packets or identifiers. */
#include <lwip/netdb.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha1.h>
#include <mbedtls/aes.h>
#include <modules/opus.h>
#include "audio_osi_wrapper.h"
#include "bk_ef.h"
#include "connectivity.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include "xz_ca.inc"
#define XZ_HOST "api.tenclass.net"
#define XZ_VERSION "3.0.11"
enum { X_CAP=12288, X_AUDIO=1500, X_TIMEOUT=12000 };
enum { X_IDLE, X_CONNECT, X_BIND, X_READY, X_LISTEN, X_WAIT, X_TEXT, X_DONE, X_ERROR, X_QUIET, X_FOLLOW };
static struct {
    unsigned phase, error, flags, http;
    char code[12];
    int tls;
    unsigned played,play_samples,play_fault;
    unsigned in_frames,out_frames,text_lines,heard_lines;
} xstat;
static volatile bool xprobe;
static bool xknown;
static void xphase(unsigned n){__atomic_store_n(&xstat.phase,n,__ATOMIC_RELEASE);}
static bool xfail(int e){
    if(!xstat.error)xstat.error=e;
    return false;
}
static bool xalive(void){return !cancelled() && net_online();}
static void xwipe(void *p,size_t n){if(p){mbedtls_platform_zeroize(p,n);psram_free(p);}}
typedef struct {
    int fd;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_x509_crt ca;
    unsigned char rx[2048];
    unsigned a,b;
} xtls_t;
typedef struct {
    xtls_t t;
    char mac[20],uuid[40],host[128],path[640],sid[160],topic[256];
    char buf[X_CAP+1],tx[X_CAP+1];
    int port,udp,protocol;
    unsigned seq,remote;
    unsigned char nonce[16];
    mbedtls_aes_context aes;
    bool mqtt,answer_window;
    unsigned char packet[X_AUDIO+32];
} xclient_t;
static int xrng(void *unused,unsigned char *p,size_t n)
{
    (void)unused;
    while(n){
        unsigned char raw[32] __attribute__((aligned(4)));
        if(bk_fill_rand(raw,sizeof(raw))!=BK_OK)return -1;
        size_t k=n>sizeof(raw)?sizeof(raw):n;
        memcpy(p,raw,k);p+=k;n-=k;mbedtls_platform_zeroize(raw,sizeof(raw));
    }
    return 0;
}
static bool xid(xclient_t *c)
{
    uint8_t m[6],id[16];
    if(!net_mac(m))return xfail(1);
    snprintf(c->mac,sizeof c->mac,"%02x:%02x:%02x:%02x:%02x:%02x",m[0],m[1],m[2],m[3],m[4],m[5]);
    if(bk_get_env_enhance("ink.xz.uuid",id,16)!=16 || (id[6]&240)!=64 || (id[8]&192)!=128){
        if(xrng(NULL,id,16))return xfail(2);
        id[6]=(id[6]&15)|64;id[8]=(id[8]&63)|128;
        if(bk_set_env_enhance("ink.xz.uuid",id,16)!=EF_NO_ERR)return xfail(2);
    }
    char *p=c->uuid;
    for(int i=0;i<16;i++){
        if(i==4||i==6||i==8||i==10)*p++='-';
        snprintf(p,3,"%02x",id[i]);p+=2;
    }
    return true;
}
static bool xresolve(const char *host,int port,struct sockaddr_in *out)
{
    struct addrinfo hints={0},*a=NULL;
    hints.ai_family=AF_INET;hints.ai_socktype=SOCK_STREAM;
    if(port<1||port>65535||lwip_getaddrinfo(host,NULL,&hints,&a)||!a)return xfail(3);
    *out=*(struct sockaddr_in*)a->ai_addr;
    lwip_freeaddrinfo(a);out->sin_port=htons(port);
    uint32_t ip=ntohl(out->sin_addr.s_addr);
    if((ip>>24)==0||(ip>>24)==127||(ip>>24)==10||(ip>>16)==0xc0a8||
       (ip>>16)==0xa9fe||(ip>>20)==0xac1||(ip>>28)>=14)return xfail(3);
    return true;
}
static int xbio_send(void *p,const unsigned char*b,size_t n){
    int r=lwip_send(((xtls_t*)p)->fd,b,n,0);
    if(r<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR))return MBEDTLS_ERR_SSL_WANT_WRITE;
    return r;
}
static int xbio_recv(void *p,unsigned char*b,size_t n){
    int r=lwip_recv(((xtls_t*)p)->fd,b,n,0);
    if(r<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR))return MBEDTLS_ERR_SSL_WANT_READ;
    return r;
}
static bool xwant(xtls_t*t,int r,uint32_t since,uint32_t ms){
    if(r!=MBEDTLS_ERR_SSL_WANT_WRITE&&r!=MBEDTLS_ERR_SSL_WANT_READ){xstat.tls=r;return false;}
    return wait_socket(t->fd,r==MBEDTLS_ERR_SSL_WANT_WRITE,since,ms);
}
static void xclose(xtls_t*t){
    if(t->fd>=0)lwip_close(t->fd);
    t->fd=-1;
    mbedtls_ssl_free(&t->ssl);
    mbedtls_ssl_config_free(&t->conf);
    mbedtls_x509_crt_free(&t->ca);
    t->a=t->b=0;
}
/* The SDK omits wall-clock checks. Use a build-time lower bound until
 * authenticated service time has been received. */
static uint32_t xday;
static uint32_t xdate(const mbedtls_x509_time *d){return d->year*10000+d->mon*100+d->day;}
static uint32_t xepoch_day(uint32_t s){
    unsigned days=s/86400,year=1970,mon=1;
    static const unsigned md[]={31,28,31,30,31,30,31,31,30,31,30,31};
    while(1){
        bool leap=!(year%4)&&((year%100)||!(year%400));unsigned n=365+leap;
        if(days<n){
            while(mon<=12){
                unsigned k=md[mon-1]+(mon==2&&leap);
                if(days<k)break;
                days-=k;mon++;
            }
            return year*10000+mon*100+days+1;
        }
        days-=n;year++;
    }
}
static int xcert(void *unused,mbedtls_x509_crt *crt,int depth,uint32_t *flags){
    (void)unused;(void)depth;
    uint32_t d=xday?xday:20261218;
    if(xdate(&crt->valid_to)<d)*flags|=MBEDTLS_X509_BADCERT_EXPIRED;
    if(xday && xdate(&crt->valid_from)>d)*flags|=MBEDTLS_X509_BADCERT_FUTURE;
    return 0;
}
static bool xopen(xtls_t*t,const char *host,int port){
    struct sockaddr_in a={0}; unsigned long nb=1;
    if(!xresolve(host,port,&a))return false;
    BK_LOGI("ink","XZ DNS OK\r\n");
    t->fd=lwip_socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if(t->fd<0||lwip_ioctl(t->fd,FIONBIO,&nb))return xfail(4);
    if(lwip_connect(t->fd,(struct sockaddr*)&a,sizeof a)){
        int err=0;socklen_t n=sizeof err;
        if(errno!=EINPROGRESS||!wait_socket(t->fd,true,rtos_get_time(),8500)||
           lwip_getsockopt(t->fd,SOL_SOCKET,SO_ERROR,&err,&n)||err)return xfail(4);
    }
    mbedtls_ssl_init(&t->ssl);mbedtls_ssl_config_init(&t->conf);mbedtls_x509_crt_init(&t->ca);
    unsigned roots=0;
    for(unsigned i=0;i<sizeof xzc_list/sizeof xzc_list[0];i++)
        if(!mbedtls_x509_crt_parse_der(&t->ca,xzc_list[i].p,xzc_list[i].n))roots++;
    if(!roots||mbedtls_ssl_config_defaults(&t->conf,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT))return xfail(5);
    mbedtls_ssl_conf_rng(&t->conf,xrng,NULL);
    mbedtls_ssl_conf_ca_chain(&t->conf,&t->ca,NULL);
    mbedtls_ssl_conf_authmode(&t->conf,MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_verify(&t->conf,xcert,NULL);
    if(mbedtls_ssl_setup(&t->ssl,&t->conf)||mbedtls_ssl_set_hostname(&t->ssl,host))return xfail(5);
    mbedtls_ssl_set_bio(&t->ssl,t,xbio_send,xbio_recv,NULL);
    uint32_t since=rtos_get_time();
    for(;;){
        int rc=mbedtls_ssl_handshake(&t->ssl);
        if(!rc)break;
        if(!xwant(t,rc,since,15000))return xfail(6);
    }
    if(mbedtls_ssl_get_verify_result(&t->ssl))return xfail(6);
    BK_LOGI("ink","XZ TLS OK\r\n");
    return true;
}
static bool xsend(xtls_t*t,const void*data,size_t size){
    const unsigned char*p=data;
    uint32_t start=rtos_get_time();
    while(size && xalive()){
        int r=mbedtls_ssl_write(&t->ssl,p,size>2048?2048:size);
        if(r>0){p+=r;size-=r;}
        else if(!xwant(t,r,start,X_TIMEOUT))return xfail(7);
    }
    return !size;
}
static int xfill(xtls_t*t,uint32_t start,uint32_t timeout){
    while(xalive()){
        int r=mbedtls_ssl_read(&t->ssl,t->rx,sizeof t->rx);
        if(r>0){t->b=r;t->a=0;return 1;}
        if(!r||r==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)return 0;
        if(!xwant(t,r,start,timeout))break;
    }
    return -1;
}
static bool xread(xtls_t*t,void*data,unsigned len,unsigned timeout){
    unsigned char*p=data;uint32_t start=rtos_get_time();
    while(len){
        if(t->a==t->b && xfill(t,start,timeout)!=1)return xfail(8);
        unsigned n=t->b-t->a;if(n>len)n=len;
        memcpy(p,t->rx+t->a,n);p+=n;t->a+=n;len-=n;
    }
    return true;
}
static bool xline(xtls_t*t,char*buf,unsigned cap){
    for(unsigned i=0;i+1<cap;i++){
        if(!xread(t,buf+i,1,X_TIMEOUT))return false;
        if(buf[i]=='\n'){buf[i&&buf[i-1]=='\r'?i-1:i]=0;return true;}
    }
    return xfail(9);
}
static int xhttp(xclient_t*c,const char*accept){
    char line[1536];
    xtls_t*t=&c->t;
    if(!xline(t,line,sizeof line)||strncmp(line,"HTTP/1.",7)||strlen(line)<12)return 0;
    int status=atoi(line+9);xstat.http=status;
    long n=-1;bool chunks=false,matched=false,upgrade=false;
    unsigned total=0;
    while(xline(t,line,sizeof line)){
        if(!*line)break;
        if((total+=strlen(line))>12288)return 0;
        char *v=strchr(line,':');if(!v)continue;
        *v++=0;while(*v==' '||*v=='\t')v++;
        if(!strcasecmp(line,"Content-Length"))n=strtol(v,NULL,10);
        if(!strcasecmp(line,"Transfer-Encoding")&&!strcasecmp(v,"chunked"))chunks=true;
        if(accept&&!strcasecmp(line,"Sec-WebSocket-Accept")&&!strcmp(v,accept))matched=true;
        if(!strcasecmp(line,"Upgrade")&&!strcasecmp(v,"websocket"))upgrade=true;
    }
    if(xstat.error)return 0;
    if(accept)return status==101 && matched && upgrade ? 101:0;
    if(status!=200)return status;
    unsigned used=0;
    if(chunks){
        for(;;){
            if(!xline(t,line,sizeof line))return 0;
            char *end;unsigned long k=strtoul(line,&end,16);
            if(end==line||k>X_CAP-used)return 0;
            if(!k)break;
            if(!xread(t,c->buf+used,k,X_TIMEOUT)||!xline(t,line,sizeof line)||line[0])return 0;
            used+=k;
        }
    }else if(n>=0){
        if(n>X_CAP||!xread(t,c->buf,n,X_TIMEOUT))return 0;
        used=n;
    }else while(used<X_CAP){
        if(t->a==t->b){
            int r=xfill(t,rtos_get_time(),X_TIMEOUT);if(!r)break;if(r<0)return 0;
        }
        c->buf[used++]=(char)t->rx[t->a++];
    }
    c->buf[used]=0;
    return status;
}
