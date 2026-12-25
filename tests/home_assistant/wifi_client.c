/* Loopback harness for the firmware HTTP client. Use the production
 * packet code and TLS library. No connection to a device or a LAN. */
#include <arpa/inet.h>
#include <assert.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/random.h>
#include <sys/select.h>
#include <time.h>
#include <unistd.h>
#include <signal.h>
#include "home_policy.h"
#define lwip_socket socket
#define lwip_ioctl ioctl
#define lwip_connect connect
#define lwip_getsockopt getsockopt
#define lwip_select select
#define lwip_send send
#define lwip_recv recv
#define lwip_close close
static uint64_t deadline;
static uint64_t millis(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}
static bool home_live(void){return millis()<deadline;}
static bool home_random(void *buf,size_t n){return getrandom(buf,n,0)==(ssize_t)n;}
static void ink_wipe(void *p,size_t n){volatile uint8_t *b=p;while(n--)*b++=0;}
#include "home_http.inc"

int main(int argc,char **argv)
{
    signal(SIGPIPE,SIG_IGN);
    assert(home_headers("HTTP/1.1 200 OK\r\ncOnTent-LengTh:16\r\n\r\n",16));
    assert(!home_headers("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n",16));
    assert(!home_headers("HTTP/1.1 200 OK\r\nContent-Length: 16\r\nContent-Length: 16\r\n\r\n",16));
    assert(!home_headers("HTTP/1.1 200 OK\r\nContent-Length: 16\r\nTransfer-Encoding: chunked\r\n\r\n",16));
    assert(!home_headers("HTTP/1.1 302 Found\r\nContent-Length: 16\r\n\r\n",16));
    assert(!home_headers("HTTP/1.1 200 OK\r\nContent-Length: 16z\r\n\r\n",16));
    if(argc!=2)return 64;
    int port=atoi(argv[1]);
    if(port<=0 || port>65535)return 64;
    home_target_t t={.host={127,0,0,1},.port=(uint16_t)port};
    uint8_t sample[HOME_SAMPLE_SIZE];
    if(fread(t.key,1,sizeof t.key,stdin)!=sizeof t.key ||
       fread(sample,1,sizeof sample,stdin)!=sizeof sample)return 65;
    deadline=millis()+HOME_HTTP_MS;
    home_status_t result=home_send(&t,sample);
    ink_wipe(&t,sizeof t);
    return result==HOME_ACK?0:10+(int)result;
}
