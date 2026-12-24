/* CLI dot extensions pass a single short token from the CP console to the AP.
 * No audio, URLs, keys or plaintext commands are accepted here. */
#include <bk_private/bk_cli.h>
static bool usb_start,usb_live;
static unsigned enrollment_bytes;
static uint8_t usb_header[4],usb_public[65];
static unsigned usb_count;
static uint8_t usb_in[MSG_LEN+16];
static int digit16(char ch)
{
    if(ch>='0' && ch<='9')return ch-'0';
    if(ch>='a' && ch<='f')return ch-'a'+10;
    return -1;
}
static void usb_input(char *out,int len,int argc,char **argv)
{
    if(out && len>0)out[0]=0;
    if(argc!=1 || strncmp(argv[0],"inkmu.",6))return;
    const char *s=argv[0]+6;
    if(!strcmp(s,"k") || !strcmp(s,"x")){scope_heartbeat(*s=='x');return;}
    /* Registration carries only a public point and still requires an
     * opened local enrollment screen and a matching-code confirmation. */
    if(*s=='p' && s[1]>='0' && s[1]<='2' && control_pairing()){
        unsigned at=(s[1]-'0')*32u,n=at==64?1u:32u;
        if(strlen(s+2)!=2*n)return;
        uint8_t b[32];
        for(unsigned i=0;i<n;i++){
            int a=digit16(s[2+2*i]),z=digit16(s[3+2*i]);
            if(a<0 || z<0)return;
            b[i]=(a<<4)|z;
        }
        uint32_t f=rtos_enter_critical();
        if(!usb_live && !usb_start && (!at || at==enrollment_bytes)){
            memcpy(usb_public+at,b,n);enrollment_bytes=at+n;
        }
        rtos_exit_critical(f);return;
    }
    if(*s=='h' && (!s[1] || (!s[2] && ((s[1]>='0' && s[1]<='3') || s[1]=='p')))){
        uint32_t f=rtos_enter_critical();
        bool start=!usb_live && !usb_start && (s[1]!='p' || enrollment_bytes==65);
        if(start){
            memcpy(usb_header,s[1]?"IC20":"ICM1",4);
            if(s[1])usb_header[3]=s[1]=='p'?'P':s[1];
            usb_start=true;enrollment_bytes=0;
        }
        rtos_exit_critical(f);
        if(start)notify_listener();
        return;
    }
    if(*s<'0'||*s>'6')return;
    unsigned offset=(unsigned)(*s++-'0')*32;
    unsigned n=sizeof(usb_in)-offset;
    if(n>32)n=32;
    if(strlen(s)!=2*n)return;
    uint8_t chunk[32];
    for(unsigned i=0;i<n;i++){
        int hi=digit16(s[i*2]),lo=digit16(s[i*2+1]);
        if(hi<0||lo<0)return;
        chunk[i]=(hi<<4)|lo;
    }
    uint32_t f=rtos_enter_critical();
    if(usb_live && offset==usb_count){
        memcpy(usb_in+offset,chunk,n);
        usb_count+=n;
    }
    rtos_exit_critical(f);
}
static const struct cli_command music_usb_command={"inkmu","InkCard music",usb_input};
static bool music_usb_io(uint8_t *data,unsigned len,bool writing)
{
    if(!writing){
        if(len==4){memcpy(data,usb_header,4);return true;}
        if(len==65){memcpy(data,usb_public,65);return true;}
        if(len!=sizeof(usb_in))return false;
        uint32_t t=rtos_get_time();
        while(rtos_get_time()-t<4800){
            uint32_t f=rtos_enter_critical();
            bool ready=usb_count==len;
            rtos_exit_critical(f);
            if(ready){
                memcpy(data,usb_in,len);
                f=rtos_enter_critical();usb_count=0;rtos_exit_critical(f);
                return true;
            }
            rtos_delay_milliseconds(8);
        }
        LOGM("USB incomplete %u\r\n",usb_count);
        return false;
    }
    const char hex[]="0123456789abcdef";
    for(unsigned pos=0;pos<len;pos+=32){
        char line[65];
        unsigned n=len-pos;
        if(n>32)n=32;
        for(unsigned k=0;k<n;k++){
            line[2*k]=hex[data[pos+k]>>4];
            line[2*k+1]=hex[data[pos+k]&15];
        }
        line[2*n]=0;
        LOGM("IK%s%u=%s\r\n",len==69?"H":"R",pos/32,line);
        rtos_delay_milliseconds(15);
    }
    return true;
}
