/* Fixed provider only. Verify against the authenticated host digest before decoding. */
#include <lwip/netdb.h>
#include <stdio.h>
#include <strings.h>
#include <stdlib.h>
#include "ff.h"
#include "connectivity.h"
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include "vendor/minimp3.h"
#include <driver/gpio.h>

#define LOGM(...) BK_LOGI("tune",__VA_ARGS__)
enum { HEADER_MAX=4096 };
#define MUSIC_BYTES (music_job.size)
static bool music_hash(const uint8_t *data)
{
    uint8_t hash[32]={0};
    const mbedtls_md_info_t *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if(!md || mbedtls_md(md,data,MUSIC_BYTES,hash))return false;
    bool ok=!memcmp(hash,music_job.sha,sizeof(hash));
    LOGM("SHA ok=%d prefix=%02x%02x%02x%02x\r\n",ok,hash[0],hash[1],hash[2],hash[3]);
    return ok;
}
static bool cdn(char *host, char *uri, const char *url)
{
    if (!strncmp(url,"http://",7)) url+=7;
    else return false;
    const char *path=strchr(url,'/');
    const char suffix[]=".music.126.net";
    if(!path || path-url>=80 || path-url<=(int)strlen(suffix) || strlen(path)>=1536 ||
       strncmp(path-strlen(suffix),suffix,strlen(suffix)))return false;
    for(const char *p=url;p<path-strlen(suffix);p++)
        if(!((*p>='a'&&*p<='z')||(*p>='0'&&*p<='9')||*p=='-'))return false;
    for(const char *p=path;*p;p++)if((unsigned char)*p<=32 || *p==127)return false;
    memcpy(host,url,path-url);host[path-url]=0;
    strcpy(uri,path);
    return true;
}
static int open_http(const char *host)
{
    struct addrinfo hints={0},*list=NULL;
    hints.ai_family=AF_INET;hints.ai_socktype=SOCK_STREAM;
    if (lwip_getaddrinfo(host,NULL,&hints,&list) || !list) { LOGM("DNS failed\r\n"); return -1; }
    struct sockaddr_in a=*(struct sockaddr_in*)list->ai_addr;
    lwip_freeaddrinfo(list);
    uint32_t ip=ntohl(a.sin_addr.s_addr);
    if((ip>>24)==0 || (ip>>24)==127 || (ip>>24)==10 || (ip>>16)==0xc0a8 ||
        (ip>>16)==0xa9fe || (ip>>20)==0xac1 || (ip>>28)>=14) return -1;
    a.sin_port=htons(80);
    int fd=lwip_socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if(fd<0)return -1;
    unsigned long nonblocking=1;
    if (!lwip_ioctl(fd,FIONBIO,&nonblocking)) {
        if (!lwip_connect(fd,(struct sockaddr*)&a,sizeof(a)))return fd;
        if (errno==EINPROGRESS && wait_socket(fd,true,rtos_get_time(),8000)) {
            int err=0;socklen_t len=sizeof(err);
            if(!lwip_getsockopt(fd,SOL_SOCKET,SO_ERROR,&err,&len) && !err)return fd;
        }
    }
    lwip_close(fd);return -1;
}

static int fetch_one(uint8_t *data,char *host,char *uri,int hop,char *head)
{
    int fd=open_http(host);
    if(fd<0){ LOGM("link failed hop=%d errno=%d\r\n",hop,errno);return -1; }
    int rc=-1;
    char range[78];
    snprintf(range,sizeof(range),"Range: bytes=0-%u\r\n",MUSIC_BYTES-1);
    int n=snprintf(head,HEADER_MAX,"GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: InkCard/1.4\r\nAccept: */*\r\nAccept-Encoding: identity\r\n%sConnection: close\r\n\r\n",
                 uri,host,hop?range:"");
    if(n<=0||n>=HEADER_MAX||!exchange(fd,true,(uint8_t*)head,n,6000))goto done;
    int pos=0;
    char *end=NULL;
    uint32_t t=rtos_get_time();
    while (pos<HEADER_MAX-1 && wait_socket(fd,false,t,9000)) {
        int r=lwip_recv(fd,head+pos,HEADER_MAX-1-pos,0);
        if(r<=0)break;
        pos+=r;
        head[pos]=0;
        end=strstr(head,"\r\n\r\n");
        if(end)break;
    }
    if (!end) { LOGM("headers failed hop=%d n=%d\r\n",hop,pos); goto done; }
    char *body=end+4;
    *end=0;
    char *p=strchr(head,' ');
    if(!p || strncmp(head,"HTTP/1.",7))goto done;
    int code=atoi(p+1);
    LOGM("HTTP hop=%d status=%d\r\n",hop,code);
    bool chunked=false;
    char *location=NULL,*field=strstr(head,"\r\n");
    while(field) {
        field+=2;
        char *next=strstr(field,"\r\n");
        if (next)*next=0;
        if(!strncasecmp(field,"Location:",9)){
            location=field+9;
            while(*location==' '||*location=='\t')location++;
        }
        if(!strncasecmp(field,"Transfer-Encoding:",18))chunked=true;
        field=next;
    }
    if(!hop && (code==301||code==302||code==307||code==308)){
        if(location && cdn(host,uri,location))rc=1;
        else LOGM("redirect not eligible\r\n");
        goto done;
    }
    if(!hop || (code!=200&&code!=206) || chunked)goto done;
    unsigned got=pos-(int)(body-head);
    if(got>MUSIC_BYTES)goto done;
    memcpy(data,body,got);
    while(got<MUSIC_BYTES && rtos_get_time()-t<70000) {
        unsigned len=MUSIC_BYTES-got;
        if(len>8192)len=8192;
        if(!exchange(fd,false,data+got,len,6000))break;
        got+=len;
        __atomic_store_n(&music_received,got,__ATOMIC_RELAXED);
    }
    LOGM("received=%u ms=%u\r\n",got,(unsigned)(rtos_get_time()-t));
    if(got==MUSIC_BYTES && music_hash(data))rc=0;
    else if(got<MUSIC_BYTES)rc=-2;
done:
    lwip_close(fd);
    return rc;
}
static bool music_fetch(uint8_t *data)
{
    char host[80]="music.163.com";
    char uri[1536];
    snprintf(uri,sizeof(uri),"/song/media/outer/url?id=%s.mp3",music_job.id);
    char *head=psram_malloc(HEADER_MAX);
    if(!head)return false;
    int rc=fetch_one(data,host,uri,0,head);
    if(rc==1) {
        rc=fetch_one(data,host,uri,1,head);
        if(rc==-2 && !cancelled() && net_online()){
            rtos_delay_milliseconds(500);
            rc=fetch_one(data,host,uri,1,head);
        }
    }
    psram_free(head);
    return rc==0;
}
